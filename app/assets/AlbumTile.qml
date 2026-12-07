import bb.cascades 1.4

// thumb is always an Image (empty without a thumbnail), so a recycled tile never keeps the old picture.
// A tap is the grid's own `triggered` (also the trackpad click): a TapHandler fires for touch only.
Container {
    id: tile
    property variant member
    property string more: ""
    property string loadingId: ""
    layout: DockLayout {
    }
    background: ui.palette.background
    ImageView {
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        image: tile.member.thumb
        scalingMethod: ScalingMethod.AspectFill
        loadEffect: ImageViewLoadEffect.None
    }
    ImageView {
        visible: tile.member.media == "video"
        horizontalAlignment: HorizontalAlignment.Center
        verticalAlignment: VerticalAlignment.Center
        preferredWidth: ui.du(6)
        preferredHeight: ui.du(6)
        imageSource: "asset:///images/play.png"
        opacity: 0.85
    }
    ActivityIndicator {
        visible: tile.loadingId == tile.member.id
        running: tile.loadingId == tile.member.id
        horizontalAlignment: HorizontalAlignment.Center
        verticalAlignment: VerticalAlignment.Center
    }
    Container {
        visible: tile.more != ""
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        background: Color.create("#99000000")
        layout: DockLayout {
        }
        Label {
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            text: tile.more
            textFormat: TextFormat.Plain
            textStyle.fontSize: FontSize.XXLarge
            textStyle.fontWeight: FontWeight.Bold
            textStyle.color: Color.White
        }
    }
}
