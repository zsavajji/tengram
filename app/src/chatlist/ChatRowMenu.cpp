#include "chatlist/ChatRow.h"

#include <bb/cascades/AbstractActionItem>
#include <bb/cascades/ActionItem>
#include <bb/cascades/ActionSet>
#include <bb/cascades/DeleteActionItem>
#include <bb/cascades/ListView>

#include "core/CardStyle.h"
#include "chatlist/ChatListModel.h"

using namespace bb::cascades;

// ChatRow's long-press menu (the chat list's; a forum's topics and the search page have none).
namespace {
// ChatRow.qml's translations apply.
const char *const kContext = "ChatRow";

void setItem(AbstractActionItem *item, const char *title, const char *icon = 0)
{
    item->setTitle(Card::tr(kContext, title));
    if (icon)
        item->setImageSource(Card::url(icon));
}
}

ActionItem *ChatRow::action(const char *slot)
{
    ActionItem *item = new ActionItem();
    connect(item, SIGNAL(triggered()), this, slot);
    m_menu->add(item);
    return item;
}

void ChatRow::makeActions()
{
    m_readItem = action(SLOT(onRead()));
    m_pinItem = action(SLOT(onPin()));
    m_reorderItem = action(SLOT(onReorder()));
    m_upItem = action(SLOT(onUp()));
    m_downItem = action(SLOT(onDown()));
    m_muteItem = action(SLOT(onMute()));
    m_translateItem = action(SLOT(onTranslate()));
    m_archiveItem = action(SLOT(onArchive()));
    // After Archive: a list that has no folders to offer has none of the item.
    if (!m_list->property("archivedList").toBool() && !m_list->property("channelList").toBool())
        m_foldersItem = action(SLOT(onFolders()));
    m_clearItem = action(SLOT(onClear()));
    m_deleteItem = new DeleteActionItem();
    connect(m_deleteItem, SIGNAL(triggered()), this, SLOT(onDelete()));
    m_menu->add(m_deleteItem);
}

// Reorder pinned chats, Move up and Move down sit under Pin: the first for a pinned chat, and on every row while the list is being
// reordered (it ends there); the others for a pinned chat only. ActionItem has no visible, so they leave the menu and come back (the
// ActionSet deletes the ones it let go of).
void ChatRow::showMoves(bool on, bool reorder)
{
    ActionItem *const items[] = {m_reorderItem, m_upItem, m_downItem};
    const bool want[] = {reorder, on, on};
    int at = 2;
    for (int i = 0; i < 3; ++i) {
        const bool in = m_menu->indexOf(items[i]) >= 0;
        if (want[i] && !in)
            m_menu->insert(at, items[i]);
        else if (!want[i] && in)
            m_menu->remove(items[i]);
        if (want[i])
            ++at;
    }
}

// "Mute..." is UTF-8 in the source, as the .ts has it: main.cpp sets UTF-8 as the codec for tr.
void ChatRow::onPopulating()
{
    if (!m_readItem)
        makeActions();
    m_menu->setTitle(str("name"));
    const bool channels = m_list->property("channelList").toBool();
    const bool archived = m_list->property("archivedList").toBool();
    const bool unread = m_chat.value("unread").toInt() != 0;

    setItem(m_readItem, unread ? QT_TRANSLATE_NOOP("ChatRow", "Mark as read") : QT_TRANSLATE_NOOP("ChatRow", "Mark as unread"),
            unread ? "file:///usr/share/icons/bb_action_markread.png"
                   : "file:///usr/share/icons/bb_action_markunread.png");
    setItem(m_pinItem, flag("pinned") ? QT_TRANSLATE_NOOP("ChatRow", "Unpin") : QT_TRANSLATE_NOOP("ChatRow", "Pin"), "asset:///images/pin_action.png");
    m_pinItem->setEnabled(!channels);
    const bool movable = flag("pinned") && !archived && !channels;
    const bool reordering = m_list->property("reordering").toBool();
    showMoves(movable, movable || reordering);
    if (movable || reordering) {
        setItem(m_reorderItem, reordering ? QT_TRANSLATE_NOOP("ChatRow", "Done reordering")
                                          : QT_TRANSLATE_NOOP("ChatRow", "Reorder pinned chats"),
                reordering ? "asset:///images/tick_action.png" : "asset:///images/reorder_action.png");
    }
    if (movable) {
        ChatListModel *model = qobject_cast<ChatListModel *>(m_list->dataModel());
        const QStringList pins = model ? model->pinnedJids() : QStringList();
        const int at = pins.indexOf(str("jid"));
        setItem(m_upItem, QT_TRANSLATE_NOOP("ChatRow", "Move up"), "asset:///images/up_action.png");
        setItem(m_downItem, QT_TRANSLATE_NOOP("ChatRow", "Move down"), "asset:///images/down_action.png");
        m_upItem->setEnabled(at > 0);
        m_downItem->setEnabled(at >= 0 && at < pins.size() - 1);
    }
    setItem(m_muteItem, flag("muted") ? QT_TRANSLATE_NOOP("ChatRow", "Unmute") : QT_TRANSLATE_NOOP("ChatRow", "Mute\xE2\x80\xA6"), "asset:///images/mute_action.png");
    m_muteItem->setEnabled(!channels);
    // Off in a secret chat (nothing of it goes to a service) and for a forum's topics, which are not chats.
    setItem(m_translateItem, QT_TRANSLATE_NOOP("ChatRow", "Translate\xE2\x80\xA6"), "asset:///images/translate_action.png");
    m_translateItem->setEnabled(m_chat.value("secret").toInt() == 0 && !m_topics);
    if (channels)
        setItem(m_archiveItem, QT_TRANSLATE_NOOP("ChatRow", "Unfollow"), "file:///usr/share/icons/bb_action_delete.png");
    else
        setItem(m_archiveItem, archived ? QT_TRANSLATE_NOOP("ChatRow", "Unarchive") : QT_TRANSLATE_NOOP("ChatRow", "Archive"),
                "file:///usr/share/icons/bb_action_archive.png");
    // Not for the archive or a channels-only list; off while there is no folder.
    if (m_foldersItem) {
        setItem(m_foldersItem, QT_TRANSLATE_NOOP("ChatRow", "Folders\xE2\x80\xA6"), "asset:///images/folder_action.png");
        m_foldersItem->setEnabled(m_list->property("foldersAvailable").toBool());
    }
    // A channel's history can't be cleared, nor a public supergroup's, which the engine answers (cant_clear) as chats.db doesn't tell the
    // two groups apart.
    const int kind = m_chat.value("kind").toInt();
    setItem(m_clearItem, QT_TRANSLATE_NOOP("ChatRow", "Clear chat"), "file:///usr/share/icons/bb_action_delete.png");
    m_clearItem->setEnabled(kind != 3);
    setItem(m_deleteItem, kind == 3   ? QT_TRANSLATE_NOOP("ChatRow", "Unfollow channel")
                          : kind == 1 ? QT_TRANSLATE_NOOP("ChatRow", "Leave group")
                                      : QT_TRANSLATE_NOOP("ChatRow", "Delete chat"));
}

void ChatRow::onRead() { Card::call(m_list, "toggleUnread", m_chat); }
void ChatRow::onPin() { Card::call(m_list, "togglePin", m_chat); }
void ChatRow::onReorder() { Card::call(m_list, "toggleReorder"); }
void ChatRow::onUp() { Card::call(m_list, "movePin", m_chat, -1); }
void ChatRow::onDown() { Card::call(m_list, "movePin", m_chat, 1); }
void ChatRow::onMute() { Card::call(m_list, "toggleMute", m_chat); }
void ChatRow::onTranslate() { Card::call(m_list, "pickTranslate", m_chat); }
void ChatRow::onArchive() { Card::call(m_list, "toggleArchive", m_chat); }
void ChatRow::onFolders() { Card::call(m_list, "pickFolders", m_chat); }
void ChatRow::onClear() { Card::call(m_list, "askClear", m_chat); }
void ChatRow::onDelete() { Card::call(m_list, "askDelete", m_chat); }
