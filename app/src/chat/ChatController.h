#ifndef CHATCONTROLLER_H
#define CHATCONTROLLER_H

#include "chat/Pins.h"

#include <bb/cascades/DataModel>
#include <bb/system/LocaleHandler>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QHash>
#include <QSet>
#include <QVariantList>
#include <QVariantMap>

namespace bb {
namespace cascades {
class ArrayDataModel;
}
}

class EngineLink;
class MessageModel;

// One open chat page, made by QML in the page's attachedObjects so it dies with the page. It owns the page's MessageModel.
class ChatController : public QObject
{
    Q_OBJECT
    // Not named engine: in `engine: engine` QML would read the controller's own property, not the context's.
    Q_PROPERTY(QObject *link READ link WRITE setLink)
    Q_PROPERTY(bb::cascades::DataModel *messages READ messages NOTIFY messagesChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString replyName READ replyName NOTIFY replyChanged)
    Q_PROPERTY(QString replyText READ replyText NOTIFY replyChanged)
    Q_PROPERTY(bool editing READ editing NOTIFY replyChanged)
    // The last group.info result {subject, description, participants} with initials, color and photo added to each participant.
    Q_PROPERTY(QVariantMap groupInfo READ groupInfo NOTIFY groupInfoChanged)
    // Unread mentions and replies to us, and our messages with unread reactions (the chat's or topic's).
    Q_PROPERTY(int mentions READ mentions NOTIFY mentionsChanged)
    Q_PROPERTY(int reactions READ reactions NOTIFY mentionsChanged)
    // Bots (ChatControllerBots.cpp). The `bot` event: a bot's chat {bot: true, desc, commands: [{c, d}], empty, blocked}, a group
    // with bots {commands: [{c, d, bot}]}, {} for any other chat.
    Q_PROPERTY(QVariantMap bot READ bot NOTIFY botChanged)
    // Start (Restart when blocked) in place of the composer: a bot's chat with no message, a blocked bot, or a start link's parameter.
    Q_PROPERTY(bool startShown READ startShown NOTIFY botChanged)
    // The bot's reply keyboard as the `keyboard` event gave it ({id, rows, resize, once, placeholder}); {} for none. A force reply
    // is not one: it puts its message in the reply bar.
    Q_PROPERTY(QVariantMap keyboard READ keyboard NOTIFY keyboardChanged)
    // The composer's hint from the bot (the keyboard's or the force reply's placeholder), "" for the usual one.
    Q_PROPERTY(QString botHint READ botHint NOTIFY keyboardChanged)
    // "<message id>:<row>:<col>" of the inline button whose answer is awaited, "" for none (KeyboardBubble's spinner).
    Q_PROPERTY(QString pressing READ pressing NOTIFY pressingChanged)
    // Inline mode (ChatControllerInline.cpp): the results of `@bot query` in the composer, and {bot, placeholder, grid, button,
    // query} (bot "" when the composer holds no inline query).
    Q_PROPERTY(bb::cascades::DataModel *inlineResults READ inlineResults CONSTANT)
    Q_PROPERTY(QVariantMap inlineInfo READ inlineInfo NOTIFY inlineChanged)
    // The GIF result being previewed, {key ("<q>:<id>"), index (in inlineResults), path ("" while fetched), ratio (height over width)};
    // empty for none.
    Q_PROPERTY(QVariantMap inlinePreview READ inlinePreview NOTIFY inlinePreviewChanged)
    // The recent inline bots, [{name, title}] (bot.recent): MentionBar lists them for a bare "@prefix".
    Q_PROPERTY(QVariantList recentBots READ recentBots NOTIFY recentBotsChanged)
public:
    explicit ChatController(QObject *parent = 0);
    ~ChatController();

    QObject *link() const;
    void setLink(QObject *link);
    bb::cascades::DataModel *messages() const;
    QString status() const;
    QString replyName() const;
    QString replyText() const;
    bool editing() const { return !m_editId.isEmpty(); }
    QVariantMap groupInfo() const;
    int mentions() const { return m_mentions; }
    int reactions() const { return m_reactions; }

    // Once; later calls do nothing. topic: a forum topic's id (0: the whole chat); everything sent then carries it. thread: a channel
    // post's comment thread (root message id as a string: ids exceed 2^53 and QML's int is 32 bits), "" for none; never both.
    Q_INVOKABLE void open(const QVariantMap &chat, int topic = 0, const QString &thread = QString());
    // A group's info only, for a page with no messages: groupInfo and changeParticipant work, nothing else.
    Q_INVOKABLE void openInfo(const QVariantMap &chat);
    Q_INVOKABLE void nearTop(const QVariantList &firstVisible);
    // False when the engine isn't connected: nothing was sent, so QML keeps the text. mentions: the {jid, name} of the "@name"s.
    // instant: the text goes in the list at once as a local row (MessageModel::addLocal); not for a caption after a file, whose row
    // comes after the file's.
    Q_INVOKABLE bool send(const QString &text, const QVariantList &mentions = QVariantList(), bool instant = false);
    Q_INVOKABLE void composing(const QString &text);
    // Whether the list shows the newest message; QML reports it on scrolling and once after positioning the list. open() starts it false.
    Q_INVOKABLE void setAtBottom(bool atBottom);

    // startVoice returns the absolute path of the WAV to record into, "" when the engine isn't connected; the page's recorder
    // stops before sendVoice, so the tail is on disk.
    Q_INVOKABLE QString startVoice();
    Q_INVOKABLE void sendVoice();
    Q_INVOKABLE void cancelVoice();
    Q_INVOKABLE QVariant playedWave(const QVariant &values, int bars) const;

    Q_INVOKABLE void reply(const QVariantMap &msg);
    // msg is one of ours; the next send is its new text (msg.edit). Returns the composer's text, formatting as Markdown (Markup::source).
    Q_INVOKABLE QString edit(const QVariantMap &msg);
    Q_INVOKABLE void cancelReply();
    // Keeps the composer's text, with the message it replies to, as Telegram's draft when it differs from the draft there ('' or
    // blanks remove it). Not while editing.
    Q_INVOKABLE void saveDraft(const QString &text);
    Q_INVOKABLE QString quoteId() const { return m_quoteId; }
    Q_INVOKABLE void copy(const QString &text);
    Q_INVOKABLE void askPins();
    // Asks for the oldest unread mention, which the engine marks read (chat.mention); unreadFound comes with its id. Nothing while an
    // answer is awaited, so a double tap doesn't skip one.
    Q_INVOKABLE void nextMention();
    Q_INVOKABLE void viewMention(const QString &id);
    Q_INVOKABLE void nextReaction();
    // The card hides at once; the request goes with commitDelete (Undo toast closed, or the page going away).
    Q_INVOKABLE void deleteForMe(const QString &id);
    Q_INVOKABLE void undoDelete();
    Q_INVOKABLE void commitDelete();
    Q_INVOKABLE bool deleteForEveryone(const QString &id);
    // action: add, remove, promote or demote; groupInfo is asked again once Telegram agrees.
    Q_INVOKABLE void changeParticipant(const QString &jid, const QString &action);
    Q_INVOKABLE void translate(const QString &id, const QString &to);
    // Asks which reactions a message allows (msg.reactions); reactionsAvailable or reactionsFailed answers. False when not connected.
    Q_INVOKABLE bool reactionsFor(const QString &id);
    // Asks for a channel post's comments (msg.thread); threadFound or threadFailed answers. False when not connected.
    Q_INVOKABLE bool openThread(const QString &id);
    // Searches the chat's (or topic's, thread's) messages on Telegram's server (chat.find); found() answers, at once and empty
    // when nothing was sent (false).
    Q_INVOKABLE bool find(const QString &text);
    Q_INVOKABLE QString languageName(const QString &code) const;

    QVariantMap bot() const { return m_botInfo; }
    bool startShown() const;
    QVariantMap keyboard() const { return m_keyboard; }
    QString botHint() const;
    QString pressing() const { return m_pressing; }
    bb::cascades::DataModel *inlineResults() const;
    QVariantMap inlineInfo() const { return m_inlineInfo; }
    QVariantMap inlinePreview() const { return m_inlinePreview; }
    QVariantList recentBots() const { return m_recentBots; }
    // An inline button of message id (KeyboardBubble): bot.press; password for kind pw, else "". botAnswered or botFailed follows.
    Q_INVOKABLE void pressButton(const QString &id, int row, int col, const QString &text, const QString &password);
    // A login button whose bot.press answered {login}, once the user agreed: bot.login with the press's own fields (the answer's
    // `press`); write: the bot may message us.
    Q_INVOKABLE void login(const QVariantMap &press, bool write);
    // Sends bot.start with the start link's parameter, if any; a blocked bot is unblocked first.
    Q_INVOKABLE void startBot();
    // A start link opened this chat: Start shows for its parameter, or with now it is sent at once.
    Q_INVOKABLE void armStart(const QString &param, bool now);
    // A text that bypasses the composer (a command, a reply keyboard's button): msg.send with quote ("" none), the page's topic or
    // thread, a local row at once. False when not connected.
    Q_INVOKABLE bool sendPlain(const QString &text, const QString &quote);
    // A reply keyboard's text button was sent: a one-time keyboard goes (bot.keyboard.done, on the next turn of the event loop:
    // the panel's rows are made again, the pressed Button among them).
    Q_INVOKABLE void keyboardUsed();
    // The same once request (poll.create's, from PollPage) succeeds; its failure keeps the keyboard.
    Q_INVOKABLE void useKeyboardOn(const QString &request);
    // The reply keyboard's request buttons: our phone number (bot.phone); users or a chat (bot.share; extra {users} or {to}). A
    // one-time keyboard goes once the engine answers.
    Q_INVOKABLE void sharePhone(int row, int col, const QString &text);
    Q_INVOKABLE void shareWithBot(int row, int col, const QString &text, const QVariantMap &extra);
    // What a reply keyboard's chat or users button accepts (bot.share.options): shareOptionsReady follows with {chats} or {people},
    // or botFailed.
    Q_INVOKABLE void shareOptions(int row, int col, const QString &text);
    // {chat, row, col, text}: the arguments of the bot requests of one keyboard button (BotActions adds the id for bot.share.options).
    Q_INVOKABLE QVariantMap keyArgs(int row, int col, const QString &text) const;
    // A location button: the phone's position (location.get), then location.send with quote ("" none).
    Q_INVOKABLE void sendLocation(const QString &quote);
    // Who a reply keyboard's request goes to, for its question: the bot's name in its own chat, "@" and its username in a group
    // (extra.bot of the keyboard's message), "" when not known.
    Q_INVOKABLE QString keyboardBot();
    // A file, sticker, album or location sent from the page as the reply bar's message: the force reply it answers is done.
    Q_INVOKABLE void forcedReplySent();
    // The composer's text changed: `@bot query` asks bot.inline 400 ms after the last change; anything else ends inline mode.
    Q_INVOKABLE void inlineText(const QString &text);
    // The next page of results, when there is one and none is awaited.
    Q_INVOKABLE void inlineMore();
    // A GIF result's own file, fetched for a moving preview (inlinePreview); the next tap sends it. Other results: nothing.
    Q_INVOKABLE void previewInline(int index);
    Q_INVOKABLE void endPreview();
    // Sends result `index` of inlineResults (bot.inline.send) with the reply bar's message; false when not connected.
    Q_INVOKABLE bool sendInline(int index);
    // The answer to inlineLocationWanted: allowed, the position is asked and the query goes again with it.
    Q_INVOKABLE void inlineLocation(bool allowed);

signals:
    void messagesChanged();
    void statusChanged();
    void replyChanged();
    void groupInfoChanged();
    void voiceReady(const QString &id, const QString &path);
    void pinsReady(const QVariantList &pins);
    void mentionsChanged();
    void unreadFound(const QString &id);
    void voiceCancelled();
    // The message and its text in `to` ("" when it already is in it).
    void translated(const QString &msgId, const QString &text, const QString &to);
    void translateFailed(const QString &code);
    // The emoji the message allows: Telegram's own bar first (`top`), then all of them. Both empty when it takes no reactions.
    void reactionsAvailable(const QString &msgId, const QStringList &top, const QStringList &all);
    void reactionsFailed(const QString &msgId);
    // The discussion group (a chat id), the thread's root message there (a string) and the group's title, "" when not mirrored.
    void threadFound(const QString &chat, const QString &thread, const QString &name);
    void threadFailed();
    // The draft found at open() (draft.get): its text and, when it replies to a message, that message as reply() takes it.
    void draftFound(const QString &text, const QVariantMap &reply);
    void minimised();
    // The ids of the messages found, newest first; empty when none matched or the search failed.
    void found(const QVariant &ids);
    void botChanged();
    void keyboardChanged();
    void pressingChanged();
    void inlineChanged();
    void inlinePreviewChanged();
    // A bot.press or bot.login reply, as the engine gave it (see docs/next/bots-plan.md).
    void botAnswered(const QVariantMap &answer);
    // A bot request failed: cmd and the engine's code (changed: the bot redrew the keyboard). location.get's own codes too.
    void botFailed(const QString &cmd, const QString &code);
    // bot.share.options' reply: {chats: [jid, ...]} for a chat button.
    void shareOptionsReady(const QVariantMap &options);
    void recentBotsChanged();
    // The inline bot asks for our position (once per bot while the page is open).
    void inlineLocationWanted(const QString &bot);

private slots:
    void sendReadUpto();
    void onTyping(const QString &chat, const QString &who, bool on, bool voice, int topic);
    void onPresence(const QString &chat, bool online, qint64 lastSeen);
    void onConnected();
    void typingIdle();
    void composePaused();
    void onIncoming();
    void onFullscreenChanged();
    void onReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onPhoto(const QString &jid, const QString &path);
    void onWantOpen();
    void onFailure();
    void onChats(const QStringList &jids);
    void onTopics(const QString &chat);
    void readMentions();
    void onCounts();
    void onMeta();
    void askUnread(const QString &cmd);
    void onTranslateReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onTranslateFailure();
    void onReactionsReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onReactionsFailure();
    void onThreadReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onThreadFailure();
    void onFindReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onFindFailure();
    void onBotEvent(const QVariantMap &info);
    void onKeyboardEvent(const QVariantMap &keyboard);
    void onBotReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onBotFailed(const QString &id, const QString &cmd, const QString &code);
    void askInline();
    void onInlineThumb(const QString &query, const QString &id, const QString &path);
    void onInlinePictures(const QStringList &ids);
    void applyThumbs();
    void finishKeyboard();

private:
    void takeGroupInfo(QVariantMap info);
    void addTopic(QVariantMap &args) const;
    void sendOpen();
    void askGroupInfo();
    void markRead();
    void setTyping(const QString &text);
    void setComposing(bool on);
    void initBots();
    void connectBots();
    void askRecentBots();
    QString botRequest(const QString &cmd, const QVariantMap &args);
    void keyboardDone();
    void sendStart();
    void takeInline(const QString &id, const QVariantMap &reply);
    void endInline();
    void setInlineInfo();
    bool takePreviewAnswer(const QString &id, const QVariant &result);
    QVariantMap pictured(QVariantMap result, const QString &key) const;

    QPointer<EngineLink> m_engine;
    MessageModel *m_messages;
    QString m_jid;
    int m_topic; // the forum topic the page shows, 0 for none
    QString m_thread; // the comment thread the page shows (its root's message id), "" for none
    QString m_name;
    QString m_quoteId;
    QString m_editId;
    QString m_voicePath;
    QString m_replyName;
    QString m_replyText;
    QVariantMap m_groupInfo;
    QString m_infoId;
    QString m_changeId;
    QString m_pinsId;
    QString m_translateId;
    QString m_translateTo; // and the language it asked for
    QString m_reactionsId;
    QString m_reactionsMsg;
    QString m_threadId;
    QString m_findId; // the chat.find request awaited (a newer one makes an older reply stale)
    QString m_mentionId; // the chat.mention or chat.reaction request awaited (one at a time)
    QString m_draftId;
    QString m_draftText; // the draft Telegram has, as found or last saved: saveDraft sends only a change
    QString m_draftQuote; // and the message it replies to, "" for none
    int m_mentions;
    QSet<QString> m_viewedMentions;
    int m_reactions;
    QString m_participants; // "N participants", the status line of a group
    QStringList m_pending;
    bool m_group;
    bool m_unseen;
    bool m_atBottom; // the list shows the newest message; false from open() until the page says
    bool m_placed; // the page has positioned the list (its first setAtBottom): reads by scrolling count from then
    QString m_pendingUpto; // the newest message shown since the last chat.read upto, sent by m_readSoon
    QTimer m_readSoon;
    qint64 m_readUpto; // the newest id chat.read was last sent up to in window mode (markRead), 0 for none
    QString m_typing;
    QString m_presence;
    QTimer m_idle;
    bool m_composing;
    QTimer m_composeRepeat;
    QTimer m_composePause;
    bb::system::LocaleHandler m_region;

    // Bots.
    QVariantMap m_botInfo;
    QVariantMap m_keyboard;
    QString m_startParam; // the start link's parameter, "" for none
    bool m_startArmed = false;
    QString m_pressing;
    QString m_pressRequest; // the bot.press or bot.login whose button shows the spinner
    QHash<QString, QVariantMap> m_pressAsks; // the bot.press requests awaited, by id: their {chat, id, row, col, text}
    QSet<QString> m_botAsks; // the bot requests awaited (bot.press, bot.login, bot.start, bot.phone, bot.share, ...)
    QString m_unblockId; // the contact.block that unblocks the bot before bot.start
    // The location.get requests awaited, by id: what each is for, {send: true, quote, kb} (a location button) or {bot} (an inline
    // bot's username, lower case).
    QHash<QString, QVariantMap> m_locationAsks;
    QHash<QString, QString> m_keyUses; // requests whose success uses the one-time keyboard: that keyboard's message id
    QString m_doneId; // the one-time keyboard finishKeyboard ends
    bool m_chatBot = false; // chats.bot of the row the page opened with: "bot" in the title bar before the `bot` event
    QString m_forceId; // the force reply's message: bot.keyboard.done once our reply to it is sent

    // Inline mode.
    bb::cascades::ArrayDataModel *m_inline = nullptr;
    QVariantMap m_inlineInfo;
    QString m_inlineBot; // the bot of the composer's `@bot query`, "" for none
    QString m_inlineQuery;
    QVariantList m_recentBots;
    QString m_recentAsk; // the bot.recent request awaited
    QString m_inlineAsk; // the bot.inline request awaited (an older reply is stale)
    bool m_inlinePage = false; // it asks the next page
    QString m_inlineNext; // their next offset, "" for none
    QTimer m_inlineSoon;
    QVariantMap m_inlinePreview;
    QString m_previewAsk; // the stickers.file request awaited
    // Where each result is, by "<q>:<id>", and the thumbnails that came since the last pass over the model (one pass a 100 ms).
    QHash<QString, int> m_inlineAt;
    QHash<QString, QString> m_thumbs;
    QTimer m_thumbSoon;
    QSet<QString> m_notInline; // usernames that are no inline bot
    QSet<QString> m_locationAsked; // bots whose location question was asked in this page
    QHash<QString, QVariantMap> m_inlineGeo; // our position given to a bot: {lat, lon}
};

#endif
