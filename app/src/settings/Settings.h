#ifndef SETTINGS_H
#define SETTINGS_H

#include <bb/system/LocaleHandler>
#include <QImage>
#include <QObject>
#include <QSettings>
#include <QVariantList>
#include <QVariantMap>

class EngineLink;

// settings.ini, which EngineLink reads with its own QSettings: each write is synced at once. QML takes it as `settings`.
class Settings : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int theme READ theme WRITE setTheme NOTIFY themeChanged)
    Q_PROPERTY(bool enterSends READ enterSends WRITE setEnterSends NOTIFY enterSendsChanged)
    Q_PROPERTY(bool notifyPreview READ notifyPreview WRITE setNotifyPreview NOTIFY notifyPreviewChanged)
    // Calls' ringtone, a file's path; "" is the stock one: the phone's own setting is not an app's to read.
    Q_PROPERTY(QString ringtone READ ringtone WRITE setRingtone NOTIFY ringtoneChanged)
    Q_PROPERTY(bool hubDeleteChat READ hubDeleteChat WRITE setHubDeleteChat NOTIFY hubDeleteChatChanged)
    Q_PROPERTY(bool startAtBoot READ startAtBoot WRITE setStartAtBoot NOTIFY startAtBootChanged)
    // Each is the engine's prefs.set field of the same name, sent as it changes and at every connect. autoNet is "none",
    // "wifi" or "all"; MB values are sizes (0 is never for the auto-downloads, no limit for keepMB).
    Q_PROPERTY(QString autoNet READ autoNet WRITE setAutoNet NOTIFY autoNetChanged)
    Q_PROPERTY(bool autoPhotos READ autoPhotos WRITE setAutoPhotos NOTIFY autoPhotosChanged)
    Q_PROPERTY(int autoVideoMB READ autoVideoMB WRITE setAutoVideoMB NOTIFY autoVideoMBChanged)
    Q_PROPERTY(int autoFileMB READ autoFileMB WRITE setAutoFileMB NOTIFY autoFileMBChanged)
    Q_PROPERTY(bool galleryPrivate READ galleryPrivate WRITE setGalleryPrivate NOTIFY galleryPrivateChanged)
    Q_PROPERTY(bool galleryGroups READ galleryGroups WRITE setGalleryGroups NOTIFY galleryGroupsChanged)
    Q_PROPERTY(bool galleryChannels READ galleryChannels WRITE setGalleryChannels NOTIFY galleryChannelsChanged)
    Q_PROPERTY(int keepMB READ keepMB WRITE setKeepMB NOTIFY keepMBChanged)
    // Off for a phone whose proximity sensor misreads: voice notes stay on the speaker, the call screen never blanks.
    Q_PROPERTY(bool earSensor READ earSensor WRITE setEarSensor NOTIFY earSensorChanged)
    // On the Passport: an opened chat leaves its composer unfocused, so the keyboard scrolls the messages.
    Q_PROPERTY(bool keyboardScroll READ keyboardScroll WRITE setKeyboardScroll NOTIFY keyboardScrollChanged)
    Q_PROPERTY(int cacheLimit READ cacheLimit WRITE setCacheLimit NOTIFY cacheLimitChanged)
    // "auto", "instant" or "batched" (every 5 minutes).
    Q_PROPERTY(QString deliveryMode READ deliveryMode WRITE setDeliveryMode NOTIFY deliveryModeChanged)
    // The night schedule: from nightFrom to nightTo (minutes of the day, 0 to 1439) the engine checks every 5 minutes
    // once the screen has been off for 30.
    Q_PROPERTY(bool nightBatched READ nightBatched WRITE setNightBatched NOTIFY nightBatchedChanged)
    Q_PROPERTY(int nightFrom READ nightFrom WRITE setNightFrom NOTIFY nightFromChanged)
    Q_PROPERTY(int nightTo READ nightTo WRITE setNightTo NOTIFY nightToChanged)
    Q_PROPERTY(int textSize READ textSize WRITE setTextSize NOTIFY textSizeChanged)
    Q_PROPERTY(qreal textScale READ textScale NOTIFY textSizeChanged)
    // 0 follows the network (resolution by steps), 1 is 1280x720, 2 640x480, 3 320x240. UI camera only: not sent to the
    // engine.
    // The camera patch was offered ahead of the first video call: only Settings offers it from then on.
    Q_PROPERTY(bool cameraPatchAsked READ cameraPatchAsked WRITE setCameraPatchAsked NOTIFY cameraPatchAskedChanged)
    // The same for our rows in the phone's Contacts, offered the first time New chat is opened.
    Q_PROPERTY(bool rowsPatchAsked READ rowsPatchAsked WRITE setRowsPatchAsked NOTIFY rowsPatchAskedChanged)
    Q_PROPERTY(int videoQuality READ videoQuality WRITE setVideoQuality NOTIFY videoQualityChanged)
    // 0 Loop, 1 Play once (a tap replays), 2 Off (still).
    Q_PROPERTY(int stickerPlay READ stickerPlay WRITE setStickerPlay NOTIFY stickerPlayChanged)
    // 0 Small (x0.7), 1 Normal (30 du), 2 Big (x1.2).
    Q_PROPERTY(int stickerSize READ stickerSize WRITE setStickerSize NOTIFY stickerSizeChanged)
    // Normal has the chat rows' bigger pictures and padding; Compact the smaller rows.
    Q_PROPERTY(bool compact READ compact WRITE setCompact NOTIFY compactChanged)
    // Square (false), or Round: discs, pills and 20 px message corners.
    Q_PROPERTY(bool round READ round WRITE setRound NOTIFY roundChanged)
    // Dark theme's page background: pure black (false) or #181818. Bright has no such choice.
    Q_PROPERTY(bool darkGrey READ darkGrey WRITE setDarkGrey NOTIFY darkGreyChanged)
    // Group calls that showed the people drawer's hint (shown in the first 2).
    Q_PROPERTY(int callHints READ callHints WRITE setCallHints NOTIFY callHintsChanged)
    // The address book goes to Telegram (contacts.book) only while on. Off by default.
    Q_PROPERTY(bool syncContacts READ syncContacts WRITE setSyncContacts NOTIFY syncContactsChanged)
    // A Google Cloud Translation API key, "" for none (Telegram translates then). The engine's pref.
    Q_PROPERTY(QString googleKey READ googleKey WRITE setGoogleKey NOTIFY googleKeyChanged)

public:
    explicit Settings(EngineLink *engine, QObject *parent = 0);
    int theme() const;
    bool enterSends() const;
    bool notifyPreview() const;
    bool hubDeleteChat() const;
    QString ringtone() const;
    void setRingtone(const QString &path);
    // [{title, path}]: the system's tones of a folder of notification-tones ("phone", "classic_other"), or for "own" the
    // user's: what is in shared/ringtones and shared/BlackBerry/ringtones, and a file chosen elsewhere.
    Q_INVOKABLE QVariantList ringtones(const QString &group) const;
    Q_INVOKABLE QString ringtoneName(const QString &path) const;
    bool startAtBoot() const;
    QString autoNet() const;
    bool autoPhotos() const;
    int autoVideoMB() const;
    int autoFileMB() const;
    bool galleryPrivate() const;
    bool galleryGroups() const;
    bool galleryChannels() const;
    int keepMB() const;
    bool earSensor() const;
    bool keyboardScroll() const;
    int cacheLimit() const;
    QString deliveryMode() const;
    bool nightBatched() const;
    int nightFrom() const;
    int nightTo() const;
    int textSize() const;
    int videoQuality() const;
    bool cameraPatchAsked() const;
    bool rowsPatchAsked() const;
    void setRowsPatchAsked(bool on);
    void setCameraPatchAsked(bool on);
    int stickerPlay() const;
    int stickerSize() const;
    qreal textScale() const;
    bool compact() const;
    bool round() const;
    bool darkGrey() const;
    int callHints() const;
    bool syncContacts() const;
    QString googleKey() const;
    void setTheme(int theme);
    void setEnterSends(bool on);
    void setNotifyPreview(bool on);
    void setHubDeleteChat(bool on);
    void setStartAtBoot(bool on);
    void setAutoNet(const QString &net);
    void setAutoPhotos(bool on);
    void setAutoVideoMB(int mb);
    void setAutoFileMB(int mb);
    void setGalleryPrivate(bool on);
    void setGalleryGroups(bool on);
    void setGalleryChannels(bool on);
    void setKeepMB(int mb);
    void setEarSensor(bool on);
    void setKeyboardScroll(bool on);
    void setCacheLimit(int mb);
    void setDeliveryMode(const QString &mode);
    void setNightBatched(bool on);
    void setNightFrom(int minutes);
    void setNightTo(int minutes);
    void setTextSize(int size);
    void setVideoQuality(int quality);
    void setStickerPlay(int mode);
    void setCompact(bool on);
    void setRound(bool on);
    void setDarkGrey(bool on);
    void setStickerSize(int size);
    void setCallHints(int count);
    void setSyncContacts(bool on);
    void setGoogleKey(const QString &key);
    // Both walk thousands of files, so Storage runs them on a worker. forgetRound() is the clearing's UI-thread part,
    // before it starts.
    static qint64 cacheBytes();
    static qint64 removeCache();
    static void forgetRound();
    // Called by main.qml's nav when the top page changes: true while no chat page is on top, and the animated stickers
    // pause.
    Q_INVOKABLE void coverStickers(bool covered);
    // The Hub card: a pooled process outlives changes made in the app, so each open reads the file again.
    Q_INVOKABLE void reload();
    // Plays images/welcome.tgs once in a logo ImageView at px; icon-288.png is the still. Plays again from the start when
    // called again.
    Q_INVOKABLE void playLogo(QObject *view, int px);
    // "" when it can't be made: QML falls back to the square picture. Two overloads: QML calls by argument count.
    Q_INVOKABLE QString roundPhoto(const QString &path);
    Q_INVOKABLE QString roundPhoto(const QString &path, int size);

signals:
    void themeChanged();
    void enterSendsChanged();
    void notifyPreviewChanged();
    void hubDeleteChatChanged();
    void ringtoneChanged();
    void startAtBootChanged();
    void autoNetChanged();
    void autoPhotosChanged();
    void autoVideoMBChanged();
    void autoFileMBChanged();
    void galleryPrivateChanged();
    void galleryGroupsChanged();
    void galleryChannelsChanged();
    void keepMBChanged();
    void earSensorChanged();
    void keyboardScrollChanged();
    void cacheLimitChanged();
    void deliveryModeChanged();
    void nightBatchedChanged();
    void nightFromChanged();
    void nightToChanged();
    void textSizeChanged();
    void videoQualityChanged(int quality);
    void cameraPatchAskedChanged();
    void rowsPatchAskedChanged();
    void stickerPlayChanged();
    void stickerSizeChanged();
    void compactChanged();
    void roundChanged();
    void darkGreyChanged();
    void callHintsChanged();
    void syncContactsChanged();
    void googleKeyChanged();

private slots:
    void bootTimerReplied();

private:
    void applyTheme();
    void applyBootTimer(bool on);
    void store(const char *key, const QVariant &value);
    // True when what Prefs::data reads back changed.
    bool storeData(const char *key, const QVariant &value);
    QSettings m_file;
    EngineLink *m_engine;
    bb::system::LocaleHandler m_region;
};

#endif
