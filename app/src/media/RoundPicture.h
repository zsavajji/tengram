#ifndef ROUNDPICTURE_H
#define ROUNDPICTURE_H

#include <QImage>
#include <QString>

// The picture cut to a disc, for Round mode (Cascades has no clipping). "" when it can't be read or written; callers show
// it as it is. size is the most px of a side.
QString roundPhoto(const QString &path, int size = 160);

// The disc roundPhoto saves; null when unreadable. Worker-safe: only QImageReader, QImage and QPainter.
QImage roundImage(const QString &path, int size);

// Never touches files on the UI thread: returns the copy if known, else "" while PreviewMaker finds or makes it on a worker
// and reports through roundKnown and ready("round:<path>"). Keyed by path alone.
QString roundPhotoSoon(const QString &path);
// "" when the picture isn't there. Not for the UI thread; PreviewMaker and the chat list's reader call it.
QString roundFileOf(const QString &path);
void roundForget(const QString &path);
// UI thread only.
void roundKnown(const QString &path, const QString &file);
// Raised by roundClear; a worker that remembers copies forgets them when it changes. Any thread.
int roundGeneration();
// UI thread only.
void roundClear();

#endif
