import bb.cascades 1.4

// A line of FoldersPage: a tab's name (All chats has none), "Shared folder" under a shared one. FoldersPage sets info, {id, name, shareable},
// and gives it its long-press actions. All chats takes no tap and no focus. The trackpad reaches the others: lit with the focus, Enter taps.
TapArea {
    id: row
    property variant info
    property bool pressed: false
    signal tapped
    horizontalAlignment: HorizontalAlignment.Fill
    focusPolicy: !!row.info && row.info.id != 0 ? FocusPolicy.KeyAndTouch : FocusPolicy.None
    background: pressed || focused ? Color.create(nav.pressColor) : Color.Transparent
    onClicked: {
        if (row.info.id != 0) {
            row.tapped()
        }
    }
    onTouch: row.pressed = !!row.info && row.info.id != 0 && (event.isDown() || event.isMove())
    onTouchExit: row.pressed = false
    Container {
        horizontalAlignment: HorizontalAlignment.Fill
        topPadding: ui.du(1.2)
        bottomPadding: ui.du(1.2)
        leftPadding: ui.du(1.5)
        rightPadding: ui.du(1.5)
        Label {
            text: !row.info ? "" : row.info.id == 0 ? qsTr("All chats") : row.info.name
            textFormat: TextFormat.Plain
            textStyle.base: nav.emojiStyle
            topMargin: 0
            bottomMargin: 0
        }
        Label {
            visible: !!row.info && row.info.shareable
            text: qsTr("Shared folder")
            topMargin: 0
            bottomMargin: 0
            textStyle.base: SystemDefaults.TextStyles.SubtitleText
            textStyle.color: ui.palette.secondaryTextOnPlain
        }
    }
    Container {
        horizontalAlignment: HorizontalAlignment.Fill
        preferredHeight: ui.px(2)
        background: ui.palette.plain
    }
}
