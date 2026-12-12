// FolderTabs::order and moved: where All chats goes among the folders, and that only folders move
// uses: FolderTabs.cpp
#include "FolderTabs.h"

#include <assert.h>
#include <stdio.h>

static QVariantMap named(int id)
{
    QVariantMap t;
    t["id"] = id;
    return t;
}

static QString ids(const QVariantList &tabs)
{
    QString s;
    foreach (const QVariant &t, tabs)
        s += QString::number(t.toMap()["id"].toInt()) + " ";
    return s.trimmed();
}

static QString nums(const QVariant &list)
{
    QString s;
    foreach (const QVariant &n, list.toList())
        s += QString::number(n.toInt()) + " ";
    return s.trimmed();
}

int main()
{
    const QVariantList folders = QVariantList() << named(2) << named(3) << named(4);
    assert(ids(FolderTabs::order(folders, named(0), 0)) == "0 2 3 4");
    assert(ids(FolderTabs::order(folders, named(0), 1)) == "2 0 3 4");
    assert(ids(FolderTabs::order(folders, named(0), 3)) == "2 3 4 0");
    assert(ids(FolderTabs::order(folders, named(0), 9)) == "2 3 4 0");
    assert(ids(FolderTabs::order(folders, named(0), -1)) == "0 2 3 4");
    assert(ids(FolderTabs::order(QVariantList(), named(0), 5)) == "0");
    // A folder moves among the folders; All chats is not moved and keeps its place among the tabs.
    const QVariantList tabs = FolderTabs::order(folders, named(0), 1); // 2 0 3 4
    assert(FolderTabs::moved(tabs, 1, 1).isEmpty());   // All chats itself
    assert(FolderTabs::moved(tabs, 0, -1).isEmpty());  // the first folder up
    assert(FolderTabs::moved(tabs, 3, 1).isEmpty());   // the last folder down
    QVariantMap m = FolderTabs::moved(tabs, 2, -1);     // folder 3 up, over All chats: 3 0 2 4
    assert(m["main"].toInt() == 1 && nums(m["ids"]) == "3 2 4");
    m = FolderTabs::moved(tabs, 0, 1);                  // folder 2 down: 3 0 2 4
    assert(m["main"].toInt() == 1 && nums(m["ids"]) == "3 2 4");
    m = FolderTabs::moved(tabs, 2, 1);                  // 2 0 4 3
    assert(m["main"].toInt() == 1 && nums(m["ids"]) == "2 4 3");
    const QVariantList first = FolderTabs::order(folders, named(0), 0); // 0 2 3 4
    m = FolderTabs::moved(first, 3, -1);                // 0 2 4 3
    assert(m["main"].toInt() == 0 && nums(m["ids"]) == "2 4 3");
    assert(FolderTabs::moved(first, 1, -1).isEmpty()); // the first folder up
    assert(FolderTabs::moved(first, 0, 1).isEmpty());  // All chats itself
    puts("ok");
    return 0;
}
