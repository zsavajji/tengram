#ifndef CHATSDB_H
#define CHATSDB_H

#include <QObject>
#include <QSqlDatabase>
#include <QString>

class EngineLink;

// The UI's one way into chats.db (SQLCipher), read-only.
namespace ChatsDb {

// Open and keyed, or closed when db.key or chats.db isn't there yet or the key fails (callers retry at the next event). Any
// thread; each thread needs its own name.
QSqlDatabase open(const QString &connectionName);

// The engine may have rebuilt chats.db (schema, key): closes every connection; the next open() reopens.
void engineReconnected();

}

// main.cpp makes it before the models so it runs before their connectedChanged slots.
class ChatsDbReconnect : public QObject
{
    Q_OBJECT
public:
    ChatsDbReconnect(EngineLink *engine, QObject *parent = 0);

private slots:
    void onConnectedChanged();

private:
    EngineLink *m_engine;
};

#endif
