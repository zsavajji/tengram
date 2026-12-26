import bb.cascades 1.4
import bb.system 1.2
import tengram 1.0

// chat is a chat list row, set right after createObject(). Asks the engine itself (channel.info) through its own ContactInfo.
Page {
    id: page
    property variant chat
    property variant info: channel.info
    property bool loaded: info.followers !== undefined
    property bool failed: !loaded && engine.failure.cmd == "channel.info"
    // The full size once the engine answers; the list's preview until then, or when there is no full one.
    property string picture: info.picture || (chat && chat.photo) || ""
    property bool hasPicture: picture != ""
    onChatChanged: {
        channel.ask(chat.jid)
        discussInfo.ask(chat.jid)
    }
    // Added once channel.discuss names a group (ActionItem has no visible).
    property bool discussAdded: false
    property string discussJid: discussInfo.info.jid || ""
    onDiscussJidChanged: {
        if (discussJid != "" && !discussAdded) {
            discussAdded = true
            addAction(discussAction, ActionBarPlacement.OnBar)
        }
    }
    titleBar: PageBar {
        title: qsTr("Channel info")
    }
    actions: [
        ActionItem {
            title: qsTr("Unfollow")
            imageSource: "file:///usr/share/icons/bb_action_delete.png"
            ActionBar.placement: ActionBarPlacement.InOverflow
            onTriggered: unfollowDialog.show()
        }
    ]
    attachedObjects: [
        ContactInfo {
            id: channel
            link: engine
            command: "channel.info"
        },
        ContactInfo {
            id: discussInfo
            link: engine
            command: "channel.discuss"
        },
        ActionItem {
            id: discussAction
            title: qsTr("Discuss")
            imageSource: "asset:///images/discuss.png"
            onTriggered: nav.openGroup(discussInfo.info.jid, discussInfo.info.name, "", "")
        },
        SystemDialog {
            id: unfollowDialog
            title: qsTr("Unfollow this channel?")
            body: page.chat ? page.chat.name : ""
            confirmButton.label: qsTr("Unfollow")
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection) {
                    engine.request("channel.unfollow", {"chat": page.chat.jid})
                    // This page and the chat page under it go.
                    for (var i = 0; i < 2 && nav.count() > 1; i++) {
                        var old = nav.at(nav.count() - 1)
                        nav.remove(old)
                        old.destroy()
                    }
                }
            }
        }
    ]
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
                        photo: page.picture
                        emojiStyle: nav.emojiStyle
                        initialsSize: 300
                        photoSize: 400
                        gestureHandlers: TapHandler {
                            onTapped: {
                                if (page.hasPicture) {
                                    nav.showPhoto(page.picture)
                                }
                            }
                        }
                        keyListeners: KeyListener {
                            onKeyReleased: {
                                if (event.key == 13 || event.key == 10) { // Enter: the trackpad's click
                                    nav.showPhoto(page.picture)
                                }
                            }
                        }
                    }
                    Label {
                        horizontalAlignment: HorizontalAlignment.Center
                        multiline: true
                        textStyle.textAlign: TextAlign.Center
                        // Saved while open: the chat keeps the row it opened with.
                        text: page.chat ? emojis.drawable((chats.revision >= 0 && chats.chat(page.chat.jid).name) || page.chat.name) : ""
                        textFormat: TextFormat.Plain
                        textStyle.base: nav.emojiStyle
                        textStyle.fontSize: FontSize.PercentageValue
                        textStyle.fontSizeValue: nav.bodySize * 1.3
                    }
                    Label {
                        visible: page.loaded
                        horizontalAlignment: HorizontalAlignment.Center
                        // 0 until channel.info answers: the hidden label is still evaluated, and qsTr's count must be a number.
                        text: qsTr("%Ln followers", "", page.info.followers || 0)
                        textStyle.textAlign: TextAlign.Center
                        textStyle.fontSize: FontSize.PercentageValue
                        textStyle.fontSizeValue: nav.bodySize
                        textStyle.color: ui.palette.secondaryTextOnPlain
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
                    text: qsTr("Couldn't load the channel's info. Check the connection and try again.")
                }
                Header {
                    visible: page.loaded && !!page.info.description
                    title: qsTr("Description")
                }
                // Padding, not margins: margins never space from the container's edge.
                Container {
                    visible: page.loaded && !!page.info.description
                    horizontalAlignment: HorizontalAlignment.Fill
                    topPadding: ui.du(1.5)
                    leftPadding: ui.du(1.5)
                    rightPadding: ui.du(1.5)
                    bottomPadding: ui.du(1.5)
                    Label {
                        horizontalAlignment: HorizontalAlignment.Fill
                        multiline: true
                        text: page.info.description || ""
                        // Active, so a link in it can be tapped.
                        content.flags: TextContentFlag.ActiveText
                        textFormat: TextFormat.Plain
                        textStyle.base: nav.emojiStyle
                        textStyle.fontSize: FontSize.PercentageValue
                        textStyle.fontSizeValue: nav.bodySize
                    }
                }
                SharedSection {
                    chat: page.chat
                }
            }
        }
    }
}
