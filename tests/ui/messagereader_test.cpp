// MessageReader over an in-memory SQLite with chats.db's tables: pages in the list's order, rows by id, the newest id, topics,
// counts, lookups, pins, where a chat opens (Meta), and ok false when chats.db isn't there
// uses: MessageReader.cpp
// moc: MessageReader.h
#include "MessageReader.h"

#include "ChatsDb.h"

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
    assert(db.open());
    QSqlQuery q(db);
    assert(q.exec("CREATE TABLE messages (chat TEXT, id TEXT, ts INTEGER, out INTEGER, state INTEGER, sender TEXT, sender_name TEXT, "
                  "kind INTEGER, text TEXT, quote_preview TEXT, edited INTEGER, deleted INTEGER, duration INTEGER, waveform BLOB, "
                  "media_state INTEGER, played INTEGER, thumb BLOB, width INTEGER, height INTEGER, size INTEGER, path TEXT, "
                  "extra TEXT, starred INTEGER, quote_id TEXT, tr TEXT, tr_lang TEXT, topic INTEGER, PRIMARY KEY (chat, id))"));
    assert(q.exec("CREATE INDEX messages_by_time ON messages (chat, ts)"));
    assert(q.exec("CREATE TABLE people (user TEXT PRIMARY KEY, color INTEGER, photo TEXT)"));
    assert(q.exec("CREATE TABLE chats (jid TEXT PRIMARY KEY, translate TEXT, read_inbox INTEGER, unread INTEGER, mentions INTEGER, "
                  "reactions INTEGER)"));
    assert(q.exec("CREATE TABLE topics (chat TEXT, topic INTEGER, read_inbox INTEGER, unread INTEGER, mentions INTEGER, "
                  "reactions INTEGER)"));
    return db;
}

static QSqlDatabase db() { return ChatsDb::open("chats-messages"); }

static void exec(const QString &sql)
{
    QSqlQuery q(db());
    if (!q.exec(sql)) {
        fprintf(stderr, "%s\n", qPrintable(sql));
        assert(false);
    }
}

static void add(const char *chat, qint64 id, qint64 ts, int out = 0, int kind = 0, const char *text = "t", int topic = 0,
                const char *quote = "", const char *sender = "")
{
    QSqlQuery q(db());
    q.prepare("INSERT INTO messages (chat, id, ts, out, state, sender, sender_name, kind, text, extra, quote_id, topic, deleted) "
              "VALUES (?, ?, ?, ?, 2, ?, 'Ann', ?, ?, '{}', ?, ?, 0)");
    q.addBindValue(chat);
    q.addBindValue(QString::number(id));
    q.addBindValue(ts);
    q.addBindValue(out);
    q.addBindValue(*sender ? QVariant(QString(sender)) : QVariant(QVariant::String));
    q.addBindValue(kind);
    q.addBindValue(text);
    q.addBindValue(*quote ? QVariant(QString(quote)) : QVariant(QVariant::String));
    q.addBindValue(topic);
    assert(q.exec());
}

static MessageRead ask(MessageRequest r)
{
    MessageRead got;
    bool answered = false;
    MessageReader *reader = MessageReader::instance();
    QObject::connect(reader, &MessageReader::done, [&](const MessageRead &x) { got = x; answered = true; });
    reader->read(r); // directly: on this thread, done() is emitted at once
    QObject::disconnect(reader, &MessageReader::done, 0, 0);
    assert(answered);
    assert(got.request.serial == r.serial && got.request.owner == r.owner);
    return got;
}

static MessageRequest rows(const char *chat)
{
    MessageRequest r;
    r.kind = MessageRequest::Rows;
    r.chat = chat;
    r.owner = 7;
    r.serial = 42;
    r.limit = 50;
    return r;
}

static QList<qint64> ids(const MessageRead &r)
{
    QList<qint64> out;
    foreach (const QVariantList &c, r.rows) {
        assert(c.size() == 33);
        assert(c[0].toLongLong() == c[1].toString().toLongLong());
        out << c[0].toLongLong();
    }
    return out;
}

int main()
{
    const qint64 noon = 1765972800;
    for (int i = 1; i <= 70; ++i)
        add("c", i, noon + i);
    add("other", 5, noon);

    // A page newest first comes back oldest first; the lookahead; the list's columns.
    MessageRequest r = rows("c");
    MessageRead got = ask(r);
    assert(got.ok && got.more);
    QList<qint64> page = ids(got);
    assert(page.size() == 50 && page.first() == 21 && page.last() == 70);
    // Oldest first, and the newest id.
    r.oldestFirst = true;
    r.newest = true;
    got = ask(r);
    page = ids(got);
    assert(got.ok && got.more && page.first() == 1 && page.last() == 50 && got.newestId == 70);
    // By id: those rows only, this chat's, in order; more is never said.
    r = rows("c");
    r.ids << "70" << "3" << "999" << "5";
    got = ask(r);
    assert(got.ok && !got.more && ids(got) == (QList<qint64>() << 3 << 5 << 70));
    // 1,200 ids: read in parts of 500, all come back.
    r = rows("c");
    for (int i = 1; i <= 1200; ++i)
        r.ids << QString::number(i);
    assert(ids(ask(r)).size() == 70);
    // A where with args, the budget's cut.
    r = rows("c");
    r.where = " AND CAST(id AS INTEGER) < ?";
    r.args << 10;
    assert(ids(ask(r)) == (QList<qint64>() << 1 << 2 << 3 << 4 << 5 << 6 << 7 << 8 << 9));

    // A topic: its rows only.
    add("f", 1, noon, 0, 0, "a", 3);
    add("f", 2, noon + 1, 0, 0, "b", 4);
    r = rows("f");
    r.topic = 3;
    assert(ids(ask(r)) == (QList<qint64>() << 1));

    // The quoted row's columns and the sender's colour come with the row.
    exec("INSERT INTO people VALUES ('u1', 4, '/p.jpg')");
    add("q", 1, noon, 0, 0, "quoted", 0, "", "u1");
    add("q", 2, noon + 1, 1, 0, "reply", 0, "1");
    r = rows("q");
    got = ask(r);
    assert(got.rows.size() == 2);
    const QVariantList quoted = got.rows[0], reply = got.rows[1];
    assert(quoted[27].toInt() == 4 && quoted[28].toString() == "/p.jpg");
    assert(reply[12].toInt() == 0 && reply[13].toString() == "u1" && reply[29].toInt() == 4 && reply[32].toInt() == 0);
    assert(reply[26].toString() == "1");

    // Count up to its limit; lookups.
    r = rows("c");
    r.kind = MessageRequest::Count;
    r.where = " AND CAST(id AS INTEGER) < ?";
    r.args << 30;
    r.limit = 20;
    got = ask(r);
    assert(got.ok && got.count == 20);
    r = rows("c");
    r.kind = MessageRequest::Lookup;
    r.ids << "33";
    got = ask(r);
    assert(got.ok && got.found && got.id == 33 && got.ts == noon + 33);
    r.ids = QStringList() << "999";
    got = ask(r);
    assert(got.ok && !got.found);

    // Pins: in the order asked, this chat's.
    exec("UPDATE messages SET deleted = 1 WHERE chat = 'c' AND id = '2'");
    r = rows("c");
    r.kind = MessageRequest::Pins;
    r.ids << "1" << "999" << "2" << "1' OR '1'='1";
    got = ask(r);
    assert(got.ok && got.pins.size() == 4);
    assert(got.pins[0].toMap()["found"].toBool() && got.pins[0].toMap()["text"].toString() == "t");
    assert(!got.pins[1].toMap()["found"].toBool());
    assert(got.pins[2].toMap()["deleted"].toBool());
    assert(!got.pins[3].toMap()["found"].toBool());

    // Meta: at the newest without unread; at the first unread when the cache holds them; a window when there are too many or the
    // cache lacks some; a thread at its newest; counts and translation.
    exec("INSERT INTO chats VALUES ('c', 'it', 0, 0, 2, 1)");
    r = rows("c");
    r.kind = MessageRequest::Meta;
    got = ask(r);
    assert(got.ok && got.meta["translate"].toString() == "it" && got.meta["mentions"].toInt() == 2
           && got.meta["reactions"].toInt() == 1 && !got.meta.contains("unreadId") && !got.meta["window"].toBool()
           && got.meta["openLimit"].toInt() == 50);
    exec("UPDATE chats SET read_inbox = 60, unread = 10 WHERE jid = 'c'");
    got = ask(r);
    assert(got.meta["unreadId"].toString() == "61" && got.meta["unread"].toInt() == 10 && got.meta["openLimit"].toInt() == 50);
    exec("UPDATE chats SET unread = 12 WHERE jid = 'c'"); // two the cache doesn't have
    got = ask(r);
    assert(got.meta["window"].toBool() && got.meta["readInbox"].toLongLong() == 60 && !got.meta.contains("unreadId"));
    for (int i = 71; i <= 300; ++i)
        add("c", i, noon + i);
    exec("UPDATE chats SET read_inbox = 100, unread = 200 WHERE jid = 'c'"); // all there, but over 150
    got = ask(r);
    assert(got.meta["window"].toBool());
    exec("UPDATE chats SET read_inbox = 200, unread = 100 WHERE jid = 'c'");
    got = ask(r);
    assert(got.meta["unreadId"].toString() == "201" && got.meta["openLimit"].toInt() == 110);
    exec("UPDATE chats SET unread = -1 WHERE jid = 'c'"); // marked unread: opens at the newest
    got = ask(r);
    assert(got.meta["unread"].toInt() == -1 && !got.meta.contains("unreadId") && !got.meta["window"].toBool());
    r.thread = 77;
    got = ask(r);
    assert(got.ok && got.meta["unread"].toInt() == 0 && !got.meta.contains("mentions"));
    r.thread = 0;
    r.kind = MessageRequest::Counts;
    got = ask(r);
    assert(got.ok && got.meta["mentions"].toInt() == 2);
    r.kind = MessageRequest::Translate;
    assert(ask(r).meta["translate"].toString() == "it");

    // A query that fails says ok false; so does a chats.db that isn't there.
    r = rows("c");
    r.where = " AND nosuch = 1";
    got = ask(r);
    assert(!got.ok && got.rows.isEmpty());
    g_closed = true;
    assert(!ask(rows("c")).ok);
    puts("messagereader_test: ok");
    return 0;
}
