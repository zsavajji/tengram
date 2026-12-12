#include "chatlist/ChatListModel.h"
#include "chatlist/ChatListFolders.h"
#include "chatlist/PinMove.h"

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

void ChatListModel::setFolder(int folder)
{
    if (folder == m_folder)
        return;
    m_folder = folder;
    emit folderChanged();
    reload();
}

// The folders changed: the list of a folder comes from them.
void ChatListModel::onFolders()
{
    if (m_folder != 0)
        reload();
}

QStringList ChatListModel::pinnedShown() const
{
    QStringList jids;
    if (m_groups.isEmpty())
        return jids;
    foreach (const QVariantMap &row, m_groups.first().rows) {
        if (!row["pinned"].toBool())
            return QStringList();
        jids << row["jid"].toString();
    }
    return jids;
}

bool ChatListModel::movePinned(const QVariantList &from, const QVariantList &to)
{
    if (from.size() != 2 || to.size() != 2 || from.first() != to.first() || !m_filter.isEmpty() || !m_kinds.isEmpty()
        || !m_only.isEmpty())
        return false;
    const int g = from.first().toInt();
    if (g < 0 || g >= m_groups.size())
        return false;
    QList<QVariantMap> &rows = m_groups[g].rows;
    QList<bool> pinned;
    foreach (const QVariantMap &row, rows)
        pinned << row["pinned"].toBool();
    const int i = from.last().toInt(), j = to.last().toInt();
    if (!PinMove::allowed(pinned, i, j))
        return false;
    rows.move(i, j);
    emit itemMoved(from, to);
    return true;
}

void ChatListModel::reread()
{
    m_full = true;
    reloadSoon();
}

// While it lasts the rows stay as the user holds them: reload() and update() only note the change, and the end reads once.
void ChatListModel::setReordering(bool on)
{
    if (on == m_reordering)
        return;
    m_reordering = on;
    emit reorderingChanged();
    if (!on && m_stale)
        reload();
}
