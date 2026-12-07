#ifndef ROUNDPICTURE_H
#define ROUNDPICTURE_H

#include <QImage>
#include <QString>

// A copy of the picture at `path` cut to a disc, for Round mode: Cascades has no clipping, so the corners are transparent in
// the file. "" when the picture can't be read or the copy written; the callers then show the picture as it is. `size` is the
// px the copy's side is at most: 160 for a tile, more for the profile pages' big pictures.
QString roundPhoto(const QString &path, int size = 160);

// The disc image roundPhoto saves: the picture at `path` read at `size` px at most, cut to its centre square and painted
// through an ellipse brush. Null when the picture can't be read. It touches only QImageReader, QImage and QPainter on a
// QImage, so a worker thread may call it (PreviewMaker's RoundPicture job does).
QImage roundImage(const QString &path, int size);

// For the chat's cards and the chat list's rows: the round copy of a sender's or a chat's picture (160 px) if it is known,
// else "" and the lookup or the making is asked of PreviewMaker, which looks for it on a worker and makes it if it isn't
// there, then tells roundKnown and names "round:<path>" in ready(). No file is touched on the UI thread, nor for a
// picture already found or being made: fillTile runs at every fill of a card (606 of 828 ms of one open's fills, the
// Classic, 1.0.0.99), and the chat list fills a row for each chat scrolled to. A sender's picture has its own file name
// per picture, so its path alone is the key here (roundPhoto's key has the file's time, for the profile's own, rewritten in place).
QString roundPhotoSoon(const QString &path);
// The file roundPhotoSoon's copy of the picture at path has (160 px, named by the picture's path and time), "" when the
// picture isn't there. It looks at the picture's file and touches nothing else (QFileInfo, a hash), so a worker may call
// it: PreviewMaker and the chat list's reader do, so the UI thread never does.
QString roundFileOf(const QString &path);
// The picture at path isn't there: the next roundPhotoSoon(path) asks again.
void roundForget(const QString &path);
// What a worker found for roundPhotoSoon(path): the copy's file. The next roundPhotoSoon(path) returns it, with no file
// looked at. UI thread only, as roundPhotoSoon.
void roundKnown(const QString &path, const QString &file);
// How many times the round copies were cleared (roundClear, with the cache): a worker that remembers copies it
// found (the chat list's reader) forgets them when this changed, and what it found under an older count is not used.
// Any thread may read it.
int roundGeneration();
// The cache is being cleared: every round copy is forgotten, and roundGeneration's count goes up. UI thread only.
void roundClear();

#endif
