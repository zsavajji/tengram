#include "media/RoundPicture.h"

#include <QAtomicInt>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImageReader>
#include <QPainter>

#include "media/PreviewMaker.h"

// By path, size and time. Emptied with the cache.
static QHash<QString, QString> s_round;
// By path alone.
static QHash<QString, QString> s_roundSoon;
// Raised on the UI thread, read on the chat list's reader.
static QAtomicInt s_roundGen(0);

void roundClear()
{
    s_roundSoon.clear();
    s_round.clear();
    s_roundGen.ref();
}

int roundGeneration()
{
    return s_roundGen.fetchAndAddOrdered(0);
}

// Painted through an ellipse brush: a clip path has no anti-aliased edge.
// ponytail: never pruned; Clear cache empties it. Prune with the other caches if it grows.
static QString roundFilePath(const QString &path, int size, uint modified)
{
    const QString key = path + QChar('@') + QString::number(size) + QChar('@') + QString::number(modified);
    const QByteArray name = QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Md5).toHex();
    return QDir::homePath() + "/cache/round/" + QString::fromLatin1(name) + ".png";
}

QString roundFileOf(const QString &path)
{
    const QFileInfo file(path);
    if (!file.isFile())
        return QString();
    return roundFilePath(path, 160, file.lastModified().toTime_t());
}

// Worker-safe: only QImageReader, QImage and QPainter on a QImage.
QImage roundImage(const QString &path, int size)
{
    QImageReader reader(path);
    QSize to = reader.size();
    if (!to.isValid())
        return QImage();
    if (qMin(to.width(), to.height()) > size) {
        to.scale(size, size, Qt::KeepAspectRatioByExpanding);
        reader.setScaledSize(to);
    }
    const QImage image = reader.read();
    if (image.isNull())
        return QImage();
    const int side = qMin(image.width(), image.height());
    QImage disc(side, side, QImage::Format_ARGB32);
    disc.fill(0);
    QPainter painter(&disc);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QBrush(image.copy((image.width() - side) / 2, (image.height() - side) / 2, side, side)));
    painter.drawEllipse(QRectF(0, 0, side, side));
    painter.end();
    return disc;
}

QString roundPhoto(const QString &path, int size)
{
    const QFileInfo file(path);
    if (!file.isFile())
        return QString();
    const QString key = path + QChar('@') + QString::number(size) + QChar('@') + QString::number(file.lastModified().toTime_t());
    const QString known = s_round.value(key);
    if (!known.isEmpty())
        return known;
    const QString out = roundFilePath(path, size, file.lastModified().toTime_t());
    if (!QFile::exists(out)) {
        const QImage disc = roundImage(path, size);
        if (disc.isNull())
            return QString();
        if (!QDir().mkpath(QDir::homePath() + "/cache/round/") || !disc.save(out, "PNG")) {
            QFile::remove(out);
            return QString();
        }
    }
    s_round.insert(key, out);
    return out;
}

// path -> round file, "" while being made.
QString roundPhotoSoon(const QString &path)
{
    const QHash<QString, QString>::const_iterator known = s_roundSoon.constFind(path);
    if (known != s_roundSoon.constEnd())
        return known.value();
    s_roundSoon.insert(path, QString());
    PreviewMaker::instance()->want("round:" + path, PreviewMaker::RoundPicture, path, QString());
    return QString();
}

void roundKnown(const QString &path, const QString &file)
{
    s_roundSoon.insert(path, file);
}

void roundForget(const QString &path)
{
    s_roundSoon.remove(path);
}
