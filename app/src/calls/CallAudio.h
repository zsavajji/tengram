#ifndef CALLAUDIO_H
#define CALLAUDIO_H

#include <QAtomicInt>
#include <QMutex>
#include <QObject>
#include <QString>
#include <QThread>

class EngineLink;

// The call's audio: the microphone and speaker belong to the UI process, the engine keeps the codec. start() opens a second
// loopback connection, says hello with the call's id, then two threads move raw PCM (16 kHz mono s16le, 60 ms frames of
// 1920 bytes) between it and libasound. Only stop() blocks the UI thread (it joins).
class CallAudio : public QObject
{
    Q_OBJECT
    // Microphone frames are sent as zeros.
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY mutedChanged)
    // false is the earpiece (the handset, the voice calls' default).
    Q_PROPERTY(bool speaker READ speaker WRITE setSpeaker NOTIFY speakerChanged)
    // From the engine's hello reply until both threads have ended.
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(QString callId READ callId NOTIFY runningChanged)
public:
    explicit CallAudio(EngineLink *engine, QObject *parent = 0);
    ~CallAudio();

    bool muted() const { return m_muted; }
    bool speaker() const { return m_speaker; }
    bool running() const { return m_running; }
    QString callId() const { return m_running ? m_callId : QString(); }
    void setMuted(bool on);
    void setSpeaker(bool on);

    // Replaces any earlier audio. Returns at once: the connection and devices open on the thread.
    Q_INVOKABLE void start(const QString &callId);
    Q_INVOKABLE void stop();

signals:
    void mutedChanged();
    void speakerChanged();
    void runningChanged();

private slots:
    void setRunning(bool on);

private:
    class Worker : public QThread
    {
    public:
        Worker(CallAudio *owner, bool capture) : m_owner(owner), m_capture(capture) {}
    protected:
        void run();
    private:
        CallAudio *m_owner;
        bool m_capture;
    };
    friend class Worker;

    void session();
    void captureLoop();
    bool openLink();
    void closeLink();
    bool openPcm(bool capture, void **pcm, unsigned int *handle, int *frag);
    bool reopenPcm(bool capture, void **pcm, unsigned int *handle, int *frag, int *reopens);
    void closePcm(bool capture, void **pcm, unsigned int *handle);
    void applyRoute(unsigned int handle);

    EngineLink *m_engine;
    Worker m_play;
    Worker m_cap;
    QString m_callId;
    int m_fd;
    QAtomicInt m_stopping;
    QMutex m_fdLock; // so stop()'s shutdown never meets a reused descriptor
    QMutex m_route;
    unsigned int m_capHandle;
    unsigned int m_playHandle;
    bool m_muted;
    volatile bool m_speaker;
    bool m_running;
};

#endif
