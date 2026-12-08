#ifndef ALBUMBUBBLE_H
#define ALBUMBUBBLE_H

#include <bb/cascades/CustomControl>
#include <QList>
#include <QString>
#include <QVariantMap>

namespace bb {
namespace cascades {
class Container;
class Label;
class ListView;
class TouchEvent;
class UIConfig;
}
}

class AlbumTile;
class MediaBubble;

// An album of photos and videos (MessageModel makes the entry; Albums.h has the rule) as square tiles, two by two: two side by
// side, three as two over one wide tile, four or more as four. With more than four the fourth is darkened with "+N" (the album's
// size less 3) and opens the album's page (the list's showAlbum); the others open their member (openMedia). The four tiles are
// fixed and take their picture from the current msg, so a recycled row never keeps the previous row's. msg is the first member's
// map plus album (members' maps, oldest first) and albumCount. An album of files (albumFiles) is a column of MediaBubbles, each
// with its caption but the last's, which is the card's text. Its bubbles are made for the largest album shown and kept.
// ponytail: the long-press menu, reactions and search tint are the first member's, so Reply, Delete and Forward act on that one
// only; Download acts on the file the finger is on (pressedFile), none with the trackpad; per-member menus if that is missed.
class AlbumBubble : public bb::cascades::CustomControl
{
    Q_OBJECT
public:
    explicit AlbumBubble(bb::cascades::ListView *list);

    void show(const QVariantMap &msg);
    bb::cascades::Container *stamp() const { return m_stamp; }
    // The file under the finger (an album of files): its map, empty when none.
    QVariantMap pressedFile() const;
    // The long-press menu is open: the pressed file stays tinted until release() (the menu hides).
    void hold();
    void release();
    bool lit() const { return m_lit >= 0; }

signals:
    void litChanged();

private slots:
    void refresh();
    void onTap();
    void onFileTouch(bb::cascades::TouchEvent *event);
    void onCapture(bb::cascades::TouchEvent *event);

private:
    QVariantMap memberAt(int i) const;
    void showFiles();
    void light(int i);

    bb::cascades::ListView *m_list;
    bb::cascades::UIConfig *m_ui;
    QVariantMap m_msg;
    AlbumTile *m_tiles[4];
    bb::cascades::Container *m_second; // the second row of tiles: an album of two has none
    bb::cascades::Container *m_stamp;
    bb::cascades::Container *m_pictures; // the tiles and the stamp
    bb::cascades::Container *m_column;   // the files
    QList<MediaBubble *> m_files;
    QList<bb::cascades::Label *> m_captions;
    int m_pressed; // the file bubble the finger is on, -1 none
    int m_lit;     // the file bubble tinted, -1 none
    bool m_held;   // the long-press menu is open on m_pressed
    float m_size; // a tile's side, set by show()
    bool m_wide;  // the third tile spans the row (an album of three)
};

#endif
