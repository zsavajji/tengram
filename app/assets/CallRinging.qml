import bb.cascades 1.4

// Over the call screen's 720 px stage, scaled by px(). The two buttons take the trackpad focus (lit #565656); Enter taps.
Container {
    id: ringing
    // Answering sends our video while withVideo.
    property bool video: false
    property bool withVideo: true
    signal message
    signal answered
    signal declined
    preferredWidth: px(720)
    preferredHeight: px(720)
    layout: AbsoluteLayout {}
    function px(n) {
        return ui.px(n * screenWidth / 720)
    }
    TapArea {
        id: videoBtn
        layoutProperties: AbsoluteLayoutProperties {
            positionX: ringing.px(308)
            positionY: ringing.px(419)
        }
        focusPolicy: FocusPolicy.KeyAndTouch
        visible: ringing.video
        layout: DockLayout {}
        ImageView {
            visible: !settings.round
            preferredWidth: ringing.px(104)
            preferredHeight: ringing.px(104)
            scalingMethod: ScalingMethod.AspectFit
            imageSource: "asset:///images/call_btn.png"
        }
        Container {
            visible: !settings.round && videoBtn.focused
            preferredWidth: ringing.px(104)
            preferredHeight: ringing.px(104)
            background: Color.create("#565656")
        }
        RoundFill {
            preferredWidth: ringing.px(104)
            preferredHeight: ringing.px(104)
            filterColor: videoBtn.focused ? Color.create("#565656") : Color.create("#060606")
        }
        ImageView {
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            preferredWidth: ringing.px(50)
            preferredHeight: ringing.px(50)
            scalingMethod: ScalingMethod.AspectFit
            imageSource: ringing.withVideo ? "asset:///images/call_video.png" : "asset:///images/call_video_off.png"
        }
        onClicked: ringing.withVideo = !ringing.withVideo
    }
    TapArea {
        id: msgBtn
        layoutProperties: AbsoluteLayoutProperties {
            positionX: ringing.px(588)
            positionY: ringing.px(419)
        }
        focusPolicy: FocusPolicy.KeyAndTouch
        layout: DockLayout {}
        ImageView {
            visible: !settings.round
            preferredWidth: ringing.px(104)
            preferredHeight: ringing.px(104)
            scalingMethod: ScalingMethod.AspectFit
            imageSource: "asset:///images/call_btn.png"
        }
        Container {
            visible: !settings.round && msgBtn.focused
            preferredWidth: ringing.px(104)
            preferredHeight: ringing.px(104)
            background: Color.create("#565656")
        }
        RoundFill {
            preferredWidth: ringing.px(104)
            preferredHeight: ringing.px(104)
            filterColor: msgBtn.focused ? Color.create("#565656") : Color.create("#060606")
        }
        ImageView {
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            preferredWidth: ringing.px(50)
            preferredHeight: ringing.px(50)
            scalingMethod: ScalingMethod.AspectFit
            imageSource: "asset:///images/call_message.png"
        }
        onClicked: ringing.message()
    }
    CallSlider {
        layoutProperties: AbsoluteLayoutProperties {
            positionX: ringing.px(27)
            positionY: ringing.px(554)
        }
        onAnswered: ringing.answered()
        onDeclined: ringing.declined()
    }
}
