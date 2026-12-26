#include "settings/Settings.h"

#include <bb/cascades/Application>
#include <bb/cascades/Color>
#include <bb/cascades/ThemeSupport>
#include <bb/cascades/VisualStyle>
#include <bb/system/InvokeDateTime>
#include <bb/system/InvokeManager>
#include <bb/system/InvokeRecurrenceRule>
#include <bb/system/InvokeRecurrenceRuleFrequency>
#include <bb/system/InvokeReply>
#include <bb/system/InvokeReplyError>
#include <bb/system/InvokeTimerRequest>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDate>
#include <QDebug>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QAtomicInt>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include <QTime>
#include <QUrl>

#include "core/EngineLink.h"
#include "core/Prefs.h"
#include "media/PreviewMaker.h"
#include "media/RoundPicture.h"
#include "media/StickerPlayer.h"
#include "core/sizes.h"

Settings::Settings(EngineLink *engine, QObject *parent)
    : QObject(parent),
      m_file(QDir::homePath() + "/settings.ini", QSettings::IniFormat),
      m_engine(engine),
      m_region(bb::system::LocaleType::Region)
{
    Prefs::setStickerPlay(stickerPlay());
    Prefs::setStickerSize(stickerSize());
    if (theme() == 1)
        applyTheme();
    // Refused (2, 12292) while the timer stands: harmless.
    if (startAtBoot())
        applyBootTimer(true);
}

int Settings::theme() const { return m_file.value("theme", 0).toInt() == 1 ? 1 : 0; }
bool Settings::enterSends() const { return m_file.value("enterSends", true).toBool(); }
bool Settings::notifyPreview() const { return m_file.value("notifyPreview", true).toBool(); }
bool Settings::hubDeleteChat() const { return m_file.value("hubDeleteChat", false).toBool(); }
bool Settings::startAtBoot() const { return m_file.value("startAtBoot", false).toBool(); }
QString Settings::autoNet() const { return Prefs::data(m_file)["autoNet"].toString(); }
bool Settings::autoPhotos() const { return Prefs::data(m_file)["autoPhotos"].toBool(); }
int Settings::autoVideoMB() const { return Prefs::data(m_file)["autoVideoMB"].toInt(); }
int Settings::autoFileMB() const { return Prefs::data(m_file)["autoFileMB"].toInt(); }
bool Settings::galleryPrivate() const { return Prefs::data(m_file)["galleryPrivate"].toBool(); }
bool Settings::galleryGroups() const { return Prefs::data(m_file)["galleryGroups"].toBool(); }
bool Settings::galleryChannels() const { return Prefs::data(m_file)["galleryChannels"].toBool(); }
int Settings::keepMB() const { return Prefs::data(m_file)["keepMB"].toInt(); }
bool Settings::earSensor() const { return m_file.value("earSensor", true).toBool(); }
bool Settings::keyboardScroll() const { return m_file.value("keyboardScroll", false).toBool(); }
int Settings::cacheLimit() const { return qBound(64, m_file.value("cacheLimit", 64).toInt(), 512); }
QString Settings::deliveryMode() const { return m_file.value("deliveryMode", "auto").toString(); }
bool Settings::nightBatched() const { return m_file.value("nightBatched", false).toBool(); }
int Settings::nightFrom() const { return qBound(0, m_file.value("nightFrom", 1380).toInt(), 1439); }
int Settings::nightTo() const { return qBound(0, m_file.value("nightTo", 420).toInt(), 1439); }
// A saved 3 (the old Larger) reads as Large.
int Settings::textSize() const { return qBound(0, m_file.value("textSize", 1).toInt(), 2); }
bool Settings::cameraPatchAsked() const { return m_file.value("cameraPatchAsked", false).toBool(); }
bool Settings::rowsPatchAsked() const { return m_file.value("rowsPatchAsked", false).toBool(); }
int Settings::videoQuality() const { return qBound(0, m_file.value("videoQuality", 0).toInt(), 3); }
int Settings::stickerPlay() const { return qBound(0, m_file.value("stickerPlay", 0).toInt(), 2); }
int Settings::stickerSize() const { return qBound(0, m_file.value("stickerSize", 1).toInt(), 2); }
bool Settings::compact() const { return m_file.value("compact", false).toBool(); }
bool Settings::round() const { return m_file.value("round", true).toBool(); }
bool Settings::darkGrey() const { return m_file.value("darkGrey", false).toBool(); }
int Settings::callHints() const { return qMax(0, m_file.value("callHints", 0).toInt()); }
bool Settings::syncContacts() const { return m_file.value("syncContacts", false).toBool(); }
QString Settings::googleKey() const { return m_file.value("googleKey").toString(); }

qreal Settings::textScale() const
{
    static const qreal scales[] = { 0.9, 1.0, 1.2 };
    return scales[textSize()];
}

void Settings::store(const char *key, const QVariant &value)
{
    m_file.setValue(key, value);
    m_file.sync();
}

void Settings::applyTheme()
{
    using namespace bb::cascades;
    Application::instance()->themeSupport()->setVisualStyleAndPrimaryColor(
        theme() == 1 ? VisualStyle::Bright : VisualStyle::Dark, Color::fromARGB(0xff24a1de),
        Color::fromARGB(0xff1b79a7));
}

void Settings::setTheme(int value)
{
    value = value == 1 ? 1 : 0;
    if (value == theme())
        return;
    store("theme", value);
    applyTheme();
    emit themeChanged();
}

void Settings::setEnterSends(bool on)
{
    if (on == enterSends())
        return;
    store("enterSends", on);
    emit enterSendsChanged();
}

void Settings::setEarSensor(bool on)
{
    if (on == earSensor())
        return;
    store("earSensor", on);
    emit earSensorChanged();
}

void Settings::setKeyboardScroll(bool on)
{
    if (on == keyboardScroll())
        return;
    store("keyboardScroll", on);
    emit keyboardScrollChanged();
}

void Settings::setNotifyPreview(bool on)
{
    if (on == notifyPreview())
        return;
    store("notifyPreview", on);
    // The hello sends it on connect.
    if (m_engine->connected()) {
        QVariantMap prefs;
        prefs["notifyPreview"] = on;
        m_engine->request("prefs.set", prefs);
    }
    emit notifyPreviewChanged();
}

void Settings::setHubDeleteChat(bool on)
{
    if (on == hubDeleteChat())
        return;
    store("hubDeleteChat", on);
    // The hello sends it on connect.
    if (m_engine->connected()) {
        QVariantMap prefs;
        prefs["hubDeleteChat"] = on;
        m_engine->request("prefs.set", prefs);
    }
    emit hubDeleteChatChanged();
}

QString Settings::ringtone() const { return m_file.value("ringtone").toString(); }

void Settings::setRingtone(const QString &path)
{
    if (path == ringtone())
        return;
    store("ringtone", path);
    // The hello sends it on connect.
    if (m_engine->connected()) {
        QVariantMap prefs;
        prefs["ringtone"] = path;
        m_engine->request("prefs.set", prefs);
    }
    emit ringtoneChanged();
}

// "evolving_destiny.m4a" is "Evolving destiny"; the user's own files keep their name.
QString Settings::ringtoneName(const QString &path) const
{
    QString name = QFileInfo(path).completeBaseName();
    if (path.startsWith("/usr/share/")) {
        name.replace('_', ' ');
        name = name.left(1).toUpper() + name.mid(1);
    }
    return name;
}

QVariantList Settings::ringtones(const QString &group) const
{
    QStringList paths;
    if (group == "own") {
        const QStringList kinds = QStringList() << "*.mp3" << "*.m4a" << "*.aac" << "*.wav" << "*.ogg" << "*.amr" << "*.flac" << "*.wma";
        foreach (const QString &dir, QStringList() << "ringtones" << "BlackBerry/ringtones") {
            foreach (const QFileInfo &file, QDir("/accounts/1000/shared/" + dir).entryInfoList(kinds, QDir::Files))
                paths << file.absoluteFilePath();
        }
        if (ringtone().startsWith("/accounts/") && !paths.contains(ringtone()))
            paths << ringtone();
    } else {
        // Named here, not listed: an app can't see into the folder (mm-renderer, which plays them, can).
        const char *names = group == "phone"
            ? "bbpro1 bbpro2 bbpro3 bbpro4 bonjour classicphone clean evolving_destiny fresh lively open radiant spirit"
            : "2loud asianmorning assemblyline bachfuguedminor calypso chivalry confirm coolrunnins cricket down2business electricall "
              "entertainer epiphany etvoila eurotrance furelise gong interlude levitate lightchime magic melodious nimblebeat orchess "
              "pianola quickbell smoothlatin soapbreak soar starchime tranquility";
        foreach (const QString &name, QString(names).split(' '))
            paths << "/usr/share/sounds/notification-tones/" + group + "/" + name + ".m4a";
    }
    QVariantList tones;
    foreach (const QString &path, paths) {
        QVariantMap tone;
        tone["title"] = ringtoneName(path);
        tone["path"] = path;
        tones << tone;
    }
    return tones;
}

void Settings::setStartAtBoot(bool on)
{
    if (on == startAtBoot())
        return;
    store("startAtBoot", on);
    applyBootTimer(on);
    emit startAtBootChanged();
}

// An unsigned app runs only once root is up, so a recurring timer on the engine's headless target (it survives reboots)
// starts it: fires before root fail, the first after starts the engine, later ones find it running. 6 minutes is the
// service's shortest.
static const char *const kBootTimer = "tengram-boot";

void Settings::applyBootTimer(bool on)
{
    bb::system::InvokeManager *invoker = m_engine->invoker();
    bb::system::InvokeReply *reply = 0;
    if (on) {
        bb::system::InvokeRecurrenceRule rule(bb::system::InvokeRecurrenceRuleFrequency::Minutely,
                                              bb::system::InvokeDateTime(QDate::currentDate(), QTime(0, 0)));
        rule.setInterval(6);
        if (!rule.isValid()) {
            qWarning() << "boot timer: the rule is not valid";
            return;
        }
        reply = invoker->registerTimer(bb::system::InvokeTimerRequest(kBootTimer, rule, "com.zsavajji.tengram.service"));
    } else {
        reply = invoker->deregisterTimer(kBootTimer);
    }
    if (!reply) {
        qWarning() << "boot timer: request not sent";
        return;
    }
    reply->setProperty("on", on);
    connect(reply, SIGNAL(finished()), this, SLOT(bootTimerReplied()));
}

void Settings::bootTimerReplied()
{
    bb::system::InvokeReply *reply = qobject_cast<bb::system::InvokeReply *>(sender());
    if (!reply)
        return;
    if (reply->error() == bb::system::InvokeReplyError::None)
        qDebug() << "boot timer:" << (reply->property("on").toBool() ? "registered" : "removed");
    else
        qWarning() << "boot timer: failed," << int(reply->error()) << reply->errorCode();
    reply->deleteLater();
}

bool Settings::storeData(const char *key, const QVariant &value)
{
    const QVariant before = Prefs::data(m_file)[key];
    store(key, value);
    const QVariant now = Prefs::data(m_file)[key];
    if (now == before)
        return false;
    // The hello sends it on connect.
    if (m_engine->connected()) {
        QVariantMap prefs;
        prefs[key] = now;
        m_engine->request("prefs.set", prefs);
    }
    return true;
}

void Settings::setAutoNet(const QString &net)
{
    if (storeData("autoNet", net))
        emit autoNetChanged();
}

void Settings::setAutoPhotos(bool on)
{
    if (storeData("autoPhotos", on))
        emit autoPhotosChanged();
}

void Settings::setAutoVideoMB(int mb)
{
    if (storeData("autoVideoMB", mb))
        emit autoVideoMBChanged();
}

void Settings::setAutoFileMB(int mb)
{
    if (storeData("autoFileMB", mb))
        emit autoFileMBChanged();
}

void Settings::setGalleryPrivate(bool on)
{
    if (storeData("galleryPrivate", on))
        emit galleryPrivateChanged();
}

void Settings::setGalleryGroups(bool on)
{
    if (storeData("galleryGroups", on))
        emit galleryGroupsChanged();
}

void Settings::setGalleryChannels(bool on)
{
    if (storeData("galleryChannels", on))
        emit galleryChannelsChanged();
}

void Settings::setKeepMB(int mb)
{
    if (storeData("keepMB", mb))
        emit keepMBChanged();
}

void Settings::setCacheLimit(int mb)
{
    mb = qBound(64, mb, 512);
    if (mb == cacheLimit())
        return;
    store("cacheLimit", mb);
    // The hello sends it on connect. The engine prunes, since it decodes.
    if (m_engine->connected()) {
        QVariantMap prefs;
        prefs["cacheMB"] = mb;
        m_engine->request("prefs.set", prefs);
    }
    emit cacheLimitChanged();
}

void Settings::setDeliveryMode(const QString &mode)
{
    if (mode == deliveryMode())
        return;
    store("deliveryMode", mode);
    // The hello sends it on connect. The engine works by it while the UI is closed.
    if (m_engine->connected()) {
        QVariantMap prefs;
        prefs["mode"] = mode;
        m_engine->request("prefs.set", prefs);
    }
    emit deliveryModeChanged();
}

void Settings::setNightBatched(bool on)
{
    if (on == nightBatched())
        return;
    store("nightBatched", on);
    if (m_engine->connected()) {
        QVariantMap prefs;
        prefs["nightBatched"] = on;
        m_engine->request("prefs.set", prefs);
    }
    emit nightBatchedChanged();
}

void Settings::setNightFrom(int minutes)
{
    minutes = qBound(0, minutes, 1439);
    if (minutes == nightFrom())
        return;
    store("nightFrom", minutes);
    if (m_engine->connected()) {
        QVariantMap prefs;
        prefs["nightFrom"] = minutes;
        m_engine->request("prefs.set", prefs);
    }
    emit nightFromChanged();
}

void Settings::setNightTo(int minutes)
{
    minutes = qBound(0, minutes, 1439);
    if (minutes == nightTo())
        return;
    store("nightTo", minutes);
    if (m_engine->connected()) {
        QVariantMap prefs;
        prefs["nightTo"] = minutes;
        m_engine->request("prefs.set", prefs);
    }
    emit nightToChanged();
}

void Settings::setTextSize(int size)
{
    size = qBound(0, size, 2);
    if (size == textSize())
        return;
    store("textSize", size);
    emit textSizeChanged();
}

void Settings::setCameraPatchAsked(bool on)
{
    if (on == cameraPatchAsked())
        return;
    store("cameraPatchAsked", on);
    emit cameraPatchAskedChanged();
}

void Settings::setRowsPatchAsked(bool on)
{
    if (on == rowsPatchAsked())
        return;
    store("rowsPatchAsked", on);
    emit rowsPatchAskedChanged();
}

void Settings::setVideoQuality(int quality)
{
    quality = qBound(0, quality, 3);
    if (quality == videoQuality())
        return;
    store("videoQuality", quality);
    emit videoQualityChanged(quality);
}

void Settings::setStickerPlay(int mode)
{
    mode = qBound(0, mode, 2);
    if (mode == stickerPlay())
        return;
    store("stickerPlay", mode);
    Prefs::setStickerPlay(mode);
    emit stickerPlayChanged();
}

void Settings::setStickerSize(int size)
{
    size = qBound(0, size, 2);
    if (size == stickerSize())
        return;
    store("stickerSize", size);
    Prefs::setStickerSize(size);
    emit stickerSizeChanged();
}

void Settings::setCompact(bool on)
{
    if (on == compact())
        return;
    store("compact", on);
    emit compactChanged();
}

void Settings::setRound(bool on)
{
    if (on == round())
        return;
    store("round", on);
    emit roundChanged();
}

void Settings::setDarkGrey(bool on)
{
    if (on == darkGrey())
        return;
    store("darkGrey", on);
    emit darkGreyChanged();
}

void Settings::setCallHints(int count)
{
    count = qMax(0, count);
    if (count == callHints())
        return;
    store("callHints", count);
    emit callHintsChanged();
}

void Settings::setSyncContacts(bool on)
{
    if (on == syncContacts())
        return;
    store("syncContacts", on);
    emit syncContactsChanged();
}

void Settings::setGoogleKey(const QString &key)
{
    if (key == googleKey())
        return;
    store("googleKey", key);
    // The hello sends it on connect.
    if (m_engine->connected()) {
        QVariantMap prefs;
        prefs["googleKey"] = key;
        m_engine->request("prefs.set", prefs);
    }
    emit googleKeyChanged();
}

// All of data/cache/ except upload/ (an upload in progress). Collected first, so nothing is deleted while the iterator
// reads.
static QStringList cacheFiles()
{
    const QString root = QDir::homePath() + "/cache";
    QStringList files;
    QDirIterator it(root, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        if (!path.startsWith(root + "/upload/"))
            files << path;
    }
    return files;
}

qint64 Settings::cacheBytes()
{
    qint64 bytes = 0;
    for (const QString &path : cacheFiles())
        bytes += QFileInfo(path).size();
    return bytes;
}

// Returns the size freed; a file that can't be removed is skipped. On Storage's worker.
qint64 Settings::removeCache()
{
    qint64 freed = 0;
    for (const QString &path : cacheFiles()) {
        const qint64 size = QFileInfo(path).size();
        if (QFile::remove(path))
            freed += size;
    }
    return freed;
}

void Settings::coverStickers(bool covered)
{
    StickerPlayer::setCovered(covered);
}

void Settings::reload()
{
    const int was = theme();
    m_file.sync();
    Prefs::setStickerPlay(stickerPlay());
    Prefs::setStickerSize(stickerSize());
    if (theme() != was)
        applyTheme(); // Dark too: the descriptor's default is only the start's
    emit themeChanged();
    emit enterSendsChanged();
    emit textSizeChanged();
    emit compactChanged();
    emit roundChanged();
    emit darkGreyChanged();
    emit earSensorChanged();
    emit keyboardScrollChanged();
    emit stickerPlayChanged();
    emit stickerSizeChanged();
    emit googleKeyChanged();
}

void Settings::playLogo(QObject *view, int px)
{
    bb::cascades::ImageView *image = qobject_cast<bb::cascades::ImageView *>(view);
    if (!image)
        return;
    const bb::cascades::Image still(QUrl("asset:///images/icon-288.png"));
    if (Prefs::stickerPlay() == 2)
        image->setImage(still);
    else
        StickerPlayer::instance()->play(image, still, QDir::currentPath() + "/app/native/assets/images/welcome.tgs",
                                        false, px);
}

void Settings::forgetRound()
{
    roundClear();
    PreviewMaker::instance()->forget();
}

QString Settings::roundPhoto(const QString &path)
{
    return ::roundPhoto(path);
}

QString Settings::roundPhoto(const QString &path, int size)
{
    return ::roundPhoto(path, size);
}
