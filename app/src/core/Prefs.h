#ifndef PREFS_H
#define PREFS_H

#include <QSettings>
#include <QVariantMap>

// The preferences that code below the Settings page reads. Settings keeps them in step with settings.ini.
namespace Prefs {

// Animated stickers: 0 loop, 1 play once, 2 off.
int stickerPlay();
void setStickerPlay(int mode);

// The sticker size's factor; size is 0 small, 1 normal, 2 large.
qreal stickerScale();
void setStickerSize(int size);

// The Data and storage preferences as prefs.set takes them, read from file with their defaults and limits.
QVariantMap data(const QSettings &file);

}

#endif
