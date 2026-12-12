#include "chatlist/FolderCalls.h"

#include "core/EngineLink.h"

FolderCalls::FolderCalls(QObject *parent)
    : QObject(parent)
{
}

QObject *FolderCalls::link() const
{
    return m_engine;
}

void FolderCalls::setLink(QObject *link)
{
    m_engine = qobject_cast<EngineLink *>(link);
    if (m_engine) {
        connect(m_engine, SIGNAL(replied(QString, QString, QVariant)), this,
                SLOT(onReplied(QString, QString, QVariant)));
        connect(m_engine, SIGNAL(failureChanged()), this, SLOT(onFailure()));
    }
}

QString FolderCalls::send(const QString &cmd, const QVariantMap &args)
{
    if (!m_engine)
        return QString();
    const QString id = m_engine->request(cmd, args);
    if (id.isEmpty()) {
        emit failed(cmd);
    } else {
        Sent sent;
        sent.cmd = cmd;
        sent.args = args;
        m_sent.insert(id, sent);
    }
    return id;
}

void FolderCalls::onReplied(const QString &id, const QString &, const QVariant &result)
{
    if (!m_sent.contains(id))
        return;
    const Sent sent = m_sent.take(id);
    answered(sent.cmd, sent.args, result);
}

// The failure carries no id: the first request with its cmd is the one that failed.
void FolderCalls::onFailure()
{
    if (!m_engine)
        return;
    const QString cmd = m_engine->failure().value("cmd").toString();
    for (QHash<QString, Sent>::iterator it = m_sent.begin(); it != m_sent.end(); ++it) {
        if (it.value().cmd == cmd) {
            m_sent.erase(it);
            emit failed(cmd);
            return;
        }
    }
}
