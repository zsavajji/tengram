import bb.cascades 1.4
import tengram 1.0

// engine.call is {id, chat, out, video, videoOurs, videoTheirs, state, reason, since}.
// px() scales the Q10's 720 px stage by screen width; a tall screen shifts the contents down by shift.
Sheet {
    id: sheet
    property variant call: engine.call
    property string phase: call.state || ""
    property bool ringing: phase == "ringing"
    property bool ended: phase == "ended"
    // Read when a call comes in; {} for a chat we don't have.
    property variant who: ({})
    property bool held: false
    // Never on the loudspeaker, where the phone is held away.
    property bool atEar: held && proximity.near && !callAudio.speaker && settings.earSensor
    // Proximity.guard switches the display and touchscreen off at the ear; the cover below only stops touches here.
    property bool guarded: held && !callAudio.speaker && settings.earSensor
    onGuardedChanged: proximity.guard(sheet, guarded)
    property bool previewHidden: false
    property string audioFor: ""
    property string videoFor: ""
    property bool isVideo: !ringing && !!(call.video || call.videoOurs || call.videoTheirs)
    property bool showPicture: isVideo && !!call.videoTheirs && callVideo.pictureWidth > 0
    property bool controlsShown: true
    property string clock: "0:00"
    property string line: wording(phase, call.reason, call.video)
    property bool timed: (phase == "active" || ended) && call.since > 0
    property bool hasPhoto: !!who.photo
    peekEnabled: false

    property real extra: ui.px(Math.max(0, screenHeight - screenWidth))
    // Shift of the stage's contents on a tall screen, 0 when square.
    property real lift: Math.min(extra, ringing ? px(274) : px(192))
    property real shift: extra - lift
    function px(n) {
        return ui.px(n * screenWidth / 720)
    }

    function wording(phase, reason, video) {
        switch (phase) {
        case "calling":
            return qsTr("Calling…")
        case "ringing":
            return video ? qsTr("Incoming video call") : qsTr("Incoming voice call")
        case "connecting":
            return qsTr("Connecting…")
        case "ended":
            var word = reasonWord(reason)
            return qsTr("Call ended") + (word != "" ? " · " + word : "")
        }
        return ""
    }
    function reasonWord(reason) {
        switch (reason) {
        case "declined":
            return qsTr("Declined")
        case "busy":
            return qsTr("Busy")
        case "no_answer":
            return qsTr("No answer")
        case "missed":
            return qsTr("Missed")
        case "failed":
            return qsTr("Call failed")
        }
        return ""
    }
    function callerRow() {
        if (who.jid) {
            return who
        }
        var name = who.name || ""
        return {"kind": 0, "jid": call.chat, "name": name, "initials": name.charAt(0).toUpperCase() || "#",
                "color": "#24A1DE"}
    }
    // m:ss from the call's own start, so a sheet opened late shows the true time.
    function refreshClock() {
        var secs = Math.max(0, Math.floor((new Date().getTime() - call.since) / 1000))
        var s = secs % 60
        clock = Math.floor(secs / 60) + ":" + (s < 10 ? "0" : "") + s
    }
    function syncHolds(wanted) {
        if (wanted && !held) {
            held = true
            proximity.acquire(sheet)
        } else if (!wanted && held) {
            held = false
            proximity.release(sheet)
        }
    }
    function wake() {
        controlsShown = true
        hider.start()
    }
    function toggleControls() {
        if (!showPicture) {
            return
        }
        if (controlsShown) {
            controlsShown = false
            hider.stop()
        } else {
            wake()
        }
    }
    function stopVideo() {
        callVideo.stop()
        videoFor = ""
        previewHidden = false
    }
    onShowPictureChanged: {
        if (showPicture) {
            wake()
        } else {
            controlsShown = true
            hider.stop()
        }
    }
    onClosed: {
        syncHolds(false)
        callAudio.stop()
        audioFor = ""
        stopVideo()
    }
    // Read the state from call itself, never from phase, ended or ringing: in Qt 4.8 this handler can run before those bindings catch up.
    onCallChanged: {
        var st = call.state || ""
        if (st == "") {
            return
        }
        syncHolds(st == "calling" || st == "connecting" || st == "active")
        // Answered without video: ours stays off while connecting.
        callVideo.sending = !!call.videoOurs && (call.out || st == "active" || ringControls.withVideo)
        if (st != "active") {
            controlsShown = true
            hider.stop()
        } else if (controlsShown) {
            hider.start()
        }
        if (st == "ended") {
            if (call.since > 0) {
                refreshClock()
            }
            ticker.stop()
            closer.start()
            callAudio.stop()
            audioFor = ""
            stopVideo()
            return
        }
        if ((st == "connecting" || st == "active") && audioFor != call.id) {
            audioFor = call.id
            callAudio.start(call.id)
        }
        closer.stop()
        who = chats.chat(call.chat)
        if (st == "active" && call.since > 0) {
            refreshClock()
            ticker.start()
        } else {
            ticker.stop()
        }
        if (!opened) {
            callAudio.muted = false
            callAudio.speaker = !!call.video
            ringControls.withVideo = !!call.video
            open()
        }
        // After open(), so the controls the windows bind to are in the sheet. Video goes to the loudspeaker once per call.
        if ((st == "connecting" || st == "active") && (call.video || call.videoOurs || call.videoTheirs) && videoFor != call.id) {
            videoFor = call.id
            callVideo.front = true
            callAudio.speaker = true
            callVideo.start(call.id, videoView.remoteIds, videoView.finderId)
        }
    }
    attachedObjects: [
        Timer {
            id: ticker
            interval: 1000
            onTimeout: sheet.refreshClock()
        },
        Timer {
            id: hider
            interval: 5000
            singleShot: true
            onTimeout: {
                if (sheet.showPicture && sheet.call.state == "active") {
                    sheet.controlsShown = false
                }
            }
        },
        Timer {
            id: closer
            interval: 2000
            singleShot: true
            onTimeout: sheet.close()
        }
    ]
    // A Page with no field, so the Q10's keys have nowhere to go; the composer under the sheet gets none.
    Page {
        // The Classic's End key, as in main.qml: the sheet is a scene of its own.
        shortcuts: DeviceShortcut {
            type: DeviceShortcuts.EndTap
            enabled: sheet.phase != "" && !sheet.ended
            onTriggered: engine.endKey()
        }
        Container {
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            // No background here or in any ancestor of the video view or controls: the peer's picture shows through.
            background: sheet.showPicture ? Color.Transparent : Color.Black
            layout: DockLayout {}
            Container {
                horizontalAlignment: HorizontalAlignment.Center
                verticalAlignment: VerticalAlignment.Bottom
                preferredWidth: sheet.px(720)
                preferredHeight: sheet.px(720) + sheet.extra
                layout: AbsoluteLayout {}
                Container {
                    layoutProperties: AbsoluteLayoutProperties {
                        positionX: 0
                        positionY: 0
                    }
                    visible: !sheet.showPicture && sheet.shift > 0
                    preferredWidth: sheet.px(720)
                    preferredHeight: sheet.shift
                    background: Color.create("#13222a")
                }
                ImageView {
                    visible: !sheet.showPicture
                    layoutProperties: AbsoluteLayoutProperties {
                        positionY: sheet.shift
                    }
                    preferredWidth: sheet.px(720)
                    preferredHeight: sheet.px(720)
                    scalingMethod: ScalingMethod.AspectFit
                    imageSource: "asset:///images/call_bg.png"
                }
                ImageView {
                    visible: sheet.hasPhoto && !sheet.showPicture
                    preferredWidth: sheet.px(720)
                    preferredHeight: (sheet.ringing ? sheet.px(510) : sheet.px(415)) + sheet.shift
                    scalingMethod: ScalingMethod.AspectFill
                    loadEffect: ImageViewLoadEffect.None
                    imageSource: sheet.hasPhoto ? "file://" + sheet.who.photo : ""
                }
                ImageView {
                    visible: sheet.hasPhoto && !sheet.showPicture
                    layoutProperties: AbsoluteLayoutProperties {
                        positionY: (sheet.ringing ? sheet.px(250) : sheet.px(155)) + sheet.shift
                    }
                    preferredWidth: sheet.px(720)
                    preferredHeight: sheet.px(260)
                    scalingMethod: ScalingMethod.AspectFit
                    imageSource: "asset:///images/call_fade.png"
                }
                Label {
                    visible: !sheet.isVideo
                    layoutProperties: AbsoluteLayoutProperties {
                        positionX: sheet.px(30)
                        positionY: (sheet.ringing ? sheet.px(284) : sheet.px(312)) + sheet.shift
                    }
                    preferredWidth: sheet.timed ? sheet.px(450) : sheet.px(650)
                    multiline: false
                    text: sheet.who.name || qsTr("Unknown")
                    textFormat: TextFormat.Plain
                    textStyle.base: nav.emojiStyle
                    textStyle.fontSize: FontSize.PercentageValue
                    textStyle.fontSizeValue: sheet.ringing ? 200 : 170
                    textStyle.color: Color.White
                }
                Label {
                    visible: !sheet.isVideo
                    layoutProperties: AbsoluteLayoutProperties {
                        positionX: sheet.px(29)
                        positionY: (sheet.ringing ? sheet.px(360) : sheet.px(372)) + sheet.shift
                    }
                    preferredWidth: sheet.timed ? sheet.px(430) : sheet.px(650)
                    text: sheet.line
                    textFormat: TextFormat.Plain
                    textStyle.color: Color.White
                }
                Label {
                    visible: sheet.timed && !sheet.isVideo
                    layoutProperties: AbsoluteLayoutProperties {
                        positionX: sheet.px(467)
                        positionY: sheet.px(373) + sheet.shift
                    }
                    preferredWidth: sheet.px(220)
                    text: sheet.clock
                    textFormat: TextFormat.Plain
                    textStyle.fontSize: FontSize.PercentageValue
                    textStyle.fontSizeValue: 95
                    textStyle.textAlign: TextAlign.Right
                    textStyle.color: Color.White
                }
                CallRinging {
                    id: ringControls
                    layoutProperties: AbsoluteLayoutProperties {
                        positionY: sheet.shift
                    }
                    visible: sheet.ringing
                    video: !!sheet.call.video
                    onAnswered: engine.request("call.answer", sheet.call.video ? {"id": sheet.call.id, "video": ringControls.withVideo} : {"id": sheet.call.id})
                    onDeclined: engine.request("call.reject", {"id": sheet.call.id})
                    // Declines, then opens the caller's chat with the composer.
                    onMessage: {
                        engine.request("call.reject", {"id": sheet.call.id})
                        sheet.close()
                        nav.openRow(sheet.callerRow())
                    }
                }
            }
            CallVideoView {
                id: videoView
            }
            CallPanel {
                horizontalAlignment: HorizontalAlignment.Center
                verticalAlignment: VerticalAlignment.Bottom
                visible: !sheet.ringing && (!sheet.isVideo || sheet.controlsShown)
                ended: sheet.ended
                lift: sheet.lift
                video: sheet.isVideo
                videoOn: !!sheet.call.videoOurs
                previewHidden: sheet.previewHidden
                onTouched: sheet.wake()
                onHangup: engine.request("call.hangup", {"id": sheet.call.id})
                onVideoTapped: {
                    if (sheet.call.id) { // not before the engine has the call
                        engine.request("call.video", {"id": sheet.call.id, "on": !sheet.call.videoOurs})
                    }
                }
                onSwitchTapped: callVideo.front = !callVideo.front
                onPreviewTapped: sheet.previewHidden = !sheet.previewHidden
            }
            Container {
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Top
                visible: !sheet.isVideo
                preferredHeight: sheet.px(55)
                background: Color.create("#0b1419")
                // Padding, not a margin: a margin doesn't count from the container's edge.
                leftPadding: sheet.px(30)
                layout: DockLayout {}
                Label {
                    verticalAlignment: VerticalAlignment.Center
                    text: sheet.call.video ? qsTr("Telegram: video call") : qsTr("Telegram: voice call")
                    textFormat: TextFormat.Plain
                    textStyle.fontSize: FontSize.PercentageValue
                    textStyle.fontSizeValue: 85
                    textStyle.color: Color.create("#e8e8e8")
                }
            }
            // At the ear: black, every touch stops here. Our viewfinder is a window above Cascades and hides itself (CallVideoView).
            Container {
                visible: sheet.atEar
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill
                background: Color.Black
                onTouch: {}
            }
        }
    }
}
