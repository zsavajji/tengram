#include "chatlist/ChatListModel.h"

#include "core/ChatsDb.h"
#include "core/EngineLink.h"
#include "core/Moves.h"
#include "core/colors.h"
#include "chat/Pins.h"
#include "chatlist/ChatListFolders.h"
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
    "jid, kind, name, last_ts, last_preview, last_out, last_state, unread, muted_until, pinned, photo, forum, secret, mentions, translate, draft, bot";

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
    row["bot"] = q.value(16).toInt() != 0; // a bot's private chat (kind 0 holds people and bots)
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

// The bot pickers' kinds, comma-separated ("" all): user, bot (kind 0 by chats.bot), group (1), channel (3).
// only: the jids allowed, [] all.
static bool kindMatches(const QString &kinds, const QStringList &only, const QVariantMap &row)
{
    if (!only.isEmpty() && !only.contains(row.value("jid").toString()))
        return false;
    if (kinds.isEmpty())
        return true;
    const int kind = row.value("kind").toInt();
    const char *k = kind == 0 ? (row.value("bot").toBool() ? "bot" : "user") : kind == 1 ? "group" : kind == 3 ? "channel" : "-";
    return kinds.split(',').contains(QString::fromLatin1(k));
}

ChatListModel::ChatListModel(EngineLink *engine, Mode mode, QObject *parent)
    : DataModel(parent)
    , m_engine(engine)
    , m_mode(mode)
    , m_dbName(mode == Archived ? "chats-archived" : kDb)
    , m_unreadTotal(0)
    , m_frameCounts(QVariantList() << 0 << 0 << 0 << 0)
    , m_frameNames(QStringList() << QString() << QString() << QString() << QString())
    , m_revision(0)
    , m_stale(false)
    , m_full(false)
    , m_folder(0)
    , m_tags(false)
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
    connect(engine, SIGNAL(foldersChanged()), this, SLOT(onFolders()));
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
    if (m_folder) {
        q.prepare("SELECT chat FROM folder_members WHERE folder = ? AND pin != 0 ORDER BY pin DESC");
        q.addBindValue(m_folder);
    } else {
        q.prepare("SELECT jid FROM chats WHERE pinned != 0 AND archived = 0 ORDER BY pinned DESC, last_ts DESC");
    }
    if (!q.exec()) {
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
    const int folder = m_folder;
    q.prepare(folder ? FolderRows::rowSql(kRowColumns) : QString("SELECT %1, archived FROM chats WHERE jid = ?").arg(kRowColumns));
    Patches patched;
    foreach (const QString &jid, m_changed) {
        if (folder)
            q.bindValue(0, folder);
        q.bindValue(folder ? 1 : 0, jid);
        if (!q.exec()) {
            qWarning() << "chat:" << q.lastError().text();
            return false;
        }
        QVariantMap row;
        bool here = false;
        if (q.next() && (folder || (q.value(17).toInt() != 0) == (m_mode == Archived))) {
            row = baseRow(q, clock.now);
            if (m_tags) {
                const QVariantList tags = FolderRows::tags(db, folder, jid).value(jid);
                if (!tags.isEmpty())
                    row["tags"] = tags;
            }
            here = matches(row);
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

bool ChatListModel::matches(const QVariantMap &row) const
{
    return nameMatches(m_filter, row.value("name").toString()) && kindMatches(m_kinds, m_only, row);
}

void ChatListModel::setKinds(const QString &kinds)
{
    if (kinds == m_kinds)
        return;
    m_kinds = kinds;
    reload();
}

// A QVariantList: what QML's array arrives as.
void ChatListModel::setOnly(const QVariantList &list)
{
    QStringList jids;
    foreach (const QVariant &v, list)
        jids << v.toString();
    if (jids == m_only)
        return;
    m_only = jids;
    reload();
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
    request.kinds = m_kinds;
    request.only = m_only;
    request.folder = m_folder;
    request.clock = RowClock(m_region.locale());
    emit readWanted(request);
}

ChatListReader::ChatListReader(const QString &connectionName)
    : m_dbName(connectionName)
    , m_roundGen(-1)
    , m_restQueued(false)
{
}

// Chats whose round picture the reader looks up before handing the rows over: more than a screen holds.
static const int kFirstRounds = 20;
// moreRounds() does the rest this many at a time: a lookup took 23 ms at start-up on the Classic, and a read waits for one batch.
static const int kRoundBatch = 5;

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
    out.folder = request.folder;
    QElapsedTimer timer;
    timer.start();
    QSqlDatabase db = ChatsDb::open(m_dbName);
    if (!db.isOpen()) {
        emit done(out);
        return;
    }
    out.tags = FolderRows::tagsOn(db);
    const QHash<QString, QVariantList> tags = out.tags ? FolderRows::tags(db, request.folder) : QHash<QString, QVariantList>();
    QSqlQuery q(db);
    bool queried;
    if (request.folder) {
        q.prepare(FolderRows::listSql(kRowColumns));
        q.addBindValue(request.folder);
        queried = q.exec();
    } else {
        const QString where = QString("archived = %1").arg(request.archived ? 1 : 0);
        queried = q.exec(QString("SELECT %1 FROM chats WHERE %2 ORDER BY pinned DESC, last_ts DESC").arg(kRowColumns).arg(where));
    }
    if (!queried) {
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
        if (tags.contains(jid))
            row["tags"] = tags.value(jid);
        if (!nameMatches(request.filter, row["name"].toString()) || !kindMatches(request.kinds, request.only, row))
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
    m_rest = rest.mid(first);
    if (!m_rest.isEmpty() && !m_restQueued) {
        m_restQueued = true;
        QMetaObject::invokeMethod(this, "moreRounds", Qt::QueuedConnection);
    }
}

void ChatListReader::moreRounds()
{
    m_restQueued = false;
    if (roundGeneration() != m_roundGen) {
        m_rest.clear(); // a cache clear: the next read starts over
        return;
    }
    QHash<QString, QString> found;
    const int n = qMin(kRoundBatch, m_rest.size());
    for (int i = 0; i < n; ++i) {
        const QString file = roundOf(m_rest.at(i));
        if (!file.isEmpty())
            found.insert(m_rest.at(i), file);
    }
    m_rest = m_rest.mid(n);
    if (!found.isEmpty())
        emit rounds(found, m_roundGen);
    if (!m_rest.isEmpty()) {
        m_restQueued = true;
        QMetaObject::invokeMethod(this, "moreRounds", Qt::QueuedConnection);
    }
}
