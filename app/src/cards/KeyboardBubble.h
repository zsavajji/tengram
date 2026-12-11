#ifndef KEYBOARDBUBBLE_H
#define KEYBOARDBUBBLE_H

#include <bb/cascades/CustomControl>
#include <QList>
#include <QString>
#include <QVariantList>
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

// A bot's inline keyboard under its card (extra.kb, the row's `kb`: [[[text, kind(, style)]]]): a row of buttons per row, each an
// equal share of the card's width, in the style's colour; a mark in the corner says what a press does (url, copy, person, switch
// inline, password). A tap calls the page's pressButton(msg, row, col); the button pressed shows a spinner while the list's
// pressingKey names it ("<id>:<row>:<col>"). Touch only, as a poll's options (the user's decision). Made again only when kb
// changes, else restyled.
class KeyboardBubble : public bb::cascades::CustomControl
{
    Q_OBJECT
public:
    explicit KeyboardBubble(bb::cascades::ListView *list);

    void show(const QVariantMap &msg);

private slots:
    void onTap();
    void onPressing();

private:
    struct Key {
        int row;
        int col;
        QString kind;
        QString style;
        bb::cascades::Container *box;
        bb::cascades::ImageView *pill; // Round mode's shape, under the text
        bb::cascades::Label *text;
        bb::cascades::Label *mark;     // 0 for a kind with none
        bb::cascades::ActivityIndicator *spin;
    };

    void rebuild();
    void restyle();

    bb::cascades::ListView *m_list;
    bb::cascades::UIConfig *m_ui;
    bb::cascades::Container *m_root;
    QVariantMap m_msg;
    QVariantList m_kb;
    bool m_built;
    QList<Key> m_keys;
};

#endif
