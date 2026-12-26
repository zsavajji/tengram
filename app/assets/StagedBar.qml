import bb.cascades 1.4

// The file picked to send, above the composer, in the reply bar's style. info is MediaOpener.prepare's item.info (only its name while
// the file is being made ready); what is typed in the composer is the caption.
Container {
    id: bar
    property variant info
    // The picture is a PNG made a JPEG: the bar offers to send the PNG as a file instead.
    property bool canFile
    property bool asFile: false
    // It can go as view-once; once is the "1" button, on.
    property bool canOnce
    property bool once: false
    // The file is a picture the system's editor can open: the bar offers Edit, and the page restages the result.
    property bool canEdit
    signal edit()
    signal cancelled()
    visible: !!info && !!info.name
    horizontalAlignment: HorizontalAlignment.Fill
    background: ui.palette.plain
    leftPadding: ui.du(1.5)
    rightPadding: ui.du(1.5)
    topPadding: ui.du(1)
    bottomPadding: ui.du(1)
    layout: StackLayout {
        orientation: LayoutOrientation.LeftToRight
    }
    // The picture, for a .jpg; set in onInfoChanged so the Image is never assigned undefined.
    ImageView {
        id: thumb
        visible: !!info && !!info.image
        verticalAlignment: VerticalAlignment.Center
        preferredWidth: ui.du(7)
        preferredHeight: ui.du(7)
        minWidth: ui.du(7)
        minHeight: ui.du(7)
        rightMargin: ui.du(1)
        scalingMethod: ScalingMethod.AspectFill
        loadEffect: ImageViewLoadEffect.None
    }
    onInfoChanged: {
        if (info && info.image) {
            thumb.image = info.image
        }
    }
    Label {
        visible: !thumb.visible
        verticalAlignment: VerticalAlignment.Center
        rightMargin: ui.du(1)
        text: "📎"
        textFormat: TextFormat.Plain
        textStyle.base: nav.emojiStyle
        textStyle.fontSize: FontSize.PercentageValue
        textStyle.fontSizeValue: 150
    }
    Container {
        verticalAlignment: VerticalAlignment.Center
        layoutProperties: StackLayoutProperties {
            spaceQuota: 1
        }
        Label {
            bottomMargin: 0
            multiline: false
            text: info ? info.name : ""
            textFormat: TextFormat.Plain
            textStyle.base: nav.emojiStyle
            textStyle.fontSize: FontSize.PercentageValue
            textStyle.fontSizeValue: nav.bodySize
        }
        Label {
            topMargin: 0
            bottomMargin: 0
            multiline: false
            text: info ? info.sizeText : ""
            textFormat: TextFormat.Plain
            textStyle.base: nav.emojiStyle
            textStyle.fontSize: FontSize.PercentageValue
            textStyle.fontSizeValue: nav.smallSize
            textStyle.color: ui.palette.secondaryTextOnPlain
        }
    }
    // The buttons are reached by the trackpad: FocusPolicy.Key, so a touch leaves the focus (and the caption's keyboard) in the composer; the focused one is darker, Enter taps.
    TapArea {
        id: editBtn
        visible: canEdit
        verticalAlignment: VerticalAlignment.Center
        leftMargin: ui.du(1)
        focusPolicy: FocusPolicy.Key
        background: settings.round ? Color.Transparent : Color.create(editBtn.focused ? "#80808080" : "#33808080")
        layout: DockLayout {}
        onClicked: edit()
        RoundFill {
            pill: true
            filterColor: Color.create(editBtn.focused ? "#80808080" : "#33808080")
        }
        Container {
            leftPadding: ui.du(1.5)
            rightPadding: ui.du(1.5)
            topPadding: ui.du(1)
            bottomPadding: ui.du(1)
            Label {
                text: qsTr("Edit")
                textFormat: TextFormat.Plain
                textStyle.fontSize: FontSize.PercentageValue
                textStyle.fontSizeValue: nav.smallSize
                textStyle.color: ui.palette.textOnPlain
            }
        }
    }
    // A PNG goes as a photo unless this is on (the page clears it for each file).
    TapArea {
        id: fileBtn
        visible: canFile
        verticalAlignment: VerticalAlignment.Center
        leftMargin: ui.du(1)
        focusPolicy: FocusPolicy.Key
        opacity: bar.asFile && fileBtn.focused ? 0.7 : 1
        background: settings.round ? Color.Transparent : bar.asFile ? ui.palette.primary : Color.create(fileBtn.focused ? "#80808080" : "#33808080")
        layout: DockLayout {}
        onClicked: {
            bar.asFile = !bar.asFile
            if (bar.asFile) {
                bar.once = false
            }
        }
        RoundFill {
            pill: true
            filterColor: bar.asFile ? ui.palette.primary : Color.create(fileBtn.focused ? "#80808080" : "#33808080")
        }
        Container {
            leftPadding: ui.du(1.5)
            rightPadding: ui.du(1.5)
            topPadding: ui.du(1)
            bottomPadding: ui.du(1)
            Label {
                text: qsTr("As file")
                textFormat: TextFormat.Plain
                textStyle.fontSize: FontSize.PercentageValue
                textStyle.fontSizeValue: nav.smallSize
                textStyle.color: bar.asFile ? Color.White : ui.palette.textOnPlain
            }
        }
    }
    // View once: a photo or video in a person's chat. Never together with As file, which can't be.
    TapArea {
        id: onceBtn
        visible: canOnce
        verticalAlignment: VerticalAlignment.Center
        leftMargin: ui.du(1)
        focusPolicy: FocusPolicy.Key
        opacity: bar.once && onceBtn.focused ? 0.7 : 1
        background: settings.round ? Color.Transparent : bar.once ? ui.palette.primary : Color.create(onceBtn.focused ? "#80808080" : "#33808080")
        layout: DockLayout {}
        onClicked: {
            bar.once = !bar.once
            if (bar.once) {
                bar.asFile = false
            }
        }
        RoundFill {
            pill: true
            filterColor: bar.once ? ui.palette.primary : Color.create(onceBtn.focused ? "#80808080" : "#33808080")
        }
        Container {
            // Uneven: a "1" has more room on its right than on its left, and sat 2.5 px off the middle.
            leftPadding: ui.du(2.3)
            rightPadding: ui.du(1.7)
            topPadding: ui.du(1)
            bottomPadding: ui.du(1)
            Label {
                text: "1"
                textFormat: TextFormat.Plain
                textStyle.fontWeight: FontWeight.Bold
                textStyle.fontSize: FontSize.PercentageValue
                textStyle.fontSizeValue: nav.smallSize
                textStyle.color: bar.once ? Color.White : ui.palette.textOnPlain
            }
        }
    }
    TapArea {
        id: dropBtn
        verticalAlignment: VerticalAlignment.Center
        leftPadding: ui.du(1.5)
        rightPadding: ui.du(0.5)
        topPadding: ui.du(1)
        bottomPadding: ui.du(1)
        focusPolicy: FocusPolicy.Key
        background: dropBtn.focused ? Color.create("#33808080") : Color.Transparent
        onClicked: cancelled()
        Label {
            text: "✕"
            textFormat: TextFormat.Plain
            textStyle.base: nav.emojiStyle
            textStyle.color: ui.palette.secondaryTextOnPlain
        }
    }
}
