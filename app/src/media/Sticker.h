#ifndef STICKER_H
#define STICKER_H

#include <QByteArray>
#include <QImage>
#include <QSet>
#include <QString>

class EngineLink;

// Neither Qt 4.8 nor the phone reads WebP, so libwebp decodes it. A TGS (Lottie) sticker's picture is frame 0 from rlottie
// (libtgs.so); StickerPlayer plays the rest.
namespace Sticker {
// Side in px of a sticker's picture and animation frames.
const int kStickerPx = 180;

// PNG of the first frame in cache/previews/, one per sticker file. "" until PreviewMaker makes it on a worker, or when it
// can't be decoded.
QString picture(const QString &id, const QString &path);
// Never made until the app restarts.
bool pictureFailed(const QString &path);
// For a caller that must not touch the disk on the UI thread: asks PreviewMaker at once (its worker finds the file made already) and
// answers "" now; pictureFile() names the file once ready() has said so.
void pictureSoon(const QString &id, const QString &path);
QString pictureFile(const QString &path);

// At most side square. Null on failure. Worker-safe (QImage, QFile, libwebp, rlottie only).
QImage still(const QString &path, int side);

// PNG cache/previews/st-<side>-<hash of path>.png, made the first time; "" on failure. Worker-safe.
QString gridPicture(const QString &path, int side);

// Starts with the two gzip bytes, which a WebP doesn't; the UI looks at the file so a row already in chats.db works.
bool isTgs(const QString &path);

// NUL-terminated for rlottie; empty when unreadable, not inflatable or over 16 MB. Worker-safe (QFile and zlib only).
QByteArray tgsJson(const QString &path);

// Asks the engine quietly for a sticker still on the server, once per id (asked takes id); the msgs event then re-reads the
// row. preview asks for a photo's display-size picture or a video's thumbnail instead. Returns the request id, "" when none
// went out.
QString fetch(EngineLink *engine, const QString &chat, const QString &id, QSet<QString> &asked, bool preview = false);
}

#endif
