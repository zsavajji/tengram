import bb.cascades 1.4

// Over the call screen's 720 px stage, whose size px() scales.
Container {
    id: panel
    property bool ended: false
    property bool video: false
    property bool videoOn: false
    property bool previewHidden: false
    property bool pressed: false
    // How far a tall screen's panel grows up into the stage (0 on square).
    property real lift: 0
    property bool tall: lift > 0
    signal hangup
    signal videoTapped
    signal switchTapped
    signal previewTapped
    // Any control tapped: the call screen holds off hiding them.
    signal touched
    preferredWidth: px(720)
    preferredHeight: px(720)
    layout: AbsoluteLayout {}
    function px(n) {
        return ui.px(n * screenWidth / 720)
    }
    Container {
        layoutProperties: AbsoluteLayoutProperties {
            positionY: panel.tall ? panel.px(223) : panel.px(415)
        }
        preferredWidth: panel.px(720)
        preferredHeight: panel.tall ? panel.px(497) : panel.px(305)
        background: panel.video ? Color.create("#99000000") : Color.Black
    }
    CallToggle {
        stacked: panel.tall
        layoutProperties: AbsoluteLayoutProperties {
            positionX: panel.tall ? 0 : panel.px(18)
            positionY: panel.tall ? panel.px(240) : panel.px(432)
        }
        icon: "asset:///images/call_speaker.png"
        text: qsTr("Speaker")
        on: callAudio.speaker
        onTapped: {
            callAudio.speaker = !callAudio.speaker
            panel.touched()
        }
    }
    CallToggle {
        stacked: panel.tall
        layoutProperties: AbsoluteLayoutProperties {
            positionX: panel.tall ? panel.px(240) : panel.px(249)
            positionY: panel.tall ? panel.px(240) : panel.px(432)
        }
        icon: "asset:///images/call_mute.png"
        text: qsTr("Mute")
        iconOn: "asset:///images/call_unmute.png"
        textOn: qsTr("Unmute")
        on: callAudio.muted
        onTapped: {
            callAudio.muted = !callAudio.muted
            panel.touched()
        }
    }
    CallToggle {
        stacked: panel.tall
        layoutProperties: AbsoluteLayoutProperties {
            positionX: panel.px(480)
            positionY: panel.tall ? panel.px(240) : panel.px(432)
        }
        icon: "asset:///images/call_video.png"
        text: qsTr("Stop video")
        iconOn: "asset:///images/call_video_off.png"
        textOn: qsTr("Start video")
        on: !panel.videoOn
        onTapped: {
            panel.videoTapped()
            panel.touched()
        }
    }
    CallToggle {
        stacked: panel.tall
        layoutProperties: AbsoluteLayoutProperties {
            positionX: panel.tall ? 0 : panel.px(18)
            positionY: panel.tall ? panel.px(390) : panel.px(520)
        }
        enabled: panel.videoOn
        opacity: panel.videoOn ? 1 : 0.5
        icon: "asset:///images/call_switch.png"
        text: qsTr("Switch camera")
        onTapped: {
            panel.switchTapped()
            panel.touched()
        }
    }
    CallToggle {
        stacked: panel.tall
        layoutProperties: AbsoluteLayoutProperties {
            positionX: panel.tall ? panel.px(240) : panel.px(249)
            positionY: panel.tall ? panel.px(390) : panel.px(520)
        }
        enabled: panel.videoOn
        opacity: panel.videoOn ? 1 : 0.5
        icon: "asset:///images/call_preview.png"
        text: qsTr("Hide preview")
        iconOn: "asset:///images/call_preview_off.png"
        textOn: qsTr("Show preview")
        on: panel.previewHidden
        onTapped: {
            panel.previewTapped()
            panel.touched()
        }
    }
    // Trackpad: takes focus, dark red as pressed; Enter ends the call.
    TapArea {
        id: endBar
        layoutProperties: AbsoluteLayoutProperties {
            positionX: panel.tall ? panel.px(12) : panel.px(18)
            positionY: panel.tall ? panel.px(530) : panel.px(610)
        }
        preferredWidth: panel.tall ? panel.px(696) : panel.px(684)
        preferredHeight: panel.tall ? panel.px(181) : panel.px(93)
        enabled: !panel.ended
        opacity: panel.ended ? 0.5 : 1
        focusPolicy: FocusPolicy.KeyAndTouch
        background: settings.round ? Color.Transparent : panel.pressed || endBar.focused ? Color.create("#b3181a") : Color.create("#ff3334")
        layout: DockLayout {}
        RoundFill {
            pill: true
            filterColor: panel.pressed || endBar.focused ? Color.create("#b3181a") : Color.create("#ff3334")
        }
        // Padding, not margins: margins never space from the container's edge.
        Container {
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            leftPadding: panel.tall ? 0 : panel.px(14)
            topPadding: panel.tall ? panel.px(48) : 0
            layout: StackLayout {
                orientation: panel.tall ? LayoutOrientation.TopToBottom : LayoutOrientation.LeftToRight
            }
            ImageView {
                horizontalAlignment: HorizontalAlignment.Center
                verticalAlignment: VerticalAlignment.Center
                preferredWidth: panel.px(62)
                preferredHeight: panel.px(22)
                scalingMethod: ScalingMethod.AspectFit
                imageSource: "asset:///images/call_end.png"
            }
            Label {
                horizontalAlignment: HorizontalAlignment.Center
                verticalAlignment: VerticalAlignment.Center
                leftMargin: panel.tall ? 0 : panel.px(20)
                topMargin: panel.tall ? panel.px(24) : 0
                text: qsTr("End call")
                textFormat: TextFormat.Plain
                textStyle.fontSize: FontSize.PercentageValue
                textStyle.fontSizeValue: 80
                textStyle.color: Color.White
            }
        }
        onTouch: panel.pressed = event.isDown() || event.isMove()
        onTouchExit: panel.pressed = false
        onClicked: {
            panel.hangup()
            panel.touched()
        }
    }
}
