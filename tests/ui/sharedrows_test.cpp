// SharedRows::links and SharedRows::host
// uses: SharedRows.cpp
#include "SharedRows.h"

#include <QVariantList>

#include <assert.h>
#include <stdio.h>

static QVariantList ent(int offset, int length, const char *type, const char *argument = 0)
{
    QVariantList e;
    e << offset << length << QString(type);
    if (argument)
        e << QString(argument);
    return e;
}

static QVariantMap withEnt(const QVariantList &a, const QVariantList &b = QVariantList())
{
    QVariantList list;
    list << QVariant(a);
    if (!b.isEmpty())
        list << QVariant(b);
    QVariantMap extra;
    extra["ent"] = list;
    return extra;
}

int main()
{
    // An entity with an argument: the argument is the link, whatever the text says.
    QStringList l = SharedRows::links("see here", withEnt(ent(4, 4, "a", "https://example.org/x")));
    assert(l == QStringList() << "https://example.org/x");
    // One with no argument: the text it covers, with a scheme added when it has none.
    l = SharedRows::links("go to github.com now", withEnt(ent(6, 10, "a")));
    assert(l == QStringList() << "http://github.com");
    l = SharedRows::links("https://a.io/p", withEnt(ent(0, 14, "a")));
    assert(l == QStringList() << "https://a.io/p");
    l = SharedRows::links("mail me@x.org", withEnt(ent(5, 8, "a", "mailto:me@x.org")));
    assert(l == QStringList() << "mailto:me@x.org");
    // The same link twice is listed once, the order of the entities kept.
    QVariantList list;
    list << QVariant(ent(0, 1, "a", "https://b.org")) << QVariant(ent(0, 1, "a", "https://a.org")) << QVariant(ent(0, 1, "a", "https://b.org"));
    QVariantMap extra;
    extra["ent"] = list;
    l = SharedRows::links("x", extra);
    assert(l == QStringList() << "https://b.org" << "https://a.org");
    // An entity past the text's end, a short one and one of another type are ignored.
    assert(SharedRows::links("abc", withEnt(ent(2, 5, "a"))).isEmpty());
    assert(SharedRows::links("abc", withEnt(ent(0, 3, "b", "https://x.org"))).isEmpty());
    QVariantList shortOne;
    shortOne << 0 << 3;
    assert(SharedRows::links("abc", withEnt(shortOne)).isEmpty());
    extra.clear();
    extra["ent"] = QString("not a list");
    assert(SharedRows::links("abc", extra).isEmpty());
    // extra.url, the preview's link, only when no entity gave one.
    extra = withEnt(ent(0, 1, "a", "https://e.org"));
    extra["url"] = "https://preview.org";
    assert(SharedRows::links("x", extra) == QStringList() << "https://e.org");
    extra = withEnt(ent(0, 1, "b"));
    extra["url"] = "preview.org/a";
    assert(SharedRows::links("x", extra) == QStringList() << "http://preview.org/a");
    // Nothing at all.
    assert(SharedRows::links("plain", QVariantMap()).isEmpty());

    assert(SharedRows::host("https://www.github.com/x") == "github.com");
    assert(SharedRows::host("http://example.org") == "example.org");
    assert(SharedRows::host("tg://resolve?domain=x") == "tg://resolve?domain=x");
    assert(SharedRows::host("mailto:me@x.org") == "mailto:me@x.org");
    assert(SharedRows::host("abc") == "abc");
    puts("sharedrows_test: ok");
    return 0;
}
