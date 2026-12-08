#ifndef CHATROWS_H
#define CHATROWS_H

#include <bb/cascades/ListItemProvider>
#include <QPointer>
#include <QString>
#include <QVariantList>

namespace bb {
namespace cascades {
class ListView;
}
}

// The rows of the chat lists, in C++ like the message cards. Types: "header" and "item" (a forum's topics are items too, in a list
// with topicList set). In a list with searchList set (the search page) a header is a SearchHeader and a row has no menu.
class ChatRows : public bb::cascades::ListItemProvider
{
    Q_OBJECT
public:
    ChatRows(QObject *parent = 0);

    bb::cascades::VisualNode *createItem(bb::cascades::ListView *list, const QString &type);
    void updateItem(bb::cascades::ListView *list, bb::cascades::VisualNode *listItem,
                    const QString &type, const QVariantList &indexPath, const QVariant &data);

private:
    QPointer<bb::cascades::ListView> m_list; // the list whose text size change is wired
};

#endif
