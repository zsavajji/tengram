#include "core/EngineLink.h"
#include "core/Prefs.h"


#include <bb/cascades/Application>
#include <bb/data/JsonDataAccess>
#include <bb/system/InvokeRequest>
#include <bb/system/InvokeTargetReply>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QSettings>

using namespace bb::data;
using namespace bb::system;

// A background app can't invoke, so retries back off: each refusal doubles the wait; returning to fullscreen retries at
// once.
static const int RetryMinMs = 500;
static const int RetryMaxMs = 60000;
// Stall detector: a beat later than StallMs means the UI thread was busy; ui.log records it.
// ponytail: a diagnostic with two wake-ups a second; remove once the freezes are found.
static const int BeatMs = 500;
static const int StallMs = 1000;

EngineLink::EngineLink(QObject *parent)
    : QObject(parent)
    , m_retryDelay(RetryMinMs)
    , m_invoker(new InvokeManager(this))
    , m_port(0)
    , m_counter(0)
    , m_connected(false)
    , m_conn("offline")
    , m_fresh(false)
    , m_sharingRevision(0)
    , m_fullscreen(true)
{
    // Qt 4.8's QElapsedTimer has no constructor: unset it holds garbage that can read as a recent START.
    m_invokedAt.invalidate();
    m_linked = QSettings(QDir::homePath() + "/settings.ini", QSettings::IniFormat).value("linked").toBool();
    m_retry.setSingleShot(true);
    connect(&m_retry, SIGNAL(timeout()), this, SLOT(tryConnect()));
    connect(&m_socket, SIGNAL(connected()), this, SLOT(socketConnected()));
    connect(&m_socket, SIGNAL(readyRead()), this, SLOT(readLines()));
    connect(&m_socket, SIGNAL(disconnected()), this, SLOT(lost()));
    connect(&m_socket, SIGNAL(error(QAbstractSocket::SocketError)), this, SLOT(lost()));
    connect(&m_beat, SIGNAL(timeout()), this, SLOT(beat()));
    m_beat.start(BeatMs);
    m_beatAt.start();
}

// The socket's destructor emits disconnected(), which would reach lost() after m_retry is gone.
EngineLink::~EngineLink()
{
    m_socket.disconnect(this);
}

bool EngineLink::connected() const { return m_connected; }
QVariantMap EngineLink::link() const { return m_link; }
QString EngineLink::conn() const { return m_conn; }
bool EngineLink::linked() const { return m_linked; }
QVariantMap EngineLink::failure() const { return m_failure; }
QVariantMap EngineLink::call() const { return m_call; }

QVariantMap EngineLink::sharingIn(const QString &chat) const
{
    foreach (const QVariant &v, m_sharing) {
        const QVariantMap item = v.toMap();
        if (item.value("chat").toString() == chat)
            return item;
    }
    return QVariantMap();
}

void EngineLink::setSharing(const QVariantList &items)
{
    m_sharing = items;
    ++m_sharingRevision;
    emit sharingChanged();
}

bool EngineLink::fullscreen() const { return m_fullscreen; }
QString EngineLink::openChat() const { return m_openChat; }

void EngineLink::start()
{
    // Each can fire twice for one change; setFullscreen acts only on a change.
    bb::cascades::Application *app = bb::cascades::Application::instance();
    connect(app, SIGNAL(fullscreen()), this, SLOT(onFullscreen()));
    connect(app, SIGNAL(thumbnail()), this, SLOT(onNotFullscreen()));
    connect(app, SIGNAL(invisible()), this, SLOT(onNotFullscreen()));
    tryConnect();
}

// Otherwise the hello runs after the QML is built and the first screen shows without the link.
void EngineLink::awaitLink()
{
    if (m_port == 0 || !m_socket.waitForConnected(150))
        return;
    QElapsedTimer waited;
    waited.start();
    while (!m_connected && waited.elapsed() < 300 && m_socket.state() == QAbstractSocket::ConnectedState)
        m_socket.waitForReadyRead(300 - int(waited.elapsed()));
}

void EngineLink::onFullscreen()
{
    setFullscreen(true);
    m_retryDelay = RetryMinMs;
    if (m_retry.isActive()) {
        m_retry.stop();
        tryConnect();
    }
}

void EngineLink::onNotFullscreen() { setFullscreen(false); }

void EngineLink::beat()
{
    if (!m_beat.isActive())
        return;
    const qint64 late = m_beatAt.restart() - BeatMs;
    if (late > StallMs)
        qDebug("ui: stalled %lld ms", late);
}

void EngineLink::setFullscreen(bool on)
{
    if (on == m_fullscreen)
        return;
    beat();
    m_fullscreen = on;
    if (on) {
        m_beat.start(BeatMs);
        m_beatAt.restart();
    } else {
        m_beat.stop();
    }
    sendUiState();
    emit fullscreenChanged();
}

void EngineLink::setOpenChat(const QString &jid)
{
    if (jid == m_openChat)
        return;
    m_openChat = jid;
    sendUiState();
}

// openChat counts only while fullscreen. Skipped while down or unlinked: the engine refuses it and the failure would hide
// the linking page's own.
void EngineLink::sendUiState()
{
    if (!m_connected || !m_linked)
        return;
    QVariantMap args;
    args["fullscreen"] = m_fullscreen;
    args["openChat"] = m_fullscreen ? m_openChat : QString();
    request("ui.state", args);
}

void EngineLink::tryConnect()
{
    m_socket.abort();
    int port = 0;
    QFile file(QDir::homePath() + "/engine.json");
    if (file.open(QIODevice::ReadOnly)) {
        JsonDataAccess json;
        const QVariant doc = json.loadFromBuffer(file.readAll());
        if (!json.hasError() && doc.type() == QVariant::Map) {
            const QVariantMap map = doc.toMap();
            port = map["port"].toInt();
            m_token = map["token"].toString();
        }
    }
    m_port = port;
    if (port == 0) {
        startEngine();
        m_retry.start(m_retryDelay);
        return;
    }
    m_socket.connectToHost(QHostAddress(QHostAddress::LocalHost), port);
}

void EngineLink::socketConnected()
{
    m_helloId = QString::number(++m_counter);
    QVariantMap hello;
    hello["@"] = m_helloId;
    hello["cmd"] = "hello";
    hello["token"] = m_token;
    hello["proto"] = 1;
    send(hello);
}

void EngineLink::startEngine()
{
    // A START that reaches an engine still exiting is lost, so another goes soon.
    if (m_invokedAt.isValid() && m_invokedAt.elapsed() < 1000)
        return;
    InvokeRequest request;
    request.setTarget("com.zsavajji.tengram.service");
    request.setAction("com.zsavajji.tengram.START");
    InvokeTargetReply *reply = m_invoker->invoke(request);
    m_invokedAt.start();
    qDebug() << "engine: START sent";
    if (!reply) {
        qWarning() << "engine: no reply from the system to START";
        return;
    }
    reply->setParent(this);
    connect(reply, SIGNAL(finished()), this, SLOT(invokeFinished()));
}

// The engine can't bring the app to the front (the navigator refuses a headless service's invoke), so the app invokes
// itself.
void EngineLink::toFront(const QString &chat)
{
    InvokeRequest request;
    request.setTarget("com.zsavajji.tengram");
    request.setAction("bb.action.OPEN");
    request.setMimeType("application/vnd.zsavajji.tengram.chat");
    request.setUri("pim:call_chat_" + chat);
    InvokeTargetReply *reply = m_invoker->invoke(request);
    qDebug() << "call: to the front" << (reply ? "asked" : "refused");
    if (reply) {
        reply->setParent(this);
        connect(reply, SIGNAL(finished()), reply, SLOT(deleteLater()));
    }
}

void EngineLink::invokeFinished()
{
    InvokeTargetReply *reply = qobject_cast<InvokeTargetReply *>(sender());
    if (!reply)
        return;
    if (reply->error() != InvokeReplyError::None) {
        qWarning() << "engine: START failed, error" << reply->error();
        m_retryDelay = qMin(m_retryDelay * 2, RetryMaxMs);
    }
    reply->deleteLater();
}

void EngineLink::readLines()
{
    while (m_socket.canReadLine()) {
        const QByteArray line = m_socket.readLine();
        JsonDataAccess json;
        const QVariant doc = json.loadFromBuffer(line);
        if (json.hasError() || doc.type() != QVariant::Map)
            continue;
        const QVariantMap map = doc.toMap();
        if (map.contains("@")) {
            const QString id = map["@"].toString();
            const bool ok = map["ok"].toBool();
            const QVariantMap error = map["error"].toMap();
            if (id == m_helloId) {
                if (ok) {
                    m_connected = true;
                    m_invokedAt.invalidate();
                    m_retryDelay = RetryMinMs;
                    if (!m_sharing.isEmpty())
                        setSharing(QVariantList());
                    setLink(map["result"].toMap());
                    emit connectedChanged();
                    sendUiState();
                    // The engine notifies while the UI is closed, so it keeps this itself.
                    QVariantMap prefs;
                    QSettings file(QDir::homePath() + "/settings.ini", QSettings::IniFormat);
                    prefs["notifyPreview"] = file.value("notifyPreview", true).toBool();
                    prefs["hubDeleteChat"] = file.value("hubDeleteChat", false).toBool();
                    prefs.unite(Prefs::data(file));
                    prefs["language"] = m_language;
                    prefs["googleKey"] = file.value("googleKey").toString();
                    prefs["cacheMB"] = qBound(64, file.value("cacheLimit", 64).toInt(), 512);
                    prefs["mode"] = file.value("deliveryMode", "auto").toString();
                    request("prefs.set", prefs);
                    qDebug() << "engine: connected, link" << m_link["state"].toString()
                             << ", conn" << m_conn;
                } else {
                    qWarning() << "engine: hello refused:" << error["code"].toString()
                               << error["message"].toString();
                    m_socket.abort();
                    lost();
                    return;
                }
            } else {
                const QString cmd = m_pending.take(id);
                const bool quiet = m_quiet.remove(id);
                if (!ok)
                    emit failed(id, cmd, error["code"].toString());
                if (!ok && quiet)
                    qWarning() << "engine:" << cmd << "failed:" << error["code"].toString()
                               << error["message"].toString();
                else if (!ok)
                    fail(cmd, error["code"].toString(), error["message"].toString());
                else
                    emit replied(id, cmd, map["result"]);
            }
        } else if (map.contains("ev")) {
            const QString ev = map["ev"].toString();
            if (ev == "link")
                setLink(map);
            else if (ev == "conn")
                setConn(map["state"].toString());
            else if (ev == "chats")
                emit chatsChanged(map["jids"].toStringList());
            else if (ev == "msgs")
                emit msgsChanged(map["chat"].toString(), map["ids"].toStringList());
            else if (ev == "topics")
                emit topicsChanged(map["chat"].toString());
            else if (ev == "folders")
                emit foldersChanged();
            else if (ev == "stories")
                emit storiesChanged();
            else if (ev == "storyviews")
                emit storyViewsChanged();
            else if (ev == "storyop")
                emit storyOp(map["cmd"].toString(), map["id"].toString(), map["ok"].toBool());
            else if (ev == "typing")
                emit typing(map["chat"].toString(), map["who"].toString(), map["on"].toBool(),
                            map["voice"].toBool(), map["topic"].toInt());
            else if (ev == "call") {
                m_call = map;
                m_call.remove("ev");
                emit callChanged();
                if (map["state"].toString() == "ringing" && !fullscreen())
                    toFront(map["chat"].toString());
            } else if (ev == "live")
                setSharing(map["items"].toList());
            else if (ev == "presence")
                emit presence(map["chat"].toString(), map["online"].toBool(),
                              map["lastSeen"].toLongLong());
            else if (ev == "photo")
                emit photo(map["jid"].toString(), map["photo"].toString());
            else if (ev == "bot")
                emit botEvent(map);
            else if (ev == "keyboard")
                emit keyboardEvent(map);
            else if (ev == "inline.thumb")
                emit inlineThumb(map["query"].toString(), map["id"].toString(), map["path"].toString());
            else if (ev == "media.progress")
                emit mediaProgress(map["chat"].toString(), map["id"].toString(), map["done"].toLongLong(),
                                   map["size"].toLongLong(), map["up"].toBool());
        }
    }
}

void EngineLink::setLink(const QVariantMap &link)
{
    m_link = link;
    // "linking" keeps what was known: the engine says it at every start. Only a state that asks for a login unlinks.
    const QString state = link["state"].toString();
    const bool linked = state == "ready" || (state == "linking" && m_linked);
    if (linked != m_linked) {
        m_linked = linked;
        QSettings settings(QDir::homePath() + "/settings.ini", QSettings::IniFormat);
        settings.setValue("linked", linked);
        settings.sync();
        emit linkedChanged();
        sendUiState();
    }
    emit linkChanged();
    setConn(link["conn"].toString());
}

void EngineLink::setConn(const QString &conn)
{
    if (conn == m_conn)
        return;
    m_conn = conn;
    emit connChanged();
}

void EngineLink::lost()
{
    if (m_retry.isActive())
        return;
    if (m_connected) {
        m_connected = false;
        emit connectedChanged();
        qDebug() << "engine: link lost";
        // The engine hangs a call up when its link goes; no `ended` event follows.
        if (!m_call.isEmpty() && m_call["state"].toString() != "ended") {
            m_call["state"] = "ended";
            m_call["reason"] = "offline";
            emit callChanged();
        }
        if (!m_sharing.isEmpty())
            setSharing(QVariantList());
    }
    const QHash<QString, QString> pending = m_pending;
    m_pending.clear();
    for (QHash<QString, QString>::const_iterator it = pending.begin(); it != pending.end(); ++it) {
        emit failed(it.key(), it.value(), "no_engine");
        if (!m_quiet.contains(it.key()))
            fail(it.value(), "no_engine", tr("The engine isn't running."));
    }
    m_quiet.clear();
    setConn("offline");
    // m_link stays: the next hello replaces it, so the linking page doesn't flash during a restart.
    startEngine();
    m_retry.start(m_retryDelay);
}

void EngineLink::fail(const QString &cmd, const QString &code, const QString &message)
{
    qWarning() << "engine:" << cmd << "failed:" << code << message;
    m_failure.clear();
    m_failure["cmd"] = cmd;
    m_failure["code"] = code;
    m_failure["message"] = message;
    emit failureChanged();
    m_fresh = true;
    emit freshFailureChanged();
    m_fresh = false;
    emit freshFailureChanged();
}

QString EngineLink::request(const QString &cmd, const QVariantMap &args)
{
    if (m_failure.value("cmd").toString() == cmd) {
        m_failure.clear();
        emit failureChanged();
    }
    if (!m_connected) {
        fail(cmd, "no_engine", tr("The engine isn't running."));
        return QString();
    }
    return post(cmd, args);
}

QString EngineLink::requestQuiet(const QString &cmd, const QVariantMap &args)
{
    if (!m_connected)
        return QString();
    const QString id = post(cmd, args);
    m_quiet.insert(id);
    return id;
}

QString EngineLink::post(const QString &cmd, const QVariantMap &args)
{
    QVariantMap map = args;
    const QString id = QString::number(++m_counter);
    map["@"] = id;
    map["cmd"] = cmd;
    m_pending.insert(id, cmd);
    send(map);
    return id;
}

// QML numbers are doubles, which JsonDataAccess doesn't write as integers; the engine's integer fields refuse them.
static QVariant wholeNumbers(const QVariant &v)
{
    if (v.type() == QVariant::Double) {
        const double d = v.toDouble();
        if (qAbs(d) < 9e15 && d == double(qlonglong(d)))
            return QVariant(qlonglong(d));
    } else if (v.type() == QVariant::Map) {
        QVariantMap m = v.toMap();
        for (QVariantMap::iterator it = m.begin(); it != m.end(); ++it)
            it.value() = wholeNumbers(it.value());
        return m;
    } else if (v.type() == QVariant::List) {
        QVariantList l = v.toList();
        for (int i = 0; i < l.size(); ++i)
            l[i] = wholeNumbers(l[i]);
        return l;
    }
    return v;
}

void EngineLink::send(const QVariantMap &map)
{
    QByteArray buf;
    JsonDataAccess json;
    json.saveToBuffer(wholeNumbers(map), &buf);
    // JsonDataAccess may indent; JSON escapes newlines in strings, so a raw one is layout. One object per line is the
    // framing.
    buf.replace('\n', "");
    buf.replace('\r', "");
    buf.append('\n');
    m_socket.write(buf);
}
