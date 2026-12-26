#include <cstring>
#include <bb/cascades/AbstractPane>
#include <bb/cascades/Application>
#include <bb/cascades/QmlDocument>
#include <bb/platform/NotificationDefaultApplicationSettings>
#include <bb/system/ApplicationStartupMode>
#include <bb/system/LocaleHandler>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTextCodec>
#include <QTimer>
#include <QTranslator>
#include <QtDeclarative>
#include <cstdio>
#include <devctl.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/procfs.h>
#include <sys/slog2.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "calls/CallAudio.h"
#include "calls/CallLog.h"
#include "calls/CallVideo.h"
#include "chat/ChatController.h"
#include "chat/TextMenu.h"
#include "chatlist/ChatRows.h"
#include "chatlist/ChatSearch.h"
#include <bb/ApplicationInfo>
#include <bb/device/DisplayInfo>
#include <QDeclarativeContext>
#include "chatlist/ChatListModel.h"
#include "chatlist/ChatPicker.h"
#include "chatlist/FolderEditor.h"
#include "chatlist/FolderLinks.h"
#include "chatlist/Folders.h"
#include "core/ChatsDb.h"
#include "people/ContactBook.h"
#include "people/ContactInfo.h"
#include "people/ContactPicker.h"
#include "stickers/EmojiModel.h"
#include "core/EngineLink.h"
#include "core/HubCard.h"
#include "chat/Invites.h"
#include "location/MapChooser.h"
#include "location/MapPicker.h"
#include "media/MediaOpener.h"
#include "settings/MemoryPatch.h"
#include "cards/MessageCards.h"
#include "core/OpenRequests.h"
#include "account/Privacy.h"
#include "account/Profile.h"
#include "people/Reactors.h"
#include "calls/Proximity.h"
#include "media/QrImage.h"
#include "account/Sessions.h"
#include "settings/Settings.h"
#include "chat/SharedMedia.h"
#include "stickers/StickerGrid.h"
#include "storage/Storage.h"
#include "chatlist/TopicModel.h"

using namespace bb::cascades;

// qDebug and qWarning, QML's errors included, go to the system log (`slog2info -b tengram`) and data/logs/ui.log, which
// outlives the process (the system recycles a closed app's log within minutes).
static slog2_buffer_t logBuffer;
static bool toSlog = false;
// A start whose scene is set later than this (ms) is slow: the address book's first read then waits SlowBookWaitMs.
static const int SlowStartMs = 2000;
static const int SlowBookWaitMs = 15000;
static FILE *logFile = 0;
// "card: " in the Hub card's process, which writes the same ui.log as the app beside it.
static const char *logTag = "";

static void writeLog(QtMsgType type, const char *msg)
{
    // Cascades logs "Invalid scaling method." at every valid ImageView::setScalingMethod(Fill): dropped, each is a write
    // and flush.
    if (strncmp(msg, "Invalid scaling method", 22) == 0)
        return;
    if (toSlog)
        slog2c(logBuffer, 0, type == QtDebugMsg ? SLOG2_INFO : SLOG2_WARNING, msg);
    if (!logFile)
        return;
    timeval now;
    gettimeofday(&now, 0);
    tm local;
    localtime_r(&now.tv_sec, &local);
    char stamp[32];
    strftime(stamp, sizeof stamp, "%b %d %H:%M:%S", &local);
    fprintf(logFile, "%s.%03d %s%s\n", stamp, int(now.tv_usec / 1000), logTag, msg);
    fflush(logFile);
}

static void startLog()
{
    slog2_buffer_set_config_t config = {};
    config.num_buffers = 1;
    config.buffer_set_name = "tengram";
    config.verbosity_level = SLOG2_INFO;
    config.buffer_config[0].buffer_name = "ui";
    config.buffer_config[0].num_pages = 4;
    toSlog = slog2_register(&config, &logBuffer, 0) == 0;
    const QString path = QDir::homePath() + "/logs/ui.log";
    QDir().mkpath(QFileInfo(path).path());
    // ponytail: rotated at start only, so one long run can pass 256 KB.
    if (QFileInfo(path).size() > 256 * 1024) {
        QFile::remove(path + ".1");
        QFile::rename(path, path + ".1");
    }
    logFile = fopen(QFile::encodeName(path).constData(), "a");
    qInstallMsgHandler(writeLog);
    qDebug("UI started, pid %d", int(getpid()));
}

// Milliseconds since the system started this process, -1 when it won't say.
static int sinceLaunch()
{
    procfs_info info;
    const int fd = open("/proc/self/as", O_RDONLY);
    if (fd < 0)
        return -1;
    const int rc = devctl(fd, DCMD_PROC_INFO, &info, sizeof info, 0);
    close(fd);
    if (rc != EOK)
        return -1;
    timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    return int((qint64(now.tv_sec) * 1000000000LL + now.tv_nsec - qint64(info.start_time)) / 1000000);
}

// A QML error otherwise quits the app at start with nothing to show.
static bool loaded(QmlDocument *document, const char *name)
{
    if (!document->hasErrors())
        return true;
    QFileInfo misc("/accounts/1000/shared/misc");
    QFile log((misc.isDir() && misc.isWritable() ? misc.filePath() : QDir::homePath())
              + "/tengram-qml-errors.log");
    if (log.open(QIODevice::WriteOnly | QIODevice::Append)) {
        foreach (const QDeclarativeError &error, document->errors())
            log.write(QString("%1: %2\n").arg(name, error.toString()).toUtf8());
    }
    return false;
}

Q_DECL_EXPORT int main(int argc, char **argv)
{
    const int atMain = sinceLaunch();
    Application app(argc, argv);
    startLog();
    qDebug("ui: main %d ms after launch, the application made at %d ms", atMain, sinceLaunch());
    // Qt 4 reads tr() and C-string literals as Latin-1 unless told.
    QTextCodec::setCodecForTr(QTextCodec::codecForName("UTF-8"));
    QTextCodec::setCodecForCStrings(QTextCodec::codecForName("UTF-8"));
    // Once at start (no live switching); English, the source text, has no .qm. Set before the QML loads. Not
    // applicationDirPath(): that is the launcher's /bin; the bar's folder is app/native under the working directory.
    QTranslator translator;
    const QString language = bb::system::LocaleHandler(bb::system::LocaleType::Messages).locale().name().section('_', 0, 0);
    if (translator.load("tengram_" + language, QDir::currentPath() + "/app/native/assets/translations"))
        app.installTranslator(&translator);
    EngineLink engine(&app);
    engine.setLanguage(language);
    // A chat's Hub item opens this entry point a second time as a card inside the Hub, beside the app or alone (HubCard.h).
    const bool asHubCard = engine.invoker()->startupMode() == bb::system::ApplicationStartupMode::InvokeCard;
    if (asHubCard) {
        logTag = "card: ";
        engine.setHubCard();
    }
    qDebug("ui: started as %s", asHubCard ? "the Hub card" : "the app");
    app.setMenuEnabled(!asHubCard); // a card has no application menu
    // First of all, before the models and QML: the engine comes up while they load.
    engine.start();
    // Before every model: its connectedChanged slot runs first, so the models find chats.db reopened.
    ChatsDbReconnect chatsDbReconnect(&engine, &app);
    Settings settings(&engine, &app);
    // The address book is the app's to read and send.
    ContactBook *book = asHubCard ? 0 : new ContactBook(&engine, &settings, &app);
    ChatListModel chats(&engine, ChatListModel::Chats, &app);
    ChatListModel archivedChats(&engine, ChatListModel::Archived, &app);
    Folders folders(&engine, &app);
    // A call's audio and video links have one owner, the app.
    CallAudio *callAudio = 0;
    CallVideo *callVideo = 0;
    if (!asHubCard) {
        callAudio = new CallAudio(&engine, &app);
        callVideo = new CallVideo(&engine, &app);
        callVideo->setQuality(settings.videoQuality());
        QObject::connect(&settings, SIGNAL(videoQualityChanged(int)), callVideo, SLOT(setQuality(int)));
    }
    Proximity proximity(&app);
    EmojiModel emojis(&app);
    QrImage qr(&app);
    // A Hub account makes instant previews possible but BB10 starts them off, and the LED off: both on by default. apply()
    // leaves what the user changed alone.
    bb::platform::NotificationDefaultApplicationSettings notifyDefaults;
    notifyDefaults.setPreview(bb::platform::NotificationPriorityPolicy::Allow);
    notifyDefaults.setLed(bb::platform::NotificationPolicy::Allow);
    if (notifyDefaults.apply() != bb::platform::NotificationSettingsError::None)
        qWarning() << "notification defaults refused";
    // Before OpenRequests, so an invocation shows the card (ui.state) before it opens the chat, as the app is fullscreen
    // before its page.
    HubCard *hubCard = asHubCard ? new HubCard(&engine, &app) : 0;
    OpenRequests openRequests(engine.invoker(), &app);
    Invites invites(&engine, &app);
    invites.setHandOff(asHubCard);
    // Offered by main.qml when the engine runs under 30 MB.
    MemoryPatch memPatch(&app);
    if (book)
        QObject::connect(&memPatch, SIGNAL(finished(bool)), book, SLOT(send()));
    TextMenu textMenu(&app);
    textMenu.hook();

    // bb.cascades has no Timer.
    qmlRegisterType<QTimer>("tengram", 1, 0, "Timer");
    qmlRegisterType<CallLog>("tengram", 1, 0, "CallLog");
    qmlRegisterType<ChatController>("tengram", 1, 0, "ChatController");
    qmlRegisterType<ChatPicker>("tengram", 1, 0, "ChatPicker");
    qmlRegisterType<ChatRows>("tengram", 1, 0, "ChatRows");
    qmlRegisterType<ChatSearch>("tengram", 1, 0, "ChatSearch");
    qmlRegisterType<ContactInfo>("tengram", 1, 0, "ContactInfo");
    qmlRegisterType<ContactPicker>("tengram", 1, 0, "ContactPicker");
    qmlRegisterType<FolderEditor>("tengram", 1, 0, "FolderEditor");
    qmlRegisterType<FolderLinks>("tengram", 1, 0, "FolderLinks");
    qmlRegisterType<MapChooser>("tengram", 1, 0, "MapChooser");
    qmlRegisterType<MapPicker>("tengram", 1, 0, "MapPicker");
    qmlRegisterType<MediaOpener>("tengram", 1, 0, "MediaOpener");
    qmlRegisterType<MessageCards>("tengram", 1, 0, "MessageCards");
    qmlRegisterType<Privacy>("tengram", 1, 0, "Privacy");
    qmlRegisterType<Profile>("tengram", 1, 0, "Profile");
    qmlRegisterType<Reactors>("tengram", 1, 0, "Reactors");
    qmlRegisterType<Sessions>("tengram", 1, 0, "Sessions");
    qmlRegisterType<SharedMedia>("tengram", 1, 0, "SharedMedia");
    qmlRegisterType<StickerGrid>("tengram", 1, 0, "StickerGrid");
    qmlRegisterType<Storage>("tengram", 1, 0, "Storage");
    qmlRegisterType<TopicModel>("tengram", 1, 0, "TopicModel");
    engine.awaitLink();
    qDebug("ui: link %s at %d ms", engine.connected() ? "up" : "not up yet", sinceLaunch());
    // The card's root is one chat's pane (HubChat.qml), not the app's.
    const char *rootQml = asHubCard ? "HubChat.qml" : "main.qml";
    QmlDocument *document = QmlDocument::create(QString("asset:///") + rootQml).parent(&app);
    if (!loaded(document, rootQml))
        return 1;
    document->setContextProperty("engine", &engine);
    document->setContextProperty("chats", &chats);
    document->setContextProperty("archivedChats", &archivedChats);
    document->setContextProperty("folders", &folders);
    if (asHubCard) {
        document->setContextProperty("hubCard", hubCard);
    } else {
        document->setContextProperty("callAudio", callAudio);
        document->setContextProperty("callVideo", callVideo);
    }
    // versionNumber.buildId, from the .bar.
    document->documentContext()->setContextProperty("appVersion", bb::ApplicationInfo().version());
    // The pages' px(): a 720 px stage scaled to the screen's width.
    document->documentContext()->setContextProperty("screenWidth", bb::device::DisplayInfo().pixelSize().width());
    // How far a tall screen (the Z10's 1280) runs above that stage.
    document->documentContext()->setContextProperty("screenHeight", bb::device::DisplayInfo().pixelSize().height());
    document->setContextProperty("proximity", &proximity);
    document->setContextProperty("emojis", &emojis);
    document->setContextProperty("qr", &qr);
    document->setContextProperty("settings", &settings);
    document->setContextProperty("openRequests", &openRequests);
    document->setContextProperty("invites", &invites);
    document->setContextProperty("memPatch", &memPatch);
    document->setContextProperty("textMenu", &textMenu);
    // Region and language ("IT", "it"): the linking page's first country, and the language of country names.
    QVariantMap phoneLocale;
    phoneLocale["region"] = bb::system::LocaleHandler(bb::system::LocaleType::Region).locale().name().section('_', 1, 1);
    phoneLocale["language"] = bb::system::LocaleHandler(bb::system::LocaleType::Messages).locale().name().section('_', 0, 0);
    document->documentContext()->setContextProperty("phoneLocale", phoneLocale);
    AbstractPane *root = document->createRootObject<AbstractPane>();
    if (!root)
        return 1;
    app.setScene(root);
    const int sceneAt = sinceLaunch();
    qDebug("ui: scene set at %d ms", sceneAt);
    // The address book's first read runs the contacts service at a higher priority than the UI thread and stalled it on a
    // slow start: such a start reads the book once things settle.
    // ponytail: SlowStartMs comes from two starts through the launcher; reset it from ui.log's "scene set" lines if a
    // "stalled" line follows a start it let through.
    const bool slow = sceneAt > SlowStartMs;
    if (slow)
        qDebug("ui: a slow start, the contact book waits %d s", SlowBookWaitMs / 1000);
    if (book)
        book->readAfter(slow ? SlowBookWaitMs : 2000);
    const int status = Application::exec();
    // As the stack objects they were: gone before the engine link they use.
    delete hubCard;
    delete callVideo;
    delete callAudio;
    delete book;
    return status;
}
