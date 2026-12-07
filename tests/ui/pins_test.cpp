// Pins::summary and Pins::previews, over an in-memory sqlite: run with tests/ui/run.sh
// uses: Pins.cpp
// ChatsDb::open (ChatsDb.cpp includes EngineLink.h) and MediaData::kindName (MediaData.cpp includes bb/cascades/Image) are
// stubbed here, so the kind names below are the stub's, not the app's.
#include "Pins.h"

#include "ChatsDb.h"
#include "MediaData.h"

#include <QSqlDatabase>
#include <QSqlQuery>

#include <assert.h>
#include <stdio.h>

static bool g_closed = false;

QSqlDatabase ChatsDb::open(const QString &name)
{
    if (g_closed)
        return QSqlDatabase();
    if (QSqlDatabase::contains(name))
        return QSqlDatabase::database(name);
    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", name);
    db.setDatabaseName(":memory:");
    const bool ok = db.open() && QSqlQuery(db).exec("CREATE TABLE messages (chat TEXT, id TEXT, kind INTEGER, text TEXT, deleted INTEGER)");
    assert(ok);
    return db;
}

QString MediaData::kindName(int kind)
{
    return kind == 1 ? "Photo" : kind == 4 ? "Document" : QString();
}

static QString U(const char *s) { return QString::fromUtf8(s); }

static void add(const char *chat, const char *id, int kind, const QString &text, int deleted = 0)
{
    QSqlQuery q(ChatsDb::open("chats"));
    q.prepare("INSERT INTO messages VALUES (?, ?, ?, ?, ?)");
    q.addBindValue(U(chat));
    q.addBindValue(U(id));
    q.addBindValue(kind);
    q.addBindValue(text);
    q.addBindValue(deleted);
    const bool ok = q.exec();
    assert(ok);
}

static QString preview(const QVariantList &l, int i) { return l.value(i).toMap()["preview"].toString(); }
static QString id(const QVariantList &l, int i) { return l.value(i).toMap()["id"].toString(); }

int main()
{
    // summary: the first line of the text, trimmed.
    assert(Pins::summary(0, U("hello")) == U("hello"));
    assert(Pins::summary(0, U("  hi  \nsecond line")) == U("hi"));
    assert(Pins::summary(0, U("\n\n  hi\nsecond")) == U("hi"));       // leading blank lines are trimmed away first
    assert(Pins::summary(0, U("a\r\nb")) == U("a"));                  // the \r is trimmed
    assert(Pins::summary(1, U("caption")) == U("caption"));           // the text wins over the kind
    // Without text: the kind's name, the voice message, else "Message".
    assert(Pins::summary(1, U("")) == U("Photo"));
    assert(Pins::summary(1, U("  \n ")) == U("Photo"));
    assert(Pins::summary(4, U("")) == U("Document"));
    assert(Pins::summary(3, U("")) == U("Voice message"));
    assert(Pins::summary(0, U("")) == U("Message"));
    assert(Pins::summary(99, U("")) == U("Message"));
    assert(Pins::summary(-1, U("")) == U("Message"));
    // Cut at 60: up to 60 stays, longer is 59 characters and an ellipsis.
    const QString a60(60, 'a'), a61(61, 'a');
    assert(Pins::summary(0, a60) == a60);
    assert(Pins::summary(0, a61) == QString(59, 'a') + U("\xE2\x80\xA6"));
    assert(Pins::summary(0, a61).size() == 60);
    // Not between the halves of an emoji: the 59th unit being a high surrogate, the cut is one earlier.
    const QString emoji = U("\xF0\x9F\x98\x80");
    assert(Pins::summary(0, QString(58, 'a') + emoji + U("bbb")) == QString(58, 'a') + U("\xE2\x80\xA6"));
    assert(Pins::summary(0, QString(57, 'a') + emoji + U("bbbb")) == QString(57, 'a') + emoji + U("\xE2\x80\xA6"));
    assert(Pins::summary(0, QString(59, 'a') + emoji) == QString(59, 'a') + U("\xE2\x80\xA6"));
    // The cut is of the first line only.
    assert(Pins::summary(0, a61 + U("\nb")) == QString(59, 'a') + U("\xE2\x80\xA6"));

    // previews: one entry per id, in the order given, from the messages table.
    add("c1", "m1", 0, U("first"));
    add("c1", "m2", 1, U(""));
    add("c1", "m3", 0, U("gone"), 1);
    add("c1", "m4", 0, QString(80, 'z'));
    add("c1", "m5", 3, U(""));
    add("c2", "m1", 0, U("other chat"));
    QVariantList p = Pins::previews("c1", QStringList() << "m2" << "m1" << "m9" << "m3" << "m4" << "m5");
    assert(p.size() == 6);
    assert(id(p, 0) == U("m2") && preview(p, 0) == U("Photo"));
    assert(id(p, 1) == U("m1") && preview(p, 1) == U("first"));
    assert(id(p, 2) == U("m9") && preview(p, 2).isEmpty() && p[2].toMap().contains("preview")); // not in chats.db: ""
    assert(preview(p, 3) == U("This message was deleted"));
    assert(preview(p, 4) == QString(59, 'z') + U("\xE2\x80\xA6"));
    assert(preview(p, 5) == U("Voice message"));
    assert(p[0].toMap().size() == 2);
    // Each chat on its own; the same id in another chat is another message.
    p = Pins::previews("c2", QStringList() << "m1" << "m2");
    assert(preview(p, 0) == U("other chat") && preview(p, 1).isEmpty());
    p = Pins::previews("nochat", QStringList() << "m1");
    assert(p.size() == 1 && preview(p, 0).isEmpty());
    // Duplicated ids give duplicated entries; no ids, no entries.
    p = Pins::previews("c1", QStringList() << "m1" << "m1");
    assert(p.size() == 2 && preview(p, 1) == U("first"));
    assert(Pins::previews("c1", QStringList()).isEmpty());
    // An id with a quote is bound, not spliced.
    p = Pins::previews("c1", QStringList() << "m1' OR '1'='1");
    assert(preview(p, 0).isEmpty());
    // chats.db not there yet (before the first launch's end): every id with "".
    g_closed = true;
    p = Pins::previews("c1", QStringList() << "m1" << "m2");
    assert(p.size() == 2 && id(p, 1) == U("m2") && preview(p, 0).isEmpty() && preview(p, 1).isEmpty());
    puts("pins_test: ok");
    return 0;
}
