#ifndef MESSAGEREAD_H
#define MESSAGEREAD_H

#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>

// A read of chats.db for a MessageModel, done by MessageReader on its thread. Plain values only: no Cascades, no QObject.
struct MessageRequest
{
    enum Kind {
        Rows,      // messages' columns (MessageReader's kColumns), cut by MessagePage; with ids: those rows, by primary key
        Meta,      // where the chat opens and what it shows: see MessageReader::meta
        Count,     // how many rows match, up to limit
        Lookup,    // ids.first()'s (ts, id), found or not
        Counts,    // the unread mentions and reactions
        Translate, // chats.translate
        Pins       // ids' kind, text and deleted
    };
    int kind;
    quintptr owner;   // the model that asked; with serial, its tag: an answer to anything else is dropped
    qint64 serial;
    QString chat;
    int topic;
    qint64 thread;
    QString where;    // " AND ..." after chat (and topic) = ?; args bound after them
    QVariantList args;
    int limit;
    bool oldestFirst;
    int budget;
    int dayCut;
    QStringList ids;
    bool newest;      // Rows: also chats.db's newest id of the chat (newestId)
    MessageRequest()
        : kind(Rows), owner(0), serial(0), topic(0), thread(0), limit(0), oldestFirst(false), budget(0), dayCut(0), newest(false) {}
};

struct MessageRead
{
    MessageRequest request;
    bool ok;                  // false: the query failed, nothing is known (never a deletion or the end of history)
    bool more;                // Rows: a further row matched
    QList<QVariantList> rows; // Rows: each row's columns as read
    QVariantMap meta;         // Meta, Counts, Translate
    QVariantList pins;        // Pins: {id, kind, text, deleted, found}
    int count;
    bool found;               // Lookup
    qint64 ts;
    qint64 id;
    qint64 newestId;
    MessageRead() : ok(false), more(false), count(0), found(false), ts(0), id(0), newestId(0) {}
};

Q_DECLARE_METATYPE(MessageRequest)
Q_DECLARE_METATYPE(MessageRead)

#endif
