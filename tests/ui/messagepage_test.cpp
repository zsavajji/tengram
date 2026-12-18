// MessagePage: a page's cut, its lookahead and the (ts, id) cursor over a real SQLite table, both directions, no gaps or repeats
#include "MessagePage.h"

#include <QSqlDatabase>
#include <QSqlError>
#include <QStringList>
#include <QVector>
#include <assert.h>
#include <stdio.h>

using namespace MessagePage;

struct Row
{
    qint64 id;
    qint64 ts;
    int kind;
    QString album;
};

static const qint64 kStride = Q_INT64_C(1) << 20; // TDLib's server ids
static const qint64 kNoon = 1765972800;            // 2025-12-17 12:00 UTC

static QSqlDatabase db;

static void fill(const QVector<Row> &rows)
{
    QSqlQuery q(db);
    assert(q.exec("DELETE FROM messages"));
    db.transaction();
    q.prepare("INSERT INTO messages (chat, id, ts, kind, extra) VALUES ('c', ?, ?, ?, ?)");
    foreach (const Row &r, rows) {
        q.addBindValue(QString::number(r.id));
        q.addBindValue(r.ts);
        q.addBindValue(r.kind);
        q.addBindValue(r.album.isEmpty() ? QString("{}") : "{\"album\":\"" + r.album + "\",\"w\":1}");
        assert(q.exec());
    }
    db.commit();
}

struct Page
{
    QList<qint64> ids; // read order
    bool more;
    Cursor last;       // the last row taken
};

// As MessageModel::select: newest first unless oldestFirst, the cut, the lookahead.
static Page page(const Cursor &from, Side side, bool oldestFirst, int limit, int dayCut, int budget)
{
    QSqlQuery q(db);
    const QString dir = oldestFirst ? "ASC" : "DESC";
    q.prepare(QString("SELECT CAST(id AS INTEGER), id, ts, kind, extra FROM messages WHERE chat = 'c'%1 "
                      "ORDER BY ts %2, CAST(id AS INTEGER) %2 LIMIT %3")
                  .arg(from.set ? where(side) : QString(), dir).arg(sqlLimit(limit)));
    if (from.set) {
        foreach (const QVariant &a, args(from))
            q.addBindValue(a);
    }
    if (!q.exec()) {
        fprintf(stderr, "%s\n", qPrintable(q.lastError().text()));
        assert(false);
    }
    Cut cut(limit, dayCut, budget);
    Page p;
    p.more = walk(q, cut, 2, 3, 4, [&](QSqlQuery &r) {
        p.ids << r.value(0).toLongLong();
        p.last = Cursor(r.value(2).toLongLong(), r.value(0).toLongLong());
    });
    return p;
}

// Every page back from the newest (or forward from the oldest): each row exactly once, in order.
static QList<QList<qint64> > pageAll(bool oldestFirst, int dayCut = kDayCut, int firstBudget = 0)
{
    QList<QList<qint64> > pages;
    Cursor at;
    for (int n = 0; n < 100000; ++n) {
        const Page p = page(at, oldestFirst ? Newer : Older, oldestFirst, kRows, oldestFirst ? 0 : dayCut,
                            n == 0 ? firstBudget : 0);
        if (p.ids.isEmpty()) {
            assert(!p.more);
            break;
        }
        pages << p.ids;
        if (!p.more)
            break;
        at = p.last;
    }
    return pages;
}

static QList<qint64> flat(const QList<QList<qint64> > &pages)
{
    QList<qint64> all;
    foreach (const QList<qint64> &p, pages)
        all += p;
    return all;
}

static QList<qint64> sortedIds(const QVector<Row> &rows, bool oldestFirst)
{
    QVector<Row> s = rows;
    qSort(s.begin(), s.end(), [](const Row &a, const Row &b) { return a.ts < b.ts || (a.ts == b.ts && a.id < b.id); });
    QList<qint64> ids;
    foreach (const Row &r, s)
        ids << r.id;
    if (!oldestFirst) {
        QList<qint64> rev;
        for (int i = ids.size() - 1; i >= 0; --i)
            rev << ids[i];
        return rev;
    }
    return ids;
}

static void checkBothWays(const QVector<Row> &rows)
{
    assert(flat(pageAll(false)) == sortedIds(rows, false));
    assert(flat(pageAll(true)) == sortedIds(rows, true));
}

static QVector<Row> sameDay(int n, bool sameSecond)
{
    QVector<Row> rows;
    for (int i = 0; i < n; ++i) {
        Row r = { (i + 1) * kStride, sameSecond ? kNoon : kNoon - n + i, 0, QString() };
        rows << r;
    }
    return rows;
}

int main()
{
    db = QSqlDatabase::addDatabase("QSQLITE");
    db.setDatabaseName(":memory:");
    assert(db.open());
    QSqlQuery make(db);
    assert(make.exec("CREATE TABLE messages (chat TEXT, id TEXT, ts INTEGER, kind INTEGER, extra TEXT, PRIMARY KEY (chat, id))"));
    assert(make.exec("CREATE INDEX messages_by_time ON messages (chat, ts)"));

    // albumOf: only the key "album", a value cut at its quote.
    assert(albumOf("{\"album\":\"123\",\"w\":1}") == "123");
    assert(albumOf("{\"xalbum\":\"1\"}").isEmpty());
    assert(albumOf("{\"text\":\"\\\"album\\\":\\\"9\\\"\"}").isEmpty());
    assert(albumOf("{}").isEmpty());

    // 19/20/49/50/51 and 10,000 rows of one day: a first page of at most 50, the lookahead says whether more are there.
    const int sizes[] = { 19, 20, 49, 50, 51, 10000 };
    for (int s = 0; s < 6; ++s) {
        const QVector<Row> rows = sameDay(sizes[s], false);
        fill(rows);
        const Page first = page(Cursor(), Older, false, kRows, kDayCut, 0);
        assert(first.ids.size() == qMin(sizes[s], kRows));
        assert(first.more == (sizes[s] > kRows));
        checkBothWays(rows);
    }

    // 10,000 rows in the same second: the id breaks the tie, both ways.
    fill(sameDay(10000, true));
    checkBothWays(sameDay(10000, true));

    // Midnight: 30 today and 40 yesterday give a page of today's 30; 15 today and 40 yesterday a full page of 50.
    {
        QVector<Row> rows;
        for (int i = 0; i < 40; ++i) {
            Row r = { (i + 1) * kStride, kNoon - 86400 + i, 0, QString() };
            rows << r;
        }
        for (int i = 0; i < 30; ++i) {
            Row r = { (100 + i) * kStride, kNoon + i, 0, QString() };
            rows << r;
        }
        fill(rows);
        Page p = page(Cursor(), Older, false, kRows, kDayCut, 0);
        assert(p.ids.size() == 30 && p.more);
        checkBothWays(rows);
        rows.remove(40, 15); // 15 of today left
        fill(rows);
        p = page(Cursor(), Older, false, kRows, kDayCut, 0);
        assert(p.ids.size() == kRows && p.more);
        checkBothWays(rows);
    }

    // Sparse ids (a cache with holes): pages still follow the order.
    {
        QVector<Row> rows;
        for (int i = 0; i < 333; ++i) {
            Row r = { (i * i + 7) * kStride, kNoon - 1000 + (i / 3), 0, QString() };
            rows << r;
        }
        fill(rows);
        checkBothWays(rows);
    }

    // An album across the page's edge: a page never ends inside it, up to kAlbumMax members.
    {
        QVector<Row> rows;
        int id = 1;
        for (int i = 0; i < 5; ++i) { // the album, older than the texts
            Row r = { id++ * kStride, kNoon - 100, 1, "A" };
            rows << r;
        }
        for (int i = 0; i < 48; ++i) {
            Row r = { id++ * kStride, kNoon - 50 + i, 0, QString() };
            rows << r;
        }
        fill(rows);
        Page p = page(Cursor(), Older, false, kRows, kDayCut, 0);
        assert(p.ids.size() == 53 && !p.more); // 48 texts and all 5 members
        checkBothWays(rows);

        // Twelve members: the page stops after kAlbumMax, the next page starts with the 11th.
        rows.clear();
        id = 1;
        for (int i = 0; i < 12; ++i) {
            Row r = { id++ * kStride, kNoon - 100, 1, "B" };
            rows << r;
        }
        for (int i = 0; i < 49; ++i) {
            Row r = { id++ * kStride, kNoon - 50 + i, 0, QString() };
            rows << r;
        }
        fill(rows);
        p = page(Cursor(), Older, false, kRows, kDayCut, 0);
        assert(p.ids.size() == 49 + kAlbumMax && p.more);
        checkBothWays(rows);

        // Oldest first, the same: the newer page's edge inside an album takes the rest of it.
        rows.clear();
        id = 1;
        for (int i = 0; i < 48; ++i) {
            Row r = { id++ * kStride, kNoon - 50 + i, 0, QString() };
            rows << r;
        }
        for (int i = 0; i < 4; ++i) {
            Row r = { id++ * kStride, kNoon + 10, 2, "C" };
            rows << r;
        }
        Row tail = { id++ * kStride, kNoon + 20, 0, QString() };
        rows << tail;
        fill(rows);
        p = page(Cursor(), Newer, true, kRows, 0, 0);
        assert(p.ids.size() == 52 && p.more);
        checkBothWays(rows);
    }

    // The first page's budget: two pictures spend it; an album of pictures costs one.
    {
        QVector<Row> rows;
        int id = 1;
        for (int i = 0; i < 10; ++i) {
            Row r = { id++ * kStride, kNoon - 100 + i, 0, QString() };
            rows << r;
        }
        for (int i = 0; i < 3; ++i) {
            Row r = { id++ * kStride, kNoon + i, 1, QString() };
            rows << r;
        }
        fill(rows);
        Page p = page(Cursor(), Older, false, kRows, kDayCut, kBudget);
        assert(p.ids.size() == 2 && p.more);
        assert(flat(pageAll(false, kDayCut, kBudget)) == sortedIds(rows, false));

        rows.clear();
        id = 1;
        for (int i = 0; i < 10; ++i) {
            Row r = { id++ * kStride, kNoon - 100 + i, 0, QString() };
            rows << r;
        }
        for (int i = 0; i < 6; ++i) {
            Row r = { id++ * kStride, kNoon, 1, "D" };
            rows << r;
        }
        Row single = { id++ * kStride, kNoon + 5, 1, QString() };
        rows << single;
        fill(rows);
        p = page(Cursor(), Older, false, kRows, kDayCut, kBudget);
        assert(p.ids.size() == 7 && p.more); // the picture and the 6-member album: 30 spent
        assert(flat(pageAll(false, kDayCut, kBudget)) == sortedIds(rows, false));
    }

    // Cursor sides: inclusive and exclusive at an equal timestamp.
    {
        fill(sameDay(5, true));
        const Cursor mid(kNoon, 3 * kStride);
        assert(page(mid, Older, false, kRows, 0, 0).ids == (QList<qint64>() << 2 * kStride << kStride));
        assert(page(mid, AtOrOlder, false, kRows, 0, 0).ids.first() == 3 * kStride);
        assert(page(mid, Newer, true, kRows, 0, 0).ids == (QList<qint64>() << 4 * kStride << 5 * kStride));
        assert(page(mid, AtOrNewer, true, kRows, 0, 0).ids.first() == 3 * kStride);
        assert(before(Cursor(kNoon, 1), Cursor(kNoon, 2)) && !before(Cursor(kNoon, 2), Cursor(kNoon, 2))
               && before(Cursor(kNoon - 1, 9), Cursor(kNoon, 1)));
    }

    printf("messagepage: ok\n");
    return 0;
}
