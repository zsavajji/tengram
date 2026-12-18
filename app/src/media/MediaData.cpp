#include "media/MediaData.h"
#include "media/PreviewMaker.h"
#include "media/Sticker.h"
#include "core/CardStyle.h"
#include "core/sizes.h"

#include <bb/cascades/Image>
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
// "-640.jpg" is the photo, "-p640.jpg" the display-size file fetched before opening. Made (or found) on a worker by PreviewMaker.
static const int PreviewSide = 640;
static QString previewFile(const QString &path, const QString &suffix)
{
    return QDir::homePath() + "/cache/previews/ph-"
           + QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Md5).toHex().left(16)) + suffix;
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

QImage MediaData::blurImage(const QString &path, const QByteArray &bytes)
{
    QImage in;
    if (!path.isEmpty()) {
        // Decoded small: the blur keeps nothing finer.
        QImageReader reader(path);
        QSize to = reader.size();
        if (!to.isValid())
            return QImage();
        to.scale(48, 48, Qt::KeepAspectRatio);
        reader.setScaledSize(to);
        in = reader.read();
    } else {
        in = QImage::fromData(bytes);
    }
    if (in.isNull())
        return QImage();
    return in.scaled(12, 12, Qt::KeepAspectRatio, Qt::SmoothTransformation)
        .scaled(160, 160, Qt::KeepAspectRatio, Qt::SmoothTransformation);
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
                     const QLocale &locale, bool blur, Need *need)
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
    // The inline thumbnail stands in until the preview is made. A covered picture never shows itself: its blur, from its file (or the
    // inline thumbnail when there is none), else a plain box (hasThumb false), also when the blur can't be made.
    QByteArray shown = thumb;
    QString file;
    Need want;
    if (kind == 1 && mediaState == 2 && !path.isEmpty()) {
        want.job = PreviewMaker::PhotoPreview;
        want.source = path;
        want.target = previewFile(path, "-640.jpg");
    } else if (kind == 1 && !previewPath.isEmpty()) {
        want.job = PreviewMaker::PhotoPreview;
        want.source = previewPath;
        want.target = previewFile(previewPath, "-p640.jpg");
    } else if (kind == 2 && !previewPath.isEmpty()) {
        file = previewPath; // the caller has checked it is there
    } else if (kind == 9) {
        file = previewPath;
    } else if (kind == 5 && mediaState == 2 && !path.isEmpty()) {
        want.job = PreviewMaker::StickerPicture;
        want.source = path;
        want.target = Sticker::pictureFile(path);
    }
    PreviewMaker *maker = PreviewMaker::instance();
    // A photo whose row has no size gets its source's, which the worker read with the preview.
    if (want.job == PreviewMaker::PhotoPreview && (width <= 0 || height <= 0)) {
        const QVariantMap info = maker->info(want.target);
        width = info.value("width").toInt();
        height = info.value("height").toInt();
    }
    if (blur) {
        const QString from = want.job >= 0 ? want.source : file;
        want = Need();
        if (!from.isEmpty() || !thumb.isEmpty()) {
            want.job = PreviewMaker::BlurPicture;
            want.source = from;
            want.bytes = from.isEmpty() ? thumb : QByteArray();
            want.target = PreviewMaker::blurFile(from, thumb);
        }
        file.clear();
        shown.clear();
    }
    if (want.job >= 0 && maker->have(want.target)) {
        file = want.target;
        want = Need();
    }
    if (want.job >= 0) {
        if (need)
            *need = want;
        else if (want.job == PreviewMaker::BlurPicture)
            maker->wantBlur(id, want.source, want.bytes, want.target);
        else
            maker->want(id, PreviewMaker::Job(want.job), want.source, want.target);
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
    // Whether a sticker is animated: the worker sniffed it with its still (PreviewMaker::info); false until then.
    const bool tgs = kind == 5 && mediaState == 2 && !path.isEmpty()
                     && maker->info(Sticker::pictureFile(path)).value("tgs").toBool();
    data["tgs"] = tgs;
    data["sizeText"] = sizeText(size, locale);
    data["durationText"] = (kind == 2 || kind == 8) && duration > 0 ? clock(duration) : QString();
    data["fileName"] = kind == 4 ? text : QString();
    data["summary"] = (kind == 4 || kind == 10) && !text.isEmpty() ? text : kindName(kind);
    return true;
}
