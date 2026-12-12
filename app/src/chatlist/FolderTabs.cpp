#include "chatlist/FolderTabs.h"

QVariantList FolderTabs::order(const QVariantList &folders, const QVariantMap &all, int main)
{
    QVariantList tabs = folders;
    tabs.insert(qBound(0, main, folders.size()), all);
    return tabs;
}

QVariantMap FolderTabs::moved(const QVariantList &tabs, int index, int delta)
{
    const int to = index + delta;
    QVariantMap out;
    if (index < 0 || index >= tabs.size() || to < 0 || to >= tabs.size())
        return out;
    QVariantList list = tabs;
    list.move(index, to);
    QVariantList ids;
    int main = 0;
    for (int i = 0; i < list.size(); ++i) {
        const int id = list.at(i).toMap()["id"].toInt();
        if (id == 0)
            main = i;
        else
            ids << id;
    }
    out["ids"] = ids;
    out["main"] = main;
    return out;
}
