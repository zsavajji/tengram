import bb.cascades 1.4

// The tile of a person or a chat: the initials on the colour with the picture over them. Square, or in Round mode a disc: Cascades has no corner radius or clipping,
// so the colour is circle.png tinted and the picture is the round copy settings.roundPhoto makes (the square one if it can't). The caller sets size, alignment and margins.
// `look` says the Shape and makes the copies: a list item's context has no ids, so a list passes `look: settings` and the row hands it on; without one the tile is square.
Container {
    id: tile
    property variant look: settings
    // The colour as "#RRGGBB", "" for none.
    property string tint
    property string initials
    property string photo
    property variant emojiStyle
    property int initialsSize: 118
    // The side in px of the round copy: 160 for a list's tile; a profile page's big picture asks for more.
    property int photoSize: 160
    // A "?" and a number after the picture's URL for a file rewritten under the same path (the view keeps the first load); "" for none.
    property string reload
    property bool round: !!tile.look && tile.look.round
    layout: DockLayout {}
    background: tile.round || tile.tint == "" ? Color.Transparent : Color.create(tile.tint)
    ImageView {
        visible: tile.round && tile.photo == ""
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        imageSource: "asset:///images/circle.png"
        scalingMethod: ScalingMethod.AspectFit
        loadEffect: ImageViewLoadEffect.None
        filterColor: tile.tint == "" ? Color.Transparent : Color.create(tile.tint)
    }
    Label {
        visible: !tile.round || tile.photo == ""
        horizontalAlignment: HorizontalAlignment.Center
        verticalAlignment: VerticalAlignment.Center
        text: tile.initials
        textFormat: TextFormat.Plain
        textStyle.base: tile.emojiStyle
        textStyle.fontSize: FontSize.PercentageValue
        textStyle.fontSizeValue: tile.initialsSize
        textStyle.color: Color.White
    }
    // `tile.round` is in the expression, so a flip of the Shape evaluates it again.
    ImageView {
        visible: tile.photo != ""
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        imageSource: tile.photo == "" ? "" : "file://" + (tile.round ? (tile.look.roundPhoto(tile.photo, tile.photoSize) || tile.photo) : tile.photo) + tile.reload
        scalingMethod: ScalingMethod.AspectFill
        loadEffect: ImageViewLoadEffect.None
    }
}
