#ifndef FOLDERTABS_H
#define FOLDERTABS_H

#include <QVariantList>
#include <QVariantMap>

namespace FolderTabs {

// The folders' tab maps in display order with `all` (the All chats tab) put at index `main`, clamped to the folder count.
// The folder at `index` moved `delta` places among the folders: {ids: the folders' ids in the new order, main: where All chats
// (id 0) is among the tabs, as it was}; empty when it would leave the folders, or is All chats, which keeps its place (moving
// it is Telegram Premium's).
QVariantMap moved(const QVariantList &tabs, int index, int delta);

QVariantList order(const QVariantList &folders, const QVariantMap &all, int main);

}

#endif
