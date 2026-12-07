#include "chat/ChatController.h"
#include "stickers/BigEmoji.h"

#include "core/ChatsDb.h"
#include "core/EngineLink.h"
#include "chat/Markup.h"
#include "core/colors.h"
#include "chat/MessageModel.h"
#include "media/Waveform.h"

#include <bb/cascades/Application>
#include <bb/cascades/Window>
#include <bb/system/Clipboard>
#include <bb/utility/i18n/Formatting>
#include <QCoreApplication>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QLocale>
#include <QSqlQuery>

using namespace bb::utility::i18n;

ChatController::ChatController(QObject *parent)
    : QObject(parent)
    , m_messages(0)
    , m_topic(0)
    , m_group(false)
    , m_unseen(false)
    , m_atBottom(true)
    , m_placed(false)
    , m_mentions(0)
    , m_reactions(0)
    , m_readUpto(0)
    , m_composing(false)
    , m_region(bb::system::LocaleType::Region)
{
    // Typing has no guaranteed end: cleared after 25 s without an update.
    m_idle.setSingleShot(true);
    m_idle.setInterval(25000);
    connect(&m_idle, SIGNAL(timeout()), this, SLOT(typingIdle()));
    // Typing times out on the other side: "on" is re-sent at most every 5 s while it continues.
    m_composeRepeat.setSingleShot(true);
    m_composeRepeat.setInterval(5000);
    // After 5 s without a key "off" is sent, so the other side never shows a stale "typing...".
    // Reading down a chat reports at most once a second: a scroll changes the bottom row many times.
    m_readSoon.setSingleShot(true);
    m_readSoon.setInterval(1000);
    connect(&m_readSoon, SIGNAL(timeout()), this, SLOT(sendReadUpto()));
    m_composePause.setSingleShot(true);
    m_composePause.setInterval(5000);
    connect(&m_composePause, SIGNAL(timeout()), this, SLOT(composePaused()));
}

ChatController::~ChatController()
{
    commitDelete(); // popping the page while the Undo toast shows still deletes
    cancelVoice(); // a recording the page never ended: the engine drops it and the WAV
    if (m_engine && m_engine->connected() && m_messages) { // openInfo() alone opened nothing to close
        QVariantMap args;
        args["chat"] = m_jid;
        if (m_composing) {
            QVariantMap off = args;
            addTopic(off);
            off["on"] = false;
            m_engine->request("chat.typing", off);
        }
        m_engine->request("chat.close", args);
    }
    if (m_engine && m_messages && m_engine->openChat() == m_jid)
        m_engine->setOpenChat(QString());
}

QObject *ChatController::link() const
{
    return m_engine;
}

// At app exit the scene (and this) may outlive the EngineLink on main()'s stack: a QPointer.
void ChatController::setLink(QObject *link)
{
    m_engine = qobject_cast<EngineLink *>(link);
}

bb::cascades::DataModel *ChatController::messages() const
{
    return m_messages;
}

QString ChatController::status() const
{
    if (!m_typing.isEmpty())
        return m_typing;
    if (m_topic || !m_thread.isEmpty())
        return m_name;
    return m_group ? m_participants : m_presence;
}

QVariant ChatController::playedWave(const QVariant &values, int bars) const
{
    QByteArray bytes;
    foreach (const QVariant &v, values.toList())
        bytes.append(char(v.toInt()));
    return Waveform::image(bytes, bars);
}

QVariantMap ChatController::groupInfo() const
{
    return m_groupInfo;
}

void ChatController::askGroupInfo()
{
    if (!m_group)
        return;
    QVariantMap args;
    args["chat"] = m_jid;
    m_infoId = m_engine->request("group.info", args);
}

void ChatController::changeParticipant(const QString &jid, const QString &action)
{
    if (!m_group || !m_engine)
        return;
    QVariantMap args;
    args["chat"] = m_jid;
    args["jid"] = jid;
    args["action"] = action;
    m_changeId = m_engine->request("group.participants", args);
}

void ChatController::onReplied(const QString &id, const QString &cmd, const QVariant &result)
{
    if (cmd == "voice.play") {
        emit voiceReady(id, result.toMap()["path"].toString());
        return;
    }
    if (cmd == "group.participants" && id == m_changeId) {
        askGroupInfo();
        return;
    }
    if ((cmd == "chat.mention" || cmd == "chat.reaction") && id == m_mentionId) {
        m_mentionId.clear();
        const QString found = result.toMap()["id"].toString();
        if (!found.isEmpty())
            emit unreadFound(found);
        return;
    }
    if (cmd == "draft.get" && id == m_draftId) {
        m_draftId.clear();
        const QVariantMap r = result.toMap();
        const QVariantMap reply = r["reply"].toMap();
        m_draftText = r["text"].toString();
        m_draftQuote = reply["id"].toString();
        if (!m_draftText.isEmpty())
            emit draftFound(m_draftText, reply);
        return;
    }
    if (cmd == "chat.pins" && id == m_pinsId) {
        emit pinsReady(Pins::previews(m_jid, result.toMap()["ids"].toStringList()));
        return;
    }
    if (cmd != "group.info" || id != m_infoId)
        return;
    takeGroupInfo(result.toMap());
}

void ChatController::askPins()
{
    if (!m_engine)
        return;
    QVariantMap args;
    args["chat"] = m_jid;
    addTopic(args);
    m_pinsId = m_engine->request("chat.pins", args);
}

// Runs on Telegram's server (chat.find), over the whole history, not the cache.
bool ChatController::find(const QString &text)
{
    if (!m_engine) {
        emit found(QVariantList());
        return false;
    }
    connect(m_engine, SIGNAL(replied(QString, QString, QVariant)), this,
            SLOT(onFindReplied(QString, QString, QVariant)), Qt::UniqueConnection);
    connect(m_engine, SIGNAL(failureChanged()), this, SLOT(onFindFailure()), Qt::UniqueConnection);
    QVariantMap args;
    args["chat"] = m_jid;
    args["query"] = text;
    addTopic(args);
    // Not connected: request() fails at once, inside the call; "-" is there for onFindFailure.
    m_findId = "-";
    m_findId = m_engine->request("chat.find", args);
    if (m_findId.isEmpty()) {
        emit found(QVariantList());
        return false;
    }
    return true;
}

void ChatController::onFindReplied(const QString &id, const QString &cmd, const QVariant &result)
{
    if (cmd != "chat.find" || id != m_findId)
        return;
    m_findId.clear();
    emit found(result.toMap()["ids"]);
}

void ChatController::onFindFailure()
{
    const QVariantMap failure = m_engine ? m_engine->failure() : QVariantMap();
    if (m_findId.isEmpty() || m_findId == "-" || failure.value("cmd").toString() != "chat.find")
        return;
    m_findId.clear();
    emit found(QVariantList());
}

void ChatController::nextMention()
{
    askUnread("chat.mention");
}

void ChatController::nextReaction()
{
    askUnread("chat.reaction");
}

void ChatController::askUnread(const QString &cmd)
{
    if (!m_engine || !m_mentionId.isEmpty())
        return;
    QVariantMap args;
    args["chat"] = m_jid;
    addTopic(args);
    m_mentionId = m_engine->request(cmd, args);
}

void ChatController::onChats(const QStringList &jids)
{
    if (!m_topic && jids.contains(m_jid))
        readMentions();
}

void ChatController::onTopics(const QString &chat)
{
    if (m_topic && chat == m_jid)
        readMentions();
}

void ChatController::readMentions()
{
    // A comment thread has no counts of its own: the group's are the group's chat's.
    QSqlDatabase db = ChatsDb::open("chats");
    if (!db.isOpen() || !m_thread.isEmpty())
        return;
    QSqlQuery q(db);
    if (m_topic) {
        q.prepare("SELECT mentions, reactions FROM topics WHERE chat = ? AND topic = ?");
        q.addBindValue(m_jid);
        q.addBindValue(m_topic);
    } else {
        q.prepare("SELECT mentions, reactions FROM chats WHERE jid = ?");
        q.addBindValue(m_jid);
    }
    const bool row = q.exec() && q.next();
    const int mentions = row ? q.value(0).toInt() : 0;
    const int reactions = row ? q.value(1).toInt() : 0;
    if (mentions != m_mentions || reactions != m_reactions) {
        m_mentions = mentions;
        m_reactions = reactions;
        emit mentionsChanged();
    }
}

void ChatController::addTopic(QVariantMap &args) const
{
    if (m_topic)
        args["topic"] = m_topic;
    if (!m_thread.isEmpty())
        args["thread"] = m_thread;
}

void ChatController::open(const QVariantMap &chat, int topic, const QString &thread)
{
    if (m_messages || !m_engine)
        return;
    m_jid = chat["jid"].toString();
    m_topic = topic;
    m_thread = thread;
    m_name = chat["name"].toString();
    m_group = chat["kind"].toInt() == 1;
    m_messages = new MessageModel(m_engine, m_jid, m_group, chat["kind"].toInt() == 3, chat["secret"].toInt() > 0, m_topic, m_thread, this);
    emit messagesChanged();
    connect(m_engine, SIGNAL(typing(QString, QString, bool, bool, int)), this,
            SLOT(onTyping(QString, QString, bool, bool, int)));
    connect(m_engine, SIGNAL(presence(QString, bool, qint64)), this,
            SLOT(onPresence(QString, bool, qint64)));
    connect(m_engine, SIGNAL(photo(QString, QString)), this, SLOT(onPhoto(QString, QString)));
    connect(m_engine, SIGNAL(connectedChanged()), this, SLOT(onConnected()));
    connect(m_engine, SIGNAL(fullscreenChanged()), this, SLOT(onFullscreenChanged()));
    connect(m_engine, SIGNAL(failureChanged()), this, SLOT(onFailure()));
    connect(m_engine, SIGNAL(replied(QString, QString, QVariant)), this,
            SLOT(onReplied(QString, QString, QVariant)));
    connect(m_engine, SIGNAL(chatsChanged(QStringList)), this, SLOT(onChats(QStringList)));
    connect(m_engine, SIGNAL(topicsChanged(QString)), this, SLOT(onTopics(QString)));
    connect(m_messages, SIGNAL(incoming()), this, SLOT(onIncoming()));
    connect(m_messages, SIGNAL(wantOpen()), this, SLOT(onWantOpen()));
    // From chats.db, not the row given: a contact from the picker or a notification tap has no unread. Marked unread is -1.
    m_unseen = m_messages->unread() != 0;
    m_engine->setOpenChat(m_jid);
    readMentions();
    sendOpen();
    QVariantMap draft;
    draft["chat"] = m_jid;
    addTopic(draft);
    m_draftId = m_engine->requestQuiet("draft.get", draft);
    askGroupInfo();
    // A chat with unread messages opens at the first one and is read once the list's bottom is on screen (setAtBottom).
    m_atBottom = false;
    markRead();
}

void ChatController::openInfo(const QVariantMap &chat)
{
    if (m_messages || !m_engine)
        return;
    if (m_jid.isEmpty()) {
        m_jid = chat["jid"].toString();
        m_name = chat["name"].toString();
        m_group = chat["kind"].toInt() == 1;
        connect(m_engine, SIGNAL(replied(QString, QString, QVariant)), this,
                SLOT(onReplied(QString, QString, QVariant)));
    }
    askGroupInfo();
}

void ChatController::setAtBottom(bool atBottom)
{
    m_atBottom = atBottom;
    m_placed = true; // the page's first call comes after it positioned the list (ChatPage.qml, settle)
    if (atBottom)
        markRead();
}

void ChatController::onIncoming()
{
    m_unseen = true;
    markRead();
}

// A message is read only when its card can be seen: at the bottom of a chat that is on screen.
void ChatController::markRead()
{
    if (!m_atBottom || !m_engine || !m_engine->connected() || !m_engine->fullscreen())
        return;
    QVariantMap args;
    args["chat"] = m_jid;
    addTopic(args);
    // In window mode the list's bottom is the newest loaded message: read up to it only; m_unseen is left for the live end.
    if (m_messages && m_messages->window()) {
        const QString newest = m_messages->newestLoaded();
        if (newest.isEmpty() || newest.toLongLong() <= m_readUpto)
            return;
        m_readUpto = newest.toLongLong();
        args["upto"] = newest; // a string: ids exceed 2^53
        m_engine->request("chat.read", args);
        return;
    }
    if (!m_unseen)
        return;
    m_unseen = false;
    m_engine->request("chat.read", args);
}

void ChatController::onFullscreenChanged()
{
    if (m_engine && !m_engine->fullscreen() && !m_voicePath.isEmpty()) {
        cancelVoice();
        emit voiceCancelled();
    }
    if (m_engine && !m_engine->fullscreen())
        emit minimised();
    if (!m_engine || !m_engine->connected())
        return;
    if (m_engine->fullscreen()) {
        sendOpen();
        markRead();
        return;
    }
    setComposing(false);
    QVariantMap args;
    args["chat"] = m_jid;
    m_engine->request("chat.close", args);
}

void ChatController::nearTop(const QVariantList &firstVisible)
{
    if (!m_messages)
        return;
    m_messages->nearTop(firstVisible);
    // Scrolling down a chat that opened at its first unread message (or a far window) marks read up to the bottom-most message on screen.
    if (!m_placed || firstVisible.isEmpty())
        return;
    const QString shown = m_messages->shownUpTo(firstVisible.value(0).toInt());
    if (shown.isEmpty() || shown.toLongLong() <= m_readUpto)
        return;
    m_pendingUpto = shown;
    if (!m_readSoon.isActive())
        m_readSoon.start();
}

void ChatController::sendReadUpto()
{
    if (m_pendingUpto.isEmpty() || m_pendingUpto.toLongLong() <= m_readUpto || !m_engine || !m_engine->connected()
        || !m_engine->fullscreen())
        return;
    m_readUpto = m_pendingUpto.toLongLong();
    QVariantMap args;
    args["chat"] = m_jid;
    addTopic(args);
    args["upto"] = m_pendingUpto;
    m_pendingUpto.clear();
    m_engine->request("chat.read", args);
}

// A msg.send failed (or the engine went down): the local rows its text put in never get a row, so they go. The failure doesn't
// say which send, so all go; the engine's rows for sends that went in come as new rows.
void ChatController::onFailure()
{
    const QString cmd = m_engine ? m_engine->failure().value("cmd").toString() : QString();
    if (m_messages && cmd == "msg.send")
        m_messages->dropLocals();
    if (cmd == "chat.mention" || cmd == "chat.reaction")
        m_mentionId.clear();
}

void ChatController::copy(const QString &text)
{
    bb::system::Clipboard clipboard;
    clipboard.clear();
    clipboard.insert("text/plain", text.toUtf8());
}

void ChatController::deleteForMe(const QString &id)
{
    if (!m_messages)
        return;
    m_pending << id;
    m_messages->hide(QStringList(id));
    if (id == m_quoteId)
        cancelReply();
}

void ChatController::undoDelete()
{
    if (m_pending.isEmpty() || !m_messages)
        return;
    m_messages->unhide(m_pending);
    m_pending.clear();
}

// A committed id stays hidden for the page's life, so the card doesn't flash back before the engine's msgs event removes it.
// ponytail: with the engine down the request fails and the card stays hidden until the page is reopened (engine.failure shows it).
void ChatController::commitDelete()
{
    if (m_pending.isEmpty())
        return;
    if (m_engine) {
        QVariantList ids;
        foreach (const QString &id, m_pending)
            ids << id;
        QVariantMap args;
        args["chat"] = m_jid;
        args["ids"] = ids;
        args["everyone"] = false;
        m_engine->request("msg.delete", args);
    }
    m_pending.clear();
}

bool ChatController::deleteForEveryone(const QString &id)
{
    if (!m_engine || !m_engine->connected())
        return false;
    QVariantMap args;
    args["chat"] = m_jid;
    args["ids"] = QVariantList() << id;
    args["everyone"] = true;
    m_engine->request("msg.delete", args);
    return true;
}
