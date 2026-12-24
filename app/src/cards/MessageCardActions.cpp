#include "cards/MessageCard.h"

#include <bb/cascades/ActionItem>
#include <bb/cascades/ActionSet>
#include <bb/cascades/ActiveTextTriggeredEvent>
#include <bb/cascades/Container>
#include <bb/cascades/DeleteActionItem>
#include <bb/cascades/ListView>
#include <bb/cascades/Shortcut>
#include <bb/cascades/TouchEvent>

#include "core/CardStyle.h"
#include "cards/AlbumBubble.h"
#include "cards/VoiceBubble.h"
#include "chat/Invites.h"
#include "chat/MessageModel.h"

using namespace bb::cascades;

namespace {
// MessageItem.qml's strings.
const char *const kContext = "MessageItem";
}


// The menu's title is when the message was sent, the day in full; ours have their state under it, in words (the title can't hold
// the ticks' pictures).
void MessageCard::fillMenu()
{
    m_menu->setTitle(str("stamp"));
    QString state;
    if (flag("out")) {
        switch (m_msg.value("state").toInt()) {
        case 0: state = Card::tr(kContext, QT_TRANSLATE_NOOP("MessageItem", "Sending")); break;
        case 1: state = Card::tr(kContext, QT_TRANSLATE_NOOP("MessageItem", "Sent")); break;
        case 2: state = Card::tr(kContext, QT_TRANSLATE_NOOP("MessageItem", "Delivered")); break;
        case 3: state = Card::tr(kContext, QT_TRANSLATE_NOOP("MessageItem", "Read")); break;
        default: state = Card::tr(kContext, QT_TRANSLATE_NOOP("MessageItem", "Not sent")); break;
        }
    }
    if (flag("edited"))
        state = state.isEmpty() ? Card::tr(kContext, QT_TRANSLATE_NOOP("MessageItem", "Edited")) : state + QString::fromUtf8(" \xC2\xB7 ") + Card::tr(kContext, QT_TRANSLATE_NOOP("MessageItem", "Edited"));
    m_menu->setSubtitle(state);
}

void MessageCard::onPopulating()
{
    if (!m_reply)
        makeActions();
    setKeys(true);
    const bool deleted = flag("deleted");
    const bool readOnly = flag("readOnly");
    m_reply->setEnabled(!deleted && !readOnly);
    m_react->setEnabled(!deleted && !flag("secret")); // a channel's post too: anyone may react; not in a secret chat
    // Who reacted, only where Telegram can tell: in and out of the menu as m_live below.
    const bool listed = flag("reactors") && !deleted;
    const bool shown = m_menu->indexOf(m_reactors) >= 0;
    if (listed && !shown)
        m_menu->insert(m_menu->indexOf(m_react) + 1, m_reactors);
    else if (!listed && shown)
        m_menu->remove(m_reactors);
    m_forward->setEnabled(flag("forwardable"));
    m_commentsItem->setEnabled(m_msg.value("comments", -1).toInt() >= 0 && !deleted); // a channel post with a discussion group
    if (m_votes)
        m_votes->setEnabled(flag("poll") && !deleted);
    // In an album of files the long-pressed file (the finger is still down); none with the trackpad.
    m_downloadMsg = flag("albumFiles") && m_album ? m_album->pressedFile() : m_msg;
    if (flag("albumFiles") && m_album)
        m_album->hold();
    if (m_download) {
        const QString media = m_downloadMsg.value("media").toString();
        m_download->setEnabled(!deleted && !flag("secret") && (media == "doc" || media == "audio"));
    }
    // A live location still running: ours to stop, extend or alert from, theirs to alert from where we may write. In the menu only
    // then, and out of it for every other row (populating changes the set; a removed action stays the set's child).
    if (m_live) {
        const bool wanted = flag("liveOn") && !deleted && (flag("out") || !readOnly);
        const bool there = m_menu->indexOf(m_live) >= 0;
        if (wanted && !there)
            m_menu->insert(m_menu->indexOf(m_copy), m_live);
        else if (!wanted && there)
            m_menu->remove(m_live);
    }
    m_copy->setEnabled(!deleted && !str("text").isEmpty());
    m_translate->setEnabled(flag("canTranslate"));
    m_translate->setTitle(Card::tr(kContext, flag("translated") ? QT_TRANSLATE_NOOP("MessageItem", "Show original") : QT_TRANSLATE_NOOP("MessageItem", "Translate")));
    const int state = m_msg.value("state").toInt();
    m_info->setEnabled(flag("out") && !deleted && !readOnly && state >= 1 && state <= 3); // sent: Telegram has it
    m_edit->setEnabled(flag("editable"));
    m_revoke->setEnabled(flag("revocable"));
    m_deleteMe->setEnabled(!readOnly);
}

// The menu's letters, as the Hub's: on from populating until it hides. Left on, they eat the letters typed into the page.
void MessageCard::setKeys(bool on)
{
    foreach (AbstractShortcut *key, m_keys)
        key->setEnabled(on);
}

void MessageCard::onMenuState(ContextMenuVisualState::Type state)
{
    if (state == ContextMenuVisualState::Hidden) {
        setKeys(false);
        if (m_album)
            m_album->release();
    }
}

ActionItem *MessageCard::action(const char *title, const char *icon, const char *slot, const char *key)
{
    ActionItem *item = new ActionItem();
    item->setTitle(Card::tr(kContext, title));
    item->setImageSource(Card::url(icon));
    connect(item, SIGNAL(triggered()), this, slot);
    Shortcut *shortcut = Shortcut::create().key(key);
    shortcut->setEnabled(false);
    item->addShortcut(shortcut);
    m_keys << shortcut;
    m_menu->add(item);
    return item;
}

void MessageCard::makeActions()
{
    m_reply = action(QT_TRANSLATE_NOOP("MessageItem", "Reply"), "file:///usr/share/icons/bb_action_reply.png", SLOT(onReply()), "r");
    m_react = action(QT_TRANSLATE_NOOP("MessageItem", "React"), "asset:///images/emoji.png", SLOT(onReact()), "a");
    m_reactors = action(QT_TRANSLATE_NOOP("MessageItem", "View reactions"), "asset:///images/contacts_action.png",
                        SLOT(onReactors()), "w");
    m_forward = action(QT_TRANSLATE_NOOP("MessageItem", "Forward"), "file:///usr/share/icons/bb_action_forward.png", SLOT(onForward()), "f");
    // The post's comments, where the line under the card is out of the trackpad's reach (onPopulating).
    m_commentsItem = action(QT_TRANSLATE_NOOP("MessageItem", "Comments"), "file:///usr/share/icons/bb_action_sendtextmessage.png", SLOT(onComments()), "m");
    if (m_rich) {
        m_votes = action(QT_TRANSLATE_NOOP("MessageItem", "View votes"), "file:///usr/share/icons/ic_accept.png", SLOT(onVotes()), "v");
        m_download = action(QT_TRANSLATE_NOOP("MessageItem", "Download"), "asset:///images/save_action.png", SLOT(onDownload()), "s");
    }
    // A live location's menu (the page's liveMenu): only the picture card has it.
    if (m_head)
        m_live = action(QT_TRANSLATE_NOOP("MessageItem", "Live location…"), "file:///usr/share/icons/ic_map_all.png",
                        SLOT(onLiveMenu()), "l");
    // /usr/share/icons has no copy icon: this one is the stock Text Messages app's.
    m_copy = action(QT_TRANSLATE_NOOP("MessageItem", "Copy"), "asset:///images/copy.png", SLOT(onCopy()), "c");
    m_translate = action(QT_TRANSLATE_NOOP("MessageItem", "Translate"), "asset:///images/translate_action.png", SLOT(onTranslate()), "t");
    m_info = action(QT_TRANSLATE_NOOP("MessageItem", "Message info"), "asset:///images/tick_action.png", SLOT(onInfo()), "i");
    m_edit = action(QT_TRANSLATE_NOOP("MessageItem", "Edit"), "file:///usr/share/icons/ic_edit.png", SLOT(onEdit()), "e");
    m_revoke = action(QT_TRANSLATE_NOOP("MessageItem", "Delete for everyone"), "file:///usr/share/icons/bb_action_delete.png",
                      SLOT(onRevoke()), "x");
    m_deleteMe = new DeleteActionItem();
    m_deleteMe->setTitle(Card::tr(kContext, QT_TRANSLATE_NOOP("MessageItem", "Delete for me")));
    connect(m_deleteMe, SIGNAL(triggered()), this, SLOT(onDeleteMe()));
    Shortcut *key = Shortcut::create().key("d");
    key->setEnabled(false);
    m_deleteMe->addShortcut(key);
    m_keys << key;
    m_menu->add(m_deleteMe);
}

void MessageCard::onReply() { Card::call(m_list, "reply", m_msg); }

void MessageCard::onQuote()
{
    if (!str("quoteId").isEmpty())
        Card::call(m_list, "openQuote", m_msg);
}

// Swipe left to reply: the card follows the finger up to 56 px left; past 36 px it replies, as the menu's Reply does; either way it
// slides back. A touch that moves up or down first is the list's scroll. The release counts where the finger left: a flick's last
// move is short of where it ends.
void MessageCard::onTouch(TouchEvent *event)
{
    const float full = 56;
    const float enough = 36;
    if (event->isDown()) {
        m_downX = event->windowX(); // the window's: the card's own coordinates move with it
        m_downY = event->windowY();
        m_swipe = 0;
        return;
    }
    const float dx = event->windowX() - m_downX;
    const float dy = event->windowY() - m_downY;
    if (event->isMove()) {
        if (m_swipe == 0 && qMax(qAbs(dx), qAbs(dy)) > m_ui->du(2)) {
            // A drag along a voice note's waveform is its seek, which has taken the touch already.
            m_swipe = (dx < 0 && qAbs(dx) > qAbs(dy) && !flag("deleted") && !flag("readOnly")
                       && !(m_voice && m_voice->scrubbing())) ? 1 : -1;
            if (m_swipe == 1)
                m_slide = ImplicitAnimationController::create(m_root, "translationX").enabled(false);
        }
        if (m_swipe == 1)
            m_root->setTranslationX(qBound(-full, dx, 0.0f));
        return;
    }
    if (m_swipe != 1) { // up or cancel
        // A tap (no move) on a card with a covered spoiler takes the cover off, wherever it lands, as Telegram's apps open every spoiler
        // of a message at once.
        MessageModel *model = qobject_cast<MessageModel *>(m_list->dataModel());
        if (m_swipe == 0 && event->isUp() && model && flag("veiled"))
            model->unspoil(str("id"));
        return;
    }
    m_swipe = 0;
    // A cancel counts as a let-go: it is the list taking the touch once a long swipe drifts up or down.
    const bool reply = qMin(dx, m_root->translationX()) <= -enough;
    if (!reply)
        qDebug("swipe: no reply, %s at %.0f px", event->isUp() ? "up" : "cancelled", dx);
    m_slide = ImplicitAnimationController(); // the animation back on, for the slide back
    m_root->setTranslationX(0);
    if (reply)
        onReply();
}
void MessageCard::onReact() { Card::call(m_list, "react", m_msg); }
void MessageCard::onReactors() { Card::call(m_list, "showReactors", str("id")); }
void MessageCard::onInfo() { Card::call(m_list, "showInfo", str("id")); }
void MessageCard::onForward() { Card::call(m_list, "forward", m_msg); }
void MessageCard::onComments() { Card::call(m_list, "openComments", str("id")); }
void MessageCard::onDownload() { Card::call(m_list, "download", m_downloadMsg); }
void MessageCard::onLiveMenu() { Card::call(m_list, "liveMenu", m_msg); }
void MessageCard::onVotes() { Card::call(m_list, "showVoters", str("votesText")); }
void MessageCard::onCopy() { Card::call(m_list, "copy", str("text")); }
void MessageCard::onTranslate() { Card::call(m_list, "translate", m_msg); }
void MessageCard::onEdit() { Card::call(m_list, "edit", m_msg); }
void MessageCard::onRevoke() { Card::call(m_list, "deleteForEveryone", str("id")); }
void MessageCard::onDeleteMe() { Card::call(m_list, "deleteForMe", str("id")); }
void MessageCard::onChip()
{
    QObject *box = sender() ? sender()->parent() : 0;
    if (box)
        Card::call(m_list, "toggleReaction", str("id"), box->property("emoji"), box->property("mine"));
}

// A tap on the sender's tile in a group: their page (openPerson), only a person (a negative id is a channel or group writing as
// itself).
void MessageCard::onTile()
{
    const QString id = str("senderId");
    if (pictured() && !id.isEmpty() && !id.startsWith('-'))
        Card::call(m_list, "openPerson", id, str("sender"));
}

Invites *MessageCard::joiner() const
{
    return qobject_cast<Invites *>(qvariant_cast<QObject *>(m_list->property("joiner")));
}

void MessageCard::onJoin()
{
    Invites *invites = joiner();
    if (invites)
        invites->openCard(str("invite"), str("id"), str("text").split("\n").first());
}

void MessageCard::onBlock()
{
    QObject *box = sender() ? sender()->parent() : 0;
    if (box)
        Card::call(m_list, "copyCode", box->property("code").toString());
}

void MessageCard::onLink(ActiveTextTriggeredEvent *event)
{
    const QString href = event->href().toString();
    qDebug("link: a tap on a %s link", qPrintable(href.section(':', 0, 0))); // the kind alone
    if (href.startsWith("hbcopy:")) {
        event->abort(); // ours: code (Markup.h), which a tap copies
        const QStringList at = href.mid(7).split(',');
        Card::call(m_list, "copyCode", str("text").mid(at.value(0).toInt(), at.value(1).toInt()));
        return;
    }
    if (href.startsWith("hbcmd:")) {
        event->abort(); // ours: a bot command (Markup.h), which a tap sends
        Card::call(m_list, "sendCommand", href.mid(6), str("bot"));
        return;
    }
    if (href.startsWith("hbmention:")) {
        event->abort(); // ours: the system can't open it
        Card::call(m_list, "openPerson", href.mid(10), event->text());
        return;
    }
    Invites *invites = joiner();
    if (invites && invites->openLink(href))
        event->abort(); // a Telegram link: it's asked here (Invites opens the browser itself when it's not ours)
}
