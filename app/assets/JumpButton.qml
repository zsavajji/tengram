import bb.cascades 1.4

// Jumps to the newest message, the next unread mention (@) or our next message with unread reactions (heart). Glyph: `image` (white, tinted) or a bold `glyph`;
// `count` above 0 is a badge. Trackpad: takes the focus, in the pressed colour; Enter taps.
TapArea {
    id: btn
    property string image: ""
    property string glyph: ""
    property int count: 0
    signal tapped()
    preferredWidth: ui.du(11)
    preferredHeight: ui.du(11)
    topMargin: ui.du(1)
    bottomMargin: 0
    focusPolicy: FocusPolicy.KeyAndTouch
    background: settings.round ? Color.Transparent : Color.create(btn.focused ? nav.pressColor : nav.inColor)
    layout: DockLayout {
    }
    onClicked: btn.tapped()
    RoundFill {
        filterColor: Color.create(btn.focused ? nav.pressColor : nav.inColor)
    }
    ImageView {
        visible: btn.image != ""
        horizontalAlignment: HorizontalAlignment.Center
        verticalAlignment: VerticalAlignment.Center
        preferredWidth: ui.du(5)
        preferredHeight: ui.du(5)
        imageSource: btn.image
        filterColor: ui.palette.textOnPlain
    }
    Label {
        visible: btn.glyph != ""
        horizontalAlignment: HorizontalAlignment.Center
        verticalAlignment: VerticalAlignment.Center
        text: btn.glyph
        textStyle.base: SystemDefaults.TextStyles.TitleText
        textStyle.fontWeight: FontWeight.Bold
        textStyle.color: ui.palette.textOnPlain
    }
    // The badge: a pill in Round mode, a square otherwise; one digit is a disc.
    Container {
        visible: btn.count > 0
        horizontalAlignment: HorizontalAlignment.Right
        verticalAlignment: VerticalAlignment.Top
        minWidth: ui.du(3.6)
        minHeight: ui.du(3.6)
        background: settings.round ? Color.Transparent : ui.palette.primary
        layout: DockLayout {
        }
        ImageView {
            visible: settings.round
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            imageSource: "asset:///images/pill_s.amd"
            scalingMethod: ScalingMethod.Fill
            loadEffect: ImageViewLoadEffect.None
            filterColor: ui.palette.primary
        }
        Container {
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Center
            leftPadding: ui.du(0.6)
            rightPadding: ui.du(0.6)
            Label {
                horizontalAlignment: HorizontalAlignment.Center
                text: btn.count > 99 ? "99+" : btn.count
                textStyle.base: SystemDefaults.TextStyles.SmallText
                textStyle.fontWeight: FontWeight.Bold
                textStyle.textAlign: TextAlign.Center
                textStyle.color: Color.White
            }
        }
    }
}
