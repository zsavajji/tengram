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
    // A row older than the loaded oldest is not this list's, and merge() drops it. The shared media page's rows come as events too, and
    // reading one asks for its preview picture (MessageRows): the chat under that page fetched 176 while it scrolled, each answer an
    // event again and a tile redrawn (the user, 2026-12-12, 1.1.0.244 on the Classic: "superslow", "images continue to be refreshed").
    if (!m_all.isEmpty() && !isLocal(m_all.first().id) && !atStart()) {
        const qint64 oldest = m_all.first().rowid;
        QStringList ours;
        foreach (const QString &id, want) {
            if (isLocal(id) || id.toLongLong() >= oldest)
                ours << id;
        }
        want = ours;
    }
    if (want.isEmpty())
        return;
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

QVariantMap MessageModel::rowOf(const QString &id)
{
    const int entry = entryOf(id);
    return entry < 0 ? QVariantMap() : data(QVariantList() << entry).toMap();
}
