import bb.cascades 1.4
import bb.system 1.2
import tengram 1.0

// A group with topics: the chat list's rows over the group's topics, drawn by TopicModel from chats.db before the engine answers. chat is a ChatListModel row, set right after createObject().
Page {
    id: page
    property variant chat
    // A file or text shared to the group, or a message to forward, waiting for the topic it goes in.
    property variant pending: ({})
    // A failure of the page's own request, once per failure; not while the engine is down.
    property bool failed: engine.failure.cmd == "topics.list" && engine.failure.code != "no_engine"
    onFailedChanged: {
        if (failed) {
            listFailed.show()
        }
    }
    onChatChanged: topics.open(chat.jid)
    // A chat page over this one went: the rows are read again (an unread count, a new order).
    function uncovered() {
        topics.reload()
    }
    function share(path, text) {
        pending = {"path": path, "text": text}
    }
    function openFiles(paths) {
        pending = {"paths": paths}
    }
    // A message to forward ({chat, id}) waits in the same place: Back without a tap sends nothing.
    function forward(fwd) {
        pending = {"forward": fwd}
    }
    function openTopic(topic) {
        if (pending.forward) {
            // Cleared so a second tap can't send it twice.
            var fwd = pending.forward
            pending = {}
            nav.forwardTo(chat, fwd, topic)
            return
        }
        var chatPage = nav.takeChatPage()
        chatPage.topic = topic.topic
        chatPage.topicName = topic.name
        chatPage.chat = chat
        nav.push(chatPage)
        chatPage.focusComposer()
        if (pending.path || pending.text) {
            chatPage.share(pending.path, pending.text)
            pending = {}
        } else if (pending.paths) {
            chatPage.openFiles(pending.paths)
            pending = {}
        }
    }
    attachedObjects: [
        TopicModel {
            id: topics
            link: engine
        },
        // Group info's controller: no messages, only the group's info.
        ChatController {
            id: infoCtl
            link: engine
        },
        SystemToast {
            id: listFailed
            body: qsTr("Couldn't load the topics")
        }
    ]
    actions: [
        InfoAction {
            title: nav.inHub ? qsTranslate("ChatPage", "Open in Tengram") : qsTranslate("GroupInfoPage", "Group info")
            ActionBar.placement: ActionBarPlacement.InOverflow
            chat: page.chat
            chatCtl: infoCtl
        },
        ActionItem {
            title: qsTr("Mark all read")
            imageSource: "file:///usr/share/icons/bb_action_markread.png"
            ActionBar.placement: ActionBarPlacement.InOverflow
            onTriggered: topics.readAll()
        }
    ]
    titleBar: TitleBar {
        kind: TitleBarKind.FreeForm
        scrollBehavior: TitleBarScrollBehavior.Sticky
        kindProperties: FreeFormTitleBarKindProperties {
            Container {
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill
                background: Color.create(nav.headerColor)
                leftPadding: nav.inHub ? 0 : ui.du(2)
                rightPadding: ui.du(2)
                layout: StackLayout {
                    orientation: LayoutOrientation.LeftToRight
                }
                // In the Hub card the topics may be the first page, whose action bar has no Back: this arrow, as the chat's
                // title bar's, closes the card there and pops anywhere else (ChatPane.backFrom).
                TapArea {
                    id: backBtn
                    visible: nav.inHub
                    verticalAlignment: VerticalAlignment.Fill
                    preferredWidth: ui.du(7)
                    layout: DockLayout {}
                    focusPolicy: FocusPolicy.KeyAndTouch
                    background: backBtn.focused ? Color.create("#33ffffff") : Color.Transparent
                    onClicked: nav.backFrom(page)
                    ImageView {
                        horizontalAlignment: HorizontalAlignment.Center
                        verticalAlignment: VerticalAlignment.Center
                        imageSource: "asset:///images/back_action.png"
                        preferredWidth: ui.du(6)
                        preferredHeight: ui.du(6)
                        scalingMethod: ScalingMethod.AspectFit
                        filterColor: Color.White
                    }
                }
                Label {
                    verticalAlignment: VerticalAlignment.Center
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1
                    }
                    text: page.chat ? page.chat.name : ""
                    textFormat: TextFormat.Plain
                    textStyle.base: nav.emojiStyle
                    textStyle.fontSize: FontSize.PercentageValue
                    textStyle.fontSizeValue: 125
                    textStyle.color: Color.White
                }
            }
        }
    }
    Container {
        background: Color.create(nav.pageColor)
        layout: DockLayout {}
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        ChatList {
            dataModel: topics
            topicList: true
            emojiStyle: nav.emojiStyle
            bodySize: nav.bodySize
            smallSize: nav.smallSize
            onChatTapped: page.openTopic(chat)
        }
        ActivityIndicator {
            property bool waiting: topics.loading && topics.empty && !page.failed
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            preferredWidth: ui.du(8)
            preferredHeight: ui.du(8)
            visible: waiting
            running: waiting
        }
        Label {
            visible: topics.empty && (!topics.loading || page.failed)
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            textStyle.color: ui.palette.secondaryTextOnPlain
            text: qsTr("No topics")
        }
    }
}
