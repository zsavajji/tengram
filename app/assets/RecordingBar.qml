import bb.cascades 1.4

// Over the action bar while a voice note records, where "Replying to" sits.
Container {
    property string clock
    horizontalAlignment: HorizontalAlignment.Fill
    background: ui.palette.plain
    leftPadding: ui.du(1.5)
    rightPadding: ui.du(1.5)
    topPadding: ui.du(1)
    bottomPadding: ui.du(1)
    layout: StackLayout {
        orientation: LayoutOrientation.LeftToRight
    }
    Label {
        verticalAlignment: VerticalAlignment.Center
        text: "●"
        textStyle.color: Color.create("#FF3333")
    }
    Label {
        verticalAlignment: VerticalAlignment.Center
        text: qsTr("Recording %1").arg(clock)
        textFormat: TextFormat.Plain
        textStyle.fontSize: FontSize.PercentageValue
        textStyle.fontSizeValue: nav.bodySize
    }
}
