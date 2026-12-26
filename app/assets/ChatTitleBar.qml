import bb.cascades 1.4
import bb.system 1.2

TitleBar {
    id: bar
    property variant chat
    property string status
    // 0 for no secret chat, else its lock and green name show.
    property int secret: 0
    // A forum topic's name, "" for a chat: the status line is then the group's name.
    property string topicName
    // The picture is read from the row the chat opened with.
    property string photo: bar.chat ? (chats.revision >= 0 && chats.chat(bar.chat.jid).photo) || bar.chat.photo || "" : ""
    property bool hasPhoto: photo != ""
    // How many are in the group, us included (ChatPage reads it from the group info); 0 until known.
    property int members: 0
    // A call button for a person's chat (a secret one too), not Saved Messages (our user id, link.me). Not in the Hub card: calls
    // are the app's.
    property bool canCall: !nav.inHub && !!bar.chat && engine.linked && !!engine.link.me && bar.chat.kind == 0
        && String(engine.link.me) != String(bar.chat.jid)
    signal tapped
    signal back
    // What the call button does: audio or video is asked.
    function placeCall() {
        callKind.show()
    }
    kind: TitleBarKind.FreeForm
    // The status line must stay: the default let the bar scroll away with the list.
    scrollBehavior: TitleBarScrollBehavior.Sticky
    kindProperties: FreeFormTitleBarKindProperties {
        Container {
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            background: Color.create(nav.headerColor)
            rightPadding: ui.px(8)
            layout: StackLayout {
                orientation: LayoutOrientation.LeftToRight
            }
            // The bar's four controls take the trackpad focus, lit with a pale veil; Enter acts as a tap.
            TapArea {
                id: backBtn
                verticalAlignment: VerticalAlignment.Fill
                preferredWidth: ui.du(7)
                layout: DockLayout {}
                focusPolicy: FocusPolicy.KeyAndTouch
                background: backBtn.focused ? Color.create("#33ffffff") : Color.Transparent
                onClicked: bar.back()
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
            // The info tap is on the name and picture only: a TapEvent has no target, so a tap on the call button reached it.
            TapArea {
                id: nameBtn
                verticalAlignment: VerticalAlignment.Center
                layoutProperties: StackLayoutProperties {
                    spaceQuota: 1
                }
                focusPolicy: FocusPolicy.KeyAndTouch
                background: nameBtn.focused ? Color.create("#33ffffff") : Color.Transparent
                onClicked: bar.tapped()
                // Two lines fit only without the labels' default margins (about 20 px).
                Container {
                    horizontalAlignment: HorizontalAlignment.Fill
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }
                    ImageView {
                        visible: bar.secret > 0
                        verticalAlignment: VerticalAlignment.Center
                        leftMargin: 0
                        rightMargin: ui.du(0.5)
                        preferredWidth: ui.du(2.4)
                        preferredHeight: ui.du(2.4)
                        scalingMethod: ScalingMethod.AspectFit
                        imageSource: "asset:///images/lock.png"
                        filterColor: Color.create(nav.headerSecret)
                    }
                    Label {
                        bottomMargin: 0
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                        // Saved while open: the chat keeps the row it opened with.
                        text: emojis.drawable(bar.topicName != "" ? bar.topicName
                            : bar.chat ? (chats.revision >= 0 && chats.chat(bar.chat.jid).name) || bar.chat.name : "")
                        textFormat: TextFormat.Plain
                        textStyle.base: nav.emojiStyle
                        textStyle.fontSize: FontSize.PercentageValue
                        textStyle.fontSizeValue: 110
                        textStyle.color: bar.secret > 0 ? Color.create(nav.headerSecret) : Color.White
                    }
                }
                Label {
                    visible: bar.status != ""
                    topMargin: 0
                    text: bar.status
                    textFormat: TextFormat.Plain
                    textStyle.base: nav.emojiStyle
                    textStyle.fontSize: FontSize.PercentageValue
                    textStyle.fontSizeValue: 75
                    textStyle.color: Color.create(nav.headerQuiet)
                }
            }
            // The call button sits outside the parts that open the info page; a dialog asks audio or video.
            TapArea {
                id: callBtn
                visible: bar.canCall
                verticalAlignment: VerticalAlignment.Center
                leftPadding: ui.du(1.5)
                rightPadding: ui.du(1.5)
                minHeight: ui.px(81)
                layout: DockLayout {}
                focusPolicy: FocusPolicy.KeyAndTouch
                background: callBtn.focused ? Color.create("#33ffffff") : Color.Transparent
                onClicked: bar.placeCall()
                attachedObjects: SystemDialog {
                    id: callKind
                    title: qsTr("Call")
                    confirmButton.label: qsTr("Audio only")
                    customButton.label: qsTr("Video")
                    cancelButton.label: qsTr("Cancel")
                    onFinished: {
                        if (value == SystemUiResult.ConfirmButtonSelection) {
                            engine.request("call.start", {"chat": bar.chat.jid})
                        } else if (value == SystemUiResult.CustomButtonSelection) {
                            nav.videoCall(bar.chat.jid)
                        }
                    }
                }
                ImageView {
                    verticalAlignment: VerticalAlignment.Center
                    imageSource: "file:///usr/share/icons/ic_phone.png"
                    filterColor: ui.palette.primary
                    preferredWidth: ui.du(screenWidth >= 1440 ? 7 : 5)
                    preferredHeight: ui.du(screenWidth >= 1440 ? 7 : 5)
                    scalingMethod: ScalingMethod.AspectFit
                }
            }
            Tile {
                id: barTile
                verticalAlignment: VerticalAlignment.Center
                leftMargin: ui.du(1.5)
                // Larger on the Passport (1440 px).
                preferredWidth: screenWidth >= 1440 ? ui.du(8.6) : ui.px(69)
                preferredHeight: screenWidth >= 1440 ? ui.du(8.6) : ui.px(69)
                tint: bar.chat ? bar.chat.color : ""
                initials: bar.chat ? bar.chat.initials : ""
                photo: bar.photo
                emojiStyle: nav.emojiStyle
                initialsSize: 150
                focusPolicy: FocusPolicy.KeyAndTouch
                opacity: barTile.focused ? 0.6 : 1
                gestureHandlers: TapHandler {
                    onTapped: bar.tapped()
                }
                keyListeners: KeyListener {
                    onKeyReleased: {
                        if (event.key == 13 || event.key == 10) { // Enter: the trackpad's click
                            bar.tapped()
                        }
                    }
                }
            }
        }
    }
}
