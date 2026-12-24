#ifndef VIDEODECODER_H
#define VIDEODECODER_H

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QMutex>
#include <QThread>
#include <QWaitCondition>
#include <OMX_Core.h>
#include <OMX_Component.h>

// The Q10's hardware H.264 decoder through OpenMAX IL (OMX.qcom.video.decoder.avc from libOmxCore.so), one Annex-B access
// unit per feed(). IL work runs on the caller of feed()/open()/close() (never the UI thread) and on a thread of its own
// that hands frames to the Sink.
class VideoDecoder
{
public:
    static const unsigned TiledNV12 = 0x7f000004;
    static const unsigned LinearNV12 = 21;
    // The same, as the Passport's decoder calls it (OMX_COLOR_FormatYUV420PackedSemiPlanar).
    static const unsigned PackedNV12 = 39;

    // Valid only inside Sink::frame(). width/height are the picture's; stride/sliceHeight the buffer's.
    struct Frame
    {
        const unsigned char *data;
        int size;
        int width, height, stride, sliceHeight;
        unsigned colorFormat;
        qint64 timestampUs;
    };

    // Called on the decoder's output thread, in order. Keep it short: the buffer returns only when it does.
    class Sink
    {
    public:
        virtual ~Sink() {}
        virtual void frame(const Frame &frame) = 0;
    };

    struct Stats
    {
        int framesIn, framesOut;
        int errors;
        double firstFrameMs;
        double latencyMeanMs;
        double latencyMaxMs;
        double cpuMs, wallMs; // process CPU time and wall time, since open() or resetStats()
    };

    explicit VideoDecoder(Sink *sink);
    ~VideoDecoder();

    // Declare the stream's real size: a wrong one costs an output reconfiguration. maxAccessUnit sizes the input buffers;
    // feed() refuses a larger unit. False after logging why.
    bool open(int width, int height, int fps, int maxAccessUnit = 128 * 1024);
    // One access unit (all of a picture's NALs; SPS/PPS may come earlier). Waits up to 200 ms for a free input buffer.
    bool feed(const QByteArray &accessUnit, qint64 timestampUs);
    void close();
    bool isOpen() const { return m_open; }
    // A failed output reconfiguration: no more pictures. The feeder closes and reopens it.
    bool broken() const;

    Stats stats() const;
    void resetStats();

    // Splits an Annex-B stream (3- or 4-byte start codes).
    // ponytail: a unit ends at a slice followed by a slice, SEI, SPS, PPS or delimiter: one slice per picture; multi-slice
    // streams need first_mb_in_slice read.
    static QList<QByteArray> splitAccessUnits(const QByteArray &annexB);
    // Each stride at least width. False if the frame is too short for its size.
    static bool detile(const Frame &frame, unsigned char *y, int yStride, unsigned char *uv, int uvStride);

private:
    static QByteArray parameterSets(const QByteArray &accessUnit);

    class Thread : public QThread
    {
    public:
        explicit Thread(VideoDecoder *owner) : m_owner(owner) {}
    protected:
        void run() { m_owner->outputLoop(); }
    private:
        VideoDecoder *m_owner;
    };
    struct Filled
    {
        OMX_BUFFERHEADERTYPE *header;
        double arrivedMs;
    };

    static OMX_ERRORTYPE onEvent(OMX_HANDLETYPE, OMX_PTR app, OMX_EVENTTYPE event, OMX_U32 d1, OMX_U32 d2, OMX_PTR);
    static OMX_ERRORTYPE onEmptied(OMX_HANDLETYPE, OMX_PTR app, OMX_BUFFERHEADERTYPE *header);
    static OMX_ERRORTYPE onFilled(OMX_HANDLETYPE, OMX_PTR app, OMX_BUFFERHEADERTYPE *header);

    bool step(const char *what, OMX_ERRORTYPE error);
    bool setUp(int width, int height, int fps, int maxAccessUnit);
    bool allocateOutput();
    bool waitState(unsigned state, int ms);
    bool waitFlag(bool *flag, int ms);
    OMX_BUFFERHEADERTYPE *takeFreeInput(int ms);
    bool sendBuffer(OMX_BUFFERHEADERTYPE *header, const char *data, int size, unsigned flags, qint64 ts);
    void outputLoop();
    void deliver(const Filled &filled);
    void reconfigureOutput(unsigned index);
    bool waitOutputReturned(int ms);
    void readOutputPort();

    Sink *m_sink;
    Thread m_thread;
    OMX_HANDLETYPE m_handle;
    bool m_open;
    bool m_inited;
    int m_inPort, m_outPort;
    QList<OMX_BUFFERHEADERTYPE *> m_inHeaders, m_outHeaders;
    int m_fps;
    // The output thread owns these.
    int m_outW, m_outH, m_outStride, m_outSlice, m_outCount;
    unsigned m_outBytes;
    unsigned m_outColor;
    bool m_warnedFill, m_warnedSize, m_warnedFree;

    bool m_cfgSent, m_firstUnit;

    mutable QMutex m_mu;
    QWaitCondition m_cv;
    QList<OMX_BUFFERHEADERTYPE *> m_freeIn;
    QList<Filled> m_filled;
    QHash<qint64, double> m_sent;
    int m_state;
    bool m_outDisabled, m_outEnabled, m_portChanged, m_stopping, m_broken;
    unsigned m_portIndex;
    int m_framesIn, m_framesOut, m_errors, m_latCount;
    double m_firstFeedMs, m_firstFrameMs, m_latSum, m_latMax, m_cpu0, m_wall0;
};

#endif
