#ifndef MESSAGEPAGE_H
#define MESSAGEPAGE_H

#include <QDateTime>
#include <QSqlQuery>
#include <QString>
#include <QVariant>
#include <QVariantList>

// How MessageModel cuts a page of chats.db's messages and where the next one starts. Qt Core and Sql only, tested on the host
// (tests/ui/messagepage_test.cpp).
namespace MessagePage {

static const int kRows = 50;     // a page
static const int kDayCut = 20;   // past this many rows, a newest-first page ends at a change of day
static const int kAlbumMax = 10; // Telegram's album: a page never ends inside one, so it may run this far past its rows
// First page's cost budget: two screens, at 15 a picture, 5 a sticker, 1 a text.
static const int kBudget = 30;

inline int costOf(int kind)
{
    return kind == 1 || kind == 2 || kind == 9 ? 15 : kind == 5 ? 5 : 1;
}

// A row's place in chats.db's order, (ts, CAST(id AS INTEGER)) as read: never a ts MessageModel::placed moved.
struct Cursor
{
    qint64 ts;
    qint64 id;
    bool set;
    Cursor() : ts(0), id(0), set(false) {}
    Cursor(qint64 t, qint64 i) : ts(t), id(i), set(true) {}
};

inline bool before(const Cursor &a, const Cursor &b)
{
    return a.ts < b.ts || (a.ts == b.ts && a.id < b.id);
}

enum Side { Older, AtOrOlder, Newer, AtOrNewer };

// " AND ..." for the rows on that side of a cursor; bind args(c) after it.
inline QString where(Side side)
{
    switch (side) {
    case Older: return " AND (ts < ? OR (ts = ? AND CAST(id AS INTEGER) < ?))";
    case AtOrOlder: return " AND (ts < ? OR (ts = ? AND CAST(id AS INTEGER) <= ?))";
    case Newer: return " AND (ts > ? OR (ts = ? AND CAST(id AS INTEGER) > ?))";
    default: return " AND (ts > ? OR (ts = ? AND CAST(id AS INTEGER) >= ?))";
    }
}

inline QVariantList args(const Cursor &c)
{
    return QVariantList() << c.ts << c.ts << c.id;
}

// Telegram's album id in messages.extra's JSON text, "" for none, without parsing the rest.
inline QString albumOf(const QString &extra)
{
    static const QString key = QString::fromLatin1("\"album\":\"");
    const int at = extra.indexOf(key);
    if (at < 0)
        return QString();
    const int from = at + key.size();
    const int end = extra.indexOf(QLatin1Char('"'), from);
    return end < 0 ? QString() : extra.mid(from, end - from);
}

inline int dayOf(qint64 ts)
{
    return QDateTime::fromTime_t(uint(ts)).date().toJulianDay();
}

// The SQL LIMIT for a page of `rows`: room for an album's continuation and one row of lookahead.
inline int sqlLimit(int rows)
{
    return rows + kAlbumMax + 1;
}

// Which rows a page keeps, asked one at a time in read order. take() is false for the row that ends the page: it is not read
// (MessageModel::read has side effects) and the next page starts with it. A row that continues the last kept one's album is always
// taken, up to kAlbumMax members. dayCut and budget: 0 for none.
class Cut
{
public:
    Cut(int limit, int dayCut, int budget)
        : m_limit(limit), m_dayCut(dayCut), m_budget(budget), m_kept(0), m_spent(0), m_lastDay(0), m_run(0) {}

    bool take(int day, const QString &album, int cost)
    {
        const bool continues = !album.isEmpty() && album == m_lastAlbum && m_run < kAlbumMax;
        if (!continues) {
            if (m_kept >= m_limit)
                return false;
            if (m_dayCut > 0 && m_kept >= m_dayCut && day != m_lastDay)
                return false;
            if (m_budget > 0 && m_spent >= m_budget)
                return false;
            m_spent += cost;
            m_run = 1;
        } else {
            ++m_run;
        }
        m_lastAlbum = album;
        m_lastDay = day;
        ++m_kept;
        return true;
    }
    int kept() const { return m_kept; }

private:
    int m_limit, m_dayCut, m_budget, m_kept, m_spent, m_lastDay, m_run;
    QString m_lastAlbum;
};

// Steps an executed query through the rows `cut` keeps, calling row(q) for each. Returns whether a further row exists (the
// lookahead). tsCol, kindCol, extraCol: those columns' places in the query.
template <class Row>
bool walk(QSqlQuery &q, Cut &cut, int tsCol, int kindCol, int extraCol, Row row)
{
    while (q.next()) {
        if (!cut.take(dayOf(q.value(tsCol).toLongLong()), albumOf(q.value(extraCol).toString()),
                      costOf(q.value(kindCol).toInt())))
            return true;
        row(q);
    }
    return false;
}

}

#endif
