#ifndef CHATLISTFOLDERS_H
#define CHATLISTFOLDERS_H

#include <QHash>
#include <QSqlDatabase>
#include <QString>
#include <QVariantList>

// What ChatListModel and its reader read of chats.db's folders.
namespace FolderRows {

// A folder's list: `columns` as the chat list reads them with the folder's pin for `pinned`; bind the folder.
QString listSql(const char *columns);
// The same for one chat, with `archived` last; bind the folder, then the jid.
QString rowSql(const char *columns);
// engine_state folders_tags.
bool tagsOn(QSqlDatabase &db);
// The tags {name, color ("#RRGGBB")} of the chats' folders, in folder order, left out when empty: those with a colour, not the
// folder shown. Only `chat` when it isn't empty.
QHash<QString, QVariantList> tags(QSqlDatabase &db, int shown, const QString &chat = QString());

}

#endif
