#include "media/MediaData.h"
#include "media/PreviewMaker.h"
#include "media/Sticker.h"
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

// "m:ss"
QString MediaData::clock(int seconds)
{
    return QString("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QChar('0'));
}

// The bubble's picture for a downloaded photo (step 6.3): a JPEG whose short side is at most 640 px
// (long side 1280), made the first time from the file and kept in data/cache/previews/ as
// ph-<hash of the file's path><suffix> (the engine wipes data/cache/ on unlink). By the file and not the message: a
// channel's post and its copy in the discussion group are two messages of one photo, and the copy made its preview again
// when the comments opened (the user, 2026-11-28); and a message's id is its chat's own, so two chats' photos could
// share a name. id is only the row PreviewMaker tells when the file is made. The suffix tells the picture's source apart: "-640.jpg"
// for the photo itself, "-p640.jpg" for the display-size file the engine fetches before the photo is opened, so
// the photo's own, sharper preview is made when it arrives instead of reusing the small one. The
// engine decodes no picture, and Qt's reader decodes straight to the smaller size. Fills width and
// height from the file when the row has none (its header, a few ms). Returns the preview's path, "" when
// it isn't made yet or can't be: the bubble's Image is made from the path, so Cascades reads and decodes the file
// off the UI thread and the model holds no bytes of it (they were read here for every row, and kept).
// A preview not made yet is asked of PreviewMaker, which makes it on a worker thread (~290 ms a photo on the Q10, 21 of
// them froze the UI for 5.9 s when a chat opened) and tells the model when it is there, which reads the row again; the
// row shows its inline thumbnail meanwhile.
// ponytail: two photos at a time, in the order the rows were read (the newest first); no priority for the ones on screen.
static const int PreviewSide = 640; // the knob: the preview's short side, in px
static QString preview(const QString &id, const QString &path, const char *suffix, int &width, int &height)
{
    const QString file = QDir::homePath() + "/cache/previews/ph-"
                         + QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Md5).toHex().left(16))
                         + suffix;
    const bool have = QFile::exists(file);
    if (width <= 0 || height <= 0) {
        const QSize size = QImageReader(path).size(); // from the header
        width = size.width();
        height = size.height();
    }
    if (have)
        return file;
    PreviewMaker::instance()->want(id, PreviewMaker::PhotoPreview, path, file);
    return QString();
}

// The photo at path decoded straight to its preview's size (null when it can't be read): what PreviewMaker saves. Only
// QImageReader is touched: a worker thread calls it.
QImage MediaData::previewImage(const QString &path)
{
    QImageReader reader(path);
    QSize to = reader.size(); // from the header
    if (!to.isValid())
        return QImage();
    // The card is ~640 px wide and crops to a square: the short side sets the sharpness.
    // A panorama's long side is capped so its decoded image stays a few MB.
    if (qMin(to.width(), to.height()) > PreviewSide)
        to.scale(PreviewSide, PreviewSide, Qt::KeepAspectRatioByExpanding);
    if (qMax(to.width(), to.height()) > 2 * PreviewSide)
        to.scale(2 * PreviewSide, 2 * PreviewSide, Qt::KeepAspectRatio);
    reader.setScaledSize(to);
    return reader.read();
}

// A spoiler's picture under its cover (step 6.6d): down to 12 px and up again, Qt's smooth scaling
// twice, so there's no filter of our own to write. Empty when it can't be read: the bubble then shows
// its plain box, never the sharp picture.
// ponytail: blurred again each time its row is read; keep the bytes if a chat of many spoilers stutters.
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

// What a reply and the long-press menu show for a message whose text is empty.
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
    // A text's link preview picture (step 6.5f), before the return below: kind 0 is no media. An
    // Image even when empty, as thumb below, so a recycled card never keeps another row's.
    if (kind == 0) {
        data["linkThumb"] = QVariant::fromValue(thumb.isEmpty() ? bb::cascades::Image()
                                                                : bb::cascades::Image(thumb));
        data["hasLinkThumb"] = !thumb.isEmpty();
    }
    if (media.isEmpty())
        return false;
    // The inline thumbnail stands in when there is no readable photo or sticker, and until the photo's preview or the
    // sticker's picture is made (PreviewMaker). A photo's preview and a sticker's picture are shown from their files; only a
    // spoiler's is read here, to blur it.
    QByteArray shown = thumb;
    QString file;
    if (kind == 1 && mediaState == 2 && !path.isEmpty()) {
        file = preview(id, path, "-640.jpg", width, height);
    } else if (kind == 1 && !previewPath.isEmpty()) {
        // Not downloaded yet, but the engine has fetched a display-size file (it has the photo's aspect ratio, so
        // the row's width and height stand).
        file = preview(id, previewPath, "-p640.jpg", width, height);
    } else if (kind == 2 && !previewPath.isEmpty() && QFile::exists(previewPath)) {
        // A video's own JPEG thumbnail, drawn as it is; a file TDLib has since dropped leaves the minithumbnail.
        file = previewPath;
    } else if (kind == 9) {
        // A location's map, the PNG the engine fetched for its point (the caller has checked it is there), drawn as it is.
        file = previewPath;
    } else if (kind == 5 && mediaState == 2 && !path.isEmpty()) {
        file = Sticker::picture(id, path); // "" until PreviewMaker has made it: the thumbnail in shown stands
    }
    if (blur) {
        QFile f(file);
        if (!file.isEmpty() && f.open(QIODevice::ReadOnly))
            shown = f.readAll();
        file.clear();
        shown = blurred(shown);
    }
    // A location's map is always twice as wide as tall (640 x 320, docs/protocol.md), here or still to come.
    if (kind == 9) {
        width = 2;
        height = 1;
    }
    // Always an Image, an empty one without a thumbnail: a recycled card assigned undefined would
    // keep the picture of the row it showed before.
    data["thumb"] = QVariant::fromValue(!file.isEmpty() ? bb::cascades::Image(QUrl::fromLocalFile(file))
                                        : shown.isEmpty() ? bb::cascades::Image()
                                                          : bb::cascades::Image(shown));
    data["hasThumb"] = !file.isEmpty() || !shown.isEmpty();
    data["ratio"] = width > 0 && height > 0 ? double(height) / width : 0.75;
    data["mediaState"] = mediaState;
    data["path"] = path;
    // A downloaded TGS (Lottie) sticker, which StickerPlayer plays; always set, so a recycled card never reads another row's.
    // A sticker file's kind never changes, so the sniff of its first bytes is made once: one entry per sticker seen. fill()
    // runs on the UI thread only.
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
    // A contact's text is its names (step 6.5d).
    data["summary"] = (kind == 4 || kind == 10) && !text.isEmpty() ? text : kindName(kind);
    return true;
}
