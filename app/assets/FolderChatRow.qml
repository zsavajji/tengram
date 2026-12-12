import bb.cascades 1.4

// A chat of a folder's working list on FolderEditPage: its name, a pin when the folder pins it, and a "×" at the right; a tap takes it out.
// The trackpad reaches it: it takes the focus, is lit with it, Enter taps.
TapArea {
    id: row
    property string name
    property bool pinned: false
    property bool pressed: false
    signal tapped
    horizontalAlignment: HorizontalAlignment.Fill
    focusPolicy: FocusPolicy.KeyAndTouch
    background: pressed || focused ? Color.create(nav.pressColor) : Color.Transparent
    onClicked: row.tapped()
    onTouch: row.pressed = event.isDown() || event.isMove()
    onTouchExit: row.pressed = false
    Container {
        horizontalAlignment: HorizontalAlignment.Fill
        topPadding: ui.du(1.2)
        bottomPadding: ui.du(1.2)
        leftPadding: ui.du(1.5)
        rightPadding: ui.du(1.5)
        layout: StackLayout {
            orientation: LayoutOrientation.LeftToRight
        }
        Label {
            verticalAlignment: VerticalAlignment.Center
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            text: row.name
            textFormat: TextFormat.Plain
            textStyle.base: nav.emojiStyle
            topMargin: 0
            bottomMargin: 0
        }
        ImageView {
            visible: row.pinned
            verticalAlignment: VerticalAlignment.Center
            preferredWidth: ui.du(3)
            preferredHeight: ui.du(3)
            loadEffect: ImageViewLoadEffect.None
            imageSource: "asset:///images/pin.png"
        }
        Label {
            verticalAlignment: VerticalAlignment.Center
            text: "×"
            textStyle.color: ui.palette.secondaryTextOnPlain
            topMargin: 0
            bottomMargin: 0
        }
    }
    Container {
        horizontalAlignment: HorizontalAlignment.Fill
        preferredHeight: ui.px(2)
        background: ui.palette.plain
    }
}
