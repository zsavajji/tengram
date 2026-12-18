#include "chat/MessageReader.h"

#include "chat/MessagePage.h"
#include "core/ChatsDb.h"

#include <QDebug>
#include <QSqlError>
#include <QSqlQuery>
#include <QThread>

static const char *const kDb = "chats-messages";

// QUOTED(col): the quoted message's column by primary key. The last columns: the sender's colour and picture, the quoted sender's
// colour, the translation and its language, the quoted message's kind.
#define QUOTED(col) "(SELECT " col " FROM messages q WHERE q.chat = messages.chat AND q.id = messages.quote_id)"
static const char *const kColumns = "CAST(id AS INTEGER), id, ts, out, state, sender, sender_name, kind, "
                                    "text, quote_preview, edited, deleted, "
                                    QUOTED("out") ", " QUOTED("sender") ", " QUOTED("sender_name") ", duration, waveform, media_state, played, "
                                    "thumb, width, height, size, path, extra, starred, quote_id, people.color, people.photo, "
                                    "(SELECT color FROM people WHERE people.user = " QUOTED("sender") "), "
                                    "messages.tr, messages.tr_lang, " QUOTED("kind");
#undef QUOTED
static const int kColumnCount = 33;

// More unread messages than this open in a window around the first unread (meta): loading back to them is too many pages.
static const int kUnreadMax = 150;

const char *MessageReader::columns()
{
    return kColumns;
}

MessageReader *MessageReader::instance()
{
    static MessageReader *reader = 0;
    if (!reader) {
        qRegisterMetaType<MessageRequest>("MessageRequest");
        qRegisterMetaType<MessageRead>("MessageRead");
        QThread *thread = new QThread; // never deleted: a QThread destroyed while running aborts the process
        reader = new MessageReader;
        reader->moveToThread(thread);
        thread->start();
    }
    return reader;
}

static QString topicSql(const MessageRequest &r)
{
    return r.topic || r.thread ? QString::fromLatin1(" AND topic = ?") : QString();
}

static void bindChat(QSqlQuery &q, const MessageRequest &r)
{
    q.addBindValue(r.chat);
    if (r.topic)
        q.addBindValue(r.topic);
    else if (r.thread)
        q.addBindValue(qlonglong(r.thread));
}

static bool failed(QSqlQuery &q)
{
    if (!q.lastError().isValid())
        return false;
    qWarning() << "messages:" << q.lastError().text();
    return true;
}

void MessageReader::read(const MessageRequest &request)
{
    MessageRead r;
    r.request = request;
    QSqlDatabase db = ChatsDb::open(kDb);
    if (db.isOpen()) {
        switch (request.kind) {
        case MessageRequest::Rows:
            rows(db, r);
            break;
        case MessageRequest::Meta:
            meta(db, r);
            break;
        case MessageRequest::Count: {
            QSqlQuery q(db);
            q.prepare(QString("SELECT count(*) FROM (SELECT 1 FROM messages WHERE chat = ?%1 %2 LIMIT %3)")
                          .arg(topicSql(request), request.where).arg(request.limit));
            bindChat(q, request);
            foreach (const QVariant &a, request.args)
                q.addBindValue(a);
            r.ok = q.exec() && q.next();
            r.count = r.ok ? q.value(0).toInt() : 0;
            failed(q);
            break;
        }
        case MessageRequest::Lookup: {
            QSqlQuery q(db);
            q.prepare(QString("SELECT ts, CAST(id AS INTEGER) FROM messages WHERE chat = ?%1 AND id = ?").arg(topicSql(request)));
            bindChat(q, request);
            q.addBindValue(request.ids.value(0));
            if (q.exec()) {
                r.found = q.next();
                r.ok = !failed(q);
                if (r.found) {
                    r.ts = q.value(0).toLongLong();
                    r.id = q.value(1).toLongLong();
                }
            } else {
                failed(q);
            }
            break;
        }
        case MessageRequest::Counts: {
            // A comment thread has no counts of its own: the group's are the group's chat's.
            QSqlQuery q(db);
            if (request.topic) {
                q.prepare("SELECT mentions, reactions FROM topics WHERE chat = ? AND topic = ?");
                q.addBindValue(request.chat);
                q.addBindValue(request.topic);
            } else {
                q.prepare("SELECT mentions, reactions FROM chats WHERE jid = ?");
                q.addBindValue(request.chat);
            }
            if (q.exec()) {
                const bool row = q.next();
                r.ok = !failed(q);
                r.meta["mentions"] = row ? q.value(0).toInt() : 0;
                r.meta["reactions"] = row ? q.value(1).toInt() : 0;
            } else {
                failed(q);
            }
            break;
        }
        case MessageRequest::Translate: {
            QSqlQuery q(db);
            q.prepare("SELECT translate FROM chats WHERE jid = ?");
            q.addBindValue(request.chat);
            if (q.exec()) {
                const bool row = q.next();
                r.ok = !failed(q);
                r.meta["translate"] = row ? q.value(0).toString() : QString();
            } else {
                failed(q);
            }
            break;
        }
        case MessageRequest::Pins: {
            r.ok = true;
            QSqlQuery q(db);
            q.prepare("SELECT kind, text, deleted FROM messages WHERE chat = ? AND id = ?");
            foreach (const QString &id, request.ids) {
                q.bindValue(0, request.chat);
                q.bindValue(1, id);
                QVariantMap pin;
                pin["id"] = id;
                if (!q.exec()) {
                    failed(q);
                    r.ok = false;
                    break;
                }
                pin["found"] = q.next();
                if (pin["found"].toBool()) {
                    pin["kind"] = q.value(0).toInt();
                    pin["text"] = q.value(1).toString();
                    pin["deleted"] = q.value(2).toInt() != 0;
                }
                q.finish();
                r.pins << pin;
            }
            break;
        }
        }
    }
    emit done(r);
}

// Rows come back in the list's order, oldest first, whichever way they were read.
// sqlite_autoindex_messages_1 is the PRIMARY KEY(chat, id)'s name: left alone SQLite walks the chat's time index for ids.
void MessageReader::rows(QSqlDatabase &db, MessageRead &r)
{
    const MessageRequest &request = r.request;
    QStringList wheres;
    QList<QVariantList> argLists;
    QList<int> limits;
    if (!request.ids.isEmpty()) {
        for (int from = 0; from < request.ids.size(); from += 500) {
            const QStringList part = request.ids.mid(from, 500);
            QStringList marks;
            QVariantList args;
            foreach (const QString &id, part) {
                marks << "?";
                args << id;
            }
            wheres << QString(" AND id IN (%1)").arg(marks.join(","));
            argLists << args;
            limits << part.size();
        }
    } else {
        wheres << request.where;
        argLists << request.args;
        limits << request.limit;
    }
    const bool byId = !request.ids.isEmpty();
    const bool oldestFirst = request.oldestFirst && !byId;
    for (int i = 0; i < wheres.size(); ++i) {
        QSqlQuery q(db);
        q.setForwardOnly(true);
        q.prepare(QString("SELECT %1 FROM messages%2 LEFT JOIN people ON people.user = messages.sender "
                          "WHERE chat = ?%3 %4 ORDER BY ts %5, CAST(id AS INTEGER) %5 LIMIT %6")
                      .arg(kColumns, byId ? " INDEXED BY sqlite_autoindex_messages_1" : "", topicSql(request), wheres[i],
                           oldestFirst ? "ASC" : "DESC")
                      .arg(MessagePage::sqlLimit(limits[i])));
        bindChat(q, request);
        foreach (const QVariant &a, argLists[i])
            q.addBindValue(a);
        if (!q.exec()) {
            failed(q);
            return;
        }
        MessagePage::Cut cut(limits[i], oldestFirst || byId ? 0 : request.dayCut, oldestFirst || byId ? 0 : request.budget);
        QList<QVariantList> part;
        const bool more = MessagePage::walk(q, cut, 2, 7, 24, [&](QSqlQuery &row) {
            QVariantList c;
            c.reserve(kColumnCount);
            for (int k = 0; k < kColumnCount; ++k)
                c << row.value(k);
            if (oldestFirst)
                part.append(c);
            else
                part.prepend(c);
        });
        if (failed(q))
            return;
        r.more = r.more || (more && !byId);
        r.rows += part;
    }
    if (request.newest) {
        QSqlQuery q(db);
        q.prepare(QString("SELECT CAST(id AS INTEGER) FROM messages WHERE chat = ?%1 ORDER BY ts DESC, CAST(id AS INTEGER) DESC "
                          "LIMIT 1").arg(topicSql(request)));
        bindChat(q, request);
        if (!q.exec()) {
            failed(q);
            return;
        }
        r.newestId = q.next() ? q.value(0).toLongLong() : 0;
    }
    r.ok = true;
}

// translate, unread (the chats or topics row's count: marked unread is -1; 0 for a thread) and, but for a thread, mentions and
// reactions. Where it opens: at the first unread message after read_inbox (unreadId) when chats.db holds every unread message and
// they are at most kUnreadMax rows, with openLimit for chat.open to verify that far; window (with readInbox) when they aren't
// there or are more; neither at the newest. A thread opens at its newest comment.
// ponytail: messageThreadInfo.unread_message_count would give a thread's first unread.
void MessageReader::meta(QSqlDatabase &db, MessageRead &r)
{
    const MessageRequest &request = r.request;
    QVariantMap &m = r.meta;
    QSqlQuery tr(db);
    tr.prepare("SELECT translate FROM chats WHERE jid = ?");
    tr.addBindValue(request.chat);
    if (!tr.exec())
        return (void)failed(tr);
    m["translate"] = tr.next() ? tr.value(0).toString() : QString();
    if (failed(tr))
        return;
    m["unread"] = 0;
    m["openLimit"] = 50;
    if (request.thread) {
        r.ok = true;
        return;
    }
    QSqlQuery q(db);
    q.prepare(request.topic ? "SELECT read_inbox, unread, mentions, reactions FROM topics WHERE chat = ? AND topic = ?"
                            : "SELECT read_inbox, unread, mentions, reactions FROM chats WHERE jid = ?");
    bindChat(q, request);
    if (!q.exec())
        return (void)failed(q);
    if (!q.next()) {
        r.ok = !failed(q);
        m["mentions"] = 0;
        m["reactions"] = 0;
        return;
    }
    const qint64 readInbox = q.value(0).toLongLong();
    const int unread = q.value(1).toInt();
    m["unread"] = unread;
    m["mentions"] = q.value(2).toInt();
    m["reactions"] = q.value(3).toInt();
    r.ok = true;
    if (unread <= 0 || readInbox <= 0)
        return;
    // The cache must hold every unread message: one TDLib announced only by its last message has the newest alone, and the divider
    // would sit above it. Counts walk the (chat, ts) index from the last read message's time when chats.db has it, else all rows.
    qint64 since = 0;
    QSqlQuery at(db);
    at.prepare("SELECT ts FROM messages WHERE chat = ? AND id = ?");
    at.addBindValue(request.chat);
    at.addBindValue(QString::number(readInbox));
    if (at.exec() && at.next())
        since = at.value(0).toLongLong();
    const QString bound = since > 0 ? " AND ts >= ?" : "";
    QSqlQuery have(db);
    have.prepare(QString("SELECT count(*), min(CAST(id AS INTEGER)) FROM messages WHERE chat = ?%1%2 AND out = 0 "
                         "AND CAST(id AS INTEGER) > ?").arg(topicSql(request), bound));
    bindChat(have, request);
    if (since > 0)
        have.addBindValue(since);
    have.addBindValue(readInbox);
    if (!have.exec() || !have.next())
        return;
    if (have.value(0).toInt() < unread) {
        m["window"] = true;
        m["readInbox"] = readInbox;
        return;
    }
    const qint64 first = have.value(1).toLongLong();
    QSqlQuery count(db);
    count.prepare(QString("SELECT count(*) FROM messages WHERE chat = ?%1%2 AND CAST(id AS INTEGER) >= ?")
                      .arg(topicSql(request), bound));
    bindChat(count, request);
    if (since > 0)
        count.addBindValue(since);
    count.addBindValue(first);
    if (!count.exec() || !count.next())
        return;
    if (count.value(0).toInt() > kUnreadMax) {
        m["window"] = true;
        m["readInbox"] = readInbox;
        return;
    }
    m["unreadId"] = QString::number(first);
    m["openLimit"] = qMax(50, count.value(0).toInt() + 10);
}
