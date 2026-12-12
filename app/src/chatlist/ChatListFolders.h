#ifndef CHATLISTFOLDERS_H
#define CHATLISTFOLDERS_H

#include <QString>

// What ChatListModel and its reader read of chats.db's folders.
namespace FolderRows {

// A folder's list: `columns` as the chat list reads them with the folder's pin for `pinned`; bind the folder.
QString listSql(const char *columns);
// The same for one chat, with `archived` last; bind the folder, then the jid.
QString rowSql(const char *columns);

}

#endif
