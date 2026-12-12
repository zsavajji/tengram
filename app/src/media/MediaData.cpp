#include "media/MediaData.h"
#include "media/PreviewMaker.h"
#include "media/Sticker.h"
#include "core/CardStyle.h"
#include "core/sizes.h"

#include <bb/cascades/Image>
#include <QBuffer>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <QUrl>

QString MediaData::clock(int seconds)
{
    return QString("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QChar('0'));
}

// Photo preview JPEG in cache/previews/, named by the file's path (a channel post and its discussion copy share it).
// "-640.jpg" is the photo, "-p640.jpg" the display-size file fetched before opening. "" until PreviewMaker makes it on a
// worker.
// ponytail: two photos at a time, newest row first; no priority for rows on screen.
static const int PreviewSide = 640;
static QString previewFile(const QString &path, const QString &suffix)
{
    return QDir::homePath() + "/cache/previews/ph-"
           + QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Md5).toHex().left(16)) + suffix;
}

static QString preview(const QString &id, const QString &path, const char *suffix, int &width, int &height)
{
    const QString file = previewFile(path, suffix);
    const bool have = QFile::exists(file);
    if (width <= 0 || height <= 0) {
        const QSize size = QImageReader(path).size();
        width = size.width();
        height = size.height();
    }
    if (have)
        return file;
    PreviewMaker::instance()->want(id, PreviewMaker::PhotoPreview, path, file);
    return QString();
}

// Null when unreadable. Only QImageReader is touched: PreviewMaker's worker calls it.
static QImage scaled(const QString &path, int side)
{
    QImageReader reader(path);
    QSize to = reader.size();
    if (!to.isValid())
        return QImage();
    // The short side sets the sharpness; a panorama's long side is capped to bound the decoded size.
    if (qMin(to.width(), to.height()) > side)
        to.scale(side, side, Qt::KeepAspectRatioByExpanding);
    if (qMax(to.width(), to.height()) > 2 * side)
        to.scale(2 * side, 2 * side, Qt::KeepAspectRatio);
    reader.setScaledSize(to);
    return reader.read();
}

QImage MediaData::previewImage(const QString &path)
{
    return scaled(path, PreviewSide);
}

// A 640 px preview in each tile was a decode and 2 MB of texture a tile, fifty a page: the grid stuttered on the Classic.
static int tileSide()
{
    return Card::screen() >= 1440 ? 360 : 240;
}

QImage MediaData::tileImage(const QString &path)
{
    return scaled(path, tileSide());
}

QString MediaData::tileFile(const QString &source)
{
    return previewFile(source, QString("-t%1.jpg").arg(tileSide()));
}

QString MediaData::tile(const QString &id, const QString &source)
{
    const QString file = tileFile(source);
    if (QFile::exists(file))
        return file;
    PreviewMaker::instance()->want(id, PreviewMaker::TilePicture, source, file);
    return QString();
}

// Down to 12 px and up again; empty when unreadable.
// ponytail: blurred again each time its row is read; cache the bytes if a chat of many spoilers stutters.
static QByteArray blurred(const QByteArray &picture)
{
    const QImage in = QImage::fromData(picture);
    if (in.isNull())
        return QByteArray();
    const QImage out = in.scaled(12, 12, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                           .scaled(160, 160, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    return out.save(&buffer, "JPEG", 70) ? bytes : QByteArray();
}

QString MediaData::kindName(int kind)
{
    static const char *const names[] = { "", QT_TRANSLATE_NOOP("MediaData", "Photo"),
        QT_TRANSLATE_NOOP("MediaData", "Video"), "", QT_TRANSLATE_NOOP("MediaData", "Document"),
        QT_TRANSLATE_NOOP("MediaData", "Sticker"), "", "", QT_TRANSLATE_NOOP("MediaData", "Audio file"),
        QT_TRANSLATE_NOOP("MediaData", "Location"),
        QT_TRANSLATE_NOOP("MediaData", "Contact") };
    if (kind < 0 || kind >= int(sizeof names / sizeof *names) || !*names[kind])
        return QString();
    return QCoreApplication::translate("MediaData", names[kind]);
}

bool MediaData::fill(QVariantMap &data, const QString &id, int kind, const QString &text,
                     const QByteArray &thumb, int width, int height, qint64 size, int duration,
                     int mediaState, const QString &path, const QString &previewPath,
                     const QLocale &locale, bool blur)
{
    QString media;
    switch (kind) {
    case 1: media = "photo"; break;
    case 2: media = "video"; break;
    case 4: media = "doc"; break;
    case 5: media = "sticker"; break;
    case 8: media = "audio"; break;
    case 9: media = "location"; break;
    case 10: media = "contact"; break;
    }
    data["media"] = media;
    // An Image even when empty: a recycled card must not keep another row's.
    if (kind == 0) {
        data["linkThumb"] = QVariant::fromValue(thumb.isEmpty() ? bb::cascades::Image()
                                                                : bb::cascades::Image(thumb));
        data["hasLinkThumb"] = !thumb.isEmpty();
    }
    if (media.isEmpty())
        return false;
    // The inline thumbnail stands in until the preview exists. Only a spoiler's picture is read here, to blur it.
    QByteArray shown = thumb;
    QString file;
    if (kind == 1 && mediaState == 2 && !path.isEmpty()) {
        file = preview(id, path, "-640.jpg", width, height);
    } else if (kind == 1 && !previewPath.isEmpty()) {
        file = preview(id, previewPath, "-p640.jpg", width, height);
    } else if (kind == 2 && !previewPath.isEmpty() && QFile::exists(previewPath)) {
        file = previewPath;
    } else if (kind == 9) {
        file = previewPath;
    } else if (kind == 5 && mediaState == 2 && !path.isEmpty()) {
        file = Sticker::picture(id, path);
    }
    if (blur) {
        QFile f(file);
        if (!file.isEmpty() && f.open(QIODevice::ReadOnly))
            shown = f.readAll();
        file.clear();
        shown = blurred(shown);
    }
    // A location's map is 640 x 320.
    if (kind == 9) {
        width = 2;
        height = 1;
    }
    // Always an Image: a recycled card assigned undefined keeps the previous row's.
    data["thumb"] = QVariant::fromValue(!file.isEmpty() ? bb::cascades::Image(QUrl::fromLocalFile(file))
                                        : shown.isEmpty() ? bb::cascades::Image()
                                                          : bb::cascades::Image(shown));
    data["hasThumb"] = !file.isEmpty() || !shown.isEmpty();
    data["ratio"] = width > 0 && height > 0 ? double(height) / width : 0.75;
    data["mediaState"] = mediaState;
    data["path"] = path;
    // The sniff of a sticker's first bytes is made once per sticker (UI thread only).
    bool tgs = false;
    if (kind == 5 && mediaState == 2 && !path.isEmpty()) {
        static QHash<QString, bool> sniffed;
        QHash<QString, bool>::const_iterator it = sniffed.constFind(path);
        if (it == sniffed.constEnd())
            it = sniffed.insert(path, Sticker::isTgs(path));
        tgs = it.value();
    }
    data["tgs"] = tgs;
    data["sizeText"] = sizeText(size, locale);
    data["durationText"] = (kind == 2 || kind == 8) && duration > 0 ? clock(duration) : QString();
    data["fileName"] = kind == 4 ? text : QString();
    data["summary"] = (kind == 4 || kind == 10) && !text.isEmpty() ? text : kindName(kind);
    return true;
}
