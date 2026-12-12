#ifndef PREVIEWMAKER_H
#define PREVIEWMAKER_H

#include <QList>
#include <QObject>
#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>

// Makes the picture files the rows show, off the UI thread: photo previews, a grid's tiles, sticker PNGs and the round copy of a
// sender's picture (ready() names it "round:<path>"). One per app, UI thread only.
class PreviewMaker : public QObject
{
    Q_OBJECT
public:
    enum Job { PhotoPreview, StickerPicture, RoundPicture, TilePicture };

    static PreviewMaker *instance();

    // Once per target: asking again for one queued, being made or failed does nothing. A RoundPicture with no target is
    // found or made on the worker.
    void want(const QString &id, Job job, const QString &source, const QString &target);
    // A failed target is not retried until restart.
    bool failed(const QString &target) const { return m_failed.contains(target); }

signals:
    // Batched over 100 ms so a chat full of photos reads its rows a few times, not once a photo.
    void ready(const QStringList &ids);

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
    };
    PreviewMaker();
    void pump();

    QList<Want> m_queue;
    // Targets queued, being made or failed, with the rows waiting on each. One leaves when made, so a wiped file is made
    // again.
    QHash<QString, QSet<QString> > m_known;
    QSet<QString> m_failed;
    int m_running;
    QSet<QString> m_done;
    QTimer m_flush;
};

#endif
