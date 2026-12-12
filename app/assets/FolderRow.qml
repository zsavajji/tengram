import bb.cascades 1.4

// A folder's line in FoldersPage's list. item is {id, name, shareable, pos, first, last}; All chats is id 0. The page's list gives the look and
// the long-press calls (toggleReorder, moveFolder, askDelete) and whether it is rearranging. All chats has no menu: it is no folder to move
// or delete, and it keeps its place.
Container {
    id: row
    property variant item
    horizontalAlignment: HorizontalAlignment.Fill
    background: row.ListItem.active ? Color.create(row.ListItem.view.pressColor) : Color.Transparent
    contextMenuHandler: ContextMenuHandler {
        onPopulating: {
            if (row.item.id == 0) {
                event.abort()
            }
        }
    }
    contextActions: [
        ActionSet {
            title: row.item.name
            ActionItem {
                title: row.ListItem.view.reordering ? qsTr("Done reordering") : qsTr("Reorder folders")
                imageSource: row.ListItem.view.reordering ? "asset:///images/tick_action.png" : "asset:///images/reorder_action.png"
                onTriggered: row.ListItem.view.toggleReorder()
            }
            ActionItem {
                title: qsTr("Move up")
                imageSource: "asset:///images/up_action.png"
                enabled: !row.item.first && !row.ListItem.view.reordering
                onTriggered: row.ListItem.view.moveFolder(row.item, -1)
            }
            ActionItem {
                title: qsTr("Move down")
                imageSource: "asset:///images/down_action.png"
                enabled: !row.item.last && !row.ListItem.view.reordering
                onTriggered: row.ListItem.view.moveFolder(row.item, 1)
            }
            DeleteActionItem {
                title: qsTr("Delete folder")
                enabled: !row.ListItem.view.reordering
                onTriggered: row.ListItem.view.askDelete(row.item)
            }
        }
    ]
    Container {
        horizontalAlignment: HorizontalAlignment.Fill
        minHeight: ui.du(row.ListItem.view.wide ? 11 : 9.4)
        leftPadding: ui.du(2)
        // In the rearrange mode the right end is the grip's: 8 du, as a chat row's (ChatRow.cpp).
        rightPadding: row.ListItem.view.reordering ? ui.du(8) : ui.du(2)
        layout: StackLayout {
            orientation: LayoutOrientation.LeftToRight
        }
        Container {
            verticalAlignment: VerticalAlignment.Center
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            Label {
                text: row.item.id == 0 ? qsTr("All chats") : row.item.name
                textFormat: TextFormat.Plain
                textStyle.base: row.ListItem.view.emojiStyle
                textStyle.fontSize: FontSize.PercentageValue
                textStyle.fontSizeValue: row.ListItem.view.bodySize
                topMargin: 0
                bottomMargin: 0
            }
            Label {
                visible: row.item.shareable
                text: qsTr("Shared folder")
                topMargin: 0
                bottomMargin: 0
                textStyle.base: SystemDefaults.TextStyles.SubtitleText
                textStyle.color: ui.palette.secondaryTextOnPlain
            }
        }
        // The grip the system draws is over the free strip at the right: a line at its edge.
        Container {
            visible: row.ListItem.view.reordering
            verticalAlignment: VerticalAlignment.Fill
            leftMargin: ui.du(2)
            preferredWidth: ui.px(2)
            background: ui.palette.plain
        }
    }
    Container {
        horizontalAlignment: HorizontalAlignment.Fill
        preferredHeight: ui.px(2)
        background: ui.palette.plain
    }
}
