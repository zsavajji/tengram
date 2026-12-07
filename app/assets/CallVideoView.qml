import bb.cascades 1.4

// CallVideo's two native windows (ids below) sit under Cascades' hole: this view and the controls' ancestors have no background.
// Sizes in the Q10's px, scaled by sheet.px().
Container {
    id: view
    // The window id of the peer's picture, in a list as callVideo.start takes it.
    property variant remoteIds: ["tengramCallVideo0"]
    property alias finderId: finder.windowId
    horizontalAlignment: HorizontalAlignment.Fill
    verticalAlignment: VerticalAlignment.Fill
    // Off while it rings so the controls get touches; on for voice calls too, so the windows are bound when video starts.
    visible: !sheet.ringing
    layout: DockLayout {}
    gestureHandlers: TapHandler {
        onTapped: sheet.toggleControls()
    }
    // The control is the frame's size, CallVideo crops to its aspect: Cascades squeezes a bigger control instead of cropping.
    // ponytail: fill crops; fit would letterbox.
    ForeignWindowControl {
        id: remote
        windowId: view.remoteIds[0]
        updatedProperties: WindowProperty.Size | WindowProperty.Position | WindowProperty.Visible
        visible: sheet.showPicture
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        attachedObjects: LayoutUpdateHandler {
            onLayoutFrameChanged: {
                if (layoutFrame.width > 0 && layoutFrame.height > 0) {
                    callVideo.setViewSize(layoutFrame.width, layoutFrame.height)
                }
            }
        }
    }
    Container {
        visible: sheet.isVideo && sheet.controlsShown
        horizontalAlignment: HorizontalAlignment.Center
        verticalAlignment: VerticalAlignment.Top
        preferredWidth: sheet.px(720)
        preferredHeight: sheet.px(260)
        layout: AbsoluteLayout {}
        ImageView {
            rotationZ: 180
            preferredWidth: sheet.px(720)
            preferredHeight: sheet.px(260)
            scalingMethod: ScalingMethod.AspectFit
            loadEffect: ImageViewLoadEffect.None
            imageSource: "asset:///images/call_fade.png"
        }
        Container {
            layoutProperties: AbsoluteLayoutProperties {
                positionY: sheet.px(95)
            }
            preferredWidth: sheet.px(720)
            preferredHeight: sheet.px(80)
            layout: DockLayout {}
            Label {
                horizontalAlignment: HorizontalAlignment.Center
                verticalAlignment: VerticalAlignment.Center
                preferredWidth: sheet.px(640)
                multiline: false
                text: sheet.who.name || qsTr("Unknown")
                textFormat: TextFormat.Plain
                textStyle.base: nav.emojiStyle
                textStyle.fontSize: FontSize.PercentageValue
                textStyle.fontSizeValue: 150
                textStyle.textAlign: TextAlign.Center
                textStyle.color: Color.White
            }
        }
        Container {
            layoutProperties: AbsoluteLayoutProperties {
                positionY: sheet.px(175)
            }
            preferredWidth: sheet.px(720)
            preferredHeight: sheet.px(60)
            layout: DockLayout {}
            Label {
                horizontalAlignment: HorizontalAlignment.Center
                verticalAlignment: VerticalAlignment.Center
                preferredWidth: sheet.px(640)
                multiline: false
                text: sheet.timed ? sheet.clock : sheet.line
                textFormat: TextFormat.Plain
                textStyle.textAlign: TextAlign.Center
                textStyle.color: Color.White
            }
        }
    }
    // Our camera's window (made by the camera library): above the panel while the controls show, at the foot when hidden.
    Container {
        horizontalAlignment: HorizontalAlignment.Center
        verticalAlignment: VerticalAlignment.Bottom
        preferredWidth: sheet.px(720)
        preferredHeight: sheet.px(720)
        layout: AbsoluteLayout {}
        ForeignWindowControl {
            id: finder
            windowId: "tengramCallFinder"
            updatedProperties: WindowProperty.Size | WindowProperty.Position | WindowProperty.Visible
            // Hidden at the ear: the window is above Cascades, so the sheet's black can't cover it.
            visible: sheet.isVideo && !!sheet.call.videoOurs && !sheet.atEar && !sheet.previewHidden
            layoutProperties: AbsoluteLayoutProperties {
                positionX: sheet.px(502)
                positionY: sheet.controlsShown ? sheet.px(248) : sheet.px(552)
            }
            preferredWidth: sheet.px(200)
            // 4:3, or 16:9 while our camera runs 1280x720: the window takes the control's size, so a wrong shape squashes us.
            preferredHeight: callVideo.wide ? sheet.px(113) : sheet.px(150)
        }
    }
}
