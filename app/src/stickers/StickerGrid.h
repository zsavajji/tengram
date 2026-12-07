#ifndef STICKERGRID_H
#define STICKERGRID_H

#include <bb/cascades/CustomControl>
#include <bb/cascades/ListItemListener>
#include <bb/cascades/ListItemProvider>
#include <bb/cascades/TextStyle>
#include <QList>
#include <QPointer>
#include <QString>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>

namespace bb {
namespace cascades {
class ActivityIndicator;
class Button;
class Container;
class ImageView;
class Label;
class ListView;
class UIConfig;
}
}

class StickerGrid;
class StickerPicker;
class StripCell;

// The sticker page: a strip of groups over a four-column grid, the empty state, and the preview over everything. A tap
// sends the sticker (picked); a long press previews it with Send and Add to/Remove from favourites. Fills its parent.
class StickerGrid : public bb::cascades::CustomControl
{
    Q_OBJECT
    // Setting it loads the data (StickerPicker::load).
    Q_PROPERTY(QObject *link READ link WRITE setLink)
    // "#RRGGBB" from main.qml's nav.
    Q_PROPERTY(QString pageColor READ pageColor WRITE setPageColor)
    Q_PROPERTY(QString pressColor READ pressColor WRITE setPressColor)
    Q_PROPERTY(QVariant emojiStyle READ emojiStyle WRITE setEmojiStyle)
public:
    explicit StickerGrid(bb::cascades::Container *parent = 0);
    ~StickerGrid();

    QObject *link() const { return m_link; }
    void setLink(QObject *link);
    QString pageColor() const { return m_pageColor; }
    void setPageColor(const QString &color);
    QString pressColor() const { return m_pressColor; }
    void setPressColor(const QString &color) { m_pressColor = color; }
    QVariant emojiStyle() const { return m_emojiStyle; }
    void setEmojiStyle(const QVariant &style) { m_emojiStyle = style; }
    bb::cascades::TextStyle emojiTextStyle() const { return m_emojiStyle.value<bb::cascades::TextStyle>(); }

    // {file, emoji, format, image, hasImage, fave}
    void openPreview(const QVariantMap &sticker);

signals:
    // Its file, which sticker.send takes.
    void picked(const QString &file);

private slots:
    void syncStrip();
    void syncState();
    void go(int group);
    void onFirstVisible(const QVariantList &path);
    void onTriggered(const QVariantList &path);
    void closePreview();
    void onSend();
    void onFave();

private:
    void mark(int group);

    QPointer<QObject> m_link;
    QPointer<StickerPicker> m_picker;
    QString m_pageColor, m_pressColor;
    QVariant m_emojiStyle;
    bb::cascades::Container *m_root;
    bb::cascades::Container *m_strip;
    QList<StripCell *> m_cells;
    int m_marked;
    bb::cascades::ActivityIndicator *m_spin;
    bb::cascades::ListView *m_list;
    bb::cascades::Label *m_empty;
    bb::cascades::Container *m_overlay;
    bb::cascades::ImageView *m_previewView;
    bb::cascades::Button *m_faveButton;
    QVariantMap m_preview;
    bool m_previewing;
};

class StickerCells : public bb::cascades::ListItemProvider
{
    Q_OBJECT
public:
    explicit StickerCells(StickerGrid *grid);

    bb::cascades::VisualNode *createItem(bb::cascades::ListView *list, const QString &type);
    void updateItem(bb::cascades::ListView *list, bb::cascades::VisualNode *listItem, const QString &type,
                    const QVariantList &indexPath, const QVariant &data);

private:
    StickerGrid *m_grid; // the list is the grid's, so the grid outlives the cells
};

// The grid picture at 90 % of the cell, or the emoji when there is none (a WebM without a thumbnail). A long press opens
// the grid's preview.
class StickerCell : public bb::cascades::CustomControl, public bb::cascades::ListItemListener
{
    Q_OBJECT
public:
    explicit StickerCell(StickerGrid *grid);

    void show(const QVariantMap &sticker);

    // A press tints the cell; selection isn't used.
    void select(bool selected);
    void activate(bool activated);
    void reset(bool selected, bool activated);

private slots:
    void onLongPress();

private:
    StickerGrid *m_grid;
    QVariantMap m_sticker;
    bb::cascades::Container *m_root;
    bb::cascades::ImageView *m_image;
    bb::cascades::Label *m_emoji;
};

// A group's picture, underlined while the grid's first visible item is in its group.
class StripCell : public bb::cascades::CustomControl
{
    Q_OBJECT
public:
    StripCell(int index, bb::cascades::UIConfig *ui);

    // The picture is set only when the key changed.
    void show(const QVariantMap &row);
    void mark(bool on);

signals:
    void tapped(int index);

private slots:
    void onTap();

private:
    int m_index;
    QString m_key;
    bb::cascades::ImageView *m_icon;
    bb::cascades::Container *m_underline;
};

#endif
