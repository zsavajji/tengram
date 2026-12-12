// FolderTabs::order and moved: where All chats goes among the folders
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

int main()
{
    const QVariantList folders = QVariantList() << named(2) << named(3) << named(4);
    assert(ids(FolderTabs::order(folders, named(0), 0)) == "0 2 3 4");
    assert(ids(FolderTabs::order(folders, named(0), 1)) == "2 0 3 4");
    assert(ids(FolderTabs::order(folders, named(0), 3)) == "2 3 4 0");
    assert(ids(FolderTabs::order(folders, named(0), 9)) == "2 3 4 0");
    assert(ids(FolderTabs::order(folders, named(0), -1)) == "0 2 3 4");
    assert(ids(FolderTabs::order(QVariantList(), named(0), 5)) == "0");
    const QVariantList tabs = FolderTabs::order(folders, named(0), 1); // 2 0 3 4
    QVariantMap m = FolderTabs::moved(tabs, 1, 1); // All chats down: 2 3 0 4
    assert(m["main"].toInt() == 2 && m["ids"].toList().size() == 3 && m["ids"].toList()[1].toInt() == 3);
    m = FolderTabs::moved(tabs, 2, -1); // folder 3 up: 2 3 0 4
    assert(m["main"].toInt() == 2 && m["ids"].toList()[1].toInt() == 3);
    m = FolderTabs::moved(tabs, 0, 1); // 0 2 3 4
    assert(m["main"].toInt() == 0 && m["ids"].toList()[0].toInt() == 2);
    assert(FolderTabs::moved(tabs, 0, -1).isEmpty());
    assert(FolderTabs::moved(tabs, 3, 1).isEmpty());
    puts("ok");
    return 0;
}
