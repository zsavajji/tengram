#ifndef FOLDERTABS_H
#define FOLDERTABS_H

#include <QVariantList>
#include <QVariantMap>

namespace FolderTabs {

// The folders' tab maps in display order with `all` (the All chats tab) put at index `main`, clamped to the folder count.
// The tab at `index` moved `delta` places: {ids: the folders' ids in the new order, main: where All chats (id 0) is among
// them}; empty when it would leave the list.
QVariantMap moved(const QVariantList &tabs, int index, int delta);

QVariantList order(const QVariantList &folders, const QVariantMap &all, int main);

}

#endif
