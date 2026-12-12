import bb.cascades 1.4

// One line of the shared media's files, links, music and voice lists. item is SharedMedia's map; the page's list gives the look and
// what is happening (loadingId, progressText, playingId, voiceLoadingId, paused) and the long press's save() and goTo(). A voice message
// or a round video has a play mark; one being fetched has a spinner.
Container {
    id: row
    property variant item
    property bool voice: row.item.media == "voice"
    property bool playing: voice && row.ListItem.view.playingId == row.item.id && !row.ListItem.view.paused
    property bool fetching: voice ? row.ListItem.view.voiceLoadingId == row.item.id : row.ListItem.view.loadingId == row.item.id
    horizontalAlignment: HorizontalAlignment.Fill
    background: row.ListItem.active ? Color.create(row.ListItem.view.pressColor) : Color.Transparent
    contextActions: [
        ActionSet {
            title: row.item.title
            ActionItem {
                title: row.item.media == "link" ? qsTranslate("FolderLinksPage", "Copy link") : qsTranslate("PhotoViewer", "Save")
                imageSource: row.item.media == "link" ? "asset:///images/copy.png" : "asset:///images/save_action.png"
                enabled: row.item.media != "link" || row.item.url != ""
                onTriggered: row.ListItem.view.save(row.item)
            }
            ActionItem {
                title: qsTr("Go to message")
                imageSource: "asset:///images/next_action.png"
                onTriggered: row.ListItem.view.goTo(row.item)
            }
        }
    ]
    Container {
        horizontalAlignment: HorizontalAlignment.Fill
        minHeight: ui.du(9.4)
        leftPadding: ui.du(1.5)
        rightPadding: ui.du(1.5)
        topPadding: ui.du(1.5)
        bottomPadding: ui.du(1.5)
        layout: StackLayout {
            orientation: LayoutOrientation.LeftToRight
        }
        Container {
            verticalAlignment: VerticalAlignment.Center
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            Label {
                text: row.item.title
                textFormat: TextFormat.Plain
                topMargin: 0
                bottomMargin: 0
                textStyle.base: row.ListItem.view.emojiStyle
                textStyle.fontSize: FontSize.PercentageValue
                textStyle.fontSizeValue: row.ListItem.view.bodySize
            }
            Label {
                text: row.fetching && !row.voice && row.ListItem.view.progressText != "" ? row.ListItem.view.progressText : row.item.detail
                textFormat: TextFormat.Plain
                topMargin: 0
                bottomMargin: 0
                textStyle.base: row.ListItem.view.emojiStyle
                textStyle.fontSize: FontSize.PercentageValue
                textStyle.fontSizeValue: row.ListItem.view.smallSize
                textStyle.color: row.item.media == "link" ? ui.palette.primary : ui.palette.secondaryTextOnPlain
            }
        }
        Container {
            visible: row.voice || row.item.round || row.fetching
            verticalAlignment: VerticalAlignment.Center
            leftMargin: ui.du(1.5)
            preferredWidth: ui.du(6)
            preferredHeight: ui.du(6)
            layout: DockLayout {
            }
            ImageView {
                visible: !row.fetching
                horizontalAlignment: HorizontalAlignment.Center
                verticalAlignment: VerticalAlignment.Center
                preferredWidth: ui.du(5)
                preferredHeight: ui.du(5)
                imageSource: row.playing ? "asset:///images/pause.png" : "asset:///images/play.png"
                filterColor: ui.palette.primary
            }
            ActivityIndicator {
                visible: row.fetching
                running: row.fetching
                horizontalAlignment: HorizontalAlignment.Center
                verticalAlignment: VerticalAlignment.Center
            }
        }
    }
    Container {
        horizontalAlignment: HorizontalAlignment.Fill
        preferredHeight: ui.px(2)
        background: ui.palette.plain
    }
}
