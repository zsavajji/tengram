#ifndef STICKERPLAYER_H
#define STICKERPLAYER_H

#include <bb/cascades/Image>
#include <bb/cascades/ImageView>
#include <QAtomicInt>
#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QString>

#include "media/Sticker.h"

class QThread;
class StickerWorker;

// Plays a TGS (Lottie) sticker in an ImageView, one at a time. rlottie draws on its own thread (on the UI thread it would
// stall scrolling). While a view plays the player owns its image; stop() and release() give the still back. Pauses while no
// chat page is on top.
// ponytail: one sticker plays at a time (newest shown or tapped); several if the dual-core budget allows.
class StickerPlayer : public QObject
{
    Q_OBJECT
public:
    static StickerPlayer *instance();
    ~StickerPlayer();

    // On the view that already plays it starts over. still is what the view shows when it stops; px the frame side.
    void play(bb::cascades::ImageView *view, const bb::cascades::Image &still, const QString &path, bool loop,
              int px = Sticker::kStickerPx);
    void release(bb::cascades::ImageView *view);
    bool playing(bb::cascades::ImageView *view) const;
    // True while a page other than a chat covers the chats: playing stops and restarts from frame 0 when false. Called
    // through Settings::coverStickers.
    static void setCovered(bool covered);

public slots:
    // Also when the app leaves the foreground.
    void stop();

private slots:
    void onFrame(int token, const QByteArray &bytes);
    void onFinished(int token);

private:
    explicit StickerPlayer(QObject *parent);
    void begin();

    QThread *m_thread;
    StickerWorker *m_worker;
    QPointer<bb::cascades::ImageView> m_view;
    bb::cascades::Image m_still;
    int m_token; // frames with another token are stale
    QString m_path;
    bool m_loop;
    int m_px;
    QAtomicInt m_latest;
    static bool s_covered;
    QAtomicInt m_inFlight; // worker sets it per frame; onFrame clears it
};

#endif
