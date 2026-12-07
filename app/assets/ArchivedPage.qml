import bb.cascades 1.4

Page {
    id: page
    titleBar: PageBar {
        title: qsTr("Archived")
        scrollBehavior: TitleBarScrollBehavior.Sticky
    }
    function openChat(chat) {
        if (chat.forum) {
            nav.at(0).openChat(chat) // the chat list's page makes the topics page
            return
        }
        var chatPage = nav.at(0).takeChatPage()
        chatPage.chat = chat
        nav.push(chatPage)
        chatPage.focusComposer()
    }
    Container {
        background: Color.create(nav.pageColor)
        layout: DockLayout {}
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        ChatList {
            dataModel: archivedChats
            archivedList: true
            emojiStyle: nav.emojiStyle
            bodySize: nav.bodySize
            smallSize: nav.smallSize
            onChatTapped: page.openChat(chat)
        }
        Label {
            visible: archivedChats.empty
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            textStyle.color: ui.palette.secondaryTextOnPlain
            text: qsTr("No archived chats")
        }
    }
}
