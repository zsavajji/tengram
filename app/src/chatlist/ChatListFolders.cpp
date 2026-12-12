#include "chatlist/ChatListModel.h"
#include "chatlist/ChatListFolders.h"

#include "core/ChatsDb.h"
#include "core/colors.h"

#include <QSqlQuery>
#include <QVariantMap>

QString FolderRows::listSql(const char *columns)
{
    QString cols = QString::fromLatin1(columns);
    cols.replace("pinned", "m.pin");
    return "SELECT " + cols + " FROM chats JOIN folder_members m ON m.chat = chats.jid WHERE m.folder = ? "
           "ORDER BY m.pin DESC, last_ts DESC";
}

QString FolderRows::rowSql(const char *columns)
{
    QString cols = QString::fromLatin1(columns);
    cols.replace("pinned", "m.pin");
    return "SELECT " + cols + ", archived FROM chats JOIN folder_members m ON m.chat = chats.jid "
           "WHERE m.folder = ? AND chats.jid = ?";
}

bool FolderRows::tagsOn(QSqlDatabase &db)
{
    QSqlQuery q(db);
    return q.exec("SELECT value FROM engine_state WHERE key = 'folders_tags'") && q.next() && q.value(0).toInt() != 0;
}

QHash<QString, QVariantList> FolderRows::tags(QSqlDatabase &db, int shown, const QString &chat)
{
    QHash<QString, QVariantList> out;
    QSqlQuery q(db);
    q.prepare(QString("SELECT m.chat, f.name, f.color FROM folder_members m JOIN folders f ON f.id = m.folder "
                      "WHERE f.color >= 0 AND f.id != ?%1 ORDER BY f.pos").arg(chat.isEmpty() ? "" : " AND m.chat = ?"));
    q.addBindValue(shown);
    if (!chat.isEmpty())
        q.addBindValue(chat);
    if (!q.exec())
        return out;
    while (q.next()) {
        const int color = q.value(2).toInt();
        QVariantMap tag;
        tag["name"] = q.value(1).toString();
        tag["color"] = QString::fromLatin1(kSenders[qBound(0, color, kSenderCount - 1)]);
        out[q.value(0).toString()].append(tag);
    }
    return out;
}

void ChatListModel::setFolder(int folder)
{
    if (folder == m_folder)
        return;
    m_folder = folder;
    emit folderChanged();
    reload();
}

// The folders changed: the list of a folder, and the tags, come from them.
void ChatListModel::onFolders()
{
    QSqlDatabase db = ChatsDb::open(m_dbName);
    if (m_folder != 0 || m_tags || (db.isOpen() && FolderRows::tagsOn(db)))
        reload();
}
