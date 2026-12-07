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
// Pages of kBridgeLimit rows a gap is bridged with; past that old rows are dropped.
static const int kBridgePages = 3;
static const int kBridgeLimit = 100;
// Floor of an empty chat: nothing is old enough to show.
static const qint64 kNoFloor = 0x7fffffffffffffffLL;
// Wait for the window's first chat.newer reply; a failed request gives none and the spinner would stay.
static const int kWindowGiveUpMs = 15000;
// m_low before the list reports a position: far, so no stale guess loads newer rows.
static const int kFar = 0x7fffffff;
static const int kSenderBatch = 100;
// Longer than this without the engine's row is a lost request: the local row goes.
static const qint64 kLocalMs = 15000;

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

void MessageModel::olderWhere(QString &where, QVariantList &args) const
{
    if (!m_all.isEmpty()) {
        const Msg &o = m_all.first();
        where = "AND (ts < ? OR (ts = ? AND CAST(id AS INTEGER) < ?))";
        args << o.ts << o.ts << o.rowid;
    }
    if (m_floorKnown) {
        where += " AND CAST(id AS INTEGER) >= ?";
        args << m_floor;
    }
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

bool MessageModel::atStart() const
{
    return m_floorKnown && !m_more
           && (m_all.isEmpty() || m_all.first().rowid <= m_floor || m_starved);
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

void MessageModel::setAsked(QString &slot, const QString &id)
{
    const bool changed = slot.isEmpty() != id.isEmpty();
    slot = id;
    if (&slot == &m_historyId) {
        if (id.isEmpty())
            m_historyRetry.stop();
        else
            m_historyRetry.start();
    }
    if (changed)
        edgeChanged();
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

// Deferred (m_edgeSync): callers sit between a change of m_all and their own refresh(); refreshing here would report it twice.
void MessageModel::syncEdge()
{
    if (m_loading)
        return;
    const bool has = !m_entries.isEmpty() && m_entries.last().key == "loading";
    if (has == (!m_entries.isEmpty() && edgeWaiting()))
        return;
    refresh(keys(), QSet<QString>());
}

void MessageModel::retryHistory()
{
    if (m_historyId.isEmpty())
        return;
    qDebug() << "chat: no answer to chat.history in" << kHistoryMs << "ms, asking again";
    setAsked(m_historyId, QString());
    askOlder();
}

void MessageModel::expectOpen(const QString &requestId)
{
    m_openId = requestId;
}

void MessageModel::onReplied(const QString &id, const QString &cmd, const QVariant &result)
{
    m_stickerAsks.remove(id);
    if (cmd == "msg.translate") {
        if (m_translating.remove(id) > 0) {
            m_retries = 0;
            if (m_translating.isEmpty())
                emit translatingChanged();
        }
        return;
    }
    if (id == m_openId)
        takeOpen(result.toMap());
    else if (!m_newerId.isEmpty() && id == m_newerId)
        takeNewer(result.toMap());
    else if (id == m_historyId)
        takeHistory(result.toMap());
    else if (id == m_bridgeId)
        takeBridge(result.toMap());
    else if (m_senderAsks.contains(id))
        takeSenders(id, result.toMap());
    else if (m_refetch.contains(id))
        onMsgs(m_chat, QStringList(m_refetch.take(id)));
}

// Ids stay wanted while the engine is away; the rows read on connecting collect them again.
void MessageModel::askSenders()
{
    if (!m_group || m_sendersWanted.isEmpty() || !m_engine || !m_engine->connected())
        return;
    const QStringList wanted = m_sendersWanted.toList();
    for (int from = 0; from < wanted.size(); from += kSenderBatch) {
        const QStringList part = wanted.mid(from, kSenderBatch);
        QVariantList users;
        foreach (const QString &id, part)
            users << id; // strings: ids exceed 2^53
        QVariantMap ask;
        ask["chat"] = m_chat;
        ask["users"] = users;
        const QString request = m_engine->requestQuiet("senders.get", ask);
        if (request.isEmpty())
            return;
        m_senderAsks.insert(request, part);
        foreach (const QString &id, part) {
            m_sendersAsked.insert(id);
            m_sendersWanted.remove(id);
        }
    }
}

void MessageModel::takeSenders(const QString &id, const QVariantMap &r)
{
    const QStringList asked = m_senderAsks.take(id);
    QSet<QString> got;
    foreach (const QString &who, asked) {
        if (!r.contains(who)) {
            m_sendersAsked.remove(who);
            continue;
        }
        const QVariantMap one = r.value(who).toMap();
        Sender s;
        s.color = one.value("color").toInt();
        s.tag = one.value("tag").toString();
        s.photo = one.value("photo").toString();
        bool changed;
        const QHash<QString, Sender>::const_iterator old = m_senders.constFind(who);
        if (old != m_senders.constEnd()) {
            changed = old->color != s.color || old->tag != s.tag || old->photo != s.photo;
        } else {
            changed = false;
            for (int i = 0; i < m_all.size(); ++i) {
                const QVariantMap &d = m_all.at(i).data;
                if (d.value("senderId").toString() != who)
                    continue;
                changed = !s.tag.isEmpty()
                    || (s.color >= 0 && s.color < kSenderCount
                        && QString::fromLatin1(kSenders[s.color]) != d.value("senderColor").toString())
                    || (!s.photo.isEmpty() && s.photo != d.value("senderPhoto").toString());
                break;
            }
        }
        m_senders.insert(who, s);
        if (changed)
            got.insert(who);
    }
    updateSenders(got, false);
}

void MessageModel::onPhoto(const QString &jid, const QString &path)
{
    QHash<QString, Sender>::iterator it = m_senders.find(jid);
    if (it == m_senders.end() || it->photo == path)
        return;
    it->photo = path;
    updateSenders(QSet<QString>() << jid, true);
}

void MessageModel::updateSenders(const QSet<QString> &senders, bool tilesOnly)
{
    if (senders.isEmpty())
        return;
    for (int i = 0; i < m_entries.size(); ++i) {
        const Entry &e = m_entries[i];
        if (e.msg < 0 || !(e.showTile || e.showTail || (!tilesOnly && (e.showName || !e.joined))))
            continue;
        if (senders.contains(m_all[e.msg].data.value("senderId").toString())) {
            emit itemUpdated(QVariantList() << i);
        }
    }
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

void MessageModel::dropBelowFloor()
{
    const QStringList old = keys();
    QList<Msg> kept;
    foreach (const Msg &m, m_all) {
        if (m.rowid >= m_floor)
            kept.append(m);
    }
    m_all = kept;
    refresh(old, QSet<QString>());
}

void MessageModel::askBridge(const QString &before)
{
    if (!m_engine)
        return;
    QVariantMap ask;
    ask["chat"] = m_chat;
    if (m_topic)
        ask["topic"] = m_topic;
    if (m_thread)
        ask["thread"] = QString::number(m_thread);
    ask["before"] = before;
    ask["limit"] = kBridgeLimit;
    m_bridgeBefore = before.toLongLong();
    m_bridgeId = m_engine->requestQuiet("chat.history", ask);
    m_bridgeAt.start();
    ++m_bridgePages;
}

void MessageModel::takeBridge(const QVariantMap &r)
{
    m_bridgeId.clear();
    const QString oldest = r["oldest"].toString();
    if (!oldest.isEmpty() && oldest.toLongLong() <= m_top) {
        m_top = qMax(m_top, m_bridgeNewest);
        return;
    }
    if (!oldest.isEmpty() && m_bridgePages < kBridgePages) {
        askBridge(oldest);
        return;
    }
    // Cap reached or nothing older: the run restarts at what the bridge verified; replies asked from the old floor are ignored.
    m_floor = oldest.isEmpty() ? m_bridgeBefore : oldest.toLongLong();
    m_top = m_bridgeNewest;
    m_more = r["more"].toBool() && !oldest.isEmpty();
    setAsked(m_historyId, QString());
    if (m_loading)
        return;
    dropBelowFloor();
    askOlder();
}

void MessageModel::takeHistory(const QVariantMap &r)
{
    setAsked(m_historyId, QString());
    const QString oldest = r["oldest"].toString();
    if (!oldest.isEmpty())
        m_floor = qMin(m_floor, oldest.toLongLong());
    m_more = r["more"].toBool() && !oldest.isEmpty();
    if (m_starved)
        loadPage();
    else {
        refresh(keys(), QSet<QString>());
        pageIfNearTop();
    }
    fillShort();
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

void MessageModel::dropLoaded()
{
    const bool had = !m_entries.isEmpty();
    m_windowGiveUp.stop();
    m_restPending = false;
    m_restTimer.stop();
    setAsked(m_newerId, QString());
    m_newerMore = false;
    m_unreadId.clear();
    m_holdOlder = false;
    if (m_floorKnown) {
        m_floorKnown = false;
        edgeChanged();
    }
    m_floor = 0;
    m_top = 0;
    m_more = false;
    m_starved = false;
    setAsked(m_historyId, QString()); // requests of the window's floor: their replies must not set the new one
    m_bridgeId.clear();
    m_all.clear();
    rebuild();
    if (had)
        emit itemsChanged(DataModelChangeType::Init);
}

void MessageModel::leaveWindow()
{
    const bool wasLoading = m_loading;
    m_window = false;
    emit windowChanged();
    dropLoaded();
    loadPage();
    if (wasLoading) {
        m_loading = false;
        emit loadingChanged();
    }
    emit wantOpen();
}

// Out of reach of the loaded rows and the cache: chat.newer verifies a page from the message; the spinner stays until it
// answers (ChatPage.loaded).
void MessageModel::openWindowAt(const QString &id)
{
    m_jumpWindow = id;
    dropLoaded();
    m_window = true;
    emit windowChanged();
    // One server id back, not id - 1: TDLib ids keep a type in their low 20 bits and id - 1 is no valid id.
    m_readInbox = id.toLongLong() - (Q_INT64_C(1) << 20);
    if (!m_loading) {
        m_loading = true;
        emit loadingChanged();
    }
    askWindow();
    m_windowGiveUp.start();
    qDebug() << "chat: window at" << id;
}

void MessageModel::releaseOlder()
{
    if (!m_holdOlder)
        return;
    const QStringList old = keys();
    m_holdOlder = false;
    m_edgeSync.start();
    refresh(old, QSet<QString>());
    qDebug() << "chat: older rows released," << old.size() << "->" << m_entries.size() << "entries";
}

void MessageModel::toLiveEnd()
{
    m_jumpWindow.clear();
    if (m_window)
        leaveWindow();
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

// Headers and the divider walk up, an album gives its newest member, a local row is walked past. "" when none.
QString MessageModel::shownUpTo(int first) const
{
    for (int i = qMax(first, 0); i < m_entries.size(); ++i) {
        const Entry &e = m_entries[i];
        if (e.msg < 0)
            continue;
        const QString id = e.members.isEmpty() ? m_all[e.msg].id : m_all[e.members.last()].id;
        if (!isLocal(id))
            return id;
    }
    return QString();
}

// -1 when the message isn't shown. One in the cache above the floor loads every message back to its day; any other opens a
// window at it (openWindowAt) and returns -1 until it is in (ChatPage.loaded).
// ponytail: a match far back loads every message in between, one itemAdded each; a window around the match if that is slow.
int MessageModel::reveal(const QString &id)
{
    releaseOlder();
    const int at = entryOf(id);
    if (at >= 0)
        return at;
    if (id == m_jumpWindow)
        return -1;
    if (m_window) {
        openWindowAt(id);
        return -1;
    }
    if (atStart() || m_all.isEmpty())
        return at;
    if (m_floorKnown) {
        const QList<Msg> target = select("AND id = ?", QVariantList() << id, 1);
        if (!target.isEmpty() && target.first().rowid >= m_floor) {
            const Msg o = m_all.first();
            const uint midnight =
                QDateTime(QDateTime::fromTime_t(target.first().ts).date(), QTime(0, 0)).toTime_t();
            merge(QStringList(), select("AND ts >= ? AND (ts < ? OR (ts = ? AND CAST(id AS INTEGER) < ?))"
                                        " AND CAST(id AS INTEGER) >= ?",
                                        QVariantList() << midnight << o.ts << o.ts << o.rowid << m_floor, -1), true);
            return entryOf(id);
        }
    }
    openWindowAt(id);
    return -1;
}

void MessageModel::unspoil(const QString &id)
{
    m_revealed.insert(id);
    onMsgs(m_chat, QStringList(id));
}

void MessageModel::onPreviews(const QStringList &ids)
{
    foreach (const QString &id, ids) {
        if (!id.startsWith("round:"))
            continue;
        const QString path = id.mid(6);
        for (int i = 0; i < m_entries.size(); ++i) {
            const Entry &e = m_entries[i];
            if (e.msg < 0 || !(e.showTile || e.showTail))
                continue;
            const QVariantMap &d = m_all[e.msg].data;
            const QHash<QString, Sender>::const_iterator it = m_senders.constFind(d.value("senderId").toString());
            const QString shown = it != m_senders.constEnd() && !it->photo.isEmpty() ? it->photo
                                                                                    : d.value("senderPhoto").toString();
            if (shown == path) {
                emit itemUpdated(QVariantList() << i);
            }
        }
    }
    const QSet<QString> made = QSet<QString>::fromList(ids);
    QStringList mine;
    foreach (const Msg &m, m_all) {
        if (made.contains(m.id))
            mine << m.id;
    }
    if (!mine.isEmpty())
        reread(mine);
}

void MessageModel::onMsgs(const QString &chat, const QStringList &ids)
{
    if (chat != m_chat || m_loading)
        return;
    foreach (const QString &id, ids) {
        foreach (const QString &path, m_goneOf.take(id))
            m_there.remove(path);
    }
    reread(ids);
}

// A worker (QtConcurrent) runs this: QFile only.
static QHash<QString, bool> filesThere(const QStringList &paths)
{
    QHash<QString, bool> there;
    foreach (const QString &path, paths)
        there.insert(path, QFile::exists(path));
    return there;
}

// As the worker found it, else taken as there and queued: the worker has the row read again if it isn't (onFilesChecked).
bool MessageModel::fileThere(const QString &path, const QString &id)
{
    const QHash<QString, bool>::const_iterator known = m_there.constFind(path);
    if (known != m_there.constEnd()) {
        if (!known.value() && !m_goneOf.value(id).contains(path))
            m_goneOf[id] << path;
        return known.value();
    }
    QStringList &rows = m_checking.contains(path) ? m_checking[path] : m_toCheck[path];
    if (!rows.contains(id))
        rows << id;
    if (!m_checkSoon.isActive() && m_checker->isFinished())
        m_checkSoon.start();
    return true;
}

void MessageModel::checkFiles()
{
    if (m_toCheck.isEmpty() || !m_checker->isFinished())
        return;
    m_checking = m_toCheck;
    m_toCheck.clear();
    m_checker->setFuture(QtConcurrent::run(filesThere, QStringList(m_checking.keys())));
}

void MessageModel::onFilesChecked()
{
    const QHash<QString, bool> there = m_checker->result();
    QStringList again;
    for (QHash<QString, bool>::const_iterator i = there.constBegin(); i != there.constEnd(); ++i) {
        m_there.insert(i.key(), i.value());
        if (i.value())
            continue;
        foreach (const QString &id, m_checking.value(i.key())) {
            if (!m_goneOf.value(id).contains(i.key()))
                m_goneOf[id] << i.key();
            if (!again.contains(id))
                again << id;
        }
    }
    m_checking.clear();
    if (!m_toCheck.isEmpty())
        m_checkSoon.start();
    if (!again.isEmpty())
        reread(again);
}

void MessageModel::reread(const QStringList &ids)
{
    QStringList want = ids;
    if (m_window) {
        want.clear();
        const qint64 reach = m_all.isEmpty() ? m_top : m_all.last().rowid;
        foreach (const QString &id, ids) {
            if (id.toLongLong() <= reach)
                want << id;
        }
    }
    QList<Msg> fresh;
    for (int from = 0; from < want.size(); from += 500) {
        const QStringList part = want.mid(from, 500);
        QVariantList args;
        QStringList marks;
        foreach (const QString &id, part) {
            args << id;
            marks << "?";
        }
        fresh += select(QString("AND id IN (%1)").arg(marks.join(",")), args, part.size(), false, 0, 0, true);
    }
    merge(want, fresh, false);
}

// Events sent while the link was down are lost: read everything from the oldest loaded message on, not the newest N, which
// would push loaded ones out.
void MessageModel::onConnected()
{
    if (!m_engine || !m_engine->connected())
        return;
    dropLocals();
    // The window's first request went out before the engine was there or died with its restart: ask again.
    if (m_window && !m_floorKnown) {
        if (m_newerAt.isValid())
            askWindow();
        return;
    }
    if (m_loading)
        return;
    m_asked.clear(); // a fetch the engine lost with its restart is asked again
    m_askedMaps.clear();
    m_stickerAsks.clear();
    m_stickerFailed.clear();
    m_refetch.clear();
    setAsked(m_historyId, QString());
    m_bridgeId.clear();
    setAsked(m_newerId, QString());
    m_senderAsks.clear();
    m_sendersAsked = QSet<QString>::fromList(m_senders.keys());
    m_askedTr.clear();
    m_toTranslate.clear();
    if (!m_translating.isEmpty()) {
        m_translating.clear();
        emit translatingChanged();
    }
    m_retries = 0;
    m_retry.stop();
    const bool had = !m_all.isEmpty();
    reload();
    if (had && m_window) {
        askOlder();
        askNewer();
    }
}

void MessageModel::onChats(const QStringList &jids)
{
    if (m_loading || !jids.contains(m_chat))
        return;
    const QString now = readTranslate();
    if (now == m_translate)
        return;
    m_translate = now;
    emit translateChanged();
    m_askedTr.clear();
    m_toTranslate.clear();
    // Requests still with Telegram are for the language just left: not translating, and a late failure isn't this language's.
    if (!m_translating.isEmpty()) {
        m_translating.clear();
        emit translatingChanged();
    }
    m_retries = 0;
    m_retry.stop();
    reload();
}

void MessageModel::onFailed(const QString &id, const QString &cmd, const QString &code)
{
    if (m_stickerAsks.contains(id)) {
        const QString msg = m_stickerAsks.take(id);
        if (code != "no_engine") {
            m_stickerFailed.insert(msg);
            reread(QStringList(msg));
        }
        return;
    }
    if (cmd != "msg.translate" || !m_translating.contains(id))
        return;
    foreach (const QString &m, m_translating.take(id))
        m_askedTr.remove(m);
    if (m_translating.isEmpty())
        emit translatingChanged();
    emit translateStalled(code);
    // ponytail: a fixed 60 s, 5 times; after the fifth the next page or reconnect asks again.
    if ((code == "rate_limited" || code == "offline" || code == "no_engine") && m_retries < 5 && !m_retry.isActive())
        m_retry.start(60000);
}

void MessageModel::retryTranslate()
{
    if (m_loading || !m_engine || !m_engine->connected())
        return;
    ++m_retries;
    reload();
}

void MessageModel::reload()
{
    if (m_all.isEmpty()) {
        loadPage();
        return;
    }
    const Msg o = m_all.first();
    QStringList asked;
    foreach (const Msg &m, m_all) {
        if (!isLocal(m.id)) // a local row waits for the engine's own; it is not read again here
            asked << m.id;
    }
    QString where = "AND (ts > ? OR (ts = ? AND CAST(id AS INTEGER) >= ?))";
    QVariantList args;
    args << o.ts << o.ts << o.rowid;
    if (m_window) {
        where += " AND CAST(id AS INTEGER) <= ?";
        args << m_all.last().rowid;
    }
    const QList<Msg> fresh = select(where, args, -1);
    foreach (const Msg &m, fresh)
        asked << m.id;
    merge(asked, fresh, false);
}

// An Image can't be compared, so a row with a picture is never the same; empty Images are skipped, a voice note's wave is
// told by waveData.
static bool sameCard(const QVariantMap &a, const QVariantMap &b)
{
    if (a.size() != b.size() || a.value("hasThumb").toBool() || a.value("hasLinkThumb").toBool()
        || a.value("hasQuoteThumb").toBool())
        return false;
    QVariantMap::const_iterator i = a.constBegin(), j = b.constBegin();
    for (; i != a.constEnd(); ++i, ++j) {
        const QString &key = i.key();
        if (key != j.key())
            return false;
        if (key == "thumb" || key == "linkThumb" || key == "quoteThumb" || key == "wave")
            continue;
        if (i.value() != j.value())
            return false;
    }
    return true;
}

void MessageModel::keepPlace(Msg &m, const Msg &old)
{
    const QPair<qint64, int> at = m_place.contains(old.id) ? m_place.value(old.id) : qMakePair(old.ts, old.day);
    m.ts = at.first;
    m.day = at.second;
    m_place.insert(m.id, at);
}

void MessageModel::placed(Msg &m) const
{
    if (m_place.contains(m.id)) {
        const QPair<qint64, int> at = m_place.value(m.id);
        m.ts = at.first;
        m.day = at.second;
    }
}

// asked: the ids read again; fresh: the rows that came back (an asked id not in fresh is gone).
void MessageModel::merge(const QStringList &asked, const QList<Msg> &fresh, bool older)
{
    QHash<QString, Msg> back;
    foreach (const Msg &m, fresh)
        back.insert(m.id, m);
    const QSet<QString> was = QSet<QString>::fromList(asked);

    QSet<QString> loaded, updated;
    QList<Msg> all;
    QStringList sending;
    foreach (const Msg &m, m_all) {
        loaded.insert(m.id);
        if (!was.contains(m.id))
            all.append(m);
        else if (back.contains(m.id)) {
            Msg again = back.value(m.id);
            placed(again);
            all.append(again);
            if (again.kind != m.kind || again.service != m.service || again.ts != m.ts || again.who != m.who
                || !sameCard(again.data, m.data))
                updated.insert(m.id);
        } else if (m.data["out"].toBool() && m.data["state"].toInt() == 0)
            sending << m.id;
    }
    const bool empty = m_all.isEmpty();
    bool incoming = false;
    // In window mode what is beyond the loaded newest arrives with loadNewer or joinLive: a live row appended now would leave a gap.
    const qint64 reach = m_all.isEmpty() ? m_top : m_all.last().rowid;
    foreach (const Msg &m, fresh) {
        if (loaded.contains(m.id))
            continue;
        if (m_window && !older && m.rowid > reach)
            continue;
        // A row of ours takes the entry of the local row it stands for (addLocal), itemUpdated under the new id: no blink. The engine
        // names the pair (extra.was, extra.local); the in-order pairings below are for rows without names.
        if (!older && m.data["out"].toBool()) {
            const QString was = m.data.value("wasId").toString();
            if (!was.isEmpty() && sending.contains(was)) {
                sending.removeOne(was);
                Msg done = m;
                foreach (const Msg &old, m_all) {
                    if (old.id == was) {
                        keepPlace(done, old);
                        break;
                    }
                }
                all.append(done);
                renameEntry(was, m.id);
                updated.insert(m.id);
                continue;
            }
            const bool named = !m.data.value("sentAs").toString().isEmpty();
            if ((named || sending.isEmpty()) && takeLocal(m, all)) {
                updated.insert(m.id);
                continue;
            }
        }
        if (older || empty || atStart() || m.ts > m_all.first().ts
            || (m.ts == m_all.first().ts && m.rowid > m_all.first().rowid)) {
            all.append(m);
            if (!older && !m.data["out"].toBool())
                incoming = true;
            if (!sending.isEmpty() && m.data["out"].toBool()) {
                const QString from = sending.takeFirst();
                foreach (const Msg &old, m_all) {
                    if (old.id == from) {
                        keepPlace(all.last(), old);
                        break;
                    }
                }
                renameEntry(from, m.id);
                updated.insert(m.id);
            }
        }
    }
    qStableSort(all.begin(), all.end(), lessThan);

    const QStringList old = keys();
    m_all = all;
    refresh(old, updated);
    askSenders();
    if (incoming)
        emit this->incoming();
}

void MessageModel::renameEntry(const QString &from, const QString &to)
{
    for (int i = 0; i < m_entries.size(); ++i) {
        Entry &e = m_entries[i];
        if (e.key == from)
            e.key = to;
        else if (e.key == "album:" + from)
            e.key = "album:" + to;
    }
}

// Takes the place of the oldest local row with the same words, so a lost request's row doesn't hold the ones after it; m gets
// the local id as `local` (reportSlide). False when none matches.
bool MessageModel::takeLocal(const Msg &m, QList<Msg> &all)
{
    if (m_locals.isEmpty())
        return false;
    // Only the local row the engine names (extra.local), so two quick sends of the same words can't swap; words are matched for a
    // row with no tag.
    const QString sentAs = m.data.value("sentAs").toString();
    if (m.kind != 0 && sentAs.isEmpty())
        return false;
    const QString said = words(m.data["text"].toString());
    for (int i = 0; i < m_locals.size(); ++i) {
        if (sentAs.isEmpty() ? m_locals[i].text != said : m_locals[i].id != sentAs)
            continue;
        const QString local = m_locals.takeAt(i).id;
        int at = -1;
        for (int j = 0; j < all.size() && at < 0; ++j) {
            if (all[j].id == local)
                at = j;
        }
        if (at < 0) { // the model was cleared under it: forgotten, and the next local row with these words has its turn
            --i;
            continue;
        }
        if (m.kind != all.at(at).kind) {
            all.removeAt(at);
            return false;
        }
        Msg taken = m;
        keepPlace(taken, all.at(at));
        all.removeAt(at);
        taken.data["local"] = local;
        all.append(taken);
        renameEntry(local, m.id);
        return true;
    }
    return false;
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

void MessageModel::dropLocal(const QString &id)
{
    removeLocals(QStringList(id));
}

void MessageModel::dropLocals()
{
    QStringList ids;
    foreach (const Local &l, m_locals)
        ids << l.id;
    removeLocals(ids);
}

void MessageModel::removeLocals(const QStringList &ids)
{
    QList<Msg> kept;
    foreach (const Msg &m, m_all) {
        if (!ids.contains(m.id))
            kept.append(m);
    }
    for (int i = m_locals.size() - 1; i >= 0; --i) {
        if (ids.contains(m_locals[i].id))
            m_locals.removeAt(i);
    }
    if (kept.size() == m_all.size())
        return;
    const QStringList old = keys();
    m_all = kept;
    refresh(old, QSet<QString>());
}

void MessageModel::tickLocal()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QStringList gone;
    foreach (const Local &l, m_locals) {
        if (now - l.at >= kLocalMs)
            gone << l.id;
    }
    if (!gone.isEmpty())
        qDebug() << "chat:" << gone.size() << "local row(s) not taken by the engine's after" << kLocalMs << "ms";
    removeLocals(gone);
    if (m_locals.isEmpty())
        m_localExpiry.stop();
}

QStringList MessageModel::keys() const
{
    QStringList k;
    foreach (const Entry &e, m_entries)
        k << e.key;
    return k;
}

static bool isSubsequence(const QStringList &a, const QStringList &b)
{
    int i = 0;
    for (int j = 0; j < b.size() && i < a.size(); ++j) {
        if (a[i] == b[j])
            ++i;
    }
    return i == a.size();
}

static int runBits(bool name, bool tile, bool joined, bool tail)
{
    return (name ? 1 : 0) | (tile ? 2 : 0) | (joined ? 4 : 0) | (tail ? 8 : 0);
}

// itemAdded and itemRemoved never move the rows on screen; an AddRemove does: removals descending, then insertions ascending,
// and an AddRemove only for a reorder. An album that keeps its key but changes members is itemUpdated.
void MessageModel::refresh(const QStringList &old, const QSet<QString> &updated)
{
    QHash<QString, QString> sigs; // the albums as they were: m_entries is still the old list
    QHash<QString, int> drawn;
    foreach (const Entry &e, m_entries) {
        if (!e.sig.isEmpty())
            sigs.insert(e.key, e.sig);
        drawn.insert(e.key, runBits(e.showName, e.showTile, e.joined, e.showTail));
    }
    rebuild();
    const QStringList now = keys();

    if (old.isEmpty()) {
        if (!now.isEmpty())
            emit itemsChanged(DataModelChangeType::Init);
        return;
    }
    const QSet<QString> there = QSet<QString>::fromList(now);
    QStringList kept;
    foreach (const QString &k, old) {
        if (there.contains(k))
            kept << k;
    }
    if (isSubsequence(kept, now)) {
        if (!now.isEmpty() && !QSet<QString>::fromList(old).contains(now[0]))
            emit newestComing();
        for (int j = old.size() - 1; j >= 0; --j) {
            if (!there.contains(old[j]))
                emit itemRemoved(QVariantList() << j);
        }
        int i = 0;
        for (int j = 0; j < now.size(); ++j) {
            if (i < kept.size() && kept[i] == now[j])
                ++i;
            else
                emit itemAdded(QVariantList() << j);
        }
    } else {
        // ponytail: if a sent message's new server time reorders rows and the list jumps, emit itemMoved.
        Moves *moves = new Moves;
        qDebug() << "chat: rows reordered, the list is told AddRemove";
        moves->oldGroups = old;
        for (int i = 0; i < now.size(); ++i)
            moves->groups.insert(now[i], i);
        emit itemsChanged(DataModelChangeType::AddRemove, QSharedPointer<IndexMapper>(moves));
    }
    QSet<int> touched;
    foreach (const QString &id, updated)
        touched.insert(entryOf(id));
    for (int j = 0; j < m_entries.size(); ++j) {
        const Entry &e = m_entries[j];
        if (!e.sig.isEmpty() && sigs.contains(e.key) && sigs.value(e.key) != e.sig)
            touched.insert(j);
        const QHash<QString, int>::const_iterator was = drawn.constFind(e.key);
        if (was != drawn.constEnd() && was.value() != runBits(e.showName, e.showTile, e.joined, e.showTail))
            touched.insert(j);
    }
    touched.remove(-1);
    foreach (int at, touched) {
        emit itemUpdated(QVariantList() << at);
    }
}

void MessageModel::hide(const QStringList &ids)
{
    const QStringList old = keys();
    foreach (const QString &id, ids)
        m_hidden.insert(id);
    refresh(old, QSet<QString>());
}

void MessageModel::unhide(const QStringList &ids)
{
    const QStringList old = keys();
    foreach (const QString &id, ids)
        m_hidden.remove(id);
    refresh(old, QSet<QString>());
}

// Once per day shown: the formatter is dear.
QString MessageModel::dayTitle(const Msg &m)
{
    const QDate today = QDate::currentDate();
    if (m_titlesDay != today.toJulianDay()) {
        m_titlesDay = today.toJulianDay();
        m_dayTitles.clear();
        dayFormatter().applyCurrentTimeAsAnchor();
    }
    QHash<int, QString>::const_iterator it = m_dayTitles.constFind(m.day);
    if (it != m_dayTitles.constEnd())
        return it.value();
    const QDateTime when = QDateTime::fromTime_t(m.ts);
    const QString title = when.date().daysTo(today) < 7 ? dayLabel(when, today, m_locale, dayFormatter())
                                                      : longDay(when.date(), m_locale);
    m_dayTitles.insert(m.day, title);
    return title;
}

// ponytail: rebuilds the entries on each change, fine for the hundreds of rows a chat holds.
void MessageModel::rebuild()
{
    const bool wasEmpty = m_entries.isEmpty();
    m_entries.clear();
    // A day's header follows its messages, none for a day of hidden ones.
    std::vector<Albums::Row> rows;
    QList<int> shown;
    for (int i = 0; i < m_all.size(); ++i) {
        const Msg &m = m_all[i];
        if (m_hidden.contains(m.id))
            continue;
        shown.append(i);
        Albums::Row r;
        r.kind = m.kind;
        r.deleted = m.data["deleted"].toBool();
        r.spoiler = m.data["spoiler"].toBool();
        r.album = m.data["albumId"].toString().toUtf8().constData();
        rows.push_back(r);
    }
    const std::vector<Albums::Run> runs = Albums::find(rows);
    QList<Entry> units;
    int run = 0;
    for (int k = 0; k < shown.size();) {
        Entry e;
        e.key = m_all[shown[k]].id;
        e.msg = shown[k];
        int n = 1;
        if (run < int(runs.size()) && runs[run].start == k) {
            n = runs[run++].count;
            QStringList ids;
            for (int j = k; j < k + n; ++j) {
                e.members << shown[j];
                ids << m_all[shown[j]].id;
            }
            e.key = "album:" + e.key;
            e.sig = ids.join(",");
        }
        k += n;
        units.append(e);
    }
    for (int u = units.size() - 1; u >= 0; --u) {
        const Msg &m = m_all[units[u].msg];
        m_entries.append(units[u]);
        if (!m_unreadId.isEmpty()) {
            bool first = units[u].key == m_unreadId;
            foreach (int j, units[u].members) {
                if (m_all[j].id == m_unreadId)
                    first = true;
            }
            if (first) {
                Entry h;
                h.key = "unread";
                h.title = tr("Unread messages");
                h.msg = -1;
                m_entries.append(h);
                if (m_holdOlder)
                    break;
            }
        }
        if (u == 0 ? atStart() : m_all[units[u - 1].msg].day != m.day) {
            Entry h;
            h.key = "day:" + QString::number(m.day);
            h.title = dayTitle(m);
            h.msg = -1;
            m_entries.append(h);
        }
    }
    // msg < 0, so markRuns and runOf treat it as a header. None on an empty list: EmptyNote has its own spinner.
    if (!m_entries.isEmpty() && edgeWaiting()) {
        Entry l;
        l.key = "loading";
        l.msg = -1;
        m_entries.append(l);
    }
    markRuns();
    if (wasEmpty != m_entries.isEmpty())
        emit emptyChanged();
}

// "" (header, divider, service line, our own, past either end) breaks a run.
QString MessageModel::runOf(int i) const
{
    if (i < 0 || i >= m_entries.size() || m_entries[i].msg < 0)
        return QString();
    return m_all[m_entries[i].msg].data.value("senderId").toString();
}

// "o" ours, "i" plus the sender's id for theirs; "" for what stands apart. A sticker is in its person's run: the card above
// it has no tail.
QString MessageModel::tailOf(int i) const
{
    if (i < 0 || i >= m_entries.size() || m_entries[i].msg < 0)
        return QString();
    const Msg &m = m_all[m_entries[i].msg];
    if (m.service)
        return QString();
    if (m.data.value("out").toBool())
        return QString::fromLatin1("o");
    const QString who = m.data.value("senderId").toString();
    return m_group && who.isEmpty() ? QString() : QString::fromLatin1("i") + who;
}

static const int kRunPause = 5 * 60;

// A message with no sender id has no picture. Round mode's cards of one side share a tail (tailOf). The list is newest first; a
// pause over kRunPause starts a new run.
void MessageModel::markRuns()
{
    QStringList sides;
    for (int i = 0; i < m_entries.size(); ++i)
        sides << tailOf(i);
    for (int i = 0; i < m_entries.size(); ++i) {
        Entry &e = m_entries[i];
        const QString side = sides[i];
        const bool older = !side.isEmpty() && sides.value(i + 1) == side
                           && qAbs(m_all[e.msg].ts - m_all[m_entries[i + 1].msg].ts) <= kRunPause;
        const bool newer = !side.isEmpty() && sides.value(i - 1) == side
                           && qAbs(m_all[e.msg].ts - m_all[m_entries[i - 1].msg].ts) <= kRunPause;
        e.joined = older;
        e.showTail = !newer;
        if (!m_group)
            continue;
        const QString who = runOf(i);
        e.showName = who.isEmpty() || runOf(i + 1) != who;
        e.showTile = !who.isEmpty() && runOf(i - 1) != who;
    }
}
