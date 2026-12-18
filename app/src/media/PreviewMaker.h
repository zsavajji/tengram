#ifndef PREVIEWMAKER_H
#define PREVIEWMAKER_H

#include <QList>
#include <QObject>
#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>

// Makes the picture files the rows show, off the UI thread: photo previews, a grid's tiles, sticker PNGs, a covered picture's blur
// and the round copy of a sender's picture (ready() names it "round:<path>"). One per app, UI thread only. A file already there is
// found by the worker (no look at the disk on the UI thread) and known from then on (have()). Files are written under a name of
// this process's own and renamed into place: the app and the Hub share the cache.
class PreviewMaker : public QObject
{
    Q_OBJECT
public:
    enum Job { PhotoPreview, StickerPicture, RoundPicture, TilePicture, BlurPicture };

    static PreviewMaker *instance();

    // Once per target: asking again for one queued, being made or failed does nothing. A RoundPicture with no target is
    // found or made on the worker.
    void want(const QString &id, Job job, const QString &source, const QString &target);
    // A BlurPicture from a file, or from bytes (a row's inline thumbnail) when source is "".
    void wantBlur(const QString &id, const QString &source, const QByteArray &bytes, const QString &target);
    // Made or found this run, since the last forget().
    bool have(const QString &target) const { return m_have.contains(target); }
    // What the worker read beside the file: "tgs" (a sticker), "width" and "height" (a photo's source). Empty until then.
    QVariantMap info(const QString &target) const { return m_info.value(target); }
    // The cache was cleared: what was known goes, and jobs running now report nothing.
    void forget();
    // Where a covered picture's blur is kept: by its source file, else by the bytes.
    static QString blurFile(const QString &source, const QByteArray &bytes);
    // A failed target is not retried until restart.
    bool failed(const QString &target) const { return m_failed.contains(target); }

signals:
    // Batched over 100 ms so a chat full of photos reads its rows a few times, not once a photo.
    void ready(const QStringList &ids);
    // The same batch by target file: made, and failed. MessageModel puts each in the rows waiting for it.
    void made(const QStringList &targets, const QStringList &failed);

private slots:
    void onMade();
    void flush();

private:
    struct Want
    {
        QString id;
        int job;
        QString source;
        QString target;
        QString key;
        QByteArray bytes;
    };
    PreviewMaker();
    void pump();
    void add(const Want &w);

    QList<Want> m_queue;
    // Targets queued, being made or failed, with the rows waiting on each. One leaves when made, so a wiped file is made
    // again.
    QHash<QString, QSet<QString> > m_known;
    QSet<QString> m_failed;
    int m_running;
    QSet<QString> m_done;
    QStringList m_madeTargets;
    QStringList m_failedTargets;
    QSet<QString> m_have;
    QHash<QString, QVariantMap> m_info;
    int m_generation;
    QTimer m_flush;
};

#endif
