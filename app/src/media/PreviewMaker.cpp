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
#include <QAtomicInt>
#include <QCryptographicHash>
#include <QImageReader>
#include <QtConcurrentRun>

// The phone has two cores and a photo decodes to a few MB.
static const int kJobs = 2;
static const int kBatchMs = 100;

struct Made
{
    QString file; // "" the source isn't there (RoundPicture only), "!" it can't be made
    QVariantMap info;
};

static QAtomicInt s_parts(0);

// A name no other job, and no other process (the Hub), writes to.
static QString partOf(const QString &to)
{
    return to + QString::fromLatin1(".%1-%2.part").arg(QCoreApplication::applicationPid()).arg(s_parts.fetchAndAddOrdered(1));
}

// On a worker: QImage, QImageReader, QFile and QDir only. Written beside target and renamed into place, so a row never gets
// half a JPEG. A target already there is taken as it is.
static Made make(int job, const QString &source, const QString &target, const QByteArray &bytes)
{
    Made made;
    QString to = target;
    if (job == PreviewMaker::RoundPicture && to.isEmpty()) {
        // No target: the worker finds the copy (roundFileOf).
        to = roundFileOf(source);
        if (to.isEmpty())
            return made;
    }
    if (job == PreviewMaker::StickerPicture)
        made.info["tgs"] = Sticker::isTgs(source);
    if (job == PreviewMaker::PhotoPreview) {
        const QSize size = QImageReader(source).size();
        made.info["width"] = size.width();
        made.info["height"] = size.height();
    }
    if (QFile::exists(to)) {
        made.file = to;
        return made;
    }
    const bool jpeg = job == PreviewMaker::PhotoPreview || job == PreviewMaker::TilePicture || job == PreviewMaker::BlurPicture;
    const QImage image = job == PreviewMaker::PhotoPreview   ? MediaData::previewImage(source)
                         : job == PreviewMaker::TilePicture  ? MediaData::tileImage(source)
                         : job == PreviewMaker::BlurPicture  ? MediaData::blurImage(source, bytes)
                         : job == PreviewMaker::RoundPicture ? roundImage(source, 160)
                                                             : Sticker::still(source, Sticker::kStickerPx);
    made.file = QString::fromLatin1("!");
    if (image.isNull() || !QDir().mkpath(QFileInfo(to).path()))
        return made;
    const QString part = partOf(to);
    const bool saved = jpeg ? image.save(part, "JPEG", job == PreviewMaker::BlurPicture ? 70 : 80) : image.save(part, "PNG");
    // QFile::rename doesn't replace: a target there now is the other process's, made from the same source.
    if (!saved || (!QFile::rename(part, to) && !QFile::exists(to))) {
        QFile::remove(part);
        return made;
    }
    QFile::remove(part);
    made.file = to;
    return made;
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
    , m_generation(0)
{
    m_flush.setSingleShot(true);
    m_flush.setInterval(kBatchMs);
    connect(&m_flush, SIGNAL(timeout()), this, SLOT(flush()));
    QtConcurrent::run(sweepOld);
}

void PreviewMaker::want(const QString &id, Job job, const QString &source, const QString &target)
{
    const Want w = { id, job, source, target, target.isEmpty() ? QString::fromLatin1("src:") + source : target, QByteArray() };
    add(w);
}

void PreviewMaker::wantBlur(const QString &id, const QString &source, const QByteArray &bytes, const QString &target)
{
    const Want w = { id, BlurPicture, source, target, target, source.isEmpty() ? bytes : QByteArray() };
    add(w);
}

void PreviewMaker::add(const Want &w)
{
    const bool queued = m_known.contains(w.key);
    m_known[w.key].insert(w.id);
    if (queued)
        return;
    m_queue.append(w);
    pump();
}

QString PreviewMaker::blurFile(const QString &source, const QByteArray &bytes)
{
    const QByteArray name = QCryptographicHash::hash(source.isEmpty() ? bytes : source.toUtf8(), QCryptographicHash::Md5).toHex();
    return QDir::homePath() + "/cache/previews/bl-" + QString::fromLatin1(name.left(16)) + ".jpg";
}

void PreviewMaker::forget()
{
    ++m_generation;
    m_have.clear();
    m_info.clear();
    m_failed.clear();
    // Queued jobs stay (they look at the disk again); running ones report nothing (onMade).
}

void PreviewMaker::pump()
{
    while (m_running < kJobs && !m_queue.isEmpty()) {
        const Want w = m_queue.takeFirst();
        QFutureWatcher<Made> *watcher = new QFutureWatcher<Made>(this);
        watcher->setProperty("key", w.key);
        watcher->setProperty("job", w.job);
        watcher->setProperty("source", w.source);
        watcher->setProperty("generation", roundGeneration());
        watcher->setProperty("ours", m_generation);
        connect(watcher, SIGNAL(finished()), this, SLOT(onMade()));
        watcher->setFuture(QtConcurrent::run(&make, w.job, w.source, w.target, w.bytes));
        ++m_running;
    }
}

void PreviewMaker::onMade()
{
    QFutureWatcher<Made> *watcher = static_cast<QFutureWatcher<Made> *>(sender());
    watcher->deleteLater();
    --m_running;
    const QString key = watcher->property("key").toString();
    const int job = watcher->property("job").toInt();
    const QString source = watcher->property("source").toString();
    const Made result = watcher->result();
    const QString made = result.file;
    // A cache clear took its file: asked again when next shown.
    const bool cleared = watcher->property("ours").toInt() != m_generation
                         || (job == RoundPicture && watcher->property("generation").toInt() != roundGeneration());
    if (made.isEmpty() || (cleared && made != QLatin1String("!"))) {
        // Forgotten so a later ask goes again; not named in ready(), or the redraw would ask again at once.
        m_known.take(key);
        if (job == RoundPicture)
            roundForget(source);
    } else if (made == QLatin1String("!")) {
        // Stays in m_known: not retried until restart. Its rows are read again so a sticker's spinner gives way (failed()).
        qDebug() << "preview: not made:" << key;
        m_failed.insert(key);
        m_done += m_known.value(key);
        m_failedTargets << key;
        if (!m_flush.isActive())
            m_flush.start();
    } else {
        if (job == RoundPicture)
            roundKnown(source, made);
        m_have.insert(made);
        if (!result.info.isEmpty())
            m_info.insert(made, result.info);
        m_done += m_known.take(key);
        m_madeTargets << made;
        if (!m_flush.isActive())
            m_flush.start();
    }
    pump();
}

void PreviewMaker::flush()
{
    const QStringList ids = m_done.toList();
    const QStringList targets = m_madeTargets, failed = m_failedTargets;
    m_done.clear();
    m_madeTargets.clear();
    m_failedTargets.clear();
    emit made(targets, failed);
    emit ready(ids);
}
