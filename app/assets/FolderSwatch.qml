import bb.cascades 1.4

// A folder colour to pick: a disc in Round mode, a square in Square mode, the colour as "#RRGGBB" or "" for none (drawn as an outline with a hole).
// `on` marks the chosen one with a tick. The trackpad reaches it: it takes the focus and is lit with it, Enter picks.
TapArea {
    id: swatch
    property string tint
    property bool on: false
    property bool pressed: false
    rightMargin: ui.du(1)
    focusPolicy: FocusPolicy.KeyAndTouch
    leftPadding: ui.du(0.5)
    rightPadding: ui.du(0.5)
    topPadding: ui.du(0.5)
    bottomPadding: ui.du(0.5)
    background: pressed || focused ? Color.create(nav.pressColor) : Color.Transparent
    onTouch: swatch.pressed = event.isDown() || event.isMove()
    onTouchExit: swatch.pressed = false
    Container {
        preferredWidth: ui.du(6)
        preferredHeight: ui.du(6)
        layout: DockLayout {}
        background: settings.round ? Color.Transparent : swatch.tint == "" ? ui.palette.secondaryTextOnPlain : Color.create(swatch.tint)
        RoundFill {
            filterColor: swatch.tint == "" ? ui.palette.secondaryTextOnPlain : Color.create(swatch.tint)
        }
        // None: the page's colour inside, so only the rim is left.
        Container {
            visible: swatch.tint == ""
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            preferredWidth: ui.du(5)
            preferredHeight: ui.du(5)
            layout: DockLayout {}
            background: settings.round ? Color.Transparent : Color.create(nav.pageColor)
            RoundFill {
                filterColor: Color.create(nav.pageColor)
            }
        }
        ImageView {
            visible: swatch.on
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            preferredWidth: ui.du(4)
            preferredHeight: ui.du(4)
            imageSource: "asset:///images/tick_action.png"
            filterColor: swatch.tint == "" ? ui.palette.secondaryTextOnPlain : Color.White
        }
    }
}
