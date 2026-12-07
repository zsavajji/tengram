#ifndef CAMERAENCODER_H
#define CAMERAENCODER_H

#include <QByteArray>
#include <QMutex>
#include <camera/camera_api.h>

// The camera as a hardware H.264 encoder (BB10 camera API; CAMERA_VIDEOCODEC_H264 is Annex-B). Access units reach the Sink
// with SPS and PPS before every keyframe whether or not the camera sends them so. The sending half of a call.
class CameraEncoder
{
public:
    class Sink
    {
    public:
        virtual ~Sink() {}
        // On the camera library's thread, in order. Keep it short. tsUs counts from the first frame. orientation: clockwise
        // quarter turns (0 to 3) that make the picture upright, the same for every unit of a run.
        virtual void accessUnit(const QByteArray &annexB, qint64 tsUs, bool keyframe, int orientation) = 0;
        // From start(), on its thread, after the camera is set and before camera_start_encode: no unit has come yet. width
        // x height is what the camera says it encodes (what was asked, if it won't say).
        virtual void cameraSize(int width, int height) = 0;
    };

    struct Stats
    {
        int frames, keyframes, dropped; // dropped: the camera's FRAME_DROPPED statuses
        double bytes;
        double maxFrameBytes;
        double wallMs;
        double intervalMeanMs, intervalMaxMs;
        double ageMeanMs, ageMaxMs;
        int width, height;
    };

    explicit CameraEncoder(Sink *sink);
    ~CameraEncoder();

    // Blocks (the camera can take seconds to open): never the UI thread. The camera library makes the viewfinder window in
    // `group` with id `vfId` for a ForeignWindowControl to adopt. False after logging why, with the camera closed.
    bool start(bool front, int width, int height, int fps, int bitrate, int keyframeSeconds,
               const QByteArray &group, const QByteArray &vfId);
    // Whether the camera took it. Whether this phone takes a mid-encoding change is learned only by trying. Only from the
    // thread that starts and stops.
    bool setBitrate(int bitsPerSecond);
    // Safe to call twice. Returns once no callback is running.
    void stop();
    bool isRunning() const { return m_handle != CAMERA_HANDLE_INVALID; }
    // The next unit is an IDR, for a peer that lost its place. Only while running and not while another thread may be in
    // start() or stop(): the handle is not guarded.
    void requestKeyframe();

    Stats stats() const;
    void resetStats();

private:
    static void onVideo(camera_handle_t, camera_buffer_t *buf, void *arg);
    static void onStatus(camera_handle_t, camera_devstatus_t status, uint16_t extra, void *arg);
    void video(camera_buffer_t *buf);
    void logCapabilities();
    void fail(const char *what, camera_error_t error);

    Sink *m_sink;
    camera_handle_t m_handle;
    bool m_viewfinder, m_encoding;
    int m_orientation;
    QByteArray m_sps, m_pps;
    qint64 m_firstUs;
    int m_logged;
    double m_lastMs;

    mutable QMutex m_mu;
    Stats m_stats;
    double m_t0;
    double m_ageSum, m_intervalSum;
};

#endif
