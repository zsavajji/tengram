import bb.cascades 1.4
import bb.system 1.2
import tengram 1.0

Page {
    id: page
    property variant picker
    property variant groupPage
    // The next chat page, built ahead while the list is on top (one idle page): building ChatPage.qml is the wait after a tap.
    property variant spareChat
    // Delayed 500 ms after the app's start (the compiling comes first), 700 ms after a pop's animation.
    property bool spareLater: false
    // Compiling ChatPage.qml and its parts takes 2 s the first time in a run, on the UI thread. Each part is compiled on its
    // own timer tick (Qt keeps a compiled file by URL), so a tap waits for one file at most; leaves first, the page last.
    property variant warmParts: ["TapArea", "Composer", "MentionBar", "CommandBar", "InlineResults", "ReplyKeyboard", "Recorder",
        "RecordingBar", "ReplyBar", "RoundFill", "StagedBar", "TrackpadScroll", "ChatInput", "Tile", "ChatTitleBar", "EmptyNote",
        "InfoAction", "JumpButton", "LiveActions", "BotActions", "LiveBar", "LocationAction", "KeyboardScroll", "MessageList",
        "PinnedAction", "PollAction", "ReactBar", "RevokeDialog", "SearchBar", "TimerAction", "Busy", "TranslateDialog",
        "TranslatePicker", "VoicePlayer", "ChatPage"]
    property int warmed: 0
    attachedObjects: [
        Timer {
            id: spareTimer
            singleShot: true
            onTimeout: page.makeSpare()
        },
        ComponentDefinition {
            id: warmDef
        },
        ComponentDefinition {
            id: chatDef
            source: "ChatPage.qml"
        },
        ComponentDefinition {
            id: topicsDef
            source: "TopicsPage.qml"
        },
        ComponentDefinition {
            id: newChatDef
            source: "NewChatPage.qml"
        },
        ComponentDefinition {
            id: newGroupDef
            source: "NewGroupPage.qml"
        },
        SystemToast {
            id: groupRefused
        },
        ComponentDefinition {
            id: archivedDef
            source: "ArchivedPage.qml"
        },
        ComponentDefinition {
            id: callsDef
            source: "CallsPage.qml"
        },
        ComponentDefinition {
            id: searchDef
            source: "SearchPage.qml"
        }
    ]
    actions: [
        // On-bar actions take the sides in declaration order.
        ActionItem {
            title: qsTr("Search")
            imageSource: "asset:///images/search.png"
            ActionBar.placement: ActionBarPlacement.OnBar
            shortcuts: SystemShortcut {
                type: SystemShortcuts.Search
            }
            onTriggered: page.openSearch()
        },
        ActionItem {
            title: qsTr("New chat")
            // /usr/share/icons only has BBM's bubble.
            imageSource: "asset:///images/message.png"
            ActionBar.placement: ActionBarPlacement.Signature
            shortcuts: SystemShortcut {
                type: SystemShortcuts.CreateNew
            }
            onTriggered: page.newChat()
        },
        ActionItem {
            title: qsTr("New group")
            imageSource: "asset:///images/contacts_action.png"
            ActionBar.placement: ActionBarPlacement.OnBar
            onTriggered: page.newGroup()
        },
        ActionItem {
            title: qsTr("Top")
            imageSource: "asset:///images/top.png"
            ActionBar.placement: ActionBarPlacement.InOverflow
            shortcuts: SystemShortcut {
                type: SystemShortcuts.JumpToTop
            }
            onTriggered: list.scrollToPosition(ScrollPosition.Beginning, ScrollAnimation.None)
        },
        ActionItem {
            title: qsTr("Bottom")
            imageSource: "asset:///images/bottom.png"
            ActionBar.placement: ActionBarPlacement.InOverflow
            shortcuts: SystemShortcut {
                type: SystemShortcuts.JumpToBottom
            }
            onTriggered: list.scrollToPosition(ScrollPosition.End, ScrollAnimation.None)
        },
        ActionItem {
            title: qsTr("Archived")
            imageSource: "file:///usr/share/icons/bb_action_archive.png"
            ActionBar.placement: ActionBarPlacement.InOverflow
            onTriggered: nav.push(archivedDef.createObject())
        },
        ActionItem {
            title: qsTr("Calls")
            imageSource: "file:///usr/share/icons/ic_phone.png"
            ActionBar.placement: ActionBarPlacement.InOverflow
            onTriggered: nav.push(callsDef.createObject())
        },
        // Saved Messages: its id is our user id (link.me); its row may not be in chats.db yet, so a bare chat is passed.
        ActionItem {
            title: qsTr("Saved Messages")
            imageSource: "file:///usr/share/icons/bb_action_markassaved.png"
            ActionBar.placement: ActionBarPlacement.InOverflow
            enabled: engine.linked && !!engine.link.me
            onTriggered: page.openSaved()
        }
    ]
    function openSaved() {
        var me = String(engine.link.me)
        var chat = chats.chat(me)
        if (!chat.jid) {
            chat = {"jid": me, "kind": 0, "name": qsTr("Saved Messages")}
        }
        openChat(chat)
    }
    // A group with topics opens TopicsPage first; every way into a chat comes here.
    function openChat(chat) {
        if (chat.forum) {
            var topicsPage = topicsDef.createObject()
            topicsPage.chat = chat
            nav.push(topicsPage)
            return topicsPage
        }
        var chatPage = page.takeChatPage()
        chatPage.chat = chat
        nav.push(chatPage)
        chatPage.focusComposer()
        return chatPage
    }
    function takeChatPage() {
        spareTimer.stop() // no compiling under the push; uncovered() goes on
        var chatPage = page.spareChat
        if (chatPage) {
            page.spareChat = null
        } else {
            chatPage = chatDef.createObject()
        }
        return chatPage
    }
    // Parented to nav, as the call sheet is: an object with no parent is the script engine's, which may collect it.
    function makeSpare() {
        if (page.spareChat) {
            return
        }
        if (page.warmed < page.warmParts.length) {
            warmDef.source = "asset:///" + page.warmParts[page.warmed] + ".qml"
            warmDef.load()
            page.warmed = page.warmed + 1
            spareTimer.interval = 50
            spareTimer.start()
            return
        }
        page.spareChat = chatDef.createObject(nav)
    }
    // Called by nav when this page is on top: builds the next page after the delay (building stutters the pop animation).
    function uncovered() {
        spareTimer.interval = page.spareLater ? 700 : 500
        page.spareLater = true
        spareTimer.start()
        refocus()
    }
    // The Passport's keyboard scrolls the list: it takes the focus when the page is on top.
    function refocus() {
        if (screenWidth >= 1440) list.requestFocus()
    }
    function openSearch() {
        var searchPage = searchDef.createObject()
        nav.push(searchPage)
        searchPage.focusSearch()
    }
    // Called as the Send to page goes: its field filtered the chat list's model.
    function closeSearch() {
        chats.setFilter("")
        chats.setKinds("")
        chats.setOnly([])
    }
    function newChat() {
        picker = newChatDef.createObject()
        picker.picked.connect(page.chatPicked)
        nav.push(picker)
        picker.focusSearch()
    }
    function chatPicked(chat) {
        openChat(chat)
        // destroy() is deferred, so destroying the page whose signal is running is safe.
        var old = picker
        picker = null
        nav.remove(old)
        old.destroy()
    }
    function newGroup() {
        groupPage = newGroupDef.createObject()
        groupPage.created.connect(page.groupCreated)
        nav.push(groupPage)
        groupPage.focusName()
    }
    function groupCreated(jid, refused) {
        // As chatPicked does; chats.db has the chat before the reply, so main.qml opens it.
        var old = groupPage
        groupPage = null
        nav.remove(old)
        old.destroy()
        nav.openRequested(jid)
        if (refused > 0) {
            groupRefused.body = qsTr("%n couldn't be added: their privacy settings don't allow it. Invite them with the group's link from your main phone.", "", refused)
            groupRefused.show()
        }
    }
    titleBar: TitleBar {
        id: listBar
        // Engine down, starting or not yet through to Telegram: the list stays and the bar shows a spinner.
        property bool waiting: !engine.connected || engine.conn != "ready" || (engine.link.state || "") == "linking"
        kind: TitleBarKind.FreeForm
        // Sticky: a bar that scrolls away resizes the list every frame, which lagged rows with many emoji.
        scrollBehavior: TitleBarScrollBehavior.Sticky
        kindProperties: FreeFormTitleBarKindProperties {
            Container {
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill
                background: Color.create(nav.headerColor)
                leftPadding: ui.du(2)
                rightPadding: ui.du(2)
                layout: StackLayout {
                    orientation: LayoutOrientation.LeftToRight
                }
                Label {
                    verticalAlignment: VerticalAlignment.Center
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1
                    }
                    text: listBar.waiting ? qsTr("Connecting…") : "Tengram" // the app's name, not translated
                    textStyle.base: SystemDefaults.TextStyles.TitleText
                    textStyle.color: Color.White
                }
                // An ActivityIndicator hides itself while stopped: running, not visible.
                ActivityIndicator {
                    verticalAlignment: VerticalAlignment.Center
                    preferredWidth: ui.du(5)
                    preferredHeight: ui.du(5)
                    running: listBar.waiting
                }
            }
        }
    }
    Container {
        background: Color.create(nav.pageColor)
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        Container {
            layout: DockLayout {}
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            ChatList {
                id: list
                refocusOnTouch: screenWidth >= 1440 && nav.top == page
                dataModel: chats
                emojiStyle: nav.emojiStyle
                bodySize: nav.bodySize
                smallSize: nav.smallSize
                onChatTapped: page.openChat(chat)
            }
            // The wait for a new link's chats is on the linking page, so empty here means no chats.
            Label {
                visible: chats.empty
                horizontalAlignment: HorizontalAlignment.Center
                verticalAlignment: VerticalAlignment.Center
                textStyle.color: ui.palette.secondaryTextOnPlain
                text: qsTr("No chats yet")
            }
        }
    }
}
