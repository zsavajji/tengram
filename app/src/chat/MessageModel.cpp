#include "chat/MessageModel.h"

#include "chat/Albums.h"
#include "core/EngineLink.h"
#include "core/Moves.h"
#include "media/PreviewMaker.h"
#include "settings/Settings.h"
#include "core/colors.h"
#include "core/dates.h"

#include <bb/utility/i18n/Formatting>
#include <QDateTime>
#include <QDebug>
#include <QElapsedTimer>
#include <QFile>
#include <QTimer>
#include <QtConcurrentRun>
#include <QHash>
#include <QLocale>
#include <QSet>

using namespace bb::cascades;
using namespace bb::utility::i18n;

static const int kPage = 50;
static const int kPageMin = 20;
// About a screen of entries.
static const int kNearTop = 8;
static const int kNearBottom = 20;
// Lets the page's push reach the system before the first page takes the UI thread.
static const int kFirstLoadMs = 50;
static const int kRestMs = 700;
static const int kHistoryMs = 15000;
// Floor of an empty chat: nothing is old enough to show.
static const qint64 kNoFloor = 0x7fffffffffffffffLL;
// Wait for the window's first chat.newer reply; a failed request gives none and the spinner would stay.
static const int kWindowGiveUpMs = 15000;
// m_low before the list reports a position: far, so no stale guess loads newer rows.
static const int kFar = 0x7fffffff;

bool MessageModel::lessThan(const Msg &a, const Msg &b)
{
    return a.ts < b.ts || (a.ts == b.ts && a.rowid < b.rowid);
}

MessageModel::MessageModel(EngineLink *engine, const QString &chat, bool group, bool channel, bool secret, int topic, const QString &thread, QObject *parent)
    : DataModel(parent)
    , m_engine(engine)
    , m_chat(chat)
    , m_group(group)
    , m_channel(channel)
    , m_secret(secret)
    , m_topic(topic)
    , m_thread(thread.toLongLong())
    , m_translate(readTranslate())
    , m_retries(0)
    , m_floor(0)
    , m_floorKnown(false)
    , m_seenFirst(-1)
    , m_top(0)
    , m_more(false)
    , m_starved(false)
    , m_loading(true)
    , m_openLimit(50)
    , m_bridgePages(0)
    , m_bridgeNewest(0)
    , m_bridgeBefore(0)
    , m_holdOlder(false)
    , m_window(false)
    , m_restPending(false)
    , m_newerMore(false)
    , m_readInbox(0)
    , m_low(kFar)
    , m_region(bb::system::LocaleType::Region)
    , m_now(0)
    , m_titlesDay(0)
    , m_localCount(0)
{
    connect(engine, SIGNAL(msgsChanged(QString, QStringList)), this,
            SLOT(onMsgs(QString, QStringList)));
    connect(engine, SIGNAL(connectedChanged()), this, SLOT(onConnected()));
    connect(engine, SIGNAL(replied(QString, QString, QVariant)), this,
            SLOT(onReplied(QString, QString, QVariant)));
    connect(engine, SIGNAL(photo(QString, QString)), this, SLOT(onPhoto(QString, QString)));
    connect(engine, SIGNAL(chatsChanged(QStringList)), this, SLOT(onChats(QStringList)));
    connect(engine, SIGNAL(failed(QString, QString, QString)), this, SLOT(onFailed(QString, QString, QString)));
    m_retry.setSingleShot(true);
    connect(&m_retry, SIGNAL(timeout()), this, SLOT(retryTranslate()));
    m_trSoon.setSingleShot(true);
    connect(&m_trSoon, SIGNAL(timeout()), this, SLOT(askTranslate()));
    m_checker = new QFutureWatcher<QHash<QString, bool> >(this);
    connect(m_checker, SIGNAL(finished()), this, SLOT(onFilesChecked()));
    m_checkSoon.setSingleShot(true);
    m_checkSoon.setInterval(0);
    connect(&m_checkSoon, SIGNAL(timeout()), this, SLOT(checkFiles()));
    connect(PreviewMaker::instance(), SIGNAL(ready(QStringList)), this, SLOT(onPreviews(QStringList)));
    m_historyAt.invalidate();
    m_bridgeAt.invalidate();
    m_newerAt.invalidate();
    m_historyRetry.setSingleShot(true);
    m_historyRetry.setInterval(kHistoryMs);
    connect(&m_historyRetry, SIGNAL(timeout()), this, SLOT(retryHistory()));
    m_edgeSync.setSingleShot(true);
    m_edgeSync.setInterval(0);
    connect(&m_edgeSync, SIGNAL(timeout()), this, SLOT(syncEdge()));
    m_windowGiveUp.setSingleShot(true);
    m_windowGiveUp.setInterval(kWindowGiveUpMs);
    connect(&m_windowGiveUp, SIGNAL(timeout()), this, SLOT(giveUp()));
    m_restTimer.setSingleShot(true);
    m_restTimer.setInterval(kRestMs);
    connect(&m_restTimer, SIGNAL(timeout()), this, SLOT(loadRest()));
    m_expiry.setInterval(1000);
    connect(&m_expiry, SIGNAL(timeout()), this, SLOT(tickExpiry()));
    m_liveTick.setInterval(30000);
    connect(&m_liveTick, SIGNAL(timeout()), this, SLOT(tickLive()));
    connect(engine, SIGNAL(fullscreenChanged()), this, SLOT(onFullscreen()));
    m_localExpiry.setInterval(1000);
    connect(&m_localExpiry, SIGNAL(timeout()), this, SLOT(tickLocal()));
    findUnread();
    QTimer::singleShot(kFirstLoadMs, this, SLOT(loadFirst()));
}

// The page moves first, with a spinner: building cards holds the UI thread.
void MessageModel::loadFirst()
{
    if (m_window) {
        askWindow();
        m_windowGiveUp.start();
        return;
    }
    QElapsedTimer took;
    took.start();
    m_holdOlder = !m_unreadId.isEmpty(); // rebuild stops at the divider until the page releases the rest
    const bool atNewest = m_unreadId.isEmpty();
    loadPage(atNewest ? kBudget : 0);
    for (int more = 0; more < 4 && !m_unreadId.isEmpty() && entryOf(m_unreadId) < 0 && !m_starved; ++more)
        loadPage();
    if (!m_unreadId.isEmpty() && entryOf(m_unreadId) < 0) {
        m_unreadId.clear();
        m_holdOlder = false;
    }
    if (atNewest && !m_all.isEmpty() && !m_starved) {
        m_restPending = true;
        m_restTimer.start();
    }
    m_loading = false;
    emit loadingChanged();
    m_edgeSync.start();
    askOlder();
    qDebug() << "chat: first page," << m_all.size() << "messages in" << took.elapsed() << "ms"
             << (m_unreadId.isEmpty() ? "" : "(opens at the first unread)");
}

void MessageModel::loadRest()
{
    if (!m_restPending)
        return;
    m_restPending = false;
    m_edgeSync.start();
    if (m_loading || atStart())
        return;
    loadPage();
}

int MessageModel::childCount(const QVariantList &indexPath)
{
    return indexPath.isEmpty() ? m_entries.size() : 0;
}

bool MessageModel::hasChildren(const QVariantList &indexPath)
{
    return indexPath.isEmpty() && !m_entries.isEmpty();
}

QString MessageModel::itemType(const QVariantList &indexPath)
{
    const Entry e = m_entries.value(indexPath.value(0).toInt());
    if (e.key == "loading")
        return "loading";
    if (e.msg < 0)
        return "header";
    const Msg &m = m_all[e.msg];
    if (m.service)
        return "service";
    const QString media = m.data["media"].toString();
    if (e.members.isEmpty() && (media == "photo" || media == "video" || media == "location"))
        return "picture";
    return e.members.isEmpty() && m.kind == 0 && m.data["linkTitle"].toString().isEmpty() ? "text" : "msg";
}

QVariant MessageModel::data(const QVariantList &indexPath)
{
    const Entry e = m_entries.value(indexPath.value(0).toInt());
    if (e.key == "loading")
        return QVariant();
    if (e.msg < 0)
        return e.title;
    QVariantMap d = e.members.isEmpty() ? m_all[e.msg].data : albumData(e);
    if (!m_translate.isEmpty()) {
        wantTranslation(m_all[e.msg]);
        foreach (int member, e.members)
            wantTranslation(m_all[member]);
    }
    const qint64 until = d.value("expiresAt").toLongLong();
    if (until > 0)
        d["ttlText"] = span(qMax<qint64>(0, until - QDateTime::currentMSecsSinceEpoch() / 1000));
    if (d.value("live").toBool()) {
        const qint64 ends = d.value("liveUntil").toLongLong();
        d["label"] = liveLabel(d, m_locale);
        d["liveOn"] = ends <= 0 || QDateTime::currentMSecsSinceEpoch() / 1000 < ends;
    }
    d["joined"] = e.joined;
    d["showTail"] = e.showTail;
    if (!m_group)
        return d;
    d["showName"] = e.showName;
    d["showTile"] = e.showTile;
    const QString who = d.value("senderId").toString();
    d["roundName"] = e.showName || !e.joined;
    d["roundTile"] = !who.isEmpty() && e.showTail;
    if (!who.isEmpty()) {
        const QHash<QString, Sender>::const_iterator it = m_senders.constFind(who);
        if (it != m_senders.constEnd() && it->color >= 0 && it->color < kSenderCount)
            d["senderColor"] = QString::fromLatin1(kSenders[it->color]);
        d["senderTag"] = it != m_senders.constEnd() ? it->tag : QString();
        if (it != m_senders.constEnd() && !it->photo.isEmpty())
            d["senderPhoto"] = it->photo;
    }
    return d;
}

QString MessageModel::idAt(int entry) const
{
    if (entry < 0 || entry >= m_entries.size())
        return QString();
    const Entry &e = m_entries.at(entry);
    if (e.msg < 0)
        return QString();
    return m_all[e.members.isEmpty() ? e.msg : e.members.first()].data["id"].toString();
}

QString MessageModel::span(qint64 secs)
{
    if (secs < 60)
        return tr("%1 s").arg(secs);
    if (secs < 3600)
        return tr("%1 min").arg((secs + 59) / 60);
    if (secs < 86400)
        return tr("%1 h").arg((secs + 3599) / 3600);
    return tr("%1 d").arg((secs + 86399) / 86400);
}

QString MessageModel::distance(int metres, const QLocale &locale)
{
    if (metres < 1000)
        return tr("%1 m").arg(locale.toString(metres));
    return tr("%1 km").arg(metres % 1000 == 0 ? locale.toString(metres / 1000) : locale.toString(metres / 1000.0, 'f', 1));
}

QString MessageModel::liveLabel(const QVariantMap &d, const QLocale &locale)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch() / 1000;
    const qint64 until = d.value("liveUntil").toLongLong();
    if (until > 0 && now >= until)
        return tr("Live location ended");
    const qint64 ago = now - d.value("liveAt").toLongLong();
    QString label = tr("Live location") + "\n" + (ago < 60 ? tr("Updated just now") : tr("Updated %1 ago").arg(span(ago)));
    if (until > 0)
        label += QString::fromUtf8(" · ") + tr("%1 left").arg(span(until - now));
    const int alert = d.value("liveAlert").toInt();
    if (d.value("out").toBool() && alert > 0)
        label += "\n" + tr("Alert within %1").arg(distance(alert, locale));
    return label;
}

void MessageModel::tickLive()
{
    if (!m_engine || !m_engine->fullscreen()) {
        m_liveTick.stop();
        return;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch() / 1000;
    bool running = false;
    for (int i = 0; i < m_entries.size(); ++i) {
        const Entry &e = m_entries.at(i);
        if (e.msg < 0 || !m_all.at(e.msg).data.value("live").toBool())
            continue;
        const qint64 until = m_all.at(e.msg).data.value("liveUntil").toLongLong();
        if (until <= 0 || now < until)
            running = true;
        emit itemUpdated(QVariantList() << i);
    }
    if (!running)
        m_liveTick.stop();
}

// A card at 0 stays until the engine deletes its row.
void MessageModel::tickExpiry()
{
    if (!m_engine || !m_engine->fullscreen()) {
        m_expiry.stop();
        return;
    }
    bool any = false;
    for (int i = 0; i < m_entries.size(); ++i) {
        const Entry &e = m_entries.at(i);
        if (e.msg < 0 || m_all.at(e.msg).data.value("expiresAt").toLongLong() <= 0)
            continue;
        any = true;
        emit itemUpdated(QVariantList() << i);
    }
    if (!any)
        m_expiry.stop();
}

void MessageModel::onFullscreen()
{
    if (m_engine && m_engine->fullscreen()) {
        m_expiry.start();
        tickExpiry();
        m_liveTick.start();
        tickLive();
    }
}

// The caption is the first member's that has one (an album of files: one per file, the card shows the last).
QVariantMap MessageModel::albumData(const Entry &e) const
{
    QVariantMap d = m_all[e.members.first()].data;
    const QVariantMap last = m_all[e.members.last()].data;
    const int kind = m_all[e.members.first()].kind;
    const bool files = kind == 4 || kind == 8;
    QVariantList members;
    bool captioned = files || !d["text"].toString().isEmpty();
    if (files) {
        const char *const keys[] = { "text", "html", "ent", "parts", "tailText", "veiled" };
        for (int k = 0; k < 6; ++k)
            d[keys[k]] = last[keys[k]];
    }
    foreach (int i, e.members) {
        members << m_all[i].data;
        if (!captioned && !m_all[i].data["text"].toString().isEmpty()) {
            d["text"] = m_all[i].data["text"];
            d["html"] = m_all[i].data["html"];
            d["ent"] = m_all[i].data["ent"];
            d["parts"] = m_all[i].data["parts"];
            d["tailText"] = m_all[i].data["tailText"];
            d["veiled"] = m_all[i].data["veiled"];
            captioned = true;
        }
    }
    d["album"] = members;
    d["albumCount"] = members.size();
    d["albumFiles"] = files;
    d["media"] = QString();
    d["time"] = last["time"];
    d["stamp"] = last["stamp"];
    d["state"] = last["state"];
    return d;
}

int MessageModel::unreadEntry() const
{
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries[i].key == "unread")
            return i;
    }
    return -1;
}

int MessageModel::entryOf(const QString &id) const
{
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries[i].key == id)
            return i;
        foreach (int j, m_entries[i].members) {
            if (m_all[j].id == id)
                return i;
        }
    }
    return -1;
}

void MessageModel::loadPage(int budget)
{
    QString where;
    QVariantList args;
    olderWhere(where, args);
    const QList<Msg> rows = select(where, args, kPage, false, budget, kPageMin);
    m_starved = rows.isEmpty();
    merge(QStringList(), rows, true);
    askOlder();
}

void MessageModel::askOlder()
{
    if (!m_floorKnown || !m_more || !m_engine || m_loading)
        return;
    if (!m_historyId.isEmpty() && m_historyAt.isValid() && m_historyAt.elapsed() < kHistoryMs)
        return;
    QString where;
    QVariantList args;
    olderWhere(where, args);
    if (pageTimes(where, args, kPage).size() >= kPage)
        return;
    QVariantMap ask;
    ask["chat"] = m_chat;
    if (m_topic)
        ask["topic"] = m_topic;
    if (m_thread)
        ask["thread"] = QString::number(m_thread); // a string: ids exceed 2^53
    ask["before"] = QString::number(m_floor);
    ask["limit"] = kPage;
    setAsked(m_historyId, m_engine->requestQuiet("chat.history", ask));
    m_historyAt.start();
}

bool MessageModel::edgeWaiting() const
{
    return !m_loading // the first page is loading: EmptyNote's spinner is up
           && !m_holdOlder
           && !m_restPending // the delay before loadRest is no wait for the engine
           && (awaitingOlder()
               // Only with a page's worth of rows, or every short chat would show a spinner as it opens.
               || (awaitingOpen() && m_all.size() >= kPageMin));
}

void MessageModel::retryHistory()
{
    if (m_historyId.isEmpty())
        return;
    qDebug() << "chat: no answer to chat.history in" << kHistoryMs << "ms, asking again";
    setAsked(m_historyId, QString());
    askOlder();
}

void MessageModel::takeOpen(const QVariantMap &r)
{
    if (m_window)
        return;
    const QString oldest = r["oldest"].toString();
    const qint64 newest = r["newest"].toString().toLongLong();
    if (m_floorKnown) {
        // A later chat.open (app back in front, engine reconnected): rows from m_floor to m_top are one verified run. A page reaching
        // m_top joins it; otherwise chat.history pages back until one does (askBridge, takeBridge).
        if (oldest.isEmpty())
            return;
        if (!m_bridgeId.isEmpty() && m_bridgeAt.isValid() && m_bridgeAt.elapsed() < kHistoryMs) {
            m_bridgeNewest = qMax(m_bridgeNewest, newest);
            return;
        }
        if (oldest.toLongLong() <= m_top) {
            m_floor = qMin(m_floor, oldest.toLongLong());
            m_top = qMax(m_top, newest);
        } else {
            m_bridgeNewest = newest;
            m_bridgePages = 0;
            askBridge(oldest);
        }
        return;
    }
    m_floorKnown = true;
    edgeChanged();
    m_openLimit = 50;
    m_floor = oldest.isEmpty() ? kNoFloor : oldest.toLongLong();
    m_top = newest;
    m_more = r["more"].toBool() && !oldest.isEmpty();
    if (m_loading)
        return;
    dropBelowFloor();
    askOlder();
    fillShort();
    pageIfNearTop();
}

void MessageModel::pageIfNearTop()
{
    if (m_seenFirst < 0 || m_restPending || m_loading || !m_floorKnown || atStart())
        return;
    if (m_seenFirst >= m_entries.size() - kNearTop)
        loadPage();
}

void MessageModel::fillShort()
{
    if (!m_restPending && !m_loading && !atStart() && m_all.size() < kPageMin)
        loadPage();
}

void MessageModel::askWindow()
{
    if (!m_engine)
        return;
    QVariantMap ask;
    ask["chat"] = m_chat;
    if (m_topic)
        ask["topic"] = m_topic;
    if (m_thread)
        ask["thread"] = QString::number(m_thread);
    ask["after"] = QString::number(m_readInbox);
    ask["limit"] = kPage;
    setAsked(m_newerId, m_engine->requestQuiet("chat.newer", ask));
    m_newerAt.start();
}

void MessageModel::takeNewer(const QVariantMap &r)
{
    setAsked(m_newerId, QString());
    if (!m_window)
        return;
    if (!m_floorKnown) {
        takeWindow(r);
        return;
    }
    const QString oldest = r["oldest"].toString();
    if (!oldest.isEmpty())
        m_top = qMax(m_top, r["newest"].toString().toLongLong());
    m_newerMore = r["more"].toBool() && !oldest.isEmpty();
    // Loading always would walk the backlog.
    if (m_low <= kNearBottom)
        loadNewer();
}

void MessageModel::takeWindow(const QVariantMap &r)
{
    const QString oldest = r["oldest"].toString();
    if (oldest.isEmpty()) {
        leaveWindow();
        return;
    }
    const qint64 floor = oldest.toLongLong();
    const qint64 top = r["newest"].toString().toLongLong();
    const QList<Msg> rows = select("AND CAST(id AS INTEGER) BETWEEN ? AND ?", QVariantList() << floor << top,
                                   kPage * 2);
    if (rows.isEmpty()) { // the engine said it wrote them: not showing anything would be worse than the newest
        leaveWindow();
        return;
    }
    m_floorKnown = true;
    edgeChanged();
    m_floor = floor;
    m_top = top;
    m_newerMore = r["more"].toBool();
    m_more = true;
    if (m_jumpWindow.isEmpty()) {
        foreach (const Msg &m, rows) {
            if (!m.data["out"].toBool()) {
                m_unreadId = m.id;
                break;
            }
        }
    }
    m_windowGiveUp.stop();
    m_holdOlder = !m_unreadId.isEmpty();
    merge(QStringList(), rows, true);
    m_loading = false;
    emit loadingChanged();
    askOlder();
    if (m_newerMore)
        askNewer();
    else
        joinLive();
    qDebug() << "chat: window of" << m_all.size() << "messages after" << m_readInbox
             << (m_jumpWindow.isEmpty() ? "" : "(a jump)") << (m_window ? "(more to come)" : "(reaches the newest)");
}

void MessageModel::askNewer()
{
    if (!m_window || !m_floorKnown || !m_engine)
        return;
    if (!m_newerId.isEmpty() && m_newerAt.isValid() && m_newerAt.elapsed() < kHistoryMs)
        return;
    QVariantMap ask;
    ask["chat"] = m_chat;
    if (m_topic)
        ask["topic"] = m_topic;
    if (m_thread)
        ask["thread"] = QString::number(m_thread);
    ask["after"] = QString::number(m_top);
    ask["limit"] = kPage;
    setAsked(m_newerId, m_engine->requestQuiet("chat.newer", ask));
    m_newerAt.start();
}

// Appended at index 0 like a live message: an end-append never moves the rows on screen.
void MessageModel::loadNewer()
{
    if (!m_window || m_all.isEmpty())
        return;
    const Msg n = m_all.last();
    const QList<Msg> rows = select("AND (ts > ? OR (ts = ? AND CAST(id AS INTEGER) > ?)) AND CAST(id AS INTEGER) <= ?",
                                   QVariantList() << n.ts << n.ts << n.rowid << m_top, kPage, true);
    merge(QStringList(), rows, true);
    if (rows.size() < kPage || rows.last().rowid >= m_top) {
        if (m_newerMore)
            askNewer();
        else
            joinLive();
    }
}

// The window reaches the newest message: the live rows merge skipped are loaded now.
// ponytail: all at once; a page at a time if a window can collect hundreds of rows.
void MessageModel::joinLive()
{
    m_window = false;
    setAsked(m_newerId, QString());
    emit windowChanged();
    merge(QStringList(), select("AND CAST(id AS INTEGER) > ?", QVariantList() << m_top, -1), true);
}

void MessageModel::giveUp()
{
    if (m_window && !m_floorKnown) {
        qDebug() << "chat: no window after" << kWindowGiveUpMs << "ms, opening at the newest";
        leaveWindow();
    }
}

void MessageModel::nearTop(const QVariantList &firstVisible)
{
    if (firstVisible.isEmpty())
        return;
    m_seenFirst = firstVisible.value(0).toInt();
    if (!m_floorKnown)
        return;
    const int first = firstVisible.value(0).toInt();
    m_low = first;
    const bool waiting = m_starved && !m_historyId.isEmpty() && m_historyAt.elapsed() < kHistoryMs;
    if (!m_restPending && !atStart() && !waiting && first >= m_entries.size() - kNearTop)
        loadPage();
    // kNearBottom, not kNearTop: when `first` is the visual top's entry the bottom shows it, and kNearTop would never be reached.
    if (m_window && first <= kNearBottom)
        loadNewer();
}

// Newest by every sort key, with the greatest rowid so dropBelowFloor keeps it in an empty chat.
QString MessageModel::addLocal(const QString &text, const QString &quoteId, bool sticker)
{
    const QString said = words(text);
    if (m_window || m_loading || said.isEmpty())
        return QString();
    const qint64 ts = qMax<qint64>(QDateTime::currentDateTime().toTime_t(), m_all.isEmpty() ? 0 : m_all.last().ts);
    const QString id = QString("local-%1").arg(++m_localCount);
    Msg m = localRow(id, text.trimmed(), quoteId, ts, sticker);
    if (m.id.isEmpty())
        return QString();
    m.rowid = kNoFloor;
    m.data["local"] = id;
    Local l;
    l.id = id;
    l.text = said;
    l.at = QDateTime::currentMSecsSinceEpoch();
    const QStringList old = keys();
    m_all.append(m);
    m_locals.append(l);
    if (!m_localExpiry.isActive())
        m_localExpiry.start();
    refresh(old, QSet<QString>());
    return id;
}
