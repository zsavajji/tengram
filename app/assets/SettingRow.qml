import bb.cascades 1.4

// A tappable line of a settings page: the title, a dimmer line under it when `subtitle` has text, a separator, lit while pressed; a tap is `tapped`.
// The trackpad reaches it: it takes the focus, is lit with it, Enter taps.
TapArea {
    id: row
    property string title
    property string subtitle
    // The letters and the inset of a line of Settings (a StandardListItem): the title a size up, the line under it the body's.
    property bool large: false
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
        leftPadding: ui.du(row.large ? 2 : 1.5)
        rightPadding: ui.du(row.large ? 2 : 1.5)
        Label {
            text: row.title
            textFormat: TextFormat.Plain
            multiline: true
            topMargin: 0
            bottomMargin: 0
            textStyle.base: row.large ? SystemDefaults.TextStyles.TitleText : SystemDefaults.TextStyles.BodyText
        }
        Label {
            visible: row.subtitle != ""
            text: row.subtitle
            textFormat: TextFormat.Plain
            multiline: true
            topMargin: 0
            bottomMargin: 0
            textStyle.base: row.large ? SystemDefaults.TextStyles.BodyText : SystemDefaults.TextStyles.SubtitleText
            textStyle.color: ui.palette.secondaryTextOnPlain
        }
    }
    Container {
        horizontalAlignment: HorizontalAlignment.Fill
        preferredHeight: ui.px(2)
        background: ui.palette.plain
    }
}
