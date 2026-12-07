#include "chatlist/ChatListModel.h"

#include "core/ChatsDb.h"
#include "core/EngineLink.h"
#include "core/Moves.h"
#include "core/colors.h"
#include "chat/Pins.h"
#include "media/PreviewMaker.h"
#include "settings/Settings.h"
#include "core/dates.h"
#include "media/RoundPicture.h"

#include <bb/utility/i18n/Formatting>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QHash>
#include <QLocale>
#include <QMetaType>
#include <QPair>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QThread>

using namespace bb::cascades;
using namespace bb::utility::i18n;

// chats.db, read-only: only the engine writes it.
static const char *const kDb = "chats";

static QString placeholder(int kind)
{
    switch (kind) {
    case 1:
        return ChatListModel::tr("Unnamed group");
    case 2:
        return ChatListModel::tr("Broadcast list");
    case 3:
        return ChatListModel::tr("Channel");
    }
    return ChatListModel::tr("Unknown");
}

static const char *const kRowColumns =
    "jid, kind, name, last_ts, last_preview, last_out, last_state, unread, muted_until, pinned, photo, forum, secret, mentions, translate, draft";

static QVariantMap baseRow(const QSqlQuery &q, qint64 now)
{
    const QString jid = q.value(0).toString();
    const int kind = q.value(1).toInt();
    const QString name = q.value(2).isNull() ? placeholder(kind) : q.value(2).toString();
    QVariantMap row;
    row["jid"] = jid;
    row["kind"] = kind;
    row["name"] = name;
    row["initials"] = initials(name);
    row["color"] = pickColor(jid, kSenders, kSenderCount);
    row["preview"] = q.value(4).toString();
    row["out"] = q.value(5).toInt() != 0;
    row["state"] = q.value(6).toInt();
    row["unread"] = q.value(7).toInt();
    row["muted"] = q.value(8).toLongLong() > now;
    // chats.pinned: 0, or the list position while pinned (larger is higher); a qint64, which a double would round.
    const qint64 pinOrder = q.value(9).toLongLong();
    row["pinned"] = pinOrder != 0;
    row["pinOrder"] = pinOrder;
    row["ts"] = q.value(3).isNull() ? qint64(-1) : q.value(3).toLongLong(); // the sort key, with pinned
    row["photo"] = q.value(10).toString(); // the engine's preview file's path, "" when none
    row["forum"] = q.value(11).toInt() != 0; // a group with topics: a tap opens its TopicsPage
    row["secret"] = q.value(12).toInt(); // 0 not a secret chat, 1 pending, 2 ready, 3 closed
    row["mentions"] = q.value(13).toInt(); // unread mentions and replies to us: the row's @ beside the count
    row["translate"] = q.value(14).toString(); // the language incoming messages are shown in, "" for off
    row["draft"] = q.value(15).toString(); // Telegram's draft of the chat, "" for none
    return row;
}

// Pinned first (by pin order), then newest: positive when a sorts before b, negative when after.
static int byKey(const QVariantMap &a, const QVariantMap &b)
{
    const bool pa = a.value("pinned").toBool();
    const bool pb = b.value("pinned").toBool();
    if (pa != pb)
        return pa ? 1 : -1;
    const qint64 oa = a.value("pinOrder").toLongLong();
    const qint64 ob = b.value("pinOrder").toLongLong();
    if (oa != ob)
        return oa > ob ? 1 : -1;
    const qint64 ta = a.value("ts").toLongLong();
    const qint64 tb = b.value("ts").toLongLong();
    return ta > tb ? 1 : ta < tb ? -1 : 0;
}

RowClock::RowClock(const QLocale &l)
    : locale(l)
    , clock(timeFormat(l, DateFormat::Short))
    , today(QDate::currentDate())
    , now(QDateTime::currentMSecsSinceEpoch() / 1000)
{
    // Days of the last week plus tomorrow (a phone whose clock is behind), labelled once a day: the formatter is dear and a history
    // sync makes a clock per patch. Asked on the UI thread so place() can run on the reader's thread.
    static QDate labelled;
    static QString labelledIn;
    static QHash<int, QString> labels;
    if (labelled != today || labelledIn != locale.name()) {
        labelled = today;
        labelledIn = locale.name();
        labels.clear();
        dayFormatter().applyCurrentTimeAsAnchor();
        for (int back = -1; back < 7; ++back) {
            const QDate date = today.addDays(-back);
            labels.insert(date.toJulianDay(), dayLabel(QDateTime(date, QTime(12, 0)), today, locale, dayFormatter()));
        }
    }
    days = labels;
}

QString RowClock::place(QVariantMap *row, const QVariant &lastTs, bool pinned) const
{
    const bool hasTime = !lastTs.isNull();
    const QDateTime when = QDateTime::fromTime_t(lastTs.toUInt());
    QString day, header;
    int age = 0;
    if (hasTime) {
        const QDate date = when.date();
        age = date.daysTo(today);
        if (age < 7) {
            day = days.value(date.toJulianDay());
            if (day.isEmpty()) // a date beyond tomorrow
                day = locale.toString(date, QLocale::ShortFormat);
        }
        header = age < 7 ? day : capitalized(locale.standaloneMonthName(date.month()));
        if (age >= 7 && date.year() != today.year())
            header += " " + QString::number(date.year());
    }
    if (hasTime)
        (*row)["time"] = age == 0 || (age < 7 && !pinned) ? locale.toString(when.time(), clock)
                       : age < 7 ? day : locale.toString(when.date(), QLocale::ShortFormat);
    return pinned ? ChatListModel::tr("Pinned") : hasTime ? header : ChatListModel::tr("No messages");
}

// By the start of any word of the name, ignoring case. An empty filter matches all.
static bool nameMatches(const QString &filter, const QString &name)
{
    if (filter.isEmpty())
        return true;
    foreach (const QString &w, name.split(' ', QString::SkipEmptyParts)) {
        if (w.startsWith(filter, Qt::CaseInsensitive))
            return true;
    }
    return false;
}

ChatListModel::ChatListModel(EngineLink *engine, Mode mode, QObject *parent)
    : DataModel(parent)
    , m_engine(engine)
    , m_mode(mode)
    , m_dbName(mode == Archived ? "chats-archived" : kDb)
    , m_unreadTotal(0)
    , m_frameCounts(QVariantList() << 0 << 0 << 0)
    , m_frameNames(QStringList() << QString() << QString() << QString())
    , m_revision(0)
    , m_stale(false)
    , m_full(false)
    , m_region(bb::system::LocaleType::Region)
    , m_thread(new QThread) // no parent, see ~ChatListModel
    , m_reading(false)
    , m_again(false)
    , m_loaded(false)
{
    // A history sync sends a chats event every 50 ms; reload at most every 250 ms.
    m_soon.setSingleShot(true);
    m_soon.setInterval(250);
    connect(&m_soon, SIGNAL(timeout()), this, SLOT(update()));
    connect(engine, SIGNAL(chatsChanged(QStringList)), this, SLOT(onChats(QStringList)));
    // Events sent while the link was down are lost; the database has what they said.
    connect(engine, SIGNAL(connectedChanged()), this, SLOT(onConnected()));
    connect(engine, SIGNAL(fullscreenChanged()), this, SLOT(onFullscreenChanged()));
    connect(PreviewMaker::instance(), SIGNAL(ready(QStringList)), this, SLOT(onPictures(QStringList)));
    qRegisterMetaType<ChatListRequest>("ChatListRequest");
    qRegisterMetaType<ChatListRead>("ChatListRead");
    qRegisterMetaType<QHash<QString, QString> >("QHash<QString,QString>");
    ChatListReader *reader = new ChatListReader(m_dbName + "-reader");
    reader->moveToThread(m_thread);
    connect(this, SIGNAL(readWanted(ChatListRequest)), reader, SLOT(read(ChatListRequest)));
    connect(reader, SIGNAL(done(ChatListRead)), this, SLOT(onRead(ChatListRead)));
    connect(reader, SIGNAL(rounds(QHash<QString,QString>,int)), this, SLOT(onRounds(QHash<QString,QString>,int)));
    m_thread->start();
    reload();
}

ChatListModel::~ChatListModel()
{
    m_thread->quit();
    m_thread->wait(2000);
// Not deleted: a QThread destroyed while running aborts the process, and this object lives as long as the app.
}

int ChatListModel::childCount(const QVariantList &indexPath)
{
    if (indexPath.isEmpty())
        return m_groups.size();
    if (indexPath.size() == 1)
        return m_groups.value(indexPath[0].toInt()).rows.size();
    return 0;
}

bool ChatListModel::hasChildren(const QVariantList &indexPath)
{
    return indexPath.size() < 2 && childCount(indexPath) > 0;
}

QString ChatListModel::itemType(const QVariantList &indexPath)
{
    return indexPath.size() == 1 ? "header" : "item";
}

// A round picture made by PreviewMaker ("round:<path>") redraws the rows that show it.
void ChatListModel::onPictures(const QStringList &ids)
{
    foreach (const QString &id, ids) {
        if (!id.startsWith("round:"))
            continue;
        const QString path = id.mid(6);
        for (int g = 0; g < m_groups.size(); ++g) {
            const QList<QVariantMap> &rows = m_groups[g].rows;
            for (int i = 0; i < rows.size(); ++i) {
                if (rows[i].value("photo").toString() == path)
                    emit itemUpdated(QVariantList() << g << i);
            }
        }
    }
}

QVariant ChatListModel::data(const QVariantList &indexPath)
{
    const Group g = m_groups.value(indexPath.value(0).toInt());
    if (indexPath.size() == 1)
        return g.title;
    return g.rows.value(indexPath.value(1).toInt());
}

// ponytail: an archived chat has no "time", which the chat page doesn't show.
QVariantMap ChatListModel::chat(const QString &jid)
{
    foreach (const Group &g, m_groups) {
        foreach (const QVariantMap &row, g.rows) {
            if (row["jid"].toString() == jid)
                return row;
        }
    }
    QSqlDatabase db = ChatsDb::open(m_dbName);
    if (!db.isOpen())
        return QVariantMap();
    QSqlQuery q(db);
    q.prepare(QString("SELECT %1 FROM chats WHERE jid = ?").arg(kRowColumns));
    q.addBindValue(jid);
    if (!q.exec() || !q.next())
        return QVariantMap();
    return baseRow(q, QDateTime::currentMSecsSinceEpoch() / 1000);
}

// Read from the table so a filter hides none. Empty on Archived.
QStringList ChatListModel::pinnedJids()
{
    QStringList jids;
    QSqlDatabase db = ChatsDb::open(m_dbName);
    if (m_mode != Chats || !db.isOpen())
        return jids;
    QSqlQuery q(db);
    if (!q.exec("SELECT jid FROM chats WHERE pinned != 0 AND archived = 0 ORDER BY pinned DESC, last_ts DESC")) {
        qWarning() << "pinned:" << q.lastError().text();
        return jids;
    }
    while (q.next())
        jids << q.value(0).toString();
    return jids;
}

bool ChatListModel::empty() const
{
    return m_loaded && m_groups.isEmpty();
}

void ChatListModel::reloadSoon()
{
    if (!m_soon.isActive())
        m_soon.start();
}

void ChatListModel::onChats(const QStringList &jids)
{
    foreach (const QString &jid, jids)
        m_changed.insert(jid);
    reloadSoon();
}

void ChatListModel::onConnected()
{
    m_full = true;
    reloadSoon();
}

void ChatListModel::onFullscreenChanged()
{
    if (m_engine->fullscreen()) {
        if (m_stale)
            reload();
    } else if (m_mode == Chats) {
        updateFrame();
    }
}

// In the background reload() only marks the list stale.
void ChatListModel::update()
{
    // A patch during a read would be overwritten by the read's older rows: reload() queues the change instead.
    if (m_reading || !m_engine->fullscreen() || m_full || m_groups.isEmpty() || !patch())
        reload();
    m_changed.clear();
    m_full = false;
}

// The row next to [g, i] across all groups (step -1 or 1) as patched; 0 past either end.
const QVariantMap *ChatListModel::adjacent(int g, int i, int step, const Patches &patched) const
{
    i += step;
    if (i < 0 || i >= m_groups.at(g).rows.size()) {
        g += step;
        if (g < 0 || g >= m_groups.size())
            return 0;
        i = step < 0 ? m_groups.at(g).rows.size() - 1 : 0;
    }
    const Patches::const_iterator it = patched.constFind(qMakePair(g, i));
    return it != patched.constEnd() ? &it.value() : &m_groups.at(g).rows.at(i);
}

// False when a row can't be patched in place: it appears, goes, changes group or moves, which only a reload shows.
bool ChatListModel::patch()
{
    if (m_changed.isEmpty())
        return true;
    QSqlDatabase db = ChatsDb::open(m_dbName);
    if (!db.isOpen())
        return false;
    QHash<QString, QPair<int, int> > at;
    for (int g = 0; g < m_groups.size(); ++g) {
        const QList<QVariantMap> &rows = m_groups.at(g).rows;
        for (int i = 0; i < rows.size(); ++i) {
            const QString jid = rows.at(i).value("jid").toString();
            if (m_changed.contains(jid))
                at.insert(jid, qMakePair(g, i));
        }
    }

    RowClock clock(m_region.locale());
    QSqlQuery q(db);
    q.prepare(QString("SELECT %1, archived FROM chats WHERE jid = ?").arg(kRowColumns));
    Patches patched;
    foreach (const QString &jid, m_changed) {
        q.bindValue(0, jid);
        if (!q.exec()) {
            qWarning() << "chat:" << q.lastError().text();
            return false;
        }
        QVariantMap row;
        bool here = false;
        if (q.next() && (q.value(16).toInt() != 0) == (m_mode == Archived)) {
            row = baseRow(q, clock.now);
            here = matches(row["name"].toString());
        }
        const QHash<QString, QPair<int, int> >::const_iterator was = at.constFind(jid);
        if (was == at.constEnd()) {
            if (here)
                return false; // it appears
            continue;
        }
        if (!here)
            return false; // it goes
        if (clock.place(&row, q.value(3), row["pinned"].toBool()) != m_groups.at(was->first).title)
            return false; // another group
        patched.insert(*was, row);
    }
    for (Patches::const_iterator it = patched.constBegin(); it != patched.constEnd(); ++it) {
        const QVariantMap *before = adjacent(it.key().first, it.key().second, -1, patched);
        const QVariantMap *after = adjacent(it.key().first, it.key().second, 1, patched);
        if ((before && byKey(*before, it.value()) < 0) || (after && byKey(it.value(), *after) < 0))
            return false;
    }
    for (Patches::const_iterator it = patched.constBegin(); it != patched.constEnd(); ++it) {
        m_groups[it.key().first].rows[it.key().second] = it.value();
        emit itemUpdated(QVariantList() << it.key().first << it.key().second);
    }
    // Even with no row here: chat(jid) reads the other lists' chats from the database.
    ++m_revision;
    emit revisionChanged();
    if (m_mode == Chats)
        updateFrame();
    return true;
}

bool ChatListModel::matches(const QString &name) const
{
    return nameMatches(m_filter, name);
}

void ChatListModel::setFilter(const QString &text)
{
    const QString t = text.trimmed();
    if (t == m_filter)
        return;
    m_filter = t;
    reload();
}

// Patches what it can (patch()); otherwise reads every chat on the reader's thread and onRead() shows it.
// ponytail: move the rows with itemMoved if reloads still show in the log.
void ChatListModel::reload()
{
    // Nobody sees the list: the next time the app is in front reads it.
    if (!m_engine->fullscreen()) {
        m_stale = true;
        m_changed.clear();
        m_full = false;
        if (m_mode == Chats)
            updateFrame();
        return;
    }
    // One read at a time; changes meanwhile are read when it returns.
    if (m_reading) {
        m_again = true;
        return;
    }
    m_reading = true;
    m_again = false;
    m_stale = false;
    m_changed.clear();
    m_full = false;
    m_readTimer.start();
    ChatListRequest request;
    request.archived = m_mode == Archived;
    request.filter = m_filter;
    request.clock = RowClock(m_region.locale());
    emit readWanted(request);
}

ChatListReader::ChatListReader(const QString &connectionName)
    : m_dbName(connectionName)
    , m_roundGen(-1)
{
}

// Chats whose round picture the reader looks up before handing the rows over: more than a screen holds; rounds() does the rest.
static const int kFirstRounds = 20;

QString ChatListReader::roundOf(const QString &path)
{
    const QHash<QString, QString>::const_iterator known = m_rounds.constFind(path);
    if (known != m_rounds.constEnd())
        return known.value();
    const QString file = roundFileOf(path);
    const QString found = !file.isEmpty() && QFile::exists(file) ? file : QString();
    m_rounds.insert(path, found);
    return found;
}

// On the reader's thread.
void ChatListReader::read(const ChatListRequest &request)
{
    ChatListRead out;
    QElapsedTimer timer;
    timer.start();
    QSqlDatabase db = ChatsDb::open(m_dbName);
    if (!db.isOpen()) {
        emit done(out);
        return;
    }
    QSqlQuery q(db);
    const QString where = QString("archived = %1").arg(request.archived ? 1 : 0);
    if (!q.exec(QString("SELECT %1 FROM chats WHERE %2 ORDER BY pinned DESC, last_ts DESC").arg(kRowColumns).arg(where))) {
        qWarning() << "chats:" << q.lastError().text();
        emit done(out);
        return;
    }
    const RowClock &clock = request.clock;

    const qint64 execNs = timer.nsecsElapsed();
    qint64 fetchNs = 0;
    QElapsedTimer step;
    for (;;) {
        step.start();
        const bool more = q.next();
        fetchNs += step.nsecsElapsed();
        if (!more)
            break;
        const QString jid = q.value(0).toString();
        QVariantMap row = baseRow(q, clock.now);
        if (!nameMatches(request.filter, row["name"].toString()))
            continue;
        const QString title = clock.place(&row, q.value(3), row["pinned"].toBool());
        if (out.groups.isEmpty() || out.groups.last().title != title) {
            out.groups.append(ChatListGroup());
            out.groups.last().title = title;
            out.groupAt.insert(title, out.groups.size() - 1);
        }
        out.itemAt.insert(jid, qMakePair(out.groups.size() - 1, out.groups.last().rows.size()));
        out.groups.last().rows.append(row);
        ++out.chats;
    }
    const qint64 builtNs = timer.nsecsElapsed();
    out.queryMs = int(execNs / 1000000);
    out.fetchMs = int(fetchNs / 1000000);
    out.rowsMs = int((builtNs - execNs - fetchNs) / 1000000);
    out.ok = true;
    // Round copies for paths not looked at yet; a cache clear forgets what was found.
    const int generation = roundGeneration();
    if (generation != m_roundGen) {
        m_rounds.clear();
        m_roundGen = generation;
    }
    out.roundGen = generation;
    QStringList rest;
    QSet<QString> seen;
    foreach (const ChatListGroup &g, out.groups) {
        foreach (const QVariantMap &row, g.rows) {
            const QString photo = row.value("photo").toString();
            if (photo.isEmpty() || seen.contains(photo))
                continue;
            seen.insert(photo);
            if (!m_rounds.contains(photo))
                rest.append(photo);
        }
    }
    const int first = qMin(kFirstRounds, rest.size());
    for (int i = 0; i < first; ++i)
        roundOf(rest.at(i));
    foreach (const QString &photo, seen) {
        const QString file = m_rounds.value(photo);
        if (!file.isEmpty())
            out.rounds.insert(photo, file);
    }
    emit done(out);
    QHash<QString, QString> found;
    for (int i = first; i < rest.size(); ++i) {
        const QString file = roundOf(rest.at(i));
        if (!file.isEmpty())
            found.insert(rest.at(i), file);
    }
    if (!found.isEmpty())
        emit rounds(found, generation);
}

// UI thread: the reader's later finds. No redraw: a visible row without its picture has asked PreviewMaker.
void ChatListModel::onRounds(const QHash<QString, QString> &found, int generation)
{
    if (generation != roundGeneration())
        return; // found before a cache clear: the files are gone
    for (QHash<QString, QString>::const_iterator it = found.constBegin(); it != found.constEnd(); ++it)
        roundKnown(it.key(), it.value());
}

// UI thread.
void ChatListModel::onRead(const ChatListRead &read)
{
    QElapsedTimer timer;
    timer.start();
    m_reading = false;
    const bool shownEmpty = empty();
    m_loaded = true;
    if (read.ok) {
        // The reader's finds first, so the rows drawn show their pictures with no file access here; none from before a cache clear.
        for (QHash<QString, QString>::const_iterator it = read.rounds.constBegin();
             read.roundGen == roundGeneration() && it != read.rounds.constEnd(); ++it)
            roundKnown(it.key(), it.value());
        const bool wasEmpty = m_groups.isEmpty();
        Moves *moves = 0;
        if (!wasEmpty) {
            moves = new Moves;
            moves->groups = read.groupAt;
            moves->items = read.itemAt;
            foreach (const Group &g, m_groups) {
                moves->oldGroups.append(g.title);
                QStringList jids;
                foreach (const QVariantMap &row, g.rows)
                    jids.append(row["jid"].toString());
                moves->oldItems.append(jids);
            }
        }
        m_groups = read.groups;
        if (wasEmpty) {
            emit itemsChanged(DataModelChangeType::Init);
        } else {
            emit itemsChanged(DataModelChangeType::AddRemove, QSharedPointer<IndexMapper>(moves));
            emit itemsChanged(DataModelChangeType::Update);
        }
        ++m_revision;
        emit revisionChanged();
        if (m_mode == Chats) {
            static bool first = true;
            if (first) {
                first = false;
                qDebug() << "chat list: first draw," << read.chats << "chats";
            }
            updateFrame();
        }
        const int total = int(m_readTimer.elapsed());
        if (total > 50)
            qDebug("chat list: reload, %d chats in %d ms (off the UI thread: query %d, fetch %d, rows %d; on it: list %d)",
                   read.chats, total, read.queryMs, read.fetchMs, read.rowsMs, int(timer.elapsed()));
    } else {
        // chats.db unreadable: the next event reads everything again instead of patching.
        m_full = true;
    }
    if (shownEmpty != empty())
        emit emptyChanged();
    if (m_again)
        reload();
}

// Unread counts and names per frame row. unread < 0 (marked unread) counts as 1; a muted chat counts only its unread mentions and
// replies to us (none when mentions_off), as the Hub does. Names are newest first, never message text.
void ChatListModel::updateFrame()
{
    if (m_engine->fullscreen())
        return;
    QSqlDatabase db = ChatsDb::open(m_dbName);
    if (!db.isOpen())
        return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch() / 1000;
    int counts[4] = {0, 0, 0, 0};
    QStringList names[4];
    QSqlQuery q(db);
    // ponytail: the first 10 names a row are more than its one line holds.
    q.prepare("SELECT name, jid, kind, CASE WHEN muted_until > ? THEN (CASE WHEN mentions_off THEN 0 ELSE mentions END) "
              "ELSE unread END AS n FROM chats "
              "WHERE n != 0 AND archived = 0 ORDER BY last_ts DESC");
    q.addBindValue(now);
    if (q.exec()) {
        while (q.next()) {
            const int kind = q.value(2).toInt();
            const int row = kind == 3 ? 2 : kind == 1 ? 1 : 0;
            const int n = q.value(3).toInt();
            counts[row] += n < 0 ? 1 : n;
            if (names[row].size() < 10) {
                const QString name = q.value(0).toString();
                names[row] << (name.isEmpty() ? q.value(1).toString().section('@', 0, 0) : name);
            }
        }
    }
    QSqlQuery calls(db);
    if (calls.exec("SELECT c.name, c.jid, COUNT(*) FROM messages m JOIN chats c ON c.jid = m.chat "
                   "WHERE m.kind = 13 AND m.out = 0 AND m.deleted = 0 AND m.text IN ('missed_call', 'missed_video_call') "
                   "AND CAST(m.id AS INTEGER) > c.read_inbox GROUP BY m.chat ORDER BY MAX(m.ts) DESC")) {
        while (calls.next()) {
            counts[3] += calls.value(2).toInt();
            if (names[3].size() < 10) {
                const QString name = calls.value(0).toString();
                names[3] << (name.isEmpty() ? calls.value(1).toString().section('@', 0, 0) : name);
            }
        }
    }
    QVariantList frameCounts;
    QStringList frameNames;
    for (int i = 0; i < 4; ++i) {
        frameCounts << counts[i];
        frameNames << names[i].join(", ");
    }
    const int total = counts[0] + counts[1] + counts[2];
    if (total != m_unreadTotal || frameCounts != m_frameCounts || frameNames != m_frameNames) {
        m_unreadTotal = total;
        m_frameCounts = frameCounts;
        m_frameNames = frameNames;
        emit frameChanged();
    }
}
