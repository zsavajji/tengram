import bb.cascades 1.4
import bb.multimedia 1.4

// Inline mode's results above the composer (MentionBar's place), for `@bot query` (ChatController.inlineText): tiles when every
// result is a picture (photo, GIF, sticker), else rows of thumbnail, title and description (a video search's results). The end of the list asks the
// next page; a tap sends the result. On top, the bot's button (opens its chat with Start armed, by its start link) and, while the
// query is empty, its placeholder (Cascades' field shows a hint only when empty, so it can't follow "@bot ").
// A GIF with a file of its own takes two taps: the first plays it in a box above the grid (MediaPlayer into a ForeignWindowControl, as
// VideoViewer plays one), the second, on the tile or the box, sends it. Any other result sends on one tap.
Container {
    id: results
    property variant chatCtl
    property variant info: chatCtl ? chatCtl.inlineInfo : ({})
    property bool grid: !!info.grid
    property int count: info.count || 0
    property int columns: screenWidth >= 1440 ? 6 : 5
    property variant preview: chatCtl ? chatCtl.inlinePreview : ({})
    property string previewKey: preview.key || ""
    property string previewPath: preview.path || ""
    property bool previewShown: previewKey != "" && !preview.failed
    // The video's own shape once the player read it, else the result's.
    property real dimsRatio: 0
    property real shape: dimsRatio > 0 ? dimsRatio : preview.ratio || 0.75
    // The player stops when another page comes over the chat or this goes away.
    property variant navTop: nav.top
    signal sending()
    signal sent()
    signal failed()
    visible: !!info.bot && (count > 0 || !!(info.button && info.button.text))
    onVisibleChanged: {
        if (!visible) {
            results.stopPreview()
        }
    }
    onNavTopChanged: results.stopPreview()
    onPreviewKeyChanged: dimsRatio = 0
    onPreviewPathChanged: {
        if (previewPath != "") {
            player.sourceUrl = "file://" + previewPath
            if (player.play() != 0) {
                console.log("inline preview: play refused")
            }
        } else {
            player.stop()
        }
    }
    horizontalAlignment: HorizontalAlignment.Fill
    background: ui.palette.plain
    function stopPreview() {
        player.stop()
        if (chatCtl && previewKey != "") {
            chatCtl.endPreview()
        }
    }
    // The previewed GIF, sent: what Enter and Send do while one is shown (ChatInput). False when there is none.
    function sendPreview() {
        if (previewKey == "") {
            return false
        }
        results.send([preview.index])
        return true
    }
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
    // Padding, not margins: a margin never spaces from the container's edge (the words sat against the screen's).
    Container {
        visible: results.info.query == "" && !!results.info.placeholder
        horizontalAlignment: HorizontalAlignment.Fill
        leftPadding: ui.du(2)
        rightPadding: ui.du(2)
        topPadding: ui.du(1)
        bottomPadding: ui.du(1)
        Label {
            text: results.info.placeholder || ""
            textFormat: TextFormat.Plain
            topMargin: 0
            bottomMargin: 0
            textStyle.base: nav.emojiStyle
            textStyle.fontSize: FontSize.PercentageValue
            textStyle.fontSizeValue: nav.smallSize
            textStyle.color: ui.palette.secondaryTextOnPlain
        }
    }
    Container {
        visible: results.previewShown
        horizontalAlignment: HorizontalAlignment.Fill
        preferredHeight: Math.min(screenWidth * results.shape, screenHeight / 3)
        background: Color.Black
        layout: DockLayout {}
        attachedObjects: LayoutUpdateHandler {
            id: area
        }
        ForeignWindowControl {
            id: surface
            windowId: "inlinePreview"
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            property real fit: Math.min(area.layoutFrame.width, area.layoutFrame.height / results.shape)
            preferredWidth: fit
            preferredHeight: fit * results.shape
            visible: boundToWindow
            updatedProperties: WindowProperty.Size | WindowProperty.Position | WindowProperty.Visible
        }
        ActivityIndicator {
            visible: results.previewPath == ""
            running: results.previewPath == ""
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
        }
        // What the box is and what the next tap does, over the picture's top (the user: it was not clear that it is a preview).
        Container {
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Top
            background: Color.create("#99000000")
            topPadding: ui.du(1)
            bottomPadding: ui.du(1)
            leftPadding: ui.du(2)
            rightPadding: ui.du(2)
            Label {
                horizontalAlignment: HorizontalAlignment.Center
                text: qsTr("Preview - tap again to send")
                topMargin: 0
                bottomMargin: 0
                textStyle.base: nav.emojiStyle
                textStyle.fontSize: FontSize.PercentageValue
                textStyle.fontSizeValue: nav.smallSize
                textStyle.color: Color.White
            }
        }
        // A tap sends it.
        Container {
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            gestureHandlers: TapHandler {
                onTapped: results.send([results.preview.index])
            }
        }
    }
    ListView {
        visible: results.grid
        property string previewKey: results.previewKey
        dataModel: results.grid && results.chatCtl ? results.chatCtl.inlineResults : null
        preferredHeight: Math.min(Math.ceil(results.count / results.columns), 2) * screenWidth / results.columns
        layout: GridListLayout {
            columnCount: results.columns
            cellAspectRatio: 1
        }
        onTriggered: {
            var d = dataModel.data(indexPath)
            if (d.kind == "gif" && d.file && results.previewKey != d.q + ":" + d.id) {
                results.chatCtl.previewInline(indexPath[0])
            } else {
                results.send(indexPath)
            }
        }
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
                background: tile.ListItem.active || tile.ListItem.view.previewKey == ListItemData.q + ":" + ListItemData.id ? ui.palette.primary : Color.Transparent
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
    attachedObjects: MediaPlayer {
        id: player
        videoOutput: VideoOutput.PrimaryDisplay
        windowId: surface.windowId
        windowGroupId: surface.windowGroup
        repeatMode: RepeatMode.Track
        // mm-renderer stretches the picture to the window: use the video's own shape once read.
        onVideoDimensionsChanged: {
            if (videoDimensions.width > 0 && videoDimensions.height > 0) {
                results.dimsRatio = videoDimensions.height / videoDimensions.width
            }
        }
        onError: console.log("inline preview: error " + mediaError)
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
