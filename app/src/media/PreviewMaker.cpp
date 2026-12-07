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

// At most this many files are made at once: the phone has two cores, and a photo decodes to a few MB.
static const int kJobs = 2;
// How long the files made are collected before ready() names them.
static const int kBatchMs = 100;

// The whole job, on a worker thread: QImage, QImageReader, QFile and QDir only, nothing of Cascades. The file is written
// beside target and renamed into place: a row read while the worker is still writing takes a file that exists for a
// finished one, and hands the half of a JPEG to Cascades. Returns the file made or found, "" when the source picture isn't
// there (RoundPicture only), and "!" when it could not be made.
static QString make(int job, const QString &source, const QString &target)
{
    QString to = target;
    if (job == PreviewMaker::RoundPicture && to.isEmpty()) {
        // roundPhotoSoon asks with no target: found here, on the worker, with the picture's time (roundFileOf).
        to = roundFileOf(source);
        if (to.isEmpty())
            return QString(); // the picture isn't there (yet): nothing made, asked again when a row next shows it
        if (QFile::exists(to))
            return to; // made in an earlier run
    }
    // RoundPicture: a sender's picture cut to a disc for the chat's cards (Settings.cpp's roundImage, as roundPhoto makes it).
    const QImage image = job == PreviewMaker::PhotoPreview   ? MediaData::previewImage(source)
                         : job == PreviewMaker::RoundPicture ? roundImage(source, 160)
                                                             : Sticker::still(source, Sticker::kStickerPx);
    if (image.isNull() || !QDir().mkpath(QFileInfo(to).path()))
        return QString::fromLatin1("!");
    const QString part = to + ".part";
    const bool saved = job == PreviewMaker::PhotoPreview ? image.save(part, "JPEG", 80) : image.save(part, "PNG");
    if (!saved || !QFile::rename(part, to)) {
        QFile::remove(part); // no half-written file left to be taken for a good one
        return QString::fromLatin1("!");
    }
    return to;
}

// The photo previews made before 1.0.5.204 were named by the message's id (MediaData's preview): nothing reads them now,
// and a chat's photos are tens of megabytes of them. On a worker, once the first chat's rows are read.
// ponytail: every start lists the folder for them (a worker's tens of ms); out after a few releases.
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
    // A cache clear while a round copy was looked for or made may have taken its file: asked again when next shown.
    const bool cleared = job == RoundPicture && watcher->property("generation").toInt() != roundGeneration();
    if (made.isEmpty() || (cleared && made != QLatin1String("!"))) {
        // A RoundPicture whose picture isn't there: forgotten, so a later roundPhotoSoon asks again, when the picture may
        // have come. No failure, and nothing named in ready(): nothing changed on screen, and naming it would draw the
        // rows, which would ask again at once.
        m_known.take(key);
        roundForget(source);
    } else if (made == QLatin1String("!")) {
        // Stays in m_known: not tried again until the app restarts. Its rows are read again all the same: a sticker's
        // spinner gives way to its word (failed()).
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
