#include "calls/CallVideo.h"

#include "core/EngineLink.h"
#include "core/LinkIo.h"

#include <bb/cascades/Application>
#include <bb/cascades/Window>
#include <errno.h>
#include <sys/neutrino.h>
#include <sys/syspage.h>
#include <time.h>
#include <signal.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <QCoreApplication>
#include <QDebug>
#include <QElapsedTimer>
#include <QEvent>
#include <QMetaObject>
#include <QMutexLocker>

// A wrong size or frame rate costs the decoder a 270 ms output reconfiguration, so it gets the peer's numbers: Width and Height
// are the decoder's and window's, Fps the peer's. Our camera's size is the step's (Steps).
static const int Width = 640, Height = 480;
static const int Fps = 15;
// 15 fps at the lowest step, where 30 would halve each frame's bits.
static const int CameraFps = 30, LowStepFps = 15;
// Our IDR interval, also the longest a lost frame shows when the peer doesn't ask for one.
static const int KeyframeSeconds = 4;
static const int MaxUnit = 256 * 1024;

// A record is a 16-byte little-endian header and the payload; a longer one ends the link.
static const int HeaderBytes = 16;
static const quint32 MaxRecord = 1 << 20;

static const int PollMs = 20;
static const int RetryMs = 3000;
static const int TickMs = 500;

// Our camera follows WebRTC's target bit rate (the engine's type-3 record) in resolution steps. floorBps: below it for
// StepDownMs, Auto steps down. enterBps: the target Auto needs for StepUpMs to step up into this step (under tgcalls' 1024
// kbit/s cap and WebRTC's cap for the size below). capBps: the most the camera is set to at this step.
struct Step
{
    int width, height;
    int capBps, floorBps, enterBps;
};
static const Step Steps[] = {
    { 1280, 720, 1000000, 700000, 850000 },
    { 640, 480, 600000, 250000, 400000 },
    { 320, 240, 300000, 0, 0 },
};
static const int StepCount = 3;
// Automatic starts with the smallest and climbs when the target allows it: a large picture at once took the voice's packets with it
// (HyperBerry on the Classic, 2026-12-22).
static const int StartStep = 2;
static const int StepDownMs = 2000;
static const int StepUpMs = 4000;
static const int StepHoldMs = 8000;
static const int MinBitrate = 100000;
static const int StartBitrate = 160000; // until the first target
static const int KeyframeEveryMs = 1000; // the peer asks again until one arrives, and each is a burst
static const int RateEveryMs = 2000;
static const int RatePercent = 15;
// The camera starts a size at CameraFps and drops to LowStepFps, for the rest of the call, once the phone has had less than
// IdleLeast % of its cores idle for LoadTimes looks in a row: the voice driver ran late then (HyperBerry on the Classic,
// 2026-12-24, 640x480@30). A few busy seconds, while the phone checks its mail, do no harm.
static const int LoadMs = 2000, LoadTimes = 3, IdleLeast = 10;
// The largest step Automatic takes in a call that has dropped to LowStepFps: 1280x720 came 2 s after it, one more restart of the
// camera on a phone just found too busy (Classic, 2026-12-24).
static const int BusyStep = 1;
static const int SummaryTicks = 20;

static void putLe(char *p, quint64 v, int bytes)
{
    for (int i = 0; i < bytes; i++)
        p[i] = char(v >> (8 * i));
}

static quint64 getLe(const char *p, int bytes)
{
    quint64 v = 0;
    for (int i = bytes - 1; i >= 0; i--)
        v = (v << 8) | (unsigned char)p[i];
    return v;
}

CallVideo::CallVideo(EngineLink *engine, QObject *parent)
    : QObject(parent)
    , m_engine(engine)
    , m_encoder(this)
    , m_reader(this, false)
    , m_camera(this, true)
    , m_timer(this)
    , m_fd(-1)
    , m_running(false)
    , m_wide(false)
    , m_picW(0)
    , m_picH(0)
    , m_ticks(0)
{
    m_front = 1;
    m_quality = 0;
    m_targetBps = 0;
    m_step = StartStep;
    m_cameraBps = 0;
    m_timer.setInterval(TickMs);
    connect(&m_timer, SIGNAL(timeout()), SLOT(tick()));
}

CallVideo::~CallVideo()
{
    stop();
}

void CallVideo::Worker::run()
{
    if (m_camera)
        m_owner->cameraLoop();
    else
        m_owner->readLoop();
}

void CallVideo::setSending(bool on)
{
    if (sending() == on)
        return;
    m_sending = on ? 1 : 0;
    emit sendingChanged();
}

void CallVideo::setFront(bool on)
{
    if (front() == on)
        return;
    m_front = on ? 1 : 0;
    emit frontChanged();
}

void CallVideo::setQuality(int quality)
{
    quality = qBound(0, quality, 3);
    if (this->quality() == quality)
        return;
    m_quality = quality;
    emit qualityChanged();
}

void CallVideo::setWide(bool on)
{
    if (m_wide == on)
        return;
    m_wide = on;
    emit wideChanged();
}

void CallVideo::setRunning(bool on)
{
    if (m_running == on)
        return;
    m_running = on;
    if (on) {
        m_ticks = 0;
        m_recordsIn = 0;
        for (int i = 0; i < Tiles; i++)
            m_tile[i].refused = 0;
        m_timer.start();
    } else {
        m_timer.stop();
    }
    emit runningChanged();
}

void CallVideo::start(const QString &callId, const QStringList &remoteWindowIds, const QString &viewfinderWindowId)
{
    stop();
    signal(SIGPIPE, SIG_IGN);
    const bb::cascades::Window *main = bb::cascades::Application::instance()->mainWindow();
    for (int i = 0; i < Tiles; i++) {
        Tile &t = m_tile[i];
        t.state = Tile::Idle;
        t.hasWindow = main && i < remoteWindowIds.size() && t.window.create(remoteWindowIds.at(i), Width, Height, false, false);
        if (!t.hasWindow && i > 0)
            qWarning("call video: the window for tile %d could not be made", i);
    }
    if (!m_tile[0].hasWindow) {
        qWarning("call video: the window for the peer's picture could not be made");
        stop();
        return;
    }
    m_group = main->groupId().toUtf8();
    m_viewfinderId = viewfinderWindowId.toUtf8();
    m_callId = callId;
    m_stopping = 0;
    m_linked = 0;
    m_keyframeWanted = 0;
    m_targetBps = 0;
    setWide(false); // until the camera says
    m_reader.start();
    m_camera.start();
}

void CallVideo::stop()
{
    m_stopping = 1;
    {
        QMutexLocker lock(&m_fdLock);
        if (m_fd >= 0)
            ::shutdown(m_fd, SHUT_RDWR);
    }
    m_reader.wait();
    m_camera.wait();
    for (int i = 0; i < Tiles; i++) {
        m_tile[i].decoder.close();
        m_tile[i].window.destroy();
        m_tile[i].hasWindow = false;
    }
    // A stale "running" must not arrive after this.
    QCoreApplication::removePostedEvents(this, QEvent::MetaCall);
    setRunning(false);
    if (m_picW || m_picH) {
        m_picW = m_picH = 0;
        emit pictureChanged();
    }
}

void CallVideo::tick()
{
    int w = 0, h = 0;
    m_tile[0].window.pictureSize(&w, &h);
    if (w != m_picW || h != m_picH) {
        m_picW = w;
        m_picH = h;
        emit pictureChanged();
    }
    if (++m_ticks % SummaryTicks == 0)
        summarize();
}

void CallVideo::summarize()
{
    CameraEncoder::Stats e;
    memset(&e, 0, sizeof e);
    if (m_encoder.isRunning())
        e = m_encoder.stats();
    for (int i = 0; i < Tiles; i++) {
        VideoDecoder &decoder = m_tile[i].decoder;
        if (i > 0 && !decoder.isOpen())
            continue;
        VideoDecoder::Stats d;
        memset(&d, 0, sizeof d);
        if (decoder.isOpen()) {
            d = decoder.stats();
            decoder.resetStats();
        }
        qDebug("call video: encoder %.1f fps %.0f kbit/s %d keyframes (step %d, target %d kbit/s, camera set %d kbit/s) "
               "| link in %d records | tile %d decoder in %d out %d "
               "(%d refused), latency mean %.1f max %.1f ms | cpu %.0f%% of a core (whole process)",
               e.wallMs > 0 ? e.frames * 1000.0 / e.wallMs : 0, e.wallMs > 0 ? e.bytes * 8 / e.wallMs : 0, e.keyframes,
               int(m_step), int(m_targetBps) / 1000, int(m_cameraBps) / 1000, int(m_recordsIn), i, d.framesIn, d.framesOut, int(m_tile[i].refused), d.latencyMeanMs, d.latencyMaxMs,
               d.wallMs > 0 ? 100 * d.cpuMs / d.wallMs : 0);
        m_tile[i].refused = 0;
    }
    if (m_encoder.isRunning())
        m_encoder.resetStats();
    m_recordsIn = 0;
}

// m_fd is set at once so stop() can shut it down while it waits.
bool CallVideo::openLink()
{
    const int port = m_engine->port();
    if (port <= 0) {
        qWarning("call video: the engine's port is unknown");
        return false;
    }
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        qWarning("call video: socket failed, errno %d", errno);
        return false;
    }
    {
        QMutexLocker lock(&m_fdLock);
        m_fd = fd;
    }
    if (m_stopping)
        return false;
    if (!LinkIo::connectLoopback(fd, port)) {
        qWarning("call video: connect failed, errno %d", errno);
        return false;
    }
    return LinkIo::hello(fd, m_engine->token(), "v", "video", m_callId, "call video");
}

void CallVideo::closeLink()
{
    {
        QMutexLocker lock(&m_fdLock);
        if (m_fd >= 0)
            ::shutdown(m_fd, SHUT_RDWR);
    }
    QMutexLocker send(&m_sendLock);
    m_linked = 0;
    QMutexLocker lock(&m_fdLock);
    if (m_fd >= 0)
        ::close(m_fd);
    m_fd = -1;
}

// False (after logging why) drops the tile's records. midStream asks the engine for the tile's next keyframe (flags' high
// byte = tile, no payload).
bool CallVideo::openTile(int tile, bool midStream)
{
    Tile &t = m_tile[tile];
    if (!t.decoder.open(Width, Height, Fps, MaxUnit)) {
        qWarning("call video: the hardware decoder did not open for tile %d; no picture from there", tile);
        t.state = Tile::Dropped;
        return false;
    }
    t.state = Tile::Decoding;
    if (midStream)
        sendRecord(2, 0, tile << 8, 0, QByteArray());
    return true;
}

void CallVideo::readLoop()
{
    if (openLink()) {
        {
            QMutexLocker lock(&m_sendLock);
            m_linked = 1;
        }
        QMetaObject::invokeMethod(this, "setRunning", Qt::QueuedConnection, Q_ARG(bool, true));
        openTile(0, false);
        char head[HeaderBytes];
        QByteArray payload;
        while (!m_stopping && LinkIo::recvAll(m_fd, head, HeaderBytes)) {
            const quint32 length = quint32(getLe(head, 4));
            if (length > MaxRecord) {
                qWarning("call video: a record of %u bytes; closing the link", unsigned(length));
                break;
            }
            payload.resize(int(length));
            if (length && !LinkIo::recvAll(m_fd, payload.data(), int(length)))
                break;
            m_recordsIn.ref();
            const int type = (unsigned char)head[4];
            if (type == 1) {
                const int tile = int(getLe(head + 6, 2) >> 8);
                if (tile >= Tiles || !m_tile[tile].hasWindow)
                    continue;
                Tile &t = m_tile[tile];
                // The turn applies to pictures decoded after it (the decoder holds a few frames). WebRTC's orientation
                // counts clockwise quarter turns, as the window does.
                t.window.setRotation((unsigned char)head[5] & 3);
                if (t.state == Tile::Idle) {
                    openTile(tile, true);
                } else if (t.state == Tile::Decoding && t.decoder.broken()) {
                    qWarning("call video: the decoder of tile %d stalled; opening it again", tile);
                    openTile(tile, true);
                }
                if (t.state == Tile::Decoding && !t.decoder.feed(payload, qint64(getLe(head + 8, 8))))
                    t.refused.ref();
            } else if (type == 2) {
                m_keyframeWanted = 1;
            } else if (type == 3 && length >= 4) {
                // 0 means "none yet" in the camera thread, so a target of 0 (the connection can't carry video now) is
                // stored as 1: below every floor.
                const quint32 bps = quint32(getLe(payload.constData(), 4));
                m_targetBps = int(qBound<quint32>(1, bps, 100000000));
            }
        }
    }
    closeLink();
    for (int i = 0; i < Tiles; i++)
        m_tile[i].decoder.close();
    QMetaObject::invokeMethod(this, "setRunning", Qt::QueuedConnection, Q_ARG(bool, false));
}

// The target capped by the step.
static int bitrateFor(int step, int target)
{
    const int cap = Steps[step].capBps;
    if (target <= 0)
        return StartBitrate;
    return qMax(MinBitrate, qMin(target, cap));
}

static int fpsFor(int step, bool slow) { return slow || step == StepCount - 1 ? LowStepFps : CameraFps; }

// How long the cores have been idle since the phone started, all together, in ms: procnto's first threads, one a core. -1: not told.
static double idleMs()
{
    double ms = 0;
    for (int i = 1; i <= _syspage_ptr->num_cpu; i++) {
        timespec t;
        if (clock_gettime(ClockId(1, i), &t) != 0)
            return -1;
        ms += t.tv_sec * 1e3 + t.tv_nsec / 1e6;
    }
    return ms;
}

// Opening the camera takes seconds, so it runs here, not on the UI thread. Auto steps down when the target stays below the
// step's floor and up when it stays at the next step's entry; a step change restarts the camera. The bit rate is applied at
// each start and, while encoding, when the target moved by RatePercent, if the phone takes it. A phone too busy for CameraFps restarts
// the camera at LowStepFps.
void CallVideo::cameraLoop()
{
    QElapsedTimer clock;
    clock.start();
    bool front = true;
    int step = StartStep;
    int startedStep = StartStep;
    int cameraBps = 0;
    bool midEncodeRefused = false;
    qint64 lowSince = -1, highSince = -1;
    qint64 changedAt = -StepHoldMs, rateAt = 0, keyframeAt = -KeyframeEveryMs;
    int runFps = 0;
    bool slow = false;
    qint64 loadAt = -1; // the last look at the idle time; -1: none since the camera started
    double idleAt = 0;
    int busyTimes = 0, looks = 0;
    int cooldown = 0;
    while (!m_stopping) {
        const qint64 now = clock.elapsed();
        const bool want = m_sending && m_linked;
        const bool wantFront = m_front;
        const int target = m_targetBps;
        const int quality = m_quality;
        if (m_encoder.isRunning() && (loadAt < 0 || now - loadAt >= LoadMs)) {
            const double idle = idleMs();
            if (loadAt >= 0 && idle >= 0 && idleAt >= 0) {
                const int share = int(100 * (idle - idleAt) / (now - loadAt) / _syspage_ptr->num_cpu);
                busyTimes = share < IdleLeast ? busyTimes + 1 : 0;
                if (busyTimes == LoadTimes && runFps == CameraFps) {
                    slow = true;
                    qDebug("call video: %d%% idle at %dx%d@%d, going to %d fps", share, Steps[step].width, Steps[step].height,
                           runFps, LowStepFps);
                } else if (looks++ % 5 == 0) {
                    qDebug("call video: %d%% idle at %dx%d@%d", share, Steps[step].width, Steps[step].height, runFps);
                }
            }
            loadAt = now;
            idleAt = idle;
        }
        int wantStep = step;
        if (quality > 0) {
            wantStep = qMin(quality - 1, StepCount - 1);
            lowSince = highSince = -1;
        } else if (m_encoder.isRunning() && target > 0) {
            const bool low = step < StepCount - 1 && target < Steps[step].floorBps;
            const bool high = step > 0 && target >= Steps[step - 1].enterBps;
            lowSince = low ? (lowSince < 0 ? now : lowSince) : -1;
            highSince = high ? (highSince < 0 ? now : highSince) : -1;
            if (now - changedAt >= StepHoldMs) {
                if (lowSince >= 0 && now - lowSince >= StepDownMs)
                    wantStep = step + 1;
                else if (highSince >= 0 && now - highSince >= StepUpMs)
                    wantStep = step - 1;
            }
        } else {
            lowSince = highSince = -1;
        }
        if (slow && quality == 0)
            wantStep = qMax(wantStep, BusyStep);
        if (m_encoder.isRunning() && (!want || wantFront != front || wantStep != step || fpsFor(step, slow) != runFps)) {
            if (wantStep != step)
                qDebug("call video: step %d -> %d (%dx%d), target %d kbit/s", step, wantStep, Steps[wantStep].width,
                       Steps[wantStep].height, target / 1000);
            m_encoder.stop();
        }
        if (!m_encoder.isRunning() && want && cooldown == 0) {
            front = wantFront;
            step = wantStep;
            const int bps = bitrateFor(step, target);
            if (m_encoder.start(front, Steps[step].width, Steps[step].height, fpsFor(step, slow), bps, KeyframeSeconds, m_group,
                                m_viewfinderId)) {
                cameraBps = bps;
                m_cameraBps = bps;
                m_step = step;
                runFps = fpsFor(step, slow);
                loadAt = -1;
                busyTimes = 0;
                QMetaObject::invokeMethod(this, "setWide", Qt::QueuedConnection,
                                          Q_ARG(bool, Steps[step].width * 3 != Steps[step].height * 4));
                rateAt = clock.elapsed();
                if (step != startedStep) {
                    changedAt = rateAt;
                    startedStep = step;
                }
            } else {
                cooldown = RetryMs / PollMs;
            }
        }
        if (cooldown > 0)
            cooldown--;
        if (m_encoder.isRunning() && !midEncodeRefused && now - rateAt >= RateEveryMs) {
            const int bps = bitrateFor(step, target);
            if (qAbs(bps - cameraBps) * 100 >= RatePercent * cameraBps) {
                rateAt = now;
                if (m_encoder.setBitrate(bps)) {
                    cameraBps = bps;
                    m_cameraBps = bps;
                } else {
                    midEncodeRefused = true;
                    qWarning("call video: the camera won't change its bit rate while encoding; it follows the target "
                             "at the next start");
                }
            }
        }
        if (now - keyframeAt >= KeyframeEveryMs && m_keyframeWanted.fetchAndStoreOrdered(0) && m_encoder.isRunning()) {
            keyframeAt = now;
            m_encoder.requestKeyframe();
        }
        usleep(PollMs * 1000);
    }
    m_encoder.stop();
}

void CallVideo::accessUnit(const QByteArray &annexB, qint64 tsUs, bool keyframe, int orientation)
{
    sendRecord(1, orientation, keyframe ? 1 : 0, tsUs, annexB);
}

// The size of the units that follow (type 3, u16 width and height), which the engine sizes WebRTC's frames by. Records go
// out under m_sendLock, so no unit passes it.
void CallVideo::cameraSize(int width, int height)
{
    char size[4];
    putLe(size, quint16(width), 2);
    putLe(size + 2, quint16(height), 2);
    sendRecord(3, 0, 0, 0, QByteArray(size, 4));
}

void CallVideo::sendRecord(int type, int orientation, int flags, qint64 tsUs, const QByteArray &payload)
{
    if (!m_linked || quint32(payload.size()) > MaxRecord)
        return;
    QByteArray record(HeaderBytes + payload.size(), 0);
    char *p = record.data();
    putLe(p, quint32(payload.size()), 4);
    p[4] = char(type);
    p[5] = char(orientation);
    putLe(p + 6, flags, 2);
    putLe(p + 8, quint64(tsUs), 8);
    memcpy(p + HeaderBytes, payload.constData(), payload.size());
    QMutexLocker lock(&m_sendLock);
    if (!m_linked)
        return;
    if (!LinkIo::sendAll(m_fd, record.constData(), record.size())) {
        qWarning("call video: a send failed, errno %d; no more video out", errno);
        m_linked = 0;
    }
}
