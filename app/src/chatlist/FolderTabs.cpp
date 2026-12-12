#include "chatlist/FolderTabs.h"

QVariantList FolderTabs::order(const QVariantList &folders, const QVariantMap &all, int main)
{
    QVariantList tabs = folders;
    tabs.insert(qBound(0, main, folders.size()), all);
    return tabs;
}

QVariantMap FolderTabs::moved(const QVariantList &tabs, int index, int delta)
{
    QVariantMap out;
    if (index < 0 || index >= tabs.size())
        return out;
    QVariantList ids;
    int main = 0, at = -1;
    for (int i = 0; i < tabs.size(); ++i) {
        const int id = tabs.at(i).toMap()["id"].toInt();
        if (id == 0) {
            main = i;
            continue;
        }
        if (i == index)
            at = ids.size();
        ids << id;
    }
    const int to = at + delta;
    if (at < 0 || to < 0 || to >= ids.size())
        return out;
    ids.move(at, to);
    out["ids"] = ids;
    out["main"] = main;
    return out;
}
