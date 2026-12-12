import bb.cascades 1.4

// The line under the folder strip when a shared folder has chats we are not in: "%n new chats in this folder" opens them, the "×" at its right
// dismisses them. Both take the trackpad's focus, lit with it; Enter taps.
Container {
    id: line
    property int count
    signal opened
    signal dismissed
    horizontalAlignment: HorizontalAlignment.Fill
    background: Color.create(nav.headerColor)
    layout: StackLayout {
        orientation: LayoutOrientation.LeftToRight
    }
    TapArea {
        id: text
        property bool pressed: false
        layoutProperties: StackLayoutProperties {
            spaceQuota: 1
        }
        focusPolicy: FocusPolicy.KeyAndTouch
        topPadding: ui.du(1)
        bottomPadding: ui.du(1)
        leftPadding: ui.du(1.5)
        background: pressed || focused ? Color.create("#1FFFFFFF") : Color.Transparent
        onClicked: line.opened()
        onTouch: text.pressed = event.isDown() || event.isMove()
        onTouchExit: text.pressed = false
        Label {
            text: qsTr("%n new chats in this folder", "", line.count)
            topMargin: 0
            bottomMargin: 0
            textStyle.color: Color.White
        }
    }
    TapArea {
        id: close
        property bool pressed: false
        focusPolicy: FocusPolicy.KeyAndTouch
        topPadding: ui.du(1)
        bottomPadding: ui.du(1)
        leftPadding: ui.du(2)
        rightPadding: ui.du(2)
        background: pressed || focused ? Color.create("#1FFFFFFF") : Color.Transparent
        onClicked: line.dismissed()
        onTouch: close.pressed = event.isDown() || event.isMove()
        onTouchExit: close.pressed = false
        Label {
            text: "×"
            topMargin: 0
            bottomMargin: 0
            textStyle.color: Color.White
        }
    }
}
