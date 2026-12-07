#include "media/StickerPlayer.h"

#include "core/Prefs.h"
#include "media/Sticker.h"

#include <bb/ImageData>
#include <bb/PixelFormat>
#include <bb/cascades/Application>
#include <QCoreApplication>
#include <QMetaObject>
#include <QThread>
#include <QTimer>
#include <QVector>
#include <rlottie_capi.h>
#include <string.h>

using Sticker::kStickerPx;

// The worker's side: holds the animation and draws a frame at each timer tick. All but the signals and slots runs on the
// worker's thread.
class StickerWorker : public QObject
{
    Q_OBJECT
public:
    StickerWorker(QAtomicInt *inFlight, QAtomicInt *latest)
        : m_inFlight(inFlight), m_latest(latest), m_animation(0), m_token(0), m_frame(0), m_frames(0), m_step(1), m_loop(false),
          m_px(kStickerPx)
    {
        m_timer = new QTimer(this);
        m_timer->setInterval(33);
        connect(m_timer, SIGNAL(timeout()), this, SLOT(tick()));
    }

    ~StickerWorker()
    {
        if (m_animation)
            lottie_animation_destroy(m_animation);
    }

public slots:
    // The last path's animation stays loaded, so replaying the same sticker parses nothing.
    void start(int token, const QString &path, bool loop, int px)
    {
        m_timer->stop();
        if (token != int(*m_latest))
            return;
        m_token = token;
        if (!m_animation || path != m_path) {
            if (m_animation)
                lottie_animation_destroy(m_animation);
            m_animation = 0;
            m_path.clear();
            const QByteArray json = Sticker::tgsJson(path);
            if (!json.isEmpty())
                m_animation = lottie_animation_from_data(json.constData(), path.toUtf8().constData(), "");
            m_frames = m_animation ? int(lottie_animation_get_totalframe(m_animation)) : 0;
            if (m_frames <= 0) {
                if (m_animation)
                    lottie_animation_destroy(m_animation);
                m_animation = 0;
                emit finished(token);
                return;
            }
            m_path = path;
            m_step = qMax(1, qRound(lottie_animation_get_framerate(m_animation) / 30.0));
        }
        m_loop = loop;
        m_px = px;
        m_buffer.resize(px * px);
        m_frame = 0;
        m_timer->start();
    }

    void halt() { m_timer->stop(); }

signals:
    // RGBA premultiplied, px square; token is start()'s.
    void frameReady(int token, const QByteArray &bytes);
    // A failed load, or the last frame of a play-once sticker.
    void finished(int token);

private slots:
    void tick()
    {
        // The UI hasn't taken the last frame: skip drawing but go on, or the animation slows down.
        if (!int(*m_inFlight)) {
            lottie_animation_render(m_animation, m_frame, m_buffer.data(), m_px, m_px, m_px * 4);
            QByteArray bytes(m_px * m_px * 4, 0);
            unsigned char *out = reinterpret_cast<unsigned char *>(bytes.data());
            for (int i = 0; i < m_buffer.size(); ++i) {
                const uint32_t p = m_buffer.at(i);
                out[4 * i] = (p >> 16) & 0xff;
                out[4 * i + 1] = (p >> 8) & 0xff;
                out[4 * i + 2] = p & 0xff;
                out[4 * i + 3] = p >> 24;
            }
            m_inFlight->fetchAndStoreOrdered(1);
            emit frameReady(m_token, bytes);
        }
        m_frame += m_step;
        if (m_frame >= m_frames) {
            if (m_loop) {
                m_frame = 0;
            } else {
                m_timer->stop();
                emit finished(m_token);
            }
        }
    }

private:
    QAtomicInt *m_inFlight;
    QAtomicInt *m_latest;
    Lottie_Animation *m_animation;
    QString m_path;
    int m_token;
    int m_frame;
    int m_frames;
    int m_step;
    bool m_loop;
    int m_px;
    QVector<uint32_t> m_buffer;
    QTimer *m_timer;
};

static StickerPlayer *s_player = 0;

bool StickerPlayer::s_covered = false;

StickerPlayer *StickerPlayer::instance()
{
    if (!s_player)
        s_player = new StickerPlayer(QCoreApplication::instance());
    return s_player;
}

StickerPlayer::StickerPlayer(QObject *parent)
    : QObject(parent), m_thread(new QThread(this)), m_worker(new StickerWorker(&m_inFlight, &m_latest)), m_token(0),
      m_loop(false), m_px(kStickerPx), m_latest(0), m_inFlight(0)
{
    m_worker->moveToThread(m_thread);
    connect(m_thread, SIGNAL(finished()), m_worker, SLOT(deleteLater()));
    connect(m_worker, SIGNAL(frameReady(int, QByteArray)), this, SLOT(onFrame(int, QByteArray)));
    connect(m_worker, SIGNAL(finished(int)), this, SLOT(onFinished(int)));
    m_thread->start();
    bb::cascades::Application *app = bb::cascades::Application::instance();
    connect(app, SIGNAL(thumbnail()), this, SLOT(stop()));
    connect(app, SIGNAL(invisible()), this, SLOT(stop()));
}

StickerPlayer::~StickerPlayer()
{
    m_thread->quit();
    m_thread->wait();
}

void StickerPlayer::play(bb::cascades::ImageView *view, const bb::cascades::Image &still, const QString &path, bool loop,
                         int px)
{
    if (m_view && m_view != view)
        stop();
    m_view = view;
    m_still = still;
    m_path = path;
    m_loop = loop;
    m_px = px;
    if (s_covered)
        return;
    begin();
}

void StickerPlayer::begin()
{
    ++m_token;
    m_latest.fetchAndStoreOrdered(m_token);
    QMetaObject::invokeMethod(m_worker, "start", Qt::QueuedConnection, Q_ARG(int, m_token), Q_ARG(QString, m_path),
                              Q_ARG(bool, m_loop), Q_ARG(int, m_px));
}

void StickerPlayer::setCovered(bool covered)
{
    if (covered == s_covered)
        return;
    s_covered = covered;
    if (!s_player || !s_player->m_view)
        return;
    if (covered) {
        ++s_player->m_token;
        s_player->m_latest.fetchAndStoreOrdered(s_player->m_token);
        QMetaObject::invokeMethod(s_player->m_worker, "halt", Qt::QueuedConnection);
        s_player->m_view->setImage(s_player->m_still);
    } else {
        s_player->begin();
    }
}

void StickerPlayer::release(bb::cascades::ImageView *view)
{
    if (m_view && m_view == view)
        stop();
}

bool StickerPlayer::playing(bb::cascades::ImageView *view) const
{
    return view && m_view == view;
}

void StickerPlayer::stop()
{
    ++m_token;
    m_latest.fetchAndStoreOrdered(m_token);
    QMetaObject::invokeMethod(m_worker, "halt", Qt::QueuedConnection);
    if (m_view)
        m_view->setImage(m_still);
    m_view = 0;
}

void StickerPlayer::onFrame(int token, const QByteArray &bytes)
{
    m_inFlight.fetchAndStoreOrdered(0);
    if (token != m_token)
        return;
    if (!m_view || Prefs::stickerPlay() == 2) {
        stop();
        return;
    }
    bb::ImageData image(bb::PixelFormat::RGBA_Premultiplied, m_px, m_px);
    unsigned char *pixels = image.pixels();
    const int stride = image.bytesPerLine();
    for (int y = 0; y < m_px; ++y)
        memcpy(pixels + y * stride, bytes.constData() + y * m_px * 4, m_px * 4);
    m_view->setImage(bb::cascades::Image(image));
}

void StickerPlayer::onFinished(int token)
{
    // Back to the still; a sticker's last frame is usually its first.
    if (token == m_token && m_view) {
        m_view->setImage(m_still);
        m_view = 0;
    }
}

#include "StickerPlayer.moc"
