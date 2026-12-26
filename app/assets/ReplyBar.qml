import bb.cascades 1.4

// The message being replied to, or edited, above the action bar; a tap cancels. Drawn as the quote in a card is.
// The trackpad reaches it: FocusPolicy.Key, so a touch leaves the composer's keyboard; lit while focused, Enter cancels.
TapArea {
    id: bar
    property string name
    property string quote
    property bool editing
    signal cancelled()
    visible: name != ""
    horizontalAlignment: HorizontalAlignment.Fill
    focusPolicy: FocusPolicy.Key
    background: bar.focused ? Color.create(nav.pressColor) : ui.palette.plain
    leftPadding: ui.du(1.5)
    rightPadding: ui.du(1.5)
    topPadding: ui.du(1)
    bottomPadding: ui.du(1)
    layout: StackLayout {
        orientation: LayoutOrientation.LeftToRight
    }
    onClicked: cancelled()
    Container {
        verticalAlignment: VerticalAlignment.Fill
        preferredWidth: ui.du(0.5)
        background: ui.palette.primary
    }
    Container {
        leftMargin: ui.du(1)
        layoutProperties: StackLayoutProperties {
            spaceQuota: 1
        }
        Label {
            bottomMargin: 0
            text: editing ? qsTr("Edit message") : qsTr("Replying to %1").arg(emojis.drawable(name))
            textFormat: TextFormat.Plain
            textStyle.base: nav.emojiStyle
            textStyle.fontSize: FontSize.PercentageValue
            textStyle.fontSizeValue: nav.smallSize
            textStyle.fontWeight: FontWeight.Bold
            textStyle.color: ui.palette.primary
        }
        Label {
            topMargin: 0
            bottomMargin: 0
            multiline: false
            // Without U+20E3, a keycap's frame, as the message card's body.
            text: emojis.drawable(quote)
            textFormat: TextFormat.Plain
            textStyle.base: nav.emojiStyle
            textStyle.fontSize: FontSize.PercentageValue
            textStyle.fontSizeValue: nav.smallSize
            textStyle.color: ui.palette.secondaryTextOnPlain
        }
    }
    Label {
        verticalAlignment: VerticalAlignment.Center
        leftMargin: ui.du(1)
        text: "✕"
        textFormat: TextFormat.Plain
        textStyle.base: nav.emojiStyle
        textStyle.color: ui.palette.secondaryTextOnPlain
    }
}
