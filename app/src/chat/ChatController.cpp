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

// On while recording: the idle lock minimises the app, which drops the recording (Q10,
// 2026-11-01: a note was lost 34 s in). Checked, since the page may outlive the window at exit.
static void keepAwake(bool on)
{
    bb::cascades::Application *app = bb::cascades::Application::instance();
    if (app && app->mainWindow())
        app->mainWindow()->setScreenIdleMode(on ? bb::cascades::ScreenIdleMode::KeepAwake
                                                : bb::cascades::ScreenIdleMode::Normal);
}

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
    // WhatsApp's typing has no guaranteed end: clear it after 25 s without an update.
    m_idle.setSingleShot(true);
    m_idle.setInterval(25000);
    connect(&m_idle, SIGNAL(timeout()), this, SLOT(typingIdle()));
    // WhatsApp's typing state times out on the other side: re-send "on" at most every 5 s while
    // typing continues (step 3.2).
    m_composeRepeat.setSingleShot(true);
    m_composeRepeat.setInterval(5000);
    // After 5 s without a key, send "off" so the other side never shows a stale "typing…".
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

// The search bar's search runs on Telegram's server (chat.find), not over the cache: the whole history, fuzzy as Telegram's
// app. The connections are made at the first search, so a chat that is never searched carries none.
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
    // Not connected, request() fails at once, inside the call: the "-" is there for onFindFailure.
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
    // A comment thread has no counts of its own: the group's are for the group's chat, not for one post's comments.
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

// The topic's own requests carry it (docs/protocol.md, Forum topics), and a comment thread's its thread (Comments).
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
    // From chats.db, not the row we were given: a contact from the picker has no unread, and
    // a notification tap (step 5.1) won't either. Marked unread is -1 (step 5.3).
    m_unseen = m_messages->unread() != 0;
    m_engine->setOpenChat(m_jid);
    readMentions();
    sendOpen();
    QVariantMap draft;
    draft["chat"] = m_jid;
    addTopic(draft);
    m_draftId = m_engine->requestQuiet("draft.get", draft);
    askGroupInfo();
    // A chat with unread messages opens at the first one, not at the newest, and is read once the list's
    // bottom is on screen: the page says so (setAtBottom) when it has positioned the list. Not before.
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
// This is what keeps a badge from showing for a chat that's open.
void ChatController::markRead()
{
    if (!m_atBottom || !m_engine || !m_engine->connected() || !m_engine->fullscreen())
        return;
    QVariantMap args;
    args["chat"] = m_jid;
    addTopic(args);
    // In window mode the list's bottom is the newest loaded message, not the chat's: reading it reads up to it
    // and no further (the messages below haven't been shown), and m_unseen is left for the live end.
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

// Minimised: stop our typing and unsubscribe; back: subscribe again, and read what came meanwhile.
void ChatController::onFullscreenChanged()
{
    // A recording doesn't survive minimising (step 4.4b); the page resets its recorder.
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
    // Telegram reads what was shown: reading down a chat that opened at its first unread message (or a window
    // far back) marks read up to the bottom-most message on screen, not only once the newest is reached.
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
    args["upto"] = m_pendingUpto; // a string: ids exceed 2^53
    m_pendingUpto.clear();
    m_engine->request("chat.read", args);
}

// A msg.send that failed (the engine's error, or the engine going down before it answered): the local rows its text put in the
// list never get a row, so they go now rather than at their 15 s. The failure doesn't say which chat or which of several sends,
// so they all go; the engine's rows for the sends that did go in come as new rows (slid in, as without a local row).
void ChatController::onFailure()
{
    const QString cmd = m_engine ? m_engine->failure().value("cmd").toString() : QString();
    if (m_messages && cmd == "msg.send")
        m_messages->dropLocals();
    if (cmd == "chat.mention" || cmd == "chat.reaction")
        m_mentionId.clear(); // the next tap asks again
}

bool ChatController::send(const QString &text, const QVariantList &mentions, bool instant)
{
    if (!m_engine || !m_engine->connected())
        return false;
    // From a window far back our own message would be dropped (it is beyond the loaded rows): go to the newest
    // first, as Telegram does. An edit adds no row.
    if (m_messages && m_editId.isEmpty())
        m_messages->toLiveEnd();
    setComposing(false);
    QVariantMap args;
    args["chat"] = m_jid;
    args["text"] = text;
    if (!m_quoteId.isEmpty())
        args["quote"] = m_quoteId;
    if (m_editId.isEmpty())
        addTopic(args); // an edit names its message
    else
        args["id"] = m_editId;
    if (!mentions.isEmpty())
        args["mentions"] = mentions;
    // The row is in the list before the request goes, so it shows at once and the page slides it in; the engine's row takes
    // its place when it comes. After toLiveEnd: the window is gone, which addLocal won't add into. m_quoteId is read before
    // cancelReply clears it. A text of one emoji goes in as the sticker TDLib makes of it, still on its way: never the emoji's
    // text, which showed before the sticker took its place (the user, 2026-11-26: never the text heart).
    QString local;
    if (instant && m_messages && m_editId.isEmpty())
        local = m_messages->addLocal(text, m_quoteId, bigEmoji(text) == 1);
    if (!local.isEmpty())
        args["local"] = local; // the engine writes it on our row: the local row is renamed to it exactly (MessageModel::takeLocal)
    const QString request = m_engine->request(m_editId.isEmpty() ? "msg.send" : "msg.edit", args);
    if (request.isEmpty() && !local.isEmpty())
        m_messages->dropLocal(local); // nothing was sent: no row will come for it
    cancelReply();
    return true;
}

QString ChatController::startVoice()
{
    if (!m_engine || !m_engine->connected())
        return QString();
    QDir home(QDir::homePath());
    home.mkpath("voice");
    cancelVoice();
    m_voicePath = home.absoluteFilePath(
        QString("voice/rec-%1.wav").arg(QDateTime::currentMSecsSinceEpoch()));
    QVariantMap args;
    args["chat"] = m_jid;
    args["path"] = m_voicePath;
    addTopic(args);
    m_engine->request("voice.start", args);
    keepAwake(true);
    return m_voicePath;
}

void ChatController::sendVoice()
{
    if (m_voicePath.isEmpty() || !m_engine)
        return;
    if (m_messages)
        m_messages->toLiveEnd(); // as send()
    QVariantMap args;
    args["chat"] = m_jid;
    args["path"] = m_voicePath;
    if (!m_quoteId.isEmpty())
        args["quote"] = m_quoteId;
    addTopic(args);
    m_engine->request("voice.send", args);
    m_voicePath.clear();
    keepAwake(false);
    cancelReply();
}

void ChatController::cancelVoice()
{
    if (m_voicePath.isEmpty())
        return;
    if (m_engine) {
        QVariantMap args;
        args["path"] = m_voicePath;
        m_engine->request("voice.cancel", args);
    }
    m_voicePath.clear();
    keepAwake(false);
}

QString ChatController::replyName() const
{
    return m_replyName;
}

QString ChatController::replyText() const
{
    return m_replyText;
}

void ChatController::reply(const QVariantMap &msg)
{
    m_quoteId = msg["id"].toString();
    if (msg["out"].toBool())
        m_replyName = tr("You");
    else if (!msg["sender"].toString().isEmpty())
        m_replyName = msg["sender"].toString();
    else
        m_replyName = m_name;
    m_replyText = msg["text"].toString();
    if (m_replyText.isEmpty()) // a photo or file with no caption has its summary (MediaData)
        m_replyText = msg.value("summary", msg["label"]).toString();
    // A voice note has neither (it is no MediaData media): the words a card's quote of one has (Pins::summary), so the bar
    // is not a name over an empty line (the user's screenshot, 2026-11-27).
    if (m_replyText.isEmpty() && msg["voice"].toBool())
        m_replyText = QCoreApplication::translate("Pins", "Voice message");
    emit replyChanged();
}

QString ChatController::edit(const QVariantMap &msg)
{
    m_quoteId.clear();
    m_editId = msg["id"].toString();
    m_replyName = tr("You");
    m_replyText = msg["text"].toString();
    emit replyChanged();
    return Markup::source(msg["text"].toString(), msg["ent"].toList());
}

void ChatController::cancelReply()
{
    if (m_quoteId.isEmpty() && m_editId.isEmpty())
        return;
    m_quoteId.clear();
    m_editId.clear();
    m_replyName.clear();
    m_replyText.clear();
    emit replyChanged();
}

void ChatController::saveDraft(const QString &text)
{
    if (!m_engine || !m_messages || editing())
        return;
    const QString t = text.trimmed().isEmpty() ? QString() : text;
    const QString quote = t.isEmpty() ? QString() : m_quoteId;
    if (t == m_draftText && quote == m_draftQuote)
        return;
    QVariantMap args;
    args["chat"] = m_jid;
    addTopic(args);
    args["text"] = t;
    if (!quote.isEmpty())
        args["quote"] = quote;
    if (m_engine->requestQuiet("draft.set", args).isEmpty())
        return;
    m_draftText = t;
    m_draftQuote = quote;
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

// A committed id stays hidden for the page's life, so the card doesn't flash back before the
// engine's msgs event removes it.
// ponytail: with the engine down the request fails and the card stays hidden until the page is
// reopened; the failure shows in engine.failure.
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

void ChatController::composing(const QString &text)
{
    if (text.isEmpty()) {
        setComposing(false);
        return;
    }
    if (!m_composing && text == m_draftText)
        return; // the draft put in the composer at the open: not typing
    if (!m_composing || !m_composeRepeat.isActive())
        setComposing(true);
    m_composePause.start();
}

void ChatController::composePaused()
{
    setComposing(false);
}

void ChatController::setComposing(bool on)
{
    QVariantMap args;
    args["chat"] = m_jid;
    addTopic(args);
    args["on"] = on;
    if (on) {
        if (m_engine && m_engine->connected())
            m_engine->request("chat.typing", args);
        m_composing = true;
        m_composeRepeat.start();
        return;
    }
    if (!m_composing)
        return;
    m_composing = false;
    m_composeRepeat.stop();
    m_composePause.stop();
    if (m_engine && m_engine->connected())
        m_engine->request("chat.typing", args);
}

void ChatController::sendOpen()
{
    QVariantMap args;
    args["chat"] = m_jid;
    addTopic(args);
    args["limit"] = m_messages ? m_messages->openLimit() : 50; // the unread ones are verified too
    const QString id = m_engine->request("chat.open", args);
    if (m_messages)
        m_messages->expectOpen(id);
}

// The model left window mode and has no floor: chat.open sets it, as at a first open. Not connected: the
// onConnected below sends it.
void ChatController::onWantOpen()
{
    if (m_engine && m_engine->connected())
        sendOpen();
}

// An engine restart loses the presence subscription, and at a cold start the first chat.open
// failed with no_engine.
void ChatController::onConnected()
{
    if (m_engine && m_engine->connected()) {
        sendOpen();
        askGroupInfo();
        markRead();
    }
}

void ChatController::setTyping(const QString &text)
{
    if (text == m_typing)
        return;
    m_typing = text;
    emit statusChanged();
}

// ponytail: in a group only the last one typing shows; keep a set of names if it matters.
void ChatController::onTyping(const QString &chat, const QString &who, bool on, bool voice, int topic)
{
    // A topic's page shows only its own; a comment thread's none (the engine's typing event names forum topics only).
    if (chat != m_jid || topic != m_topic || !m_thread.isEmpty())
        return;
    if (!on) {
        m_idle.stop();
        setTyping(QString());
        return;
    }
    m_idle.start();
    if (m_group)
        setTyping(voice ? tr("%1 is recording audio…").arg(who) : tr("%1 is typing…").arg(who));
    else
        setTyping(voice ? tr("recording audio…") : tr("typing…"));
}

void ChatController::typingIdle()
{
    setTyping(QString());
}

// A group's status line is "N participants", set when group.info arrives.
void ChatController::onPresence(const QString &chat, bool online, qint64 lastSeen)
{
    if (chat != m_jid || m_group)
        return;
    QString text;
    if (online) {
        text = tr("online");
    } else if (lastSeen > 0) {
        const QLocale locale = m_region.locale();
        const QDateTime when = QDateTime::fromTime_t(lastSeen);
        const QString time = locale.toString(when.time(), timeFormat(locale, DateFormat::Short));
        const int age = when.date().daysTo(QDate::currentDate());
        if (age == 0)
            text = tr("last seen today at %1").arg(time);
        else if (age == 1)
            text = tr("last seen yesterday at %1").arg(time);
        else
            text = tr("last seen %1 at %2").arg(locale.toString(when.date(), QLocale::ShortFormat), time);
    }
    if (text != m_presence) {
        m_presence = text;
        emit statusChanged();
    }
}
