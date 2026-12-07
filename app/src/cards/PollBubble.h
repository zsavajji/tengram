#ifndef POLLBUBBLE_H
#define POLLBUBBLE_H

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

// The options of a poll in a card, under its question: per option a mark (● ○ one choice, ☑ ☐ several), the name, the count, and
// a bar of the share of the voters who chose it. A tap on an option votes (the page's vote) unless the poll is closed. Cascades
// has no Repeater: the rows are made again whenever the vote changes, and removeAll() deletes the old rows.
class PollBubble : public bb::cascades::CustomControl
{
    Q_OBJECT
public:
    explicit PollBubble(bb::cascades::ListView *list);

    // msg is a "msg" row of MessageModel (see Polls.h).
    void show(const QVariantMap &msg);

private slots:
    void onChoose();

private:
    struct Row {
        bool picked;
        bb::cascades::Container *row;
        bb::cascades::Label *mark;
        bb::cascades::Label *name;
        bb::cascades::Label *count;
        bb::cascades::Container *have; // the bar's part for the ones who chose it
        bb::cascades::Container *rest; // and for the rest
    };

    void rebuild();
    void makeRow(int index, const QVariantMap &option);
    void restyle();
    bool chosen(int i) const;
    void choose(int i);

    bb::cascades::ListView *m_list;
    bb::cascades::UIConfig *m_ui;
    bb::cascades::Container *m_root;
    QVariantMap m_msg;
    // False until the first show.
    bool m_built;
    QList<Row> m_rows;
};

#endif
