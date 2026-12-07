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

// The round copies roundPhoto has made, by the picture's path, size and time: a list scrolling asks again and again. Emptied
// with the cache, which holds the files.
static QHash<QString, QString> s_round;
// roundPhotoSoon's: by the picture's path alone.
static QHash<QString, QString> s_roundSoon;
// roundGeneration's count: raised on the UI thread, read on the chat list's reader.
static QAtomicInt s_roundGen(0);

void roundClear()
{
    s_roundSoon.clear();
    s_round.clear(); // the round pictures' names: their files are about to go
    s_roundGen.ref(); // and the chat list's reader forgets the ones it found
}

int roundGeneration()
{
    return s_roundGen.fetchAndAddOrdered(0);
}

// Round mode's pictures (the user's ask, 2026-11-19): the file is read scaled to `size` px on its short side at most (160 for a
// tile, 74 px on the Classic; 400 for a profile page's, 20 du, the user, 2026-11-19: 160 was blurred there), cut to its centre
// square and painted into a transparent image through an ellipse brush, which has anti-aliased edges where a clip path has
// none. Named by an md5 of the path, the size and the file's time, in data/cache/round/: a new picture is a new file (the
// profile's own is rewritten under one path), a size has its own, and one already made is not drawn again.
// ponytail: never pruned (about 15 KB a tile, 100 KB a profile picture); Clear cache empties it. Prune it with the other
// caches if it ever grows.
// The round copy's file for a picture: named by an md5 of the path, the size and the file's time (modified, in seconds).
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

// The disc itself: the picture read scaled and painted into a transparent image, null when it can't be read. It touches
// only QImageReader, QImage and QPainter on a QImage, so a worker thread may call it (PreviewMaker does).
QImage roundImage(const QString &path, int size)
{
    QImageReader reader(path);
    QSize to = reader.size(); // from the header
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

// roundPhotoSoon's memory (the header says what it is for): picture path -> its round file, "" while it is being made.
// Emptied with the cache (forgetRound), filled by roundKnown, and per picture when it isn't there (roundForget).
QString roundPhotoSoon(const QString &path)
{
    const QHash<QString, QString>::const_iterator known = s_roundSoon.constFind(path);
    if (known != s_roundSoon.constEnd())
        return known.value();
    // Not known yet: a worker looks for the copy and makes it if it isn't there (PreviewMaker's RoundPicture, with no
    // target: it finds it, roundFileOf), and tells roundKnown. "" here meanwhile, and no file looked at on the UI thread:
    // two checks for each picture scrolled to held the chat list 6 s on the Classic (1.0.6.210).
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
