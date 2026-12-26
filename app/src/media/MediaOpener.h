#ifndef MEDIAOPENER_H
#define MEDIAOPENER_H

#include <bb/system/CardDoneMessage>
#include <bb/system/InvokeManager>
#include <bb/system/LocaleHandler>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QVariantMap>

class EngineLink;

// Made in the chat page's attachedObjects so no engine connection outlives the page.
class MediaOpener : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *link READ link WRITE setLink)
    Q_PROPERTY(QString loadingId READ loadingId NOTIFY loadingIdChanged)
    // 0 to 1; 0 until bytes arrive.
    Q_PROPERTY(qreal progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString progressText READ progressText NOTIFY progressChanged)
    // Messages of ours being sent: id -> {progress 0 to 1, text "1.2 MB / 23 MB"}.
    // ponytail: keyed by message id alone; ids from two chats could collide. Key by chat too if it matters.
    Q_PROPERTY(QVariantMap uploads READ uploads NOTIFY uploadsChanged)
public:
    explicit MediaOpener(QObject *parent = 0);

    QObject *link() const;
    void setLink(QObject *link);
    QString loadingId() const;
    qreal progress() const;
    QString progressText() const;
    QVariantMap uploads() const;

    // media.get; ready() follows. A newer get replaces an older one. With save the file is also copied to Downloads and
    // saved() follows instead.
    Q_INVOKABLE void get(const QString &chat, const QString &id, const QString &kind, bool save = false);
    // Its get() ends with a "cancelled" failure that nobody shows.
    Q_INVOKABLE void cancel();
    // false when the system gave no reply.
    Q_INVOKABLE bool openFile(const QString &path);
    // bb.action.EDIT: the picture editor card for .jpg, .png, .gif, .bmp; the video editor card for .mp4, .3gp, .mov.
    // pictureEdited() on return, openFailed() on no reply.
    Q_INVOKABLE void editPicture(const QString &path);
    // Opens the Contacts app's import screen; a failure is logged and emits openFailed().
    Q_INVOKABLE void importContact(const QString &vcard);
    // The copy's path under shared/photos/Tengram/; "" on failure.
    Q_INVOKABLE QString saveToPictures(const QString &path);
    // Deletes the copy media.get gave of a self-destructing file (cache/once), when its viewer closes; any other path is left alone.
    Q_INVOKABLE void forget(const QString &path);
    // A file picked to send, made ready on a worker; prepared(ticket, item) follows once, unless dropPrepared(ticket) came first.
    // item: path (a .png as a JPEG the engine can send: flattened on black, long side at most 2048 px, in cache/convert/ at quality
    // 90; else the file itself), png (the PNG it was made from, "" none), info {name, sizeText, picture (photo or video), image (a
    // .jpg's thumbnail as an Image)}, photo (for media.send, the engine decodes no picture: {thumb: base64 JPEG of at most 96 px
    // and 16 KB (absent if none fits), width, height}, empty but for a .jpg), preview (with withPreview: the JPEG scaled to fit
    // 720 x 720 in cache/previews/, "" otherwise). An empty item: the file can't be read.
    Q_INVOKABLE int prepare(const QString &path, bool withPreview);
    Q_INVOKABLE void dropPrepared(int ticket);
    // Base64 JPEG: a play mark on grey. "" on failure.
    Q_INVOKABLE QString videoPoster();
    // {length, fragmented}: length in ms, 0 when unreadable; fragmented files can't be sought, so the viewer offers the
    // system player.
    Q_INVOKABLE QVariantMap videoInfo(const QString &path);

signals:
    void loadingIdChanged();
    void progressChanged();
    void uploadsChanged();
    // kind is what get() was given.
    void ready(const QString &id, const QString &kind, const QString &path);
    void saved(const QString &path);
    // This opener's own get() failed, not by cancel(); saving: it was a save.
    void failed(bool saving);
    void openFailed();
    void pictureEdited(const QString &path);
    void prepared(int ticket, const QVariantMap &item);

private slots:
    void onReplied(const QString &id, const QString &cmd, const QVariant &result);
    void onFailed(const QString &id, const QString &cmd, const QString &code);
    void onProgress(const QString &chat, const QString &id, qint64 done, qint64 size, bool up);
    void onInvoked();
    void onCardDone(const bb::system::CardDoneMessage &done);
    void onPrepared();

private:
    void setLoadingId(const QString &id);

    QPointer<EngineLink> m_engine;
    bb::system::InvokeManager m_invoker;
    QString m_loadingId;
    QString m_chat;
    qreal m_progress;
    QString m_progressText;
    QVariantMap m_uploads;
    QString m_kind;
    QString m_reqId;
    bool m_saving; // reply is saved(), not ready()
    bool m_editing; // its done is ours, not an OPEN's or the contact import's
    bb::system::LocaleHandler m_region;
    int m_tickets;
    QSet<int> m_preparing;
};

#endif
