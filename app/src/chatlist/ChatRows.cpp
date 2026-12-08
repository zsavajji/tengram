#include "chatlist/ChatRows.h"

#include <bb/cascades/Header>
#include <bb/cascades/ListView>

#include "chatlist/ChatRow.h"
#include "chatlist/SearchHeader.h"

using namespace bb::cascades;

ChatRows::ChatRows(QObject *parent)
    : ListItemProvider(parent)
{
}

VisualNode *ChatRows::createItem(ListView *list, const QString &type)
{
    // A text size, interface or Shape change refills every row: its sizes and tile were set from the old one.
    if (m_list != list) {
        m_list = list;
        if (!connect(list, SIGNAL(textScaleChanged()), this, SIGNAL(itemUpdatesNeeded())))
            qWarning("chat rows: the list has no textScaleChanged");
        if (!connect(list, SIGNAL(compactChanged()), this, SIGNAL(itemUpdatesNeeded())))
            qWarning("chat rows: the list has no compactChanged");
        if (!connect(list, SIGNAL(roundChanged()), this, SIGNAL(itemUpdatesNeeded())))
            qWarning("chat rows: the list has no roundChanged");
    }
    if (type == "header") {
        if (list->property("searchList").toBool())
            return new SearchHeader(list);
        return new Header();
    }
    return new ChatRow(list);
}

void ChatRows::updateItem(ListView *, VisualNode *listItem, const QString &type,
                          const QVariantList &, const QVariant &data)
{
    if (type == "header") {
        if (SearchHeader *head = qobject_cast<SearchHeader *>(listItem))
            head->show(data.toMap());
        else
            static_cast<Header *>(listItem)->setTitle(data.toString());
    } else
        static_cast<ChatRow *>(listItem)->show(data.toMap());
}
