import bb.cascades 1.4

// A button's shape in Round mode: Cascades has no corner radius, so the colour a square button has as its `background` is this image instead, first in a DockLayout under the content,
// with `filterColor` set to that colour and the Container's own background left off. A disc (circle.png, scaled to the box) or a pill (pill.amd, nine-sliced so the ends stay round; stretched with Fill).
// Shown only in Round mode: a list item, which may not reach `settings`, sets `visible` from its view. The box is the Container's whole, so the padding goes in an inner Container.
ImageView {
    property bool pill: false
    visible: settings.round
    horizontalAlignment: HorizontalAlignment.Fill
    verticalAlignment: VerticalAlignment.Fill
    imageSource: pill ? "asset:///images/pill.amd" : "asset:///images/circle.png"
    scalingMethod: pill ? ScalingMethod.Fill : ScalingMethod.AspectFit
    loadEffect: ImageViewLoadEffect.None
}
