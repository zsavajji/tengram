#ifndef CALLVIDEO_H
#define CALLVIDEO_H

#include "calls/CameraEncoder.h"
#include "video/VideoDecoder.h"
#include "video/VideoWindow.h"

#include <QAtomicInt>
#include <QByteArray>
#include <QMutex>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QThread>
#include <QTimer>

class EngineLink;

// The call's video: the camera and screen belong to the UI process, the engine keeps the call. start() opens a third
// loopback connection and says hello; a reader thread feeds the peer's H.264 access units (turned upright by each record's
// orientation) to the hardware decoder and its VideoWindow, and a camera thread runs the hardware encoder while `sending`
// is on and the link is up. A call without the link has no picture and keeps going. Tiles is 1 (1:1 calls); a record's tile
// is the flags' high byte, others are dropped.
class CallVideo : public QObject, private CameraEncoder::Sink
{
    Q_OBJECT
    // From the engine's hello reply until the link ends.
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    // Our camera is open and its pictures go out; QML sets it from the call event's videoOurs.
    Q_PROPERTY(bool sending READ sending WRITE setSending NOTIFY sendingChanged)
    // false is the rear; changing it while sending reopens the camera.
    Q_PROPERTY(bool front READ front WRITE setFront NOTIFY frontChanged)
    // 0 Auto (steps 1280x720, 640x480, 320x240 by WebRTC's target bit rate), 1 1280x720, 2 640x480, 3 320x240 fixed. Read
    // by the camera thread, so a change comes at its next look.
    Q_PROPERTY(int quality READ quality WRITE setQuality NOTIFY qualityChanged)
    // Our camera runs 16:9 (the 1280x720 step), not 4:3: the shape of our preview.
    Q_PROPERTY(bool wide READ wide NOTIFY wideChanged)
    // The peer's picture after turning: 0 x 0 until the first frame.
    Q_PROPERTY(int pictureWidth READ pictureWidth NOTIFY pictureChanged)
    Q_PROPERTY(int pictureHeight READ pictureHeight NOTIFY pictureChanged)
public:
    explicit CallVideo(EngineLink *engine, QObject *parent = 0);
    ~CallVideo();

    bool running() const { return m_running; }
    bool sending() const { return m_sending != 0; }
    bool wide() const { return m_wide; }
    bool front() const { return m_front != 0; }
    int quality() const { return m_quality; }
    int pictureWidth() const { return m_picW; }
    int pictureHeight() const { return m_picH; }
    void setSending(bool on);
    void setFront(bool on);

    // remoteWindowIds (one per tile; the first is used) and viewfinderWindowId are ids of existing ForeignWindowControls:
    // the peer's picture goes to the first, the other adopts our viewfinder. Replaces any earlier video; returns at once.
    Q_INVOKABLE void start(const QString &callId, const QStringList &remoteWindowIds, const QString &viewfinderWindowId);
    // Joins both threads (a camera still opening can take seconds) and frees the windows. Safe to call twice.
    Q_INVOKABLE void stop();
    Q_INVOKABLE void setViewSize(int w, int h) { m_tile[0].window.setViewSize(w, h); }

signals:
    void runningChanged();
    void sendingChanged();
    void frontChanged();
    void qualityChanged();
    void wideChanged();
    void pictureChanged();

public slots:
    void setQuality(int quality);

private slots:
    void setRunning(bool on);
    void setWide(bool on);
    void tick();

private:
    class Worker : public QThread
    {
    public:
        Worker(CallVideo *owner, bool camera) : m_owner(owner), m_camera(camera) {}
    protected:
        void run();
    private:
        CallVideo *m_owner;
        bool m_camera;
    };
    friend class Worker;

    static const int Tiles = 1;

    struct Tile
    {
        enum State { Idle, Decoding, Dropped };
        Tile() : decoder(&window), hasWindow(false), state(Idle) {}
        VideoWindow window;
        VideoDecoder decoder;
        bool hasWindow;
        State state;
        QAtomicInt refused;
    };

    void accessUnit(const QByteArray &annexB, qint64 tsUs, bool keyframe, int orientation);
    void cameraSize(int width, int height);
    void sendRecord(int type, int orientation, int flags, qint64 tsUs, const QByteArray &payload);
    void readLoop();
    void cameraLoop();
    bool openLink();
    void closeLink();
    bool openTile(int tile, bool midStream);
    void summarize();

    EngineLink *m_engine;
    Tile m_tile[Tiles];
    CameraEncoder m_encoder;
    Worker m_reader;
    Worker m_camera;
    QTimer m_timer;
    QString m_callId;
    QByteArray m_group, m_viewfinderId;
    int m_fd;
    QMutex m_fdLock;
    QMutex m_sendLock;
    QAtomicInt m_linked;
    QAtomicInt m_stopping;
    QAtomicInt m_sending, m_front;
    QAtomicInt m_quality;
    QAtomicInt m_targetBps;
    QAtomicInt m_step, m_cameraBps;
    QAtomicInt m_keyframeWanted;
    QAtomicInt m_recordsIn;
    bool m_running;
    bool m_wide;
    int m_picW, m_picH;
    int m_ticks;
};

#endif
