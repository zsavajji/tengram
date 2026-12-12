#include "chatlist/Folders.h"

#include "chatlist/FolderTabs.h"
#include "core/ChatsDb.h"
#include "core/EngineLink.h"

#include <QDateTime>
#include <QDebug>
#include <QHash>
#include <QPair>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QtConcurrentRun>

// The worker's own connection: made and dropped inside one run, so no thread pool thread ever meets another's.
static const char *const kReaderDb = "folders-reader";

static QVariantMap tab(int id, const QString &name, bool shareable)
{
    QVariantMap t;
    t["id"] = id;
    t["name"] = name;
    t["unread"] = 0;
    t["loud"] = false;
    t["shareable"] = shareable;
    return t;
}

// A worker runs this.
static FolderRead readFolders(qint64 now)
{
    FolderRead out;
    {
        QSqlDatabase db = ChatsDb::open(kReaderDb);
        if (!db.isOpen())
            return out;
        QSqlQuery q(db);
        QVariantList folders;
        if (!q.exec("SELECT id, name, shareable FROM folders ORDER BY pos")) {
            qWarning() << "folders:" << q.lastError().text();
            return out;
        }
        while (q.next())
            folders << tab(q.value(0).toInt(), q.value(1).toString(), q.value(2).toInt() != 0);
        int main = 0;
        if (q.exec("SELECT key, value FROM engine_state WHERE key IN ('folders_main', 'folders_tags')")) {
            while (q.next()) {
                if (q.value(0).toString() == "folders_main")
                    main = q.value(1).toInt();
                else
                    out.tags = q.value(1).toInt() != 0;
            }
        }
        // A chat counts when something is unread; it is loud unless muted with no mention.
        const QString quiet = "SUM(CASE WHEN c.muted_until > :now AND c.mentions = 0 THEN 0 ELSE 1 END)";
        QHash<int, QPair<int, int> > counts;
        q.prepare("SELECT m.folder, COUNT(*), " + quiet + " FROM folder_members m JOIN chats c ON c.jid = m.chat "
                  "WHERE c.unread != 0 OR c.mentions > 0 GROUP BY m.folder");
        q.bindValue(":now", now);
        if (q.exec()) {
            while (q.next())
                counts.insert(q.value(0).toInt(), qMakePair(q.value(1).toInt(), q.value(2).toInt()));
        }
        QVariantMap all = tab(0, QString(), false);
        q.prepare("SELECT COUNT(*), " + quiet + " FROM chats c WHERE c.archived = 0 AND (c.unread != 0 OR c.mentions > 0)");
        q.bindValue(":now", now);
        if (q.exec() && q.next()) {
            all["unread"] = q.value(0).toInt();
            all["loud"] = q.value(1).toInt() > 0;
        }
        for (int i = 0; i < folders.size(); ++i) {
            QVariantMap t = folders.at(i).toMap();
            const QPair<int, int> n = counts.value(t["id"].toInt());
            t["unread"] = n.first;
            t["loud"] = n.second > 0;
            folders[i] = t;
        }
        out.tabs = FolderTabs::order(folders, all, main);
        out.ok = true;
    }
    QSqlDatabase::removeDatabase(kReaderDb);
    return out;
}

Folders::Folders(EngineLink *engine, QObject *parent)
    : QObject(parent)
    , m_engine(engine)
    , m_reading(false)
    , m_again(false)
    , m_stale(false)
{
    m_read.tabs << tab(0, QString(), false);
    m_soon.setSingleShot(true);
    m_soon.setInterval(500);
    connect(&m_soon, SIGNAL(timeout()), this, SLOT(refresh()));
    connect(&m_watcher, SIGNAL(finished()), this, SLOT(onDone()));
    connect(engine, SIGNAL(foldersChanged()), this, SLOT(refresh()));
    connect(engine, SIGNAL(chatsChanged(QStringList)), this, SLOT(onChats()));
    connect(engine, SIGNAL(connectedChanged()), this, SLOT(refresh()));
    connect(engine, SIGNAL(fullscreenChanged()), this, SLOT(onFullscreenChanged()));
    connect(engine, SIGNAL(replied(QString, QString, QVariant)), this, SLOT(onReplied(QString, QString, QVariant)));
    refresh();
}

void Folders::onChats()
{
    if (!m_soon.isActive())
        m_soon.start();
}

void Folders::onFullscreenChanged()
{
    if (m_engine->fullscreen() && m_stale)
        refresh();
}

void Folders::refresh()
{
    if (!m_engine->fullscreen()) {
        m_stale = true;
        return;
    }
    if (m_reading) {
        m_again = true;
        return;
    }
    m_reading = true;
    m_again = false;
    m_stale = false;
    m_watcher.setFuture(QtConcurrent::run(readFolders, qint64(QDateTime::currentMSecsSinceEpoch() / 1000)));
}

void Folders::onDone()
{
    m_reading = false;
    const FolderRead read = m_watcher.result();
    if (read.ok && (read.tabs != m_read.tabs || read.tags != m_read.tags)) {
        m_read = read;
        emit tabsChanged();
    }
    if (m_again)
        refresh();
}

QVariantList Folders::memberOf(const QString &jid)
{
    QVariantList ids;
    QSqlDatabase db = ChatsDb::open("chats");
    if (!db.isOpen())
        return ids;
    QSqlQuery q(db);
    q.prepare("SELECT folder FROM folder_members WHERE chat = ?");
    q.addBindValue(jid);
    if (q.exec()) {
        while (q.next())
            ids << q.value(0).toInt();
    }
    return ids;
}

void Folders::setChat(int folder, const QString &jid, bool in)
{
    QVariantMap args;
    args["folder"] = folder;
    args["chat"] = jid;
    args["in"] = in;
    m_engine->request("folder.chat", args);
}

void Folders::askOptions(const QString &jid)
{
    QVariantMap args;
    args["chat"] = jid;
    const QString id = m_engine->request("folder.chat.options", args);
    if (!id.isEmpty())
        m_asked.insert(id, jid);
}

void Folders::readAll(int folder)
{
    QVariantMap args;
    if (folder != 0)
        args["folder"] = folder;
    m_engine->request("chat.readAll", args);
}

void Folders::remove(int folder)
{
    QVariantMap args;
    args["folder"] = folder;
    m_engine->request("folder.delete", args);
}

QVariantMap Folders::moved(int index, int delta) const
{
    return FolderTabs::moved(m_read.tabs, index, delta);
}

void Folders::onReplied(const QString &id, const QString &cmd, const QVariant &result)
{
    if (cmd != "folder.chat.options" || !m_asked.contains(id))
        return;
    const int n = m_answer.value("n").toInt() + 1;
    m_answer.clear();
    m_answer["jid"] = m_asked.take(id);
    m_answer["add"] = result.toMap().value("add").toList();
    m_answer["n"] = n;
    emit answerChanged();
}
