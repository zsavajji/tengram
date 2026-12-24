#ifndef ENGINELINK_H
#define ENGINELINK_H

#include "core/StartingCall.h"

#include <bb/system/InvokeManager>
#include <QAbstractSocket>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTcpSocket>
#include <QTimer>
#include <QVariantMap>

// Reconnects and restarts the engine by itself.
class EngineLink : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
    Q_PROPERTY(bool fullscreen READ fullscreen NOTIFY fullscreenChanged)
    // Last link body: state, conn, qr, code, me, name.
    Q_PROPERTY(QVariantMap link READ link NOTIFY linkChanged)
    // offline, connecting or ready.
    Q_PROPERTY(QString conn READ conn NOTIFY connChanged)
    // Kept in settings.ini so a cold start shows the chat list before the engine answers.
    Q_PROPERTY(bool linked READ linked NOTIFY linkedChanged)
    // {cmd, code, message}; code "no_engine" when the engine was down. Cleared by request() of the same cmd.
    Q_PROPERTY(QVariantMap failure READ failure NOTIFY failureChanged)
    // failure only while its change is delivered, then empty: Cascades runs a handler for a binding's first value, so a
    // late page would toast again.
    Q_PROPERTY(QVariantMap freshFailure READ freshFailure NOTIFY freshFailureChanged)
    // The last `call` event: {id, chat, out, state, reason, since}. Stays after "ended" until the next call.
    // A call.start shows here at once, with id "" until the engine has the call; call.hangup takes that "".
    Q_PROPERTY(QVariantMap call READ call NOTIFY callChanged)
    // Bumps on every change of our live locations; QML reads sharingIn().
    Q_PROPERTY(int sharingRevision READ sharingRevision NOTIFY sharingChanged)
public:
    explicit EngineLink(QObject *parent = 0);
    ~EngineLink();

    bb::system::InvokeManager *invoker() const { return m_invoker; }

    // Sent with prefs.set on every connect.
    void setLanguage(const QString &language) { m_language = language; }

    bool connected() const;
    QVariantMap link() const;
    QString conn() const;
    bool linked() const;
    QVariantMap failure() const;
    QVariantMap freshFailure() const { return m_fresh ? m_failure : QVariantMap(); }
    QVariantMap call() const;
    int sharingRevision() const { return m_sharingRevision; }
    // {chat, id, until, alert}; empty when none is shared there.
    Q_INVOKABLE QVariantMap sharingIn(const QString &chat) const;
    // engine.json's port and hello token (0 and "" before the first read).
    int port() const { return m_port; }
    QString token() const { return m_token; }
    // Thumbnail and invisible both mean false. The Hub card counts only while shown.
    bool fullscreen() const;
    QString openChat() const;
    // "" for none. Sends ui.state.
    void setOpenChat(const QString &jid);

    // This process is the Hub card, not the app (before start()): it is on screen only once invoked, and a ringing call is the
    // app's to bring up.
    void setHubCard();
    // The Hub card was invoked (true) or pooled (false).
    void setHubCardShown(bool on);

    // Starts the engine first when it isn't running. Call once, from main().
    void start();
    // Call after the C++ objects exist and before the QML is built.
    void awaitLink();


    // Returns the request id, "" when the engine isn't connected.
    Q_INVOKABLE QString request(const QString &cmd, const QVariantMap &args);
    // A failure is logged but never put in failure. Returns the request id, "" when nothing was sent.
    QString requestQuiet(const QString &cmd, const QVariantMap &args);

    // Ends the call, or declines it while it rings: the Classic's End key.
    Q_INVOKABLE void endKey();

signals:
    void connectedChanged();
    void linkChanged();
    void connChanged();
    void chatsChanged(const QStringList &jids);
    void msgsChanged(const QString &chat, const QStringList &ids);
    void storiesChanged();
    void storyViewsChanged();
    void storyOp(const QString &cmd, const QString &id, bool ok);
    void topicsChanged(const QString &chat);
    // The chat folders' rows changed: read them again.
    void foldersChanged();
    // voice: recording; topic: the forum topic, 0 for none.
    void typing(const QString &chat, const QString &who, bool on, bool voice, int topic);
    // lastSeen in unix seconds, 0 when hidden.
    void presence(const QString &chat, bool online, qint64 lastSeen);
    // size 0 when unknown; with up, id is the temporary id of a message being sent.
    void mediaProgress(const QString &chat, const QString &id, qint64 done, qint64 size, bool up);
    // path "" when the member has none.
    void photo(const QString &jid, const QString &path);
    // The `bot` event: a bot's chat {chat, bot, desc, commands, empty, blocked}, or a group with bots {chat, commands}.
    void botEvent(const QVariantMap &info);
    // The `keyboard` event: a chat's reply keyboard, a force reply, or none ({chat, id: ""}).
    void keyboardEvent(const QVariantMap &keyboard);
    // An inline result's thumbnail is on the phone (`inline.thumb`): query is the inline query's id.
    void inlineThumb(const QString &query, const QString &id, const QString &path);
    // Not emitted for hello. For C++ objects only: a connection ends with its object.
    void replied(const QString &id, const QString &cmd, const QVariant &result);
    // Every failed request, quiet ones too. code "no_engine" when the engine went down before replying. For C++ objects
    // only.
    void failed(const QString &id, const QString &cmd, const QString &code);
    void linkedChanged();
    void failureChanged();
    void freshFailureChanged();
    void callChanged();
    void sharingChanged();
    // Emitted after ui.state went out, so it reaches the engine before a chat.close/chat.open.
    void fullscreenChanged();

private slots:
    void tryConnect();
    void socketConnected();
    void readLines();
    void lost();
    void invokeFinished();
    void onFullscreen();
    void onNotFullscreen();
    void beat();

private:
    bool handleLine(const QByteArray &line);
    void toFront(const QString &chat);
    void startEngine();
    void endCall(const QString &reason);
    bool startAnswered(const QString &id, const QString &cmd, bool ok);
    QString post(const QString &cmd, const QVariantMap &args);
    bool holdUntilLinked(const QString &id, const QVariantMap &error);
    void releaseHeld(const QString &state);
    void send(const QVariantMap &map);
    void setLink(const QVariantMap &link);
    void setConn(const QString &conn);
    void setFullscreen(bool on);
    void applyFullscreen();
    void sendUiState();
    void fail(const QString &cmd, const QString &code, const QString &message);
    void setSharing(const QVariantList &items);

    QTcpSocket m_socket;
    QTimer m_retry;
    int m_retryDelay; // ms; RetryMinMs..RetryMaxMs
    bb::system::InvokeManager *m_invoker;
    QElapsedTimer m_invokedAt;
    QString m_token;
    int m_port;
    QString m_language;
    int m_counter;
    QString m_helloId;
    QHash<QString, QString> m_pending;
    QSet<QString> m_quiet;
    // The requests out, whole, until their reply; and those the engine answered `unlinked` while it was still signing in, to send
    // again when it is in (holdUntilLinked, releaseHeld).
    QHash<QString, QVariantMap> m_sent;
    QStringList m_held;
    bool m_connected;
    QVariantMap m_link;
    QString m_conn;
    bool m_linked;
    QVariantMap m_failure;
    bool m_fresh;
    QVariantMap m_call;
    StartingCall m_starting;
    QVariantList m_sharing;
    int m_sharingRevision;
    // m_window: what Application's fullscreen, thumbnail and invisible last said; m_fullscreen is the effective value.
    bool m_fullscreen;
    bool m_window;
    bool m_hubCard;
    bool m_shown;
    bool m_drainSoon; // readLines' continuation is queued
    bool m_draining;  // lost() takes the buffered lines
    QString m_openChat;
    QTimer m_beat;
    QElapsedTimer m_beatAt;
};

#endif
