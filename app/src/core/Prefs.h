#ifndef PREFS_H
#define PREFS_H

#include <QSettings>
#include <QVariantMap>

// Preferences read below the Settings page; Settings keeps them in step with settings.ini.
namespace Prefs {

int stickerPlay();
void setStickerPlay(int mode);

// size 0 small, 1 normal, 2 large.
qreal stickerScale();
void setStickerSize(int size);

// Data and storage prefs as prefs.set takes them.
QVariantMap data(const QSettings &file);

}

#endif
