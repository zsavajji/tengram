#ifndef MEDIABUBBLE_H
#define MEDIABUBBLE_H

#include <bb/cascades/Color>
#include <bb/cascades/CustomControl>
#include <QString>
#include <QVariantMap>

namespace bb {
namespace cascades {
class ActivityIndicator;
class Container;
class ImageView;
class Label;
class ListView;
class UIConfig;
}
}

// A photo, video, audio file, document, sticker, location or contact in a card, mirroring MediaBubble.qml. list is the chat page's
// list, which holds the fetch (mediaLoadingId) and opens the file (openMedia). A TGS sticker plays (StickerPlayer) and a tap plays
// it again. A location is a picture half as tall as wide: its map with a pin on the centre (red, or blue while liveOn), or the
// page's colour with "Location" until the map is here. A spoiler is a picture under a blurred cover: a tap takes it off (unspoil),
// the next opens it. Wide (the picture card): the picture spans the card, and stamp() is the corner at its bottom right where the
// time goes when there is no caption. A fetch shows a spinner until bytes arrive, then a ring that fills (mediaProgress) with a
// cross: a tap cancels; mediaProgressText replaces a video's length and a file's size line. The upload of a message of ours being
// sent shows the same, from mediaUploads (by message id): a tap stops the send.
class MediaBubble : public bb::cascades::CustomControl
{
    Q_OBJECT
public:
    MediaBubble(bb::cascades::ListView *list, bool wide = false);

    bb::cascades::Container *stamp() const { return m_stamp; }
    bb::cascades::Container *stickerStamp() const { return m_stickerStamp; }

    // A picture's corner (0 top left, 1 top right, 2 bottom right, 3 bottom left) rounded to `radius` px: a mask of images/corner.png in
    // `behind`, the colour of what is behind the corner, since Cascades can't clip. 0 shows none.
    void setCorner(int corner, const bb::cascades::Color &behind, int radius);

    void show(const QVariantMap &msg);
    // A file row in an album tinted as a pressed card.
    void setPressed(bool on);

private slots:
    void refresh();
    void onTap();

private:
    QString str(const char *key) const { return m_msg.value(key).toString(); }
    bool flag(const char *key) const { return m_msg.value(key).toBool(); }
    void restyle();

    bb::cascades::ListView *m_list;
    bb::cascades::UIConfig *m_ui;
    QVariantMap m_msg;
    bool m_picture;
    bool m_sticker;
    float m_wide; // the picture's width in the picture card, 0 elsewhere

    bool m_styled;
    int m_body;
    int m_small;
    bb::cascades::Color m_plain;

    bb::cascades::Container *m_root;
    bb::cascades::Container *m_photo;
    bb::cascades::ImageView *m_thumb;
    bb::cascades::Container *m_none;
    bb::cascades::Label *m_noneText;
    bb::cascades::ImageView *m_pin; // a location's, over its map
    int m_pinLive; // the pin m_pin has: -1 none yet, 0 red, 1 the live one's blue
    bb::cascades::ImageView *m_play;
    bb::cascades::Label *m_length;
    bb::cascades::Container *m_lengthBox; // m_length in from the corner
    bb::cascades::Container *m_lengthChip; // its box: square, or m_lengthPill in Round mode
    bb::cascades::ImageView *m_lengthPill;
    bb::cascades::Container *m_cover;
    bb::cascades::Container *m_dim;
    bb::cascades::ImageView *m_corner[4];
    bb::cascades::Container *m_stamp;
    bb::cascades::ActivityIndicator *m_photoSpin;
    bb::cascades::ImageView *m_photoRing;
    bb::cascades::Container *m_stickerBox; // the picture with its stamp over the bottom right
    bb::cascades::ImageView *m_stickerImage;
    bb::cascades::ActivityIndicator *m_stickerSpin; // in the sticker's square while its picture is on its way
    bb::cascades::Container *m_stickerStamp;
    QString m_stickerId; // the id of the row whose TGS this plays or has played; "" for none
    bb::cascades::Label *m_stickerText;
    bb::cascades::Container *m_file;
    bb::cascades::ImageView *m_icon;
    bb::cascades::Label *m_emoji;
    bb::cascades::Label *m_name;
    bb::cascades::Label *m_info;
    QString m_infoText; // what m_info says when nothing is being fetched
    bb::cascades::ActivityIndicator *m_fileSpin;
    bb::cascades::ImageView *m_fileRing;
};

#endif
