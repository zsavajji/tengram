#ifndef MESSAGEREADER_H
#define MESSAGEREADER_H

#include "chat/MessageRead.h"

#include <QObject>
#include <QSqlDatabase>

// chats.db's reads for every MessageModel of the process, one at a time on a thread of its own, with a read-only connection of its
// own ("chats-messages", opened there and reopened after an engine reconnect: ChatsDb). Answers in the order asked. Each query is
// finished before the next; an error says ok false.
class MessageReader : public QObject
{
    Q_OBJECT
public:
    // Made on first use with its thread, which lives as long as the app (ChatListModel's reasoning).
    static MessageReader *instance();

    // The messages' columns a Rows read gives, in MessageModel::read's order.
    static const char *columns();

public slots:
    void read(const MessageRequest &request);

signals:
    void done(const MessageRead &result);

private:
    MessageReader() {}
    void rows(QSqlDatabase &db, MessageRead &r);
    void meta(QSqlDatabase &db, MessageRead &r);
};

#endif
