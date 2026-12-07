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
// ponytail: the long-press menu, reactions and search tint are the first photo's, so Delete and Reply act on that one only;
// per-member menus if that is missed.
class AlbumBubble : public bb::cascades::CustomControl
{
    Q_OBJECT
public:
    explicit AlbumBubble(bb::cascades::ListView *list);

    void show(const QVariantMap &msg);
    bb::cascades::Container *stamp() const { return m_stamp; }

private slots:
    void refresh();
    void onTap();

private:
    QVariantMap memberAt(int i) const;
    void showFiles();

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
    float m_size; // a tile's side, set by show()
    bool m_wide;  // the third tile spans the row (an album of three)
};

#endif
