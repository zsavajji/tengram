#include "core/ChatsDb.h"

#include "core/EngineLink.h"
#include "qsql_sqlcipher.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QSqlError>
#include <QSqlQuery>

namespace {

// Raised by engineReconnected(); a connection opened under an older number is stale.
int generation = 0;
QHash<QString, int> openedIn;
// Guards the two above across the UI thread and the chat list's reader; not held while opening.
QMutex mutex;

QString readKey()
{
    QFile file(QDir::homePath() + "/db.key");
    if (!file.open(QIODevice::ReadOnly))
        return QString();
    const QString key = QString::fromLatin1(file.readAll().trimmed());
    if (key.size() != 64)
        return QString();
    for (int i = 0; i < key.size(); ++i) {
        const ushort c = key.at(i).unicode();
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')))
            return QString();
    }
    return key;
}

// A wrong key raises no error at keying: the first statement fails with "file is not a database", so one SELECT proves it.
bool keyed(QSqlDatabase &db, const QString &key)
{
    QSqlQuery q(db);
    if (!q.exec("PRAGMA key = \"x'" + key + "'\"")) {
        qWarning() << "chats.db: key:" << q.lastError().text();
        return false;
    }
    if (!q.exec("SELECT count(*) FROM sqlite_master") || !q.next()) {
        qWarning() << "chats.db: the key does not open it:" << q.lastError().text();
        return false;
    }
    return true;
}

}

QSqlDatabase ChatsDb::open(const QString &connectionName)
{
    if (!QSqlDatabase::contains(connectionName)) {
        // Qt 4.8's SQLite driver on SQLCipher; the phone's QtSql already has a QSQLiteDriver.
        QSqlDatabase added = QSqlDatabase::addDatabase(new QSQLCipherDriver, connectionName);
        added.setDatabaseName(QDir::homePath() + "/chats.db");
        added.setConnectOptions("QSQLITE_OPEN_READONLY");
    }
    QSqlDatabase db = QSqlDatabase::database(connectionName, false);
    int now;
    bool stale;
    {
        QMutexLocker lock(&mutex);
        now = generation;
        stale = openedIn.value(connectionName, -1) != now;
    }
    if (db.isOpen() && stale)
        db.close();
    if (db.isOpen())
        return db;
    const QString key = readKey();
    if (key.isEmpty() || !db.open())
        return db;
    if (!keyed(db, key)) {
        db.close();
        return db;
    }
    {
        QMutexLocker lock(&mutex);
        openedIn.insert(connectionName, now);
    }
    return db;
}

void ChatsDb::engineReconnected()
{
    QMutexLocker lock(&mutex);
    ++generation;
}

ChatsDbReconnect::ChatsDbReconnect(EngineLink *engine, QObject *parent)
    : QObject(parent)
    , m_engine(engine)
{
    connect(engine, SIGNAL(connectedChanged()), this, SLOT(onConnectedChanged()));
}

void ChatsDbReconnect::onConnectedChanged()
{
    if (m_engine->connected())
        ChatsDb::engineReconnected();
}
