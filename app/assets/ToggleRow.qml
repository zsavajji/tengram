import bb.cascades 1.4

// A switch line of a settings page: the title and the switch at the right. `checked` is the switch's; the page binds it to a setting and writes it back on `toggled`.
// `active` false greys it out.
Container {
    id: row
    property string title
    property alias checked: toggle.checked
    property alias active: toggle.enabled
    signal toggled(bool on)
    horizontalAlignment: HorizontalAlignment.Fill
    topPadding: ui.du(1.5)
    layout: StackLayout {
        orientation: LayoutOrientation.LeftToRight
    }
    Container {
        layoutProperties: StackLayoutProperties {
            spaceQuota: 1
        }
        verticalAlignment: VerticalAlignment.Center
        opacity: row.active ? 1 : 0.5
        Label {
            text: row.title
            bottomMargin: 0
        }
    }
    ToggleButton {
        id: toggle
        verticalAlignment: VerticalAlignment.Center
        onCheckedChanged: row.toggled(checked)
    }
}
