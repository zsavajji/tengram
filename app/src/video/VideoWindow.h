#ifndef VIDEOWINDOW_H
#define VIDEOWINDOW_H

#include "video/VideoDecoder.h"

#include <QAtomicInt>
#include <QMutex>
#include <QString>
#include <screen/screen.h>

// A Screen child window bound by a QML ForeignWindowControl with the same windowId. NV12 if Screen takes it, else RGBX8888
// with a conversion. The sink de-tiles each frame into the window's buffer on the decoder's output thread.
class VideoWindow : public VideoDecoder::Sink
{
public:
    VideoWindow();
    ~VideoWindow();

    // UI thread only (asks the Cascades main window for its group), after the ForeignWindowControl with this windowId
    // exists. rgb skips NV12; above puts the window in front of Cascades instead of under its hole.
    bool create(const QString &windowId, int width, int height, bool rgb, bool above);
    // Only once nothing calls frame() any more.
    void destroy();
    bool isNv12() const { return m_format == SCREEN_FORMAT_NV12; }

    // Quarter turns clockwise that make the frames upright. Any thread, from the next frame. The RGB fallback ignores it.
    void setRotation(int quarterTurns) { m_turns = quarterTurns & 3; }
    // The control's size; Screen's source viewport crops the picture to its aspect, so the control never outgrows its
    // parent (a Cascades parent squeezes a bigger child). Any thread.
    void setViewSize(int w, int h) { m_viewW = w; m_viewH = h; }
    // After turning; 0 x 0 until the first frame. The buffers are remade when a frame's size differs.
    void pictureSize(int *w, int *h) const;
    void logPosition(const char *what) const;

    void frame(const VideoDecoder::Frame &frame);

    // Time frame() took to bring a frame to NV12 in the buffer (RGB in the fallback), since the last reset.
    void detileStats(double *meanMs, double *maxMs) const;
    void resetStats();

private:
    bool build(int format, const QString &windowId, const QByteArray &group, int z);
    void toLinear(const VideoDecoder::Frame &f, unsigned char *y, int yStride, unsigned char *uv, int uvStride);
    bool resize(int w, int h);
    void crop(int vw, int vh);

    screen_context_t m_ctx;
    screen_window_t m_win;
    int m_format;
    int m_w, m_h;
    QAtomicInt m_turns;
    QAtomicInt m_viewW, m_viewH;
    int m_cropForW, m_cropForH;
    QByteArray m_scratch;
    bool m_warned, m_resizeWarned;
    bool m_postLogged;
    mutable QMutex m_mu;
    int m_picW, m_picH;
    double m_detileSum, m_detileMax;
    int m_detileCount;
};

#endif
