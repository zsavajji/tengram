import bb.cascades 1.4

// Where a file or text shared to the app goes: the chat list, where a tap opens the chat with the file staged and the text in the composer. Back drops the share.
// share is OpenRequests.shared's {path, text}, or {paths}, set right after createObject().
Page {
    id: page
    property variant share
    // A message to forward, {chat, id}, instead of a share: a tap sends it to the chat (a forum asks for its topic first),
    // with copy true when the switch says not to show the original sender's name.
    property variant forward
    // A chat to pick for a bot (a switch inline button, a reply keyboard's chat button): a tap gives it to picked().
    property bool picking: false
    signal picked(variant chat)
    // Only chats of these kinds while picking (ChatListModel.setKinds: user, bot, group, channel; "" all), cleared with the text filter.
    property string kinds: ""
    onKindsChanged: chats.setKinds(kinds)
    // And only these chats' jids ([] all), with the kinds: what a bot's chat button accepts. Cleared with them.
    property variant only: []
    onOnlyChanged: chats.setOnly(only)
    titleBar: PageBar {
        title: page.forward ? qsTr("Forward to") : qsTr("Send to")
        scrollBehavior: TitleBarScrollBehavior.Sticky
    }
    // The field filters the chat list's own model: main.qml clears it when this page goes.
    property bool filtersChats: true
    // The picker lists every chat, whatever folder the chat list shows; ChatsPage.closeSearch() puts it back.
    onCreationCompleted: chats.folder = 0
    function focusSearch() {
        search.requestFocus()
    }
    Container {
        background: Color.create(nav.pageColor)
        TextField {
            id: search
            hintText: qsTr("Search chats")
            input.submitKey: SubmitKey.Search
            onTextChanging: chats.setFilter(text)
        }
        Container {
            visible: page.forward ? true : false
            topPadding: ui.du(1)
            leftPadding: ui.du(2)
            rightPadding: ui.du(2)
            bottomPadding: ui.du(1)
            layout: StackLayout {
                orientation: LayoutOrientation.LeftToRight
            }
            Label {
                text: qsTr("Show sender's name")
                verticalAlignment: VerticalAlignment.Center
                layoutProperties: StackLayoutProperties {
                    spaceQuota: 1
                }
            }
            ToggleButton {
                id: keepName
                verticalAlignment: VerticalAlignment.Center
                checked: true
            }
        }
        ChatList {
            dataModel: chats
            emojiStyle: nav.emojiStyle
            bodySize: nav.bodySize
            smallSize: nav.smallSize
            onChatTapped: page.picking ? page.picked(chat) : page.forward ? nav.forwardTo(chat, {"chat": page.forward.chat, "id": page.forward.id, "copy": !keepName.checked}) : nav.shareTo(chat, page.share)
        }
    }
}
