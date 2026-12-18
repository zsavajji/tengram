#ifndef MESSAGECARDS_H
#define MESSAGECARDS_H

#include <bb/cascades/CustomControl>
#include <bb/cascades/ListItemProvider>
#include <QHash>
#include <QList>
#include <QPointer>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

namespace bb {
namespace cascades {
class ActivityIndicator;
class Container;
class ImageView;
class Label;
class LayoutUpdateHandler;
class ListView;
}
}
class MessageCard;

// The cards of the chat page's list, in C++: a row is built once, in createItem, and filled on each recycle, in updateItem, with
// setters in place of bindings. The page sets it as the list's listItemProvider. Types: "header", "service", "loading" (the
// spinner row at the top edge), "text" (the light card) and "msg".
class MessageCards : public bb::cascades::ListItemProvider
{
    Q_OBJECT
public:
    MessageCards(QObject *parent = 0);

    bb::cascades::VisualNode *createItem(bb::cascades::ListView *list, const QString &type);
    void updateItem(bb::cascades::ListView *list, bb::cascades::VisualNode *listItem,
                    const QString &type, const QVariantList &indexPath, const QVariant &data);

    // The new message's slide (ChatPage's added): a card already showing row id reports its height now, since a reused card that keeps
    // its size and place is never laid out again.
    Q_INVOKABLE void slideRow(const QString &id);
    Q_INVOKABLE void checkMentions(const QVariantList &first, float height, bool atEnd);

signals:
    void rowsChanged();
    void mentionVisible(const QString &id);

private:
    struct Row {
        QPointer<bb::cascades::LayoutUpdateHandler> measurement;
        QString key; // tracks the row across insertions and recycling
    };
    QHash<bb::cascades::VisualNode *, Row> m_rows;
    QPointer<bb::cascades::ListView> m_list; // the list whose text size change is wired
    QList<QPointer<MessageCard> > m_cards;  // the message cards made, for slideRow
};

// A service line ("service" rows of MessageModel): a chip. The day headers are its too.
class ServiceCard : public bb::cascades::CustomControl
{
    Q_OBJECT
public:
    ServiceCard(bb::cascades::ListView *list);

    void show(const QVariantMap &msg);
    void showText(const QString &text);

private:
    bb::cascades::ListView *m_list;
    bb::cascades::Container *m_chip;
    bb::cascades::ImageView *m_pill; // Round mode's shape of the chip, under the text
    bb::cascades::Label *m_text;
};

// The "loading" row of MessageModel (edgeWaiting): a spinner at the list's top edge while an older page is awaited. It takes no
// data and exists only while the list waits.
class LoadingCard : public bb::cascades::CustomControl
{
    Q_OBJECT
public:
    LoadingCard(bb::cascades::ListView *list);
};

#endif
