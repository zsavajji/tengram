#include "chatlist/ChatListModel.h"

#include "core/ChatsDb.h"
#include "core/EngineLink.h"
#include "core/Moves.h"
#include "core/colors.h"
#include "chat/Pins.h"
#include "media/PreviewMaker.h"
#include "settings/Settings.h"
#include "core/dates.h"
#include "media/RoundPicture.h"

#include <bb/utility/i18n/Formatting>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QHash>
#include <QLocale>
#include <QMetaType>
#include <QPair>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QThread>

using namespace bb::cascades;
using namespace bb::utility::i18n;

// UI thread: the reader's later finds. No redraw: a visible row without its picture has asked PreviewMaker.
void ChatListModel::onRounds(const QHash<QString, QString> &found, int generation)
{
    if (generation != roundGeneration())
        return; // found before a cache clear: the files are gone
    for (QHash<QString, QString>::const_iterator it = found.constBegin(); it != found.constEnd(); ++it)
        roundKnown(it.key(), it.value());
}

// UI thread.
void ChatListModel::onRead(const ChatListRead &read)
{
    QElapsedTimer timer;
    timer.start();
    m_reading = false;
    // A read that was out when the drag began is older than the user's order: dropped, and read again when the drag ends.
    if (m_reordering) {
        m_stale = true;
        m_again = false;
        return;
    }
    if (read.folder != m_folder) {
        // Asked for another folder than the one shown now: the read that follows (m_again) is the right one.
        if (m_again)
            reload();
        return;
    }
    const bool shownEmpty = empty();
    m_loaded = true;
    if (read.ok) {
        // The reader's finds first, so the rows drawn show their pictures with no file access here; none from before a cache clear.
        for (QHash<QString, QString>::const_iterator it = read.rounds.constBegin();
             read.roundGen == roundGeneration() && it != read.rounds.constEnd(); ++it)
            roundKnown(it.key(), it.value());
        const bool wasEmpty = m_groups.isEmpty();
        Moves *moves = 0;
        if (!wasEmpty) {
            moves = new Moves;
            moves->groups = read.groupAt;
            moves->items = read.itemAt;
            foreach (const Group &g, m_groups) {
                moves->oldGroups.append(g.title);
                QStringList jids;
                foreach (const QVariantMap &row, g.rows)
                    jids.append(row["jid"].toString());
                moves->oldItems.append(jids);
            }
        }
        m_groups = read.groups;
        if (wasEmpty) {
            emit itemsChanged(DataModelChangeType::Init);
        } else {
            emit itemsChanged(DataModelChangeType::AddRemove, QSharedPointer<IndexMapper>(moves));
            emit itemsChanged(DataModelChangeType::Update);
        }
        ++m_revision;
        emit revisionChanged();
        if (m_mode == Chats) {
            static bool first = true;
            if (first) {
                first = false;
                qDebug() << "chat list: first draw," << read.chats << "chats";
            }
            updateFrame();
        }
        const int total = int(m_readTimer.elapsed());
        if (total > 50)
            qDebug("chat list: reload, %d chats in %d ms (off the UI thread: query %d, fetch %d, rows %d; on it: list %d)",
                   read.chats, total, read.queryMs, read.fetchMs, read.rowsMs, int(timer.elapsed()));
    } else {
        // chats.db unreadable: the next event reads everything again instead of patching.
        m_full = true;
    }
    if (shownEmpty != empty())
        emit emptyChanged();
    if (m_again)
        reload();
}

// Unread counts and names per frame row. unread < 0 (marked unread) counts as 1; a muted chat counts only its unread mentions and
// replies to us (none when mentions_off), as the Hub does. Names are newest first, never message text.
void ChatListModel::updateFrame()
{
    if (m_engine->fullscreen())
        return;
    QSqlDatabase db = ChatsDb::open(m_dbName);
    if (!db.isOpen())
        return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch() / 1000;
    int counts[4] = {0, 0, 0, 0};
    QStringList names[4];
    QSqlQuery q(db);
    // ponytail: the first 10 names a row are more than its one line holds.
    q.prepare("SELECT name, jid, kind, CASE WHEN muted_until > ? THEN (CASE WHEN mentions_off THEN 0 ELSE mentions END) "
              "ELSE unread END AS n FROM chats "
              "WHERE n != 0 AND archived = 0 ORDER BY last_ts DESC");
    q.addBindValue(now);
    if (q.exec()) {
        while (q.next()) {
            const int kind = q.value(2).toInt();
            const int row = kind == 3 ? 2 : kind == 1 ? 1 : 0;
            const int n = q.value(3).toInt();
            counts[row] += n < 0 ? 1 : n;
            if (names[row].size() < 10) {
                const QString name = q.value(0).toString();
                names[row] << (name.isEmpty() ? q.value(1).toString().section('@', 0, 0) : name);
            }
        }
    }
    QSqlQuery calls(db);
    if (calls.exec("SELECT c.name, c.jid, COUNT(*) FROM messages m JOIN chats c ON c.jid = m.chat "
                   "WHERE m.kind = 13 AND m.out = 0 AND m.deleted = 0 AND m.text IN ('missed_call', 'missed_video_call') "
                   "AND CAST(m.id AS INTEGER) > c.read_inbox GROUP BY m.chat ORDER BY MAX(m.ts) DESC")) {
        while (calls.next()) {
            counts[3] += calls.value(2).toInt();
            if (names[3].size() < 10) {
                const QString name = calls.value(0).toString();
                names[3] << (name.isEmpty() ? calls.value(1).toString().section('@', 0, 0) : name);
            }
        }
    }
    QVariantList frameCounts;
    QStringList frameNames;
    for (int i = 0; i < 4; ++i) {
        frameCounts << counts[i];
        frameNames << names[i].join(", ");
    }
    const int total = counts[0] + counts[1] + counts[2];
    if (total != m_unreadTotal || frameCounts != m_frameCounts || frameNames != m_frameNames) {
        m_unreadTotal = total;
        m_frameCounts = frameCounts;
        m_frameNames = frameNames;
        emit frameChanged();
    }
}
