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
#include <QVariantList>
#include <QVariantMap>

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
    void askUnread(const QString &cmd);
    void onTranslateReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onTranslateFailure();
    void onReactionsReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onReactionsFailure();
    void onThreadReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onThreadFailure();
    void onFindReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onFindFailure();

private:
    void takeGroupInfo(QVariantMap info);
    void addTopic(QVariantMap &args) const;
    void sendOpen();
    void askGroupInfo();
    void markRead();
    void setTyping(const QString &text);
    void setComposing(bool on);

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
};

#endif
