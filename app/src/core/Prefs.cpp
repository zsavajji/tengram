#include "core/Prefs.h"

static int s_stickerPlay = 0;
static int s_stickerSize = 1;

int Prefs::stickerPlay() { return s_stickerPlay; }
void Prefs::setStickerPlay(int mode) { s_stickerPlay = mode; }

qreal Prefs::stickerScale()
{
    static const qreal scales[] = { 0.7, 1.0, 1.2 };
    return scales[s_stickerSize];
}
void Prefs::setStickerSize(int size) { s_stickerSize = size; }

// The defaults are the engine's; the limits are the ones it refuses a value outside of, which would leave the whole
// prefs.set unapplied.
QVariantMap Prefs::data(const QSettings &file)
{
    QVariantMap prefs;
    const QString net = file.value("autoNet", "wifi").toString();
    prefs["autoNet"] = net == "none" || net == "all" ? net : QString("wifi");
    prefs["autoPhotos"] = file.value("autoPhotos", true).toBool();
    prefs["autoVideoMB"] = qBound(0, file.value("autoVideoMB", 15).toInt(), 2000);
    prefs["autoFileMB"] = qBound(0, file.value("autoFileMB", 3).toInt(), 2000);
    prefs["galleryPrivate"] = file.value("galleryPrivate", false).toBool();
    prefs["galleryGroups"] = file.value("galleryGroups", false).toBool();
    prefs["galleryChannels"] = file.value("galleryChannels", false).toBool();
    const int keep = file.value("keepMB", 2048).toInt();
    prefs["keepMB"] = keep <= 0 ? 0 : qBound(256, keep, 20000);
    return prefs;
}
