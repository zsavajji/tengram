import bb.cascades 1.4
import tengram 1.0

// Emoji | field | Attach | Send | ⋮, replacing TextInputActionItem (no layout control or text style; emoji past Unicode 6 drew as boxes).
// Buttons are FocusPolicy.Key, not KeyAndTouch: a touch taking the focus would drop the field's and the keyboard (see focusRetentionPolicyFlags).
Container {
    id: bar
    property alias field: field
    property bool mic
    property bool recording
    // A channel (chat.kind == 3) or a pending/closed secret chat: no field, only the menu (`notice` in the field's place).
    property bool readOnly
    property string notice
    // Channel bar: Search, the mute toggle and, with channel.discuss, Discuss before the menu.
    property bool channel: false
    property bool muted: false
    property bool discuss: false
    // Not joined: Join takes the row but for the menu (and a channel's Search and Discuss). Set with readOnly.
    property bool join: false
    // A bot's chat: Start (startText) takes the row but for the menu, as Join does. Set with readOnly.
    property bool start: false
    property string startText
    // A bot's own chat with commands (not a group that has a bot): the "/" key; a bot's reply keyboard: its toggle (keysShown while the panel shows).
    property bool commands: false
    property bool keys: false
    property bool keysShown: false
    // The bot's placeholder, "" for the usual hint.
    property string hint
    signal startTapped
    signal slashTapped
    signal keysTapped
    signal emoji
    signal discard
    signal attach
    signal send
    signal submitted
    // Forwarded: field.text notifies only when committed; this follows the keys.
    signal changing(string text)
    signal menu
    signal discussTapped
    signal searchTapped
    signal muteTapped
    signal joinTapped
    // Telegram's Markdown marks around the selection: remembered as it changes (selectionMoved) and taken at menuOpening,
    // as the field has none when an item is tapped. With none, the marks go in at the cursor.
    // ponytail: positions and lengths count UTF-16 units; if a selection holding an emoji is not wrapped, count code points.
    property int selFrom: 0
    property int selTo: 0
    property string selText: ""
    property double selLost: 0 // when that selection went (ms), 0 while it stands
    property int markFrom: 0
    property int markTo: 0
    property string markText: "" // what the menu's items wrap, "" for nothing
    function selectionMoved() {
        var e = field.editor
        var text = e.selectedText
        // Start, end and text change in turn: only a state where they agree is kept.
        if (text != "" && e.selectionEnd - e.selectionStart == text.length) {
            selFrom = e.selectionStart
            selTo = e.selectionEnd
            selText = text
            selLost = 0
        } else if (text == "" && selText != "" && selLost == 0) {
            selLost = new Date().getTime()
        }
    }
    function menuOpening() {
        selectionMoved()
        var kept = selText != "" && (selLost == 0 || new Date().getTime() - selLost < 2000)
        markFrom = kept ? selFrom : 0
        markTo = kept ? selTo : 0
        markText = kept ? selText : ""
    }
    // `words` replace the selection (at the cursor if none); the cursor goes `back` before their end, set later: at once it stayed at the end.
    property int cursorAt: 0
    function put(words, back) {
        var e = field.editor
        var from = e.cursorPosition
        if (markText != "") {
            from = markFrom
            e.setSelection(markFrom, markTo)
        }
        e.insertPlainText(words)
        if (back > 0) {
            cursorAt = from + words.length - back
            cursorTimer.start()
        }
        markText = ""
    }
    function mark(open, close) {
        if (field.editor.selectedText != "") {
            menuOpening()
        }
        put(open + markText + close, markText == "" ? close.length : 0)
    }
    function askLink() {
        if (field.editor.selectedText != "") {
            menuOpening()
        }
        linkText.text = markText.trim()
        linkUrl.text = ""
        linkDialog.open()
        if (linkText.text == "") {
            linkText.requestFocus()
        } else {
            linkUrl.requestFocus()
        }
    }
    // "[text](address)", or the address alone; nothing without one. The selection's edge blanks stay outside the link.
    function linkDone() {
        var label = linkText.text.trim()
        var url = linkUrl.text.trim()
        linkDialog.close()
        if (url != "") {
            put(/^\s*/.exec(markText)[0] + (label == "" ? url : "[" + label + "](" + url + ")") + /\s*$/.exec(markText)[0], 0)
        }
        markText = ""
        field.requestFocus()
    }
    onCreationCompleted: {
        field.editor.selectedTextChanged.connect(bar.selectionMoved)
        field.editor.selectionStartChanged.connect(bar.selectionMoved)
        field.editor.selectionEndChanged.connect(bar.selectionMoved)
    }
    attachedObjects: [
        Timer {
            id: cursorTimer
            interval: 100
            singleShot: true
            onTimeout: field.editor.cursorPosition = bar.cursorAt
        },
        Dialog {
            id: linkDialog
            Container {
                layout: DockLayout {}
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill
                Container {
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Fill
                    background: Color.create("#B3000000")
                    gestureHandlers: TapHandler {
                        onTapped: linkDialog.close()
                    }
                }
                Container {
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Top
                    topMargin: ui.du(4)
                    leftMargin: ui.du(2)
                    rightMargin: ui.du(2)
                    background: Color.create(nav.pageColor)
                    topPadding: ui.du(2)
                    bottomPadding: ui.du(2)
                    leftPadding: ui.du(2)
                    rightPadding: ui.du(2)
                    Label {
                        text: qsTr("Link")
                        textStyle.fontWeight: FontWeight.Bold
                    }
                    TextField {
                        id: linkText
                        hintText: qsTr("Text")
                        textStyle.base: nav.emojiStyle
                    }
                    TextField {
                        id: linkUrl
                        hintText: qsTr("Address")
                        inputMode: TextFieldInputMode.Url
                        input {
                            submitKey: SubmitKey.Done
                            onSubmitted: bar.linkDone()
                        }
                    }
                    Container {
                        topMargin: ui.du(2)
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }
                        Button {
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }
                            text: qsTr("Cancel")
                            onClicked: linkDialog.close()
                        }
                        Button {
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }
                            text: qsTr("Add")
                            onClicked: bar.linkDone()
                        }
                    }
                }
            }
        }
    ]
    // Passport: a quarter bigger; Classic (720 x 720, 8 px a du): a fifth; others 1.
    // ponytail: the 72 and 81 px icons are scaled up on the Passport; draw them at 2x if they look soft.
    property real big: screenWidth >= 1440 ? 1.25
                       : screenWidth == 720 && screenHeight == 720 && ui.du(1) < 9 ? 1.2 : 1
    horizontalAlignment: HorizontalAlignment.Fill
    Container {
        horizontalAlignment: HorizontalAlignment.Fill
        preferredHeight: ui.px(1)
        minHeight: ui.px(1)
        background: Color.Gray
    }
    Container {
        horizontalAlignment: HorizontalAlignment.Fill
        background: Color.create(settings.theme == 1 ? "#f0f0f0" : "#282828")
        layout: StackLayout {
            orientation: LayoutOrientation.LeftToRight
        }
        TapArea {
            id: emojiBtn
            verticalAlignment: VerticalAlignment.Center
            preferredWidth: ui.du(9 * bar.big)
            minHeight: ui.du(9 * bar.big)
            visible: !bar.readOnly
            layout: DockLayout {}
            focusPolicy: FocusPolicy.Key
            background: emojiBtn.focused ? Color.create(nav.pressColor) : Color.Transparent
            onClicked: bar.recording ? bar.discard() : bar.emoji()
            ImageView {
                horizontalAlignment: HorizontalAlignment.Center
                verticalAlignment: VerticalAlignment.Center
                preferredWidth: ui.du(8 * bar.big)
                preferredHeight: ui.du(8 * bar.big)
                scalingMethod: ScalingMethod.AspectFit
                imageSource: bar.recording ? "file:///usr/share/icons/bb_action_delete.png"
                                           : "asset:///images/emoji.png"
                filterColor: ui.palette.textOnPlain
            }
        }
        Container {
            visible: !bar.readOnly
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            verticalAlignment: VerticalAlignment.Fill
            background: Color.create(settings.theme == 1 ? "#ffffff" : "#000000")
            topPadding: ui.du(0.5)
            bottomPadding: ui.du(0.5)
            layout: StackLayout {
                orientation: LayoutOrientation.LeftToRight
            }
            TextArea {
                id: field
                layoutProperties: StackLayoutProperties {
                    spaceQuota: 1
                }
                verticalAlignment: VerticalAlignment.Center
                hintText: bar.hint != "" ? bar.hint : qsTr("Message")
                textFormat: TextFormat.Plain
                textStyle.base: nav.emojiStyle
                textStyle.fontSize: FontSize.PercentageValue
                textStyle.fontSizeValue: 100 * bar.big
                // Our colour, not the theme's: with no field background the theme drew selected text dark on black.
                textStyle.color: ui.palette.textOnPlain
                backgroundVisible: false
                focusHighlightEnabled: false
                // A tap on Send, Attach or Emoji (not focusable) leaves the focus here, so keys still reach the input method.
                focusRetentionPolicyFlags: FocusRetentionPolicy.LoseToFocusable
                autoSize.maxLineCount: 5
                input {
                    submitKey: SubmitKey.Send
                    submitKeyFocusBehavior: SubmitKeyFocusBehavior.Keep
                    onSubmitted: bar.submitted()
                }
                onTextChanging: bar.changing(text)
                contextMenuHandler: ContextMenuHandler {
                    onPopulating: bar.menuOpening()
                }
                contextActions: [
                    ActionSet {
                        ActionItem {
                            title: qsTr("Bold")
                            imageSource: "asset:///images/format_bold.png"
                            onTriggered: bar.mark("**", "**")
                        }
                        ActionItem {
                            title: qsTr("Italic")
                            imageSource: "asset:///images/format_italic.png"
                            onTriggered: bar.mark("__", "__")
                        }
                        ActionItem {
                            title: qsTr("Strikethrough")
                            imageSource: "asset:///images/format_strike.png"
                            onTriggered: bar.mark("~~", "~~")
                        }
                        ActionItem {
                            title: qsTr("Spoiler")
                            imageSource: "asset:///images/format_spoiler.png"
                            onTriggered: bar.mark("||", "||")
                        }
                        ActionItem {
                            title: qsTr("Monospace")
                            imageSource: "asset:///images/format_mono.png"
                            onTriggered: bar.mark("`", "`")
                        }
                        ActionItem {
                            title: qsTr("Link")
                            imageSource: "asset:///images/format_link.png"
                            onTriggered: bar.askLink()
                        }
                    }
                ]
            }
            // Key, not KeyAndTouch, as Attach: a touch must leave the field its focus.
            TapArea {
                id: slashBtn
                visible: bar.commands
                verticalAlignment: VerticalAlignment.Bottom
                preferredWidth: ui.du(7 * bar.big)
                minHeight: ui.du(8 * bar.big)
                layout: DockLayout {}
                focusPolicy: FocusPolicy.Key
                background: slashBtn.focused ? Color.create(nav.pressColor) : Color.Transparent
                onClicked: bar.slashTapped()
                ImageView {
                    horizontalAlignment: HorizontalAlignment.Center
                    verticalAlignment: VerticalAlignment.Center
                    preferredWidth: ui.du(6 * bar.big)
                    preferredHeight: ui.du(6 * bar.big)
                    scalingMethod: ScalingMethod.AspectFit
                    imageSource: "asset:///images/slash.png"
                    filterColor: ui.palette.textOnPlain
                }
            }
            TapArea {
                id: keysBtn
                visible: bar.keys
                verticalAlignment: VerticalAlignment.Bottom
                preferredWidth: ui.du(7 * bar.big)
                minHeight: ui.du(8 * bar.big)
                layout: DockLayout {}
                focusPolicy: FocusPolicy.Key
                background: keysBtn.focused ? Color.create(nav.pressColor) : Color.Transparent
                onClicked: bar.keysTapped()
                ImageView {
                    horizontalAlignment: HorizontalAlignment.Center
                    verticalAlignment: VerticalAlignment.Center
                    preferredWidth: ui.du(6 * bar.big)
                    preferredHeight: ui.du(6 * bar.big)
                    scalingMethod: ScalingMethod.AspectFit
                    imageSource: "asset:///images/keyboard.png"
                    filterColor: bar.keysShown ? ui.palette.primary : ui.palette.textOnPlain
                }
            }
            TapArea {
                id: attachBtn
                verticalAlignment: VerticalAlignment.Bottom
                preferredWidth: ui.du(8 * bar.big)
                minHeight: ui.du(8 * bar.big)
                layout: DockLayout {}
                focusPolicy: FocusPolicy.Key
                background: attachBtn.focused ? Color.create(nav.pressColor) : Color.Transparent
                onClicked: bar.attach()
                ImageView {
                    horizontalAlignment: HorizontalAlignment.Center
                    verticalAlignment: VerticalAlignment.Center
                    preferredWidth: ui.du(6 * bar.big)
                    preferredHeight: ui.du(6 * bar.big)
                    scalingMethod: ScalingMethod.AspectFit
                    imageSource: "asset:///images/attach_action.png"
                    filterColor: ui.palette.textOnPlain
                }
            }
            TapArea {
                id: sendBtn
                verticalAlignment: VerticalAlignment.Bottom
                preferredWidth: ui.du(8 * bar.big)
                minHeight: ui.du(8 * bar.big)
                layout: DockLayout {}
                focusPolicy: FocusPolicy.Key
                background: sendBtn.focused ? Color.create(nav.pressColor) : Color.Transparent
                onClicked: bar.send()
                ImageView {
                    horizontalAlignment: HorizontalAlignment.Center
                    verticalAlignment: VerticalAlignment.Center
                    preferredWidth: ui.du(6 * bar.big)
                    preferredHeight: ui.du(6 * bar.big)
                    scalingMethod: ScalingMethod.AspectFit
                    imageSource: bar.mic ? "asset:///images/record.png"
                                         : "file:///usr/share/icons/bb_action_sendtextmessage.png"
                    filterColor: ui.palette.textOnPlain
                }
            }
        }
        TapArea {
            id: searchBtn
            visible: bar.readOnly && bar.channel
            verticalAlignment: VerticalAlignment.Center
            preferredWidth: ui.du(9 * bar.big)
            minHeight: ui.du(9 * bar.big)
            layout: DockLayout {}
            focusPolicy: FocusPolicy.Key
            background: searchBtn.focused ? Color.create(nav.pressColor) : Color.Transparent
            onClicked: bar.searchTapped()
            ImageView {
                horizontalAlignment: HorizontalAlignment.Center
                verticalAlignment: VerticalAlignment.Center
                preferredWidth: ui.du(6 * bar.big)
                preferredHeight: ui.du(6 * bar.big)
                scalingMethod: ScalingMethod.AspectFit
                imageSource: "asset:///images/search.png"
                filterColor: ui.palette.textOnPlain
            }
        }
        // The stock Button: a custom pill read as a label. No field here, so a touch's focus takes no keyboard away.
        Button {
            visible: bar.readOnly && bar.channel && !bar.join
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Center
            text: bar.muted ? qsTr("Unmute notifications") : qsTr("Mute notifications")
            onClicked: bar.muteTapped()
        }
        Button {
            visible: bar.join || bar.start
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Center
            text: bar.start ? bar.startText : qsTr("Join")
            color: ui.palette.primary
            onClicked: bar.start ? bar.startTapped() : bar.joinTapped()
        }
        Container {
            visible: bar.readOnly && !bar.channel && !bar.join && !bar.start
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            verticalAlignment: VerticalAlignment.Center
            leftPadding: ui.du(1.5)
            Label {
                visible: bar.notice != ""
                horizontalAlignment: HorizontalAlignment.Fill
                multiline: true
                text: bar.notice
                textFormat: TextFormat.Plain
                textStyle.base: nav.emojiStyle
                textStyle.fontSize: FontSize.PercentageValue
                textStyle.fontSizeValue: 90
                textStyle.color: ui.palette.secondaryTextOnPlain
            }
        }
        TapArea {
            id: discussBtn
            visible: bar.readOnly && bar.discuss
            verticalAlignment: VerticalAlignment.Center
            preferredWidth: ui.du(9 * bar.big)
            minHeight: ui.du(9 * bar.big)
            layout: DockLayout {}
            focusPolicy: FocusPolicy.Key
            background: discussBtn.focused ? Color.create(nav.pressColor) : Color.Transparent
            onClicked: bar.discussTapped()
            ImageView {
                horizontalAlignment: HorizontalAlignment.Center
                verticalAlignment: VerticalAlignment.Center
                preferredWidth: ui.du(6 * bar.big)
                preferredHeight: ui.du(6 * bar.big)
                scalingMethod: ScalingMethod.AspectFit
                imageSource: "asset:///images/discuss.png"
                filterColor: ui.palette.textOnPlain
            }
        }
        // Always live: a channel needs it too.
        TapArea {
            id: menuBtn
            verticalAlignment: VerticalAlignment.Center
            preferredWidth: ui.du(9 * bar.big)
            minHeight: ui.du(9 * bar.big)
            layout: DockLayout {}
            focusPolicy: FocusPolicy.Key
            background: menuBtn.focused ? Color.create(nav.pressColor) : Color.Transparent
            onClicked: bar.menu()
            ImageView {
                horizontalAlignment: HorizontalAlignment.Center
                verticalAlignment: VerticalAlignment.Center
                preferredWidth: ui.du(6 * bar.big)
                preferredHeight: ui.du(6 * bar.big)
                scalingMethod: ScalingMethod.AspectFit
                imageSource: "asset:///images/overflow_action.png"
                filterColor: ui.palette.textOnPlain
            }
        }
    }
}
