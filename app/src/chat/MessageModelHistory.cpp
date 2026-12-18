#include "chat/MessageModel.h"

#include "chat/Albums.h"
#include "core/ChatsDb.h"
#include "core/EngineLink.h"
#include "core/Moves.h"
#include "media/PreviewMaker.h"
#include "settings/Settings.h"
#include "core/colors.h"
#include "core/dates.h"

#include <bb/utility/i18n/Formatting>
#include <QDateTime>
#include <QDebug>
#include <QElapsedTimer>
#include <QFile>
#include <QTimer>
#include <QtConcurrentRun>
#include <QHash>
#include <QLocale>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlQuery>

using namespace bb::cascades;
using namespace bb::utility::i18n;

// Pages of kBridgeLimit rows a gap is bridged with; past that old rows are dropped.
static const int kBridgePages = 3;
static const int kBridgeLimit = 100;

static const int kSenderBatch = 100;

const MessageModel::Msg *MessageModel::oldestRow() const
{
    for (int i = 0; i < m_all.size(); ++i) {
        if (!isLocal(m_all[i].id))
            return &m_all[i];
    }
    return 0;
}

const MessageModel::Msg *MessageModel::newestRow() const
{
    for (int i = m_all.size() - 1; i >= 0; --i) {
        if (!isLocal(m_all[i].id))
            return &m_all[i];
    }
    return 0;
}

void MessageModel::olderWhere(QString &where, QVariantList &args) const
{
    if (const Msg *o = oldestRow()) {
        where = MessagePage::where(MessagePage::Older);
        args << MessagePage::args(o->cursor());
    }
    if (m_floorKnown) {
        where += " AND CAST(id AS INTEGER) >= ?";
        args << m_floor;
    }
}

bool MessageModel::atStart() const
{
    return m_floorKnown && !m_more
           && (m_all.isEmpty() || m_all.first().rowid <= m_floor || m_starved);
}

void MessageModel::setAsked(QString &slot, const QString &id)
{
    const bool changed = slot.isEmpty() != id.isEmpty();
    slot = id;
    if (&slot == &m_historyId) {
        if (id.isEmpty())
            m_historyRetry.stop();
        else
            m_historyRetry.start();
    }
    if (changed)
        edgeChanged();
}

// Deferred (m_edgeSync): callers sit between a change of m_all and their own refresh(); refreshing here would report it twice.
void MessageModel::syncEdge()
{
    if (m_loading)
        return;
    const bool has = !m_entries.isEmpty() && m_entries.last().key == "loading";
    if (has == (!m_entries.isEmpty() && edgeWaiting()))
        return;
    refresh(keys(), QSet<QString>());
}

void MessageModel::expectOpen(const QString &requestId)
{
    m_openId = requestId;
}

void MessageModel::onReplied(const QString &id, const QString &cmd, const QVariant &result)
{
    m_stickerAsks.remove(id);
    if (cmd == "msg.translate") {
        if (m_translating.remove(id) > 0) {
            m_retries = 0;
            if (m_translating.isEmpty())
                emit translatingChanged();
        }
        return;
    }
    if (id == m_openId)
        takeOpen(result.toMap());
    else if (!m_newerId.isEmpty() && id == m_newerId)
        takeNewer(result.toMap());
    else if (id == m_historyId)
        takeHistory(result.toMap());
    else if (id == m_bridgeId)
        takeBridge(result.toMap());
    else if (m_senderAsks.contains(id))
        takeSenders(id, result.toMap());
    else if (m_refetch.contains(id))
        onMsgs(m_chat, QStringList(m_refetch.take(id)));
}

// Ids stay wanted while the engine is away; the rows read on connecting collect them again.
void MessageModel::askSenders()
{
    if (!m_group || m_sendersWanted.isEmpty() || !m_engine || !m_engine->connected())
        return;
    const QStringList wanted = m_sendersWanted.toList();
    for (int from = 0; from < wanted.size(); from += kSenderBatch) {
        const QStringList part = wanted.mid(from, kSenderBatch);
        QVariantList users;
        foreach (const QString &id, part)
            users << id; // strings: ids exceed 2^53
        QVariantMap ask;
        ask["chat"] = m_chat;
        ask["users"] = users;
        const QString request = m_engine->requestQuiet("senders.get", ask);
        if (request.isEmpty())
            return;
        m_senderAsks.insert(request, part);
        foreach (const QString &id, part) {
            m_sendersAsked.insert(id);
            m_sendersWanted.remove(id);
        }
    }
}

void MessageModel::takeSenders(const QString &id, const QVariantMap &r)
{
    const QStringList asked = m_senderAsks.take(id);
    QSet<QString> got;
    foreach (const QString &who, asked) {
        if (!r.contains(who)) {
            m_sendersAsked.remove(who);
            continue;
        }
        const QVariantMap one = r.value(who).toMap();
        Sender s;
        s.color = one.value("color").toInt();
        s.tag = one.value("tag").toString();
        s.photo = one.value("photo").toString();
        bool changed;
        const QHash<QString, Sender>::const_iterator old = m_senders.constFind(who);
        if (old != m_senders.constEnd()) {
            changed = old->color != s.color || old->tag != s.tag || old->photo != s.photo;
        } else {
            changed = false;
            for (int i = 0; i < m_all.size(); ++i) {
                const QVariantMap &d = m_all.at(i).data;
                if (d.value("senderId").toString() != who)
                    continue;
                changed = !s.tag.isEmpty()
                    || (s.color >= 0 && s.color < kSenderCount
                        && QString::fromLatin1(kSenders[s.color]) != d.value("senderColor").toString())
                    || (!s.photo.isEmpty() && s.photo != d.value("senderPhoto").toString());
                break;
            }
        }
        m_senders.insert(who, s);
        if (changed)
            got.insert(who);
    }
    updateSenders(got, false);
}

void MessageModel::onPhoto(const QString &jid, const QString &path)
{
    QHash<QString, Sender>::iterator it = m_senders.find(jid);
    if (it == m_senders.end() || it->photo == path)
        return;
    it->photo = path;
    updateSenders(QSet<QString>() << jid, true);
}

void MessageModel::updateSenders(const QSet<QString> &senders, bool tilesOnly)
{
    if (senders.isEmpty())
        return;
    for (int i = 0; i < m_entries.size(); ++i) {
        const Entry &e = m_entries[i];
        if (e.msg < 0 || !(e.showTile || e.showTail || (!tilesOnly && (e.showName || !e.joined))))
            continue;
        if (senders.contains(m_all[e.msg].data.value("senderId").toString())) {
            emit itemUpdated(QVariantList() << i);
        }
    }
}

void MessageModel::dropBelowFloor()
{
    const QStringList old = keys();
    QList<Msg> kept;
    foreach (const Msg &m, m_all) {
        if (m.rowid >= m_floor)
            kept.append(m);
    }
    m_all = kept;
    refresh(old, QSet<QString>());
}

void MessageModel::askBridge(const QString &before)
{
    if (!m_engine)
        return;
    QVariantMap ask;
    ask["chat"] = m_chat;
    if (m_topic)
        ask["topic"] = m_topic;
    if (m_thread)
        ask["thread"] = QString::number(m_thread);
    ask["before"] = before;
    ask["limit"] = kBridgeLimit;
    m_bridgeBefore = before.toLongLong();
    m_bridgeId = m_engine->requestQuiet("chat.history", ask);
    m_bridgeAt.start();
    ++m_bridgePages;
}

void MessageModel::takeBridge(const QVariantMap &r)
{
    m_bridgeId.clear();
    const QString oldest = r["oldest"].toString();
    if (!oldest.isEmpty() && oldest.toLongLong() <= m_top) {
        m_top = qMax(m_top, m_bridgeNewest);
        return;
    }
    if (!oldest.isEmpty() && m_bridgePages < kBridgePages) {
        askBridge(oldest);
        return;
    }
    // Cap reached or nothing older: the run restarts at what the bridge verified; replies asked from the old floor are ignored.
    m_floor = oldest.isEmpty() ? m_bridgeBefore : oldest.toLongLong();
    m_top = m_bridgeNewest;
    m_more = r["more"].toBool() && !oldest.isEmpty();
    setAsked(m_historyId, QString());
    if (m_loading)
        return;
    dropBelowFloor();
    askOlder();
}

void MessageModel::takeHistory(const QVariantMap &r)
{
    setAsked(m_historyId, QString());
    const QString oldest = r["oldest"].toString();
    if (!oldest.isEmpty())
        m_floor = qMin(m_floor, oldest.toLongLong());
    m_more = r["more"].toBool() && !oldest.isEmpty();
    if (m_starved)
        loadPage(PPlain, 0, true);
    else {
        refresh(keys(), QSet<QString>());
        pageIfNearTop();
    }
    fillShort();
}
