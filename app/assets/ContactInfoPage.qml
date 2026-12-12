import bb.cascades 1.4
import bb.system 1.2
import tengram 1.0

// chat is a chat list row, or one built like the contact picker's for a person with no chat yet.
// Asks the engine itself (contact.info) through its own ContactInfo.
Page {
    id: page
    property variant chat
    property variant info: contact.info
    property bool loaded: info.groups !== undefined
    property bool failed: !loaded && engine.failure.cmd == "contact.info"
    property bool hasPicture: !!info.picture
    // From info, not a method call: a binding isn't re-read when a method's result changes.
    property int groupCount: loaded ? info.groups.length : 0
    property bool muted: false
    // The chat exists in chats.db; without it there is nothing to mute, export, clear or delete.
    property bool hasChat: false
    property string failedCmd: engine.freshFailure.cmd || ""
    // One ask at a time: a second would make a second chat.
    property bool starting: false
    // A bot: the chat row says so, or contact.info does. Its page has no calls and no secret chat, and "Stop bot" for Block.
    property bool isBot: !!(chat && chat.bot) || !!info.bot
    property bool callsAdded: false
    onIsBotChanged: {
        if (isBot && callsAdded) {
            callsAdded = false
            removeAction(voiceAction)
            removeAction(videoAction)
            removeAction(secretAction)
        }
    }
    onFailedCmdChanged: {
        if (failedCmd == "contact.block" || failedCmd == "chat.export") {
            failedToast.show()
        } else if (failedCmd == "secret.start") {
            starting = false
            secretFailed.show()
        }
    }
    onChatChanged: {
        // !!: a contact picked with no chat yet has no muted, and undefined fails a bool.
        muted = !!chat.muted
        hasChat = !!chats.chat(chat.jid).jid
        contact.ask(chat.jid)
        // Not for Saved Messages.
        if (String(engine.link.me) != String(chat.jid) && !chat.bot) {
            callsAdded = true
            addAction(voiceAction, ActionBarPlacement.OnBar)
            addAction(videoAction, ActionBarPlacement.OnBar)
            addAction(secretAction, ActionBarPlacement.InOverflow)
        }
    }
    onInfoChanged: fill()
    // Cascades' QML has no Connections: both live and die with the page.
    onCreationCompleted: {
        contact.exported.connect(page.exported)
        contact.secretStarted.connect(page.secretStarted)
    }
    titleBar: PageBar {
        title: page.isBot ? qsTr("Bot info") : qsTr("Contact info")
    }
    actions: [
        ActionItem {
            title: qsTr("Message")
            imageSource: "file:///usr/share/icons/bb_action_sendtextmessage.png"
            ActionBar.placement: ActionBarPlacement.OnBar
            onTriggered: nav.openRow(page.chat)
        },
        ActionItem {
            title: qsTr("Export chat")
            imageSource: "asset:///images/save_action.png"
            enabled: page.hasChat
            ActionBar.placement: ActionBarPlacement.InOverflow
            onTriggered: {
                contact.exportChat()
            }
        },
        ActionItem {
            title: qsTr("Clear chat")
            imageSource: "file:///usr/share/icons/bb_action_delete.png"
            enabled: page.hasChat
            ActionBar.placement: ActionBarPlacement.InOverflow
            onTriggered: {
                clearDialog.show()
            }
        },
        ActionItem {
            title: page.info.blocked ? qsTr("Unblock") : page.isBot ? qsTr("Stop bot") : qsTr("Block")
            imageSource: "asset:///images/block_action.png"
            enabled: page.loaded
            ActionBar.placement: ActionBarPlacement.InOverflow
            onTriggered: {
                if (page.info.blocked) {
                    contact.block(false)
                } else {
                    blockDialog.show()
                }
            }
        },
        DeleteActionItem {
            title: qsTr("Delete chat")
            enabled: page.hasChat
            ActionBar.placement: ActionBarPlacement.InOverflow
            onTriggered: {
                deleteDialog.show()
            }
        }
    ]
    attachedObjects: [
        ContactInfo {
            id: contact
            link: engine
        },
        ActionItem {
            id: voiceAction
            title: qsTr("Voice call")
            imageSource: "file:///usr/share/icons/ic_phone.png"
            enabled: engine.linked
            ActionBar.placement: ActionBarPlacement.OnBar
            onTriggered: engine.request("call.start", {"chat": page.chat.jid})
        },
        ActionItem {
            id: videoAction
            title: qsTr("Video call")
            imageSource: "file:///usr/share/icons/ic_chat_video.png"
            enabled: engine.linked
            ActionBar.placement: ActionBarPlacement.OnBar
            onTriggered: engine.request("call.start", {"chat": page.chat.jid, "video": true})
        },
        // Added in onChatChanged for another person (ActionItem has no visible).
        // A secret chat's page names the chat itself; a closed one is started again from it.
        ActionItem {
            id: secretAction
            title: qsTr("Start secret chat")
            imageSource: "asset:///images/lock_action.png"
            enabled: !page.starting
            ActionBar.placement: ActionBarPlacement.InOverflow
            onTriggered: {
                page.starting = true
                contact.startSecret(page.chat.secret > 0)
            }
        },
        ComponentDefinition {
            id: groupDef
            TapArea {
                id: row
                property variant group
                property string photo: row.group ? chats.chat(row.group.jid).photo || "" : ""
                property bool pressed: false
                horizontalAlignment: HorizontalAlignment.Fill
                // Trackpad: takes the focus, lit as pressed; Enter opens the group.
                focusPolicy: FocusPolicy.KeyAndTouch
                background: pressed || focused ? Color.create(nav.pressColor) : Color.Transparent
                onClicked: nav.openRequested(row.group.jid)
                onTouch: row.pressed = event.isDown() || event.isMove()
                onTouchExit: row.pressed = false
                // Larger on the Passport (1440 px) unless Compact.
                Container {
                    id: groupLine
                    property bool big: screenWidth >= 1440 && !settings.compact
                    horizontalAlignment: HorizontalAlignment.Fill
                    minHeight: ui.du(big ? 11.4 : 9.4)
                    leftPadding: ui.du(1.5)
                    rightPadding: ui.du(1.5)
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }
                    Tile {
                        verticalAlignment: VerticalAlignment.Center
                        preferredWidth: ui.du(groupLine.big ? 9 : 7)
                        preferredHeight: ui.du(groupLine.big ? 9 : 7)
                        tint: row.group ? row.group.color : ""
                        initials: row.group ? row.group.initials : ""
                        photo: row.photo
                        emojiStyle: nav.emojiStyle
                    }
                    Label {
                        verticalAlignment: VerticalAlignment.Center
                        leftMargin: ui.du(1.5)
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                        text: row.group ? row.group.name : ""
                        textFormat: TextFormat.Plain
                        textStyle.base: nav.emojiStyle
                        textStyle.fontSize: FontSize.PercentageValue
                        textStyle.fontSizeValue: nav.bodySize
                    }
                }
                Container {
                    horizontalAlignment: HorizontalAlignment.Fill
                    preferredHeight: ui.px(2)
                    background: ui.palette.plain
                }
            }
        },
        SystemDialog {
            id: clearDialog
            title: qsTr("Clear this chat?")
            // The history goes from the account, on every device; a secret chat's on both sides.
            body: page.chat && (page.chat.secret == 1 || page.chat.secret == 2)
                  ? qsTr("Its messages will be deleted for both of you.")
                  : qsTr("Its messages will be deleted for you on all your devices. The others in the chat keep theirs.")
            confirmButton.label: qsTr("Clear")
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection) {
                    engine.request("chat.clear", {"chat": page.chat.jid})
                }
            }
        },
        SystemDialog {
            id: blockDialog
            title: page.isBot ? qsTr("Stop %1?").arg(page.chat ? page.chat.name : "") : qsTr("Block %1?").arg(page.chat ? page.chat.name : "")
            body: page.isBot ? qsTr("It won't be able to send you messages.") : qsTr("Blocked contacts can't call you or send you messages.")
            confirmButton.label: page.isBot ? qsTr("Stop") : qsTr("Block")
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection) {
                    contact.block(true)
                }
            }
        },
        SystemDialog {
            id: deleteDialog
            title: qsTr("Delete this chat?")
            body: page.chat && (page.chat.secret == 1 || page.chat.secret == 2)
                  ? qsTr("The secret chat ends, and its messages are deleted for both of you.")
                  : qsTr("Its messages will be deleted for you on all your devices, and the chat leaves your list.")
            confirmButton.label: qsTr("Delete")
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection) {
                    engine.request("chat.delete", {"chat": page.chat.jid})
                    nav.backToList()
                }
            }
        },
        SystemToast {
            id: exportedToast
        },
        SystemToast {
            id: secretFailed
            body: qsTr("Couldn't start a secret chat")
        },
        SystemToast {
            id: failedToast
            body: qsTr("Couldn't do that. Check the connection and try again.")
        }
    ]
    // ponytail: on mutes always; the list's menu offers 8 hours and a week too.
    function setMuted(on) {
        if (on == muted) {
            return
        }
        muted = on
        engine.request("chat.set", {"chat": chat.jid, "mute": on ? -1 : 0})
    }
    // Opens over the list (the pages above go), as a notification's tap does.
    function secretStarted(jid) {
        nav.openRequested(jid)
    }
    function exported(path) {
        exportedToast.body = qsTr("Saved to Downloads: %1").arg(path.substring(path.lastIndexOf("/") + 1))
        exportedToast.show()
    }
    function fill() {
        groupsBox.removeAll()
        if (info && info.groups) {
            for (var i = 0; i < info.groups.length; i++) {
                var row = groupDef.createObject()
                row.group = info.groups[i]
                groupsBox.add(row)
            }
        }
    }
    // One scrolling column, groups included: a ListView inside a ScrollView misbehaves.
    Container {
        background: Color.create(nav.pageColor)
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        ScrollView {
            horizontalAlignment: HorizontalAlignment.Fill // Fill from the start: a content-sized view opens narrow and grows.
            verticalAlignment: VerticalAlignment.Fill
            Container {
                horizontalAlignment: HorizontalAlignment.Fill
                // A ScrollView's content is as wide as its widest child: with only the error text it centres off left.
                preferredWidth: ui.px(screenWidth)
                Container {
                    horizontalAlignment: HorizontalAlignment.Fill
                    topPadding: ui.du(3)
                    bottomPadding: ui.du(2)
                    leftPadding: ui.du(1.5)
                    rightPadding: ui.du(1.5)
                    // Round: a disc, the picture asked at 400 px.
                    // Opens full size on a tap or the trackpad: focusable only when there is one.
                    Tile {
                        id: bigPhoto
                        horizontalAlignment: HorizontalAlignment.Center
                        preferredWidth: ui.du(20)
                        preferredHeight: ui.du(20)
                        focusPolicy: page.hasPicture ? FocusPolicy.KeyAndTouch : FocusPolicy.None
                        opacity: bigPhoto.focused ? 0.6 : 1
                        tint: page.chat ? page.chat.color : ""
                        initials: page.chat ? page.chat.initials : ""
                        photo: page.hasPicture ? page.info.picture : ""
                        emojiStyle: nav.emojiStyle
                        initialsSize: 300
                        photoSize: 400
                        gestureHandlers: TapHandler {
                            onTapped: {
                                if (page.hasPicture) {
                                    nav.showPhoto(page.info.picture)
                                }
                            }
                        }
                        keyListeners: KeyListener {
                            onKeyReleased: {
                                if (event.key == 13 || event.key == 10) { // Enter: the trackpad's click
                                    nav.showPhoto(page.info.picture)
                                }
                            }
                        }
                    }
                    Label {
                        horizontalAlignment: HorizontalAlignment.Center
                        multiline: true
                        textStyle.textAlign: TextAlign.Center
                        // Saved in the address book while open: the chat keeps the row it opened with.
                        text: page.chat ? (chats.revision >= 0 && chats.chat(page.chat.jid).name) || page.chat.name : ""
                        textFormat: TextFormat.Plain
                        textStyle.base: nav.emojiStyle
                        textStyle.fontSize: FontSize.PercentageValue
                        textStyle.fontSizeValue: nav.bodySize * 1.3
                    }
                    // A bot is marked as one, and has its username in place of a number.
                    Label {
                        visible: page.isBot
                        horizontalAlignment: HorizontalAlignment.Center
                        text: qsTr("bot")
                        textStyle.base: nav.emojiStyle
                        textStyle.fontSize: FontSize.PercentageValue
                        textStyle.fontSizeValue: nav.bodySize
                        textStyle.color: ui.palette.secondaryTextOnPlain
                    }
                    Label {
                        visible: page.isBot && !!page.info.username
                        horizontalAlignment: HorizontalAlignment.Center
                        text: "@" + (page.info.username || "")
                        textFormat: TextFormat.Plain
                        textStyle.base: nav.emojiStyle
                        textStyle.fontSize: FontSize.PercentageValue
                        textStyle.fontSizeValue: nav.bodySize
                        textStyle.color: ui.palette.secondaryTextOnPlain
                    }
                    // A link in the primary colour: tap, or Enter on the trackpad, saves the number to contacts.
                    Label {
                        id: phoneLink
                        visible: !!page.info.phone
                        horizontalAlignment: HorizontalAlignment.Center
                        focusPolicy: FocusPolicy.KeyAndTouch
                        opacity: phoneLink.focused ? 0.5 : 1
                        text: page.info.phone || ""
                        textFormat: TextFormat.Plain
                        textStyle.base: nav.emojiStyle
                        textStyle.fontSize: FontSize.PercentageValue
                        textStyle.fontSizeValue: nav.bodySize
                        textStyle.color: ui.palette.primary
                        gestureHandlers: TapHandler {
                            onTapped: contact.saveNumber(page.info.phone)
                        }
                        keyListeners: KeyListener {
                            onKeyReleased: {
                                if (event.key == 13 || event.key == 10) { // Enter: the trackpad's click
                                    contact.saveNumber(page.info.phone)
                                }
                            }
                        }
                    }
                }
                Busy {
                    running: !page.loaded && !page.failed
                    topPadding: ui.du(4)
                    text: qsTr("Loading…")
                }
                Label {
                    visible: page.failed
                    horizontalAlignment: HorizontalAlignment.Center
                    topMargin: ui.du(3)
                    multiline: true
                    textStyle.textAlign: TextAlign.Center
                    textStyle.color: ui.palette.secondaryTextOnPlain
                    text: qsTr("Couldn't load the contact's info. Check the connection and try again.")
                }
                Header {
                    visible: page.loaded && !!page.info.about
                    title: page.isBot ? qsTranslate("EmptyNote", "What can this bot do?") : qsTr("About")
                }
                // Padding, not margins: margins never space from the container's edge.
                Container {
                    visible: page.loaded && !!page.info.about
                    horizontalAlignment: HorizontalAlignment.Fill
                    topPadding: ui.du(1.5)
                    leftPadding: ui.du(1.5)
                    rightPadding: ui.du(1.5)
                    bottomPadding: ui.du(1.5)
                    Label {
                        horizontalAlignment: HorizontalAlignment.Fill
                        multiline: true
                        text: page.info.about || ""
                        textFormat: TextFormat.Plain
                        textStyle.base: nav.emojiStyle
                        textStyle.fontSize: FontSize.PercentageValue
                        textStyle.fontSizeValue: nav.bodySize
                    }
                }
                Container {
                    visible: page.hasChat
                    horizontalAlignment: HorizontalAlignment.Fill
                    topPadding: ui.du(1.5)
                    leftPadding: ui.du(1.5)
                    rightPadding: ui.du(1.5)
                    bottomPadding: ui.du(1.5)
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }
                    Label {
                        verticalAlignment: VerticalAlignment.Center
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                        text: qsTr("Mute notifications")
                    }
                    ToggleButton {
                        verticalAlignment: VerticalAlignment.Center
                        checked: page.muted
                        onCheckedChanged: page.setMuted(checked)
                    }
                }
                SharedSection {
                    chat: page.chat
                }
                Header {
                    visible: page.groupCount > 0
                    title: page.groupCount == 1 ? qsTr("1 group in common") : qsTr("%1 groups in common").arg(page.groupCount)
                }
                Container {
                    id: groupsBox
                    horizontalAlignment: HorizontalAlignment.Fill
                }
            }
        }
    }
}
