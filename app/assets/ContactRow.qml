import bb.cascades 1.4

// contact is a row of ContactPicker's model; the view supplies the emoji style, sizes and `look: settings` for the tile's Shape.
// A `sub` adds a second line; rows that carry a time show `when`.
Container {
    property variant contact
    id: row
    horizontalAlignment: HorizontalAlignment.Fill
    background: row.ListItem.active ? Color.create(row.ListItem.view.pressColor) : Color.Transparent
    Container {
        id: line
        horizontalAlignment: HorizontalAlignment.Fill
        // The chat list's sizes: Compact 7 du tile in a 9.4 du row, else 9 in 11.4.
        property bool compact: !!row.ListItem.view.look && row.ListItem.view.look.compact
        minHeight: ui.du(compact ? 9.4 : 11.4)
        leftPadding: ui.du(1.5)
        rightPadding: ui.du(1.5)
        layout: StackLayout {
            orientation: LayoutOrientation.LeftToRight
        }
        // The picture over the initials, when the row has one; a disc in Round mode.
        Tile {
            verticalAlignment: VerticalAlignment.Center
            preferredWidth: ui.du(line.compact ? 7 : 9)
            preferredHeight: ui.du(line.compact ? 7 : 9)
            look: row.ListItem.view.look
            tint: row.contact.color
            initials: row.contact.initials
            photo: row.contact.photo || ""
            emojiStyle: row.ListItem.view.emojiStyle
        }
        Container {
            verticalAlignment: VerticalAlignment.Center
            leftMargin: ui.du(1.5)
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            Label {
                horizontalAlignment: HorizontalAlignment.Fill
                text: row.contact.name
                textFormat: TextFormat.Plain
                textStyle.base: row.ListItem.view.emojiStyle
                textStyle.fontSize: FontSize.PercentageValue
                textStyle.fontSizeValue: row.ListItem.view.bodySize
                bottomMargin: 0
            }
            Label {
                visible: !!row.contact.sub
                topMargin: 0
                horizontalAlignment: HorizontalAlignment.Fill
                text: row.contact.sub ? row.contact.sub : ""
                textFormat: TextFormat.Plain
                textStyle.fontSize: FontSize.PercentageValue
                textStyle.fontSizeValue: row.ListItem.view.smallSize
                textStyle.color: ui.palette.secondaryTextOnPlain
            }
        }
        Label {
            visible: !!row.contact.time
            verticalAlignment: VerticalAlignment.Center
            text: row.contact.time ? row.contact.time : ""
            textFormat: TextFormat.Plain
            textStyle.fontSize: FontSize.PercentageValue
            textStyle.fontSizeValue: row.ListItem.view.smallSize
            textStyle.color: ui.palette.secondaryTextOnPlain
        }
        // A reaction (ReactionsPage).
        Label {
            visible: !!row.contact.emoji
            verticalAlignment: VerticalAlignment.Center
            text: row.contact.emoji ? row.contact.emoji : ""
            textFormat: TextFormat.Plain
            textStyle.base: row.ListItem.view.emojiStyle
            textStyle.fontSize: FontSize.PercentageValue
            textStyle.fontSizeValue: row.ListItem.view.bodySize
        }
        ImageView {
            visible: !!row.contact.chosen
            verticalAlignment: VerticalAlignment.Center
            preferredWidth: ui.du(5)
            preferredHeight: ui.du(5)
            imageSource: "asset:///images/tick_action.png"
            filterColor: ui.palette.primary
        }
    }
    Container {
        horizontalAlignment: HorizontalAlignment.Fill
        preferredHeight: ui.px(2)
        background: ui.palette.plain
    }
}
