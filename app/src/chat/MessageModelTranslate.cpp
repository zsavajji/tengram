#include "chat/MessageModel.h"

#include "core/ChatsDb.h"
#include "core/EngineLink.h"

#include <QSqlDatabase>
#include <QSqlQuery>

static const char *const kDb = "chats";

// The read-only connection, opened on first use: the engine hasn't made chats.db before the first link.
static QSqlDatabase database()
{
    return ChatsDb::open(kDb);
}

QString MessageModel::readTranslate() const
{
    QSqlDatabase db = database();
    if (!db.isOpen())
        return QString();
    QSqlQuery q(db);
    q.prepare("SELECT translate FROM chats WHERE jid = ?");
    q.addBindValue(m_chat);
    return q.exec() && q.next() ? q.value(0).toString() : QString();
}

// A row the list draws that wants its translation is queued once and the queue goes out 200 ms later: a screenful is one
// request. A whole page at once kept Telegram busy for tens of seconds.
void MessageModel::wantTranslation(const Msg &m)
{
    if (!m.data.value("wantTr").toBool() || m_askedTr.contains(m.id) || m_toTranslate.contains(m.id))
        return;
    m_toTranslate << m.id;
    if (!m_trSoon.isActive())
        m_trSoon.start(200);
}

// Goes out in requests of at most 200 ids. The engine's msgs event reads each row again with its tr_lang, so nothing is queued
// twice. A failure forgets the ids (onFailed); one timer retries.
void MessageModel::askTranslate()
{
    QStringList ids = m_toTranslate;
    m_toTranslate.clear();
    while (!ids.isEmpty() && m_engine) {
        const QStringList part = ids.mid(0, 200);
        ids = ids.mid(part.size());
        QVariantMap args;
        args["chat"] = m_chat;
        QVariantList list;
        foreach (const QString &id, part)
            list << id;
        args["ids"] = list;
        args["to"] = m_translate;
        const QString request = m_engine->requestQuiet("msg.translate", args);
        if (request.isEmpty())
            return;
        m_translating.insert(request, part);
        if (m_translating.size() == 1)
            emit translatingChanged();
        foreach (const QString &id, part)
            m_askedTr.insert(id);
    }
}
