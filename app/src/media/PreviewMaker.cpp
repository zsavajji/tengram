#include "media/PreviewMaker.h"

#include "media/MediaData.h"
#include "media/Sticker.h"
#include "media/RoundPicture.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QImage>
#include <QtConcurrentRun>

// The phone has two cores and a photo decodes to a few MB.
static const int kJobs = 2;
static const int kBatchMs = 100;

// On a worker: QImage, QImageReader, QFile and QDir only. Written beside target and renamed into place, so a row never gets
// half a JPEG. Returns the file, "" when the source isn't there (RoundPicture only), "!" when it can't be made.
static QString make(int job, const QString &source, const QString &target)
{
    QString to = target;
    if (job == PreviewMaker::RoundPicture && to.isEmpty()) {
        // No target: the worker finds the copy (roundFileOf).
        to = roundFileOf(source);
        if (to.isEmpty())
            return QString();
        if (QFile::exists(to))
            return to;
    }
    // A sticker's still made before (an inline result's, asked without a look at the disk): nothing to do.
    if (job == PreviewMaker::StickerPicture && QFile::exists(to))
        return to;
    const bool jpeg = job == PreviewMaker::PhotoPreview || job == PreviewMaker::TilePicture;
    const QImage image = job == PreviewMaker::PhotoPreview   ? MediaData::previewImage(source)
                         : job == PreviewMaker::TilePicture  ? MediaData::tileImage(source)
                         : job == PreviewMaker::RoundPicture ? roundImage(source, 160)
                                                             : Sticker::still(source, Sticker::kStickerPx);
    if (image.isNull() || !QDir().mkpath(QFileInfo(to).path()))
        return QString::fromLatin1("!");
    const QString part = to + ".part";
    const bool saved = jpeg ? image.save(part, "JPEG", 80) : image.save(part, "PNG");
    if (!saved || !QFile::rename(part, to)) {
        QFile::remove(part);
        return QString::fromLatin1("!");
    }
    return to;
}

// ponytail: lists the folder at every start; remove after a few releases.
static void sweepOld()
{
    QDir dir(QDir::homePath() + "/cache/previews");
    foreach (const QString &name, dir.entryList(QStringList() << "*-640.jpg" << "*-p640.jpg", QDir::Files)) {
        if (!name.startsWith("ph-"))
            dir.remove(name);
    }
}

PreviewMaker *PreviewMaker::instance()
{
    static PreviewMaker *maker = 0;
    if (!maker)
        maker = new PreviewMaker;
    return maker;
}

PreviewMaker::PreviewMaker()
    : QObject(QCoreApplication::instance())
    , m_running(0)
{
    m_flush.setSingleShot(true);
    m_flush.setInterval(kBatchMs);
    connect(&m_flush, SIGNAL(timeout()), this, SLOT(flush()));
    QtConcurrent::run(sweepOld);
}

void PreviewMaker::want(const QString &id, Job job, const QString &source, const QString &target)
{
    const QString key = target.isEmpty() ? QString::fromLatin1("src:") + source : target;
    const bool queued = m_known.contains(key);
    m_known[key].insert(id);
    if (queued)
        return;
    const Want w = { id, job, source, target, key };
    m_queue.append(w);
    pump();
}

void PreviewMaker::pump()
{
    while (m_running < kJobs && !m_queue.isEmpty()) {
        const Want w = m_queue.takeFirst();
        QFutureWatcher<QString> *watcher = new QFutureWatcher<QString>(this);
        watcher->setProperty("key", w.key);
        watcher->setProperty("job", w.job);
        watcher->setProperty("source", w.source);
        watcher->setProperty("generation", roundGeneration());
        connect(watcher, SIGNAL(finished()), this, SLOT(onMade()));
        watcher->setFuture(QtConcurrent::run(&make, w.job, w.source, w.target));
        ++m_running;
    }
}

void PreviewMaker::onMade()
{
    QFutureWatcher<QString> *watcher = static_cast<QFutureWatcher<QString> *>(sender());
    watcher->deleteLater();
    --m_running;
    const QString key = watcher->property("key").toString();
    const int job = watcher->property("job").toInt();
    const QString source = watcher->property("source").toString();
    const QString made = watcher->result();
    // A cache clear took its file: asked again when next shown.
    const bool cleared = job == RoundPicture && watcher->property("generation").toInt() != roundGeneration();
    if (made.isEmpty() || (cleared && made != QLatin1String("!"))) {
        // Forgotten so a later roundPhotoSoon asks again; not named in ready(), or the redraw would ask again at once.
        m_known.take(key);
        roundForget(source);
    } else if (made == QLatin1String("!")) {
        // Stays in m_known: not retried until restart. Its rows are read again so a sticker's spinner gives way (failed()).
        qDebug() << "preview: not made:" << key;
        m_failed.insert(key);
        m_done += m_known.value(key);
        if (!m_flush.isActive())
            m_flush.start();
    } else {
        if (job == RoundPicture)
            roundKnown(source, made);
        m_done += m_known.take(key);
        if (!m_flush.isActive())
            m_flush.start();
    }
    pump();
}

void PreviewMaker::flush()
{
    const QStringList ids = m_done.toList();
    m_done.clear();
    emit ready(ids);
}
