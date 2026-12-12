import bb.cascades 1.4

// Inline mode's results above the composer (MentionBar's place), for `@bot query` (ChatController.inlineText): tiles when every
// result is a picture (photo, GIF, sticker), else rows of thumbnail, title and description (a video search's results). The end of the list asks the
// next page; a tap sends the result. On top, the bot's button (opens its chat with Start armed, by its start link) and, while the
// query is empty, its placeholder (Cascades' field shows a hint only when empty, so it can't follow "@bot ").
Container {
    id: results
    property variant chatCtl
    property variant info: chatCtl ? chatCtl.inlineInfo : ({})
    property bool grid: !!info.grid
    property int count: info.count || 0
    property int columns: screenWidth >= 1440 ? 6 : 5
    signal sending()
    signal sent()
    signal failed()
    visible: !!info.bot && (count > 0 || !!(info.button && info.button.text))
    horizontalAlignment: HorizontalAlignment.Fill
    background: ui.palette.plain
    function send(indexPath) {
        results.sending()
        if (results.chatCtl.sendInline(indexPath[0])) {
            results.sent()
        } else {
            results.failed()
        }
    }
    Button {
        visible: !!(results.info.button && results.info.button.text)
        horizontalAlignment: HorizontalAlignment.Fill
        text: results.info.button ? results.info.button.text || "" : ""
        onClicked: invites.openLink("https://t.me/" + results.info.bot + "?start=" + encodeURIComponent(results.info.button.start || ""))
    }
    Label {
        visible: results.info.query == "" && !!results.info.placeholder
        leftMargin: ui.du(1.5)
        text: results.info.placeholder || ""
        textFormat: TextFormat.Plain
        textStyle.base: nav.emojiStyle
        textStyle.fontSize: FontSize.PercentageValue
        textStyle.fontSizeValue: nav.smallSize
        textStyle.color: ui.palette.secondaryTextOnPlain
    }
    ListView {
        visible: results.grid
        dataModel: results.grid && results.chatCtl ? results.chatCtl.inlineResults : null
        preferredHeight: Math.min(Math.ceil(results.count / results.columns), 2) * screenWidth / results.columns
        layout: GridListLayout {
            columnCount: results.columns
            cellAspectRatio: 1
        }
        onTriggered: results.send(indexPath)
        attachedObjects: ListScrollStateHandler {
            onAtEndChanged: {
                if (atEnd) {
                    results.chatCtl.inlineMore()
                }
            }
        }
        listItemComponents: ListItemComponent {
            type: ""
            Container {
                id: tile
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill
                layout: DockLayout {}
                background: tile.ListItem.active ? ui.palette.primary : Color.Transparent
                leftPadding: ui.px(2)
                rightPadding: ui.px(2)
                topPadding: ui.px(2)
                bottomPadding: ui.px(2)
                ImageView {
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Fill
                    imageSource: ListItemData.pic
                    scalingMethod: ListItemData.kind == "sticker" ? ScalingMethod.AspectFit : ScalingMethod.AspectFill
                    loadEffect: ImageViewLoadEffect.None
                }
            }
        }
    }
    ListView {
        visible: !results.grid
        dataModel: !results.grid && results.chatCtl ? results.chatCtl.inlineResults : null
        property variant emojiStyle: nav.emojiStyle
        property int bodySize: nav.bodySize
        property int smallSize: nav.smallSize
        property string pressColor: nav.pressColor
        preferredHeight: Math.min(results.count, 4) * (ui.du(10) + ui.px(2))
        onTriggered: results.send(indexPath)
        attachedObjects: ListScrollStateHandler {
            onAtEndChanged: {
                if (atEnd) {
                    results.chatCtl.inlineMore()
                }
            }
        }
        listItemComponents: ListItemComponent {
            type: ""
            Container {
                id: row
                horizontalAlignment: HorizontalAlignment.Fill
                background: row.ListItem.active ? Color.create(row.ListItem.view.pressColor) : Color.Transparent
                Container {
                    horizontalAlignment: HorizontalAlignment.Fill
                    minHeight: ui.du(10)
                    leftPadding: ui.du(1.5)
                    rightPadding: ui.du(1.5)
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }
                    ImageView {
                        visible: ListItemData.pic != ""
                        verticalAlignment: VerticalAlignment.Center
                        rightMargin: ui.du(1.5)
                        preferredWidth: ui.du(8)
                        preferredHeight: ui.du(8)
                        minWidth: ui.du(8)
                        imageSource: ListItemData.pic
                        scalingMethod: ScalingMethod.AspectFill
                        loadEffect: ImageViewLoadEffect.None
                    }
                    Container {
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                        verticalAlignment: VerticalAlignment.Center
                        Label {
                            visible: !!ListItemData.title
                            bottomMargin: 0
                            text: ListItemData.title || ""
                            textFormat: TextFormat.Plain
                            textStyle.base: row.ListItem.view.emojiStyle
                            textStyle.fontSize: FontSize.PercentageValue
                            textStyle.fontSizeValue: row.ListItem.view.bodySize
                            textStyle.fontWeight: FontWeight.Bold
                        }
                        Label {
                            visible: !!ListItemData.desc
                            topMargin: 0
                            text: ListItemData.desc || ""
                            textFormat: TextFormat.Plain
                            textStyle.base: row.ListItem.view.emojiStyle
                            textStyle.fontSize: FontSize.PercentageValue
                            textStyle.fontSizeValue: row.ListItem.view.smallSize
                            textStyle.color: ui.palette.secondaryTextOnPlain
                        }
                    }
                }
                Container {
                    horizontalAlignment: HorizontalAlignment.Fill
                    preferredHeight: ui.px(2)
                    background: ui.palette.plain
                }
            }
        }
    }
}
