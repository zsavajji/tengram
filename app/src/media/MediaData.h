#ifndef MEDIADATA_H
#define MEDIADATA_H

#include <QByteArray>
#include <QImage>
#include <QLocale>
#include <QString>
#include <QVariantMap>

namespace MediaData {
QString clock(int seconds);

// "" for kinds without a name.
QString kindName(int kind);

// Short side at most 640 px, long at most 1280; null when unreadable. Worker-thread safe.
QImage previewImage(const QString &path);

// A grid's small copy of a picture file (the shared media page's tiles): short side a tile's, a third of 720 px or a quarter of
// the Passport's 1440. tile() is the cached file in cache/previews/, "" until PreviewMaker has made it for row `id` (it says
// ready then); tileImage() makes it on the worker.
QString tile(const QString &id, const QString &source);
QString tileFile(const QString &source); // where tile() keeps it, there or not
QImage tileImage(const QString &path);
// A covered picture as the card shows it: down to 12 px and up to 160. From the file, else from bytes; null when unreadable.
// Worker-thread safe.
QImage blurImage(const QString &path, const QByteArray &bytes);

// The picture file a row waits for (PreviewMaker): its job (-1 none), source, target, and bytes for a blur with no file.
struct Need
{
    int job;
    QString source;
    QString target;
    QByteArray bytes;
    Need() : job(-1) {}
};

// Sets the media keys from the row's columns (kind is messages.kind, 0 deleted); returns whether it is media.
// media: "photo", "video", "doc", "sticker", "audio", "location", "contact" or "" (always set); thumb, hasThumb, ratio,
// mediaState, path, tgs, sizeText, durationText, fileName only for media; blur for a spoiler.
// previewPath is the row's extra.preview: a display-size photo, a video's JPEG thumbnail or a location's map PNG (ratio
// 0.5).
// A text (kind 0) gets linkThumb and hasLinkThumb.
// Nothing is read from the disk: a picture file PreviewMaker hasn't made or found yet (have()) is asked for, and the row shows
// the inline thumbnail meanwhile; a covered picture (blur) shows only its blur, a plain box until that is made. need given: the
// job goes there, for the caller to ask when the row is shown; else it is asked now, for row `id`.
bool fill(QVariantMap &data, const QString &id, int kind, const QString &text,
          const QByteArray &thumb, int width, int height, qint64 size, int duration,
          int mediaState, const QString &path, const QString &previewPath, const QLocale &locale,
          bool blur, Need *need = 0);
}

#endif
