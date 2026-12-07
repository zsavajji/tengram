#include "core/EngineLink.h"

#include "settings/Settings.h"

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

// The wait before the next try at reaching the engine. A background app can't invoke, so while
// the engine was down a try every 500 ms kept the phone busy for 18 hours (Q10, 2026-11-03: 55,560
// refused STARTs). Each refusal doubles the wait, and coming back to fullscreen retries at once.
static const int RetryMinMs = 500;
static const int RetryMaxMs = 60000;
// The stall detector (the user's 5 s freeze, 2026-11-19): a beat every BeatMs while the app is in front; one that comes
// more than StallMs late means the UI thread was busy that long, and ui.log says so with the time.
// ponytail: a diagnostic, two wake-ups a second while the screen is on anyway; remove once the freezes are found.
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
    , m_fullscreen(true) // the app opens fullscreen
{
    // Qt 4.8's QElapsedTimer has no constructor: left alone it holds stack garbage, which can
    // read as "a START went out just now" on every retry, and the engine never starts (Q10,
    // 2026-10-31: stuck on "Starting…" until the app was reopened).
    m_invokedAt.invalidate();
    m_linked = QSettings(QDir::homePath() + "/settings.ini", QSettings::IniFormat).value("linked").toBool();
    m_retry.setSingleShot(true);
    connect(&m_retry, SIGNAL(timeout()), this, SLOT(tryConnect()));
    connect(&m_socket, SIGNAL(connected()), this, SLOT(socketConnected()));
    connect(&m_socket, SIGNAL(readyRead()), this, SLOT(readLines()));
    // One loss can fire both; lost() copes.
    connect(&m_socket, SIGNAL(disconnected()), this, SLOT(lost()));
    connect(&m_socket, SIGNAL(error(QAbstractSocket::SocketError)), this, SLOT(lost()));
    connect(&m_beat, SIGNAL(timeout()), this, SLOT(beat()));
    m_beat.start(BeatMs);
    m_beatAt.start();
}

// The socket is a member: its destructor aborts a live connection and emits disconnected(),
// which would reach lost() after m_retry is already gone.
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
    // Each of these can fire twice for one change; setFullscreen acts only on a change.
    bb::cascades::Application *app = bb::cascades::Application::instance();
    connect(app, SIGNAL(fullscreen()), this, SLOT(onFullscreen()));
    connect(app, SIGNAL(thumbnail()), this, SLOT(onNotFullscreen()));
    connect(app, SIGNAL(invisible()), this, SLOT(onNotFullscreen()));
    tryConnect();
}

// The socket's connect, the hello and its reply otherwise run in the event loop, which starts only after the QML is
// built: the link came 0.7 s after the first screen, and a call that opened the app showed the chat list first (Q10,
// 2026-11-19). Over loopback a running engine answers in a few ms, so this waits for it, 300 ms at most: the link, and a
// live call's event that follows the hello's reply, are known when the QML reads them. A stopped engine (no port, or
// a refused connect) costs nothing: the usual retries go on.
void EngineLink::awaitLink()
{
    if (m_port == 0 || !m_socket.waitForConnected(150))
        return;
    QElapsedTimer waited;
    waited.start();
    while (!m_connected && waited.elapsed() < 300 && m_socket.state() == QAbstractSocket::ConnectedState)
        m_socket.waitForReadyRead(300 - int(waited.elapsed())); // readLines() runs from it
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
    beat(); // a stall that ends with leaving the app is still told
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

// openChat counts only while fullscreen: the notifier must speak up for a chat that's open but
// minimised. Skipped while down, and before linking, when the engine refuses it (unlinked) and
// that failure would hide the linking page's own; the hello and the link turning ready send it.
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
    // Resets a socket left by the last try.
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
    // A START that reaches an engine still exiting is lost (2.2: about 0.5 s), so another goes
    // soon; a spare one is harmless.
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

// A ringing call brings the app to the front, as the phone's own calls come (the user, 2026-11-19). The engine can't:
// the navigator refuses a headless service's invoke of an app ("target of different type"), so the app invokes itself.
// The uri names the call's Hub item, so OpenRequests opens the chat under the call sheet. A closed app is opened by a
// tap on the Hub's banner.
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
                    // The engine says `live` after hello only when it shares something: none until it does.
                    if (!m_sharing.isEmpty())
                        setSharing(QVariantList());
                    setLink(map["result"].toMap());
                    emit connectedChanged();
                    sendUiState(); // a restart loses this device's availability
                    // The engine notifies while the UI is closed, so it keeps this itself.
                    QVariantMap prefs;
                    QSettings file(QDir::homePath() + "/settings.ini", QSettings::IniFormat);
                    prefs["notifyPreview"] = file.value("notifyPreview", true).toBool();
                    prefs["hubDeleteChat"] = file.value("hubDeleteChat", false).toBool();
                    // Data and storage: automatic download, the gallery copy, the media kept (Settings::dataPrefs).
                    prefs.unite(Settings::dataPrefs(file));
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
            else if (ev == "media.progress")
                emit mediaProgress(map["chat"].toString(), map["id"].toString(), map["done"].toLongLong(),
                                   map["size"].toLongLong(), map["up"].toBool());
        }
    }
}

void EngineLink::setLink(const QVariantMap &link)
{
    m_link = link;
    // "linking" passes: the engine says it at every start while TDLib opens (and during a login step), so it keeps
    // what was known. Taken as "not linked" it swapped the chat list for the linking page's "Starting…" at every
    // engine restart (the user, 2026-11-17). Only a state that asks for a login unlinks.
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
    // The socket's disconnected() and error() can both fire for one loss.
    if (m_retry.isActive())
        return;
    if (m_connected) {
        m_connected = false;
        emit connectedChanged();
        qDebug() << "engine: link lost";
        // The engine hangs a call up when its link goes; no `ended` event can follow.
        if (!m_call.isEmpty() && m_call["state"].toString() != "ended") {
            m_call["state"] = "ended";
            m_call["reason"] = "offline";
            emit callChanged();
        }
        // Our live locations are the next engine's to tell: it sends `live` after hello when it has any.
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
    // The m_link stays as it was: the next hello replaces it, so the UI doesn't flash back to
    // the linking page during a restart.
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
    // The pages bound to it act now (bindings follow a NOTIFY at once); the second change leaves nothing for a later page.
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

// QML hands every number over as a double, which JsonDataAccess doesn't write as a plain
// integer, and the engine's integer fields refuse anything else: the 8-hour mute's unix time
// never took (Q10, 0.0.1.87). Whole numbers go as integers.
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
    // JsonDataAccess may write indented JSON. JSON escapes newlines inside strings, so a raw one
    // can only be layout: dropping them keeps one object per line, as the engine's framing needs.
    buf.replace('\n', "");
    buf.replace('\r', "");
    buf.append('\n');
    m_socket.write(buf);
}
