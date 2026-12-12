#include "media/Sticker.h"

#include "core/EngineLink.h"
#include "media/PreviewMaker.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <rlottie_capi.h>
#include <string.h>
#include <webp/demux.h>
#include <zlib.h>

using Sticker::kStickerPx;

static QImage firstFrame(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QImage();
    const QByteArray bytes = f.readAll();
    WebPData data = { reinterpret_cast<const uint8_t *>(bytes.constData()), size_t(bytes.size()) };
    // The decoder allocates the whole canvas (4 bytes a pixel) for whatever a sender claims; stickers are 512 px.
    int w = 0, h = 0;
    if (!WebPGetInfo(data.bytes, data.size, &w, &h) || w > 2048 || h > 2048)
        return QImage();
    WebPAnimDecoderOptions options;
    if (!WebPAnimDecoderOptionsInit(&options))
        return QImage();
    // B, G, R, premultiplied alpha: Format_ARGB32_Premultiplied on little-endian ARM.
    options.color_mode = MODE_bgrA;
    WebPAnimDecoder *decoder = WebPAnimDecoderNew(&data, &options);
    if (!decoder)
        return QImage();
    QImage image;
    WebPAnimInfo info;
    uint8_t *pixels = 0; // copied: the decoder frees it
    int timestamp = 0;
    if (WebPAnimDecoderGetInfo(decoder, &info) && WebPAnimDecoderGetNext(decoder, &pixels, &timestamp)) {
        const int width = int(info.canvas_width), height = int(info.canvas_height);
        image = QImage(pixels, width, height, width * 4, QImage::Format_ARGB32_Premultiplied).copy();
    }
    WebPAnimDecoderDelete(decoder);
    return image;
}

bool Sticker::isTgs(const QString &path)
{
    QFile f(path);
    unsigned char magic[2];
    return f.open(QIODevice::ReadOnly) && f.read(reinterpret_cast<char *>(magic), 2) == 2 && magic[0] == 0x1f
        && magic[1] == 0x8b;
}

QByteArray Sticker::tgsJson(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QByteArray();
    const QByteArray zipped = f.readAll();
    z_stream zs;
    memset(&zs, 0, sizeof zs);
    if (inflateInit2(&zs, 15 + 16) != Z_OK)
        return QByteArray();
    zs.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(zipped.constData()));
    zs.avail_in = uInt(zipped.size());
    const int kChunk = 64 * 1024, kMax = 16 * 1024 * 1024;
    QByteArray json;
    int ret = Z_OK;
    while (ret == Z_OK && json.size() <= kMax) {
        const int have = json.size();
        json.resize(have + kChunk);
        zs.next_out = reinterpret_cast<Bytef *>(json.data()) + have;
        zs.avail_out = kChunk;
        ret = inflate(&zs, Z_NO_FLUSH);
        json.resize(have + kChunk - int(zs.avail_out));
    }
    inflateEnd(&zs);
    return ret == Z_STREAM_END && json.size() <= kMax ? json : QByteArray();
}

static QImage tgsFirstFrame(const QString &path, int side)
{
    const QByteArray json = Sticker::tgsJson(path);
    if (json.isEmpty())
        return QImage();
    Lottie_Animation *animation = lottie_animation_from_data(json.constData(), path.toUtf8().constData(), "");
    if (!animation)
        return QImage();
    // rlottie's premultiplied 0xAARRGGBB is B, G, R, A in memory on ARM.
    QImage image(side, side, QImage::Format_ARGB32_Premultiplied);
    image.fill(0);
    lottie_animation_render(animation, 0, reinterpret_cast<uint32_t *>(image.bits()), side, side, image.bytesPerLine());
    lottie_animation_destroy(animation);
    return image;
}

// A TGS's frame 0, a WebP's first frame, else Qt's readers (a JPEG or PNG thumbnail). Null on failure.
QImage Sticker::still(const QString &path, int side)
{
    QImage image = Sticker::isTgs(path) ? tgsFirstFrame(path, side) : firstFrame(path);
    if (image.isNull())
        image = QImage(path);
    if (image.width() > side || image.height() > side)
        image = image.scaled(side, side, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return image;
}

static QString cached(const QString &file, const QString &path, int side)
{
    if (!QFile::exists(file)) {
        const QImage image = Sticker::still(path, side);
        if (image.isNull() || !QDir().mkpath(QFileInfo(file).path()))
            return QString();
        if (!image.save(file, "PNG")) {
            QFile::remove(file);
            return QString();
        }
    }
    return file;
}

// Named by the path's hash: every message of a sticker shares the file.
static QString stillFile(const QString &path, int side)
{
    return QDir::homePath() + "/cache/previews/st-" + QString::number(side) + "-" + QString::number(qHash(path), 16) + ".png";
}

// Named by file, so a sent sticker's row keeps it when its temporary id changes. "" until PreviewMaker makes it, or when
// the file doesn't decode (not retried until restart).
// ponytail: two at a time, in the order rows were read; no priority for rows on screen.
QString Sticker::picture(const QString &id, const QString &path)
{
    const QString file = stillFile(path, kStickerPx);
    if (QFile::exists(file))
        return file;
    PreviewMaker::instance()->want(id, PreviewMaker::StickerPicture, path, file);
    return QString();
}

void Sticker::pictureSoon(const QString &id, const QString &path)
{
    PreviewMaker::instance()->want(id, PreviewMaker::StickerPicture, path, stillFile(path, kStickerPx));
}

QString Sticker::pictureFile(const QString &path)
{
    return stillFile(path, kStickerPx);
}

bool Sticker::pictureFailed(const QString &path)
{
    return PreviewMaker::instance()->failed(stillFile(path, kStickerPx));
}

// Keyed by path and side so the grid's and the preview's sizes don't share a file. Worker-safe.
QString Sticker::gridPicture(const QString &path, int side)
{
    return cached(stillFile(path, side), path, side);
}

QString Sticker::fetch(EngineLink *engine, const QString &chat, const QString &id, QSet<QString> &asked, bool preview)
{
    if (!engine || asked.contains(id))
        return QString();
    QVariantMap args;
    args["chat"] = chat;
    args["id"] = id;
    if (preview)
        args["preview"] = true;
    const QString request = engine->requestQuiet("media.get", args);
    if (!request.isEmpty())
        asked.insert(id);
    return request;
}
