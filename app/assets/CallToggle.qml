import bb.cascades 1.4

// Grey #565656 while pressed or on; iconOn/textOn replace icon and text while on; stacked puts the icon over the label.
// Round mode: the grey is a disc behind the icon, so the content sits in a Container of its own over the disc.
TapArea {
    id: toggle
    property string icon
    property string text
    property string iconOn: icon
    property string textOn: text
    property bool on: false
    property bool pressed: false
    property bool stacked: false
    signal tapped
    preferredWidth: stacked ? px(240) : px(222)
    preferredHeight: stacked ? px(140) : px(90)
    focusPolicy: FocusPolicy.KeyAndTouch
    background: !settings.round && (toggle.on || toggle.pressed || toggle.focused) ? Color.create("#565656") : Color.Transparent
    layout: DockLayout {}
    function px(n) {
        return ui.px(n * screenWidth / 720)
    }
    // Centred on the icon: a margin doesn't count from a dock's edge.
    RoundFill {
        visible: settings.round && (toggle.on || toggle.pressed || toggle.focused)
        horizontalAlignment: toggle.stacked ? HorizontalAlignment.Center : HorizontalAlignment.Left
        verticalAlignment: toggle.stacked ? VerticalAlignment.Top : VerticalAlignment.Center
        preferredWidth: toggle.stacked ? toggle.px(88) : toggle.px(86)
        preferredHeight: toggle.stacked ? toggle.px(88) : toggle.px(86)
        filterColor: Color.create("#565656")
    }
    Container {
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        leftPadding: toggle.stacked ? 0 : toggle.px(18)
        topPadding: toggle.stacked ? toggle.px(14) : 0
        layout: StackLayout {
            orientation: toggle.stacked ? LayoutOrientation.TopToBottom : LayoutOrientation.LeftToRight
        }
        ImageView {
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            preferredWidth: toggle.stacked ? toggle.px(60) : toggle.px(50)
            preferredHeight: toggle.stacked ? toggle.px(60) : toggle.px(50)
            scalingMethod: ScalingMethod.AspectFit
            imageSource: toggle.on ? toggle.iconOn : toggle.icon
        }
        Label {
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            leftMargin: toggle.stacked ? 0 : toggle.px(20)
            topMargin: toggle.stacked ? toggle.px(10) : 0
            preferredWidth: toggle.stacked ? toggle.px(230) : toggle.px(134)
            multiline: true
            text: toggle.on ? toggle.textOn : toggle.text
            textFormat: TextFormat.Plain
            textStyle.fontSize: FontSize.PercentageValue
            textStyle.fontSizeValue: 80
            textStyle.textAlign: toggle.stacked ? TextAlign.Center : TextAlign.Default
            textStyle.color: Color.create("#e8e8e8")
        }
    }
    onTouch: toggle.pressed = event.isDown() || event.isMove()
    onTouchExit: toggle.pressed = false
    onClicked: toggle.tapped()
}
