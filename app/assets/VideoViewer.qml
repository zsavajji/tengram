import bb.cascades 1.4
import bb.multimedia 1.4
import tengram 1.0

// A received video full screen on black (MediaPlayer into a ForeignWindowControl). Our bar (timeline, play/pause, time) sits above the stock Back bar;
// both go after 3 s of playing. A GIF loops and has only the stock bar. path, ratio (height over width) and gif are set after createObject();
// start() plays once pushed. A self-destructing video's path is a copy in cache/once: no other app gets it, and it is deleted on closing.
Page {
    id: page
    property string path
    property bool once: path.indexOf("/cache/once/") >= 0
    property real ratio: 0.75
    property bool gif: false
    // Length in ms read from the file, for a player that reports none.
    property real fileMs: 0
    // A fragmented MP4: the player can't seek in it, so the timeline is hidden and Open in player shows.
    property bool fragmented: false
    // No peeking while this page is on top (main.qml): a drag on the timeline would slide the page away.
    property bool noPeek: true
    property bool handedOver: false
    // The bars are on screen. The stock bar has its own flag: on the way out ours goes first (slideOut.onEnded).
    property bool barShown: true
    property bool stockShown: true
    // The timeline is under a finger, or let go before the player reports its new place: the fill stays at `at` (0 to 1).
    property bool scrubbing: false
    property bool settling: false
    property real at: 0
    // The video played to its end: the last reported position falls a little short, so the fill stays full.
    property bool ended: false
    property bool playing: player.mediaState == MediaState.Started
    // Length in ms, 0 until the player knows it. A fragmented MP4 has 0 in its track headers: the file's own is read.
    property real dur: player.duration > 0 ? player.duration : page.fileMs
    // The player seeks only in a file whose length it knows (a fragmented one answers UnsupportedOperation and stops): the timeline only shows the place.
    property bool canSeek: player.duration > 0
    // A seek was asked and the player hasn't moved since: an error now is the seek's refusal, not an unplayable file.
    property bool seekAsked: false
    property real frac: page.scrubbing || page.settling ? page.at
                        : page.ended ? 1 : page.dur > 0 ? Math.min(player.position / page.dur, 1) : 0
    // The bar's side padding and the timeline dot's size: the finger's x is measured inside them.
    property real side: ui.du(2)
    property real dot: ui.du(3)
    // The stock action bar's height, which our bar stands above.
    property real abar: ui.du(12)
    actionBarVisibility: page.stockShown ? ChromeVisibility.Overlay : ChromeVisibility.Hidden

    function clock(ms) {
        var s = Math.floor(ms / 1000)
        var m = Math.floor(s / 60)
        s = s % 60
        return m + ":" + (s < 10 ? "0" : "") + s
    }
    // Called by nav.showVideo once pushed, not on the control's bind: the player creates the window when it prepares.
    function start() {
        var info = opener.videoInfo(page.path)
        page.fileMs = info.length
        page.fragmented = info.fragmented
        player.sourceUrl = "file://" + page.path
        page.check(player.play())
        idle.start()
    }
    // The pane calls it before the page goes.
    function leaving() {
        if (page.once) {
            player.stop()
            opener.forget(page.path)
        }
    }
    function check(e) {
        if (e != 0) {
            page.fail("error " + e)
        }
    }
    // The system's player gets the file: ours pauses so the two don't play at once.
    function openOut() {
        if (page.playing) {
            page.check(player.pause())
        }
        opener.openFile(page.path)
    }
    function fail(why) {
        console.log("chat video: " + why)
        if (!page.handedOver && !page.once) {
            page.handedOver = true
            opener.openFile(page.path)
        }
    }
    function toggle() {
        page.check(page.playing ? player.pause() : player.play())
        page.wake()
    }
    function wake() {
        if (!page.barShown) {
            page.barShown = true
            page.stockShown = true
            slideIn.play()
        }
        idle.stop()
        idle.start()
    }
    function hideBar() {
        idle.stop()
        if (page.barShown) {
            page.barShown = false
            if (page.gif) {
                page.stockShown = false
            } else {
                slideOut.play()
            }
        }
    }
    function tapped() {
        if (page.barShown) {
            page.hideBar()
        } else {
            page.wake()
        }
    }
    // A finger on the timeline; the player is asked at the end. The drag ends at up or cancel: the bar's touchExit is not an end.
    function scrub(event, width) {
        if (!page.canSeek) {
            if (event.isDown()) {
                page.wake()
            }
            return
        }
        if (event.isDown() || event.isMove()) {
            if (event.isDown()) {
                console.log("video scrub: down at " + Math.round(event.windowX) + " of " + Math.round(width))
            }
            page.scrubbing = true
            page.at = Math.max(0, Math.min(1, (event.windowX - page.side - page.dot / 2) / (width - page.dot)))
            stale.start()
        } else {
            console.log("video scrub: " + (event.isCancel() ? "cancel" : "up") + " at " + Math.round(page.at * 1000) / 1000
                        + ", player at " + player.position + " of " + player.duration + ", length " + page.dur)
            page.release()
        }
    }
    function release() {
        stale.stop()
        if (!page.scrubbing) {
            return
        }
        page.scrubbing = false
        page.ended = false
        page.settling = true
        page.seekAsked = true
        if (player.seekTime(Math.round(page.at * page.dur)) != 0) {
            page.settling = false
        }
        page.wake()
    }

    attachedObjects: [
        MediaOpener {
            id: opener
        },
        MediaPlayer {
            id: player
            videoOutput: VideoOutput.PrimaryDisplay
            windowId: surface.windowId
            windowGroupId: surface.windowGroup
            statusInterval: 250
            repeatMode: page.gif ? RepeatMode.Track : RepeatMode.None
            onPositionChanged: {
                page.settling = false
                page.seekAsked = false
            }
            onPlaybackCompleted: page.ended = true
            onMediaStateChanged: {
                if (mediaState == MediaState.Started) {
                    page.ended = false
                    console.log("chat video: started, the player's length " + player.duration + ", seekable " + player.seekable
                                + ", the file's " + page.fileMs)
                }
            }
            // mm-renderer stretches the picture to the window and the message's size can be wrong: use the video's own shape once read.
            onVideoDimensionsChanged: {
                if (videoDimensions.width > 0 && videoDimensions.height > 0) {
                    page.ratio = videoDimensions.height / videoDimensions.width
                }
            }
            onError: {
                if (page.seekAsked) {
                    page.seekAsked = false
                    page.settling = false
                    console.log("chat video: seek refused, error " + mediaError)
                } else {
                    page.fail("error " + mediaError + " at " + position)
                }
            }
        },
        // A drag whose end never came ends 1.5 s after its last move, so the dot is never left stuck.
        Timer {
            id: stale
            interval: 1500
            singleShot: true
            onTimeout: page.release()
        },
        // The bars go after 3 s without a touch while it plays; paused, they stay.
        Timer {
            id: idle
            interval: 3000
            singleShot: true
            onTimeout: {
                if (page.playing && !page.scrubbing) {
                    page.hideBar()
                }
            }
        }
    ]
    Container {
        background: Color.Black
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        layout: DockLayout {}
        attachedObjects: LayoutUpdateHandler {
            id: area
        }
        ForeignWindowControl {
            id: surface
            windowId: "chatVideo"
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            property real fit: Math.min(area.layoutFrame.width, area.layoutFrame.height / page.ratio)
            preferredWidth: fit
            preferredHeight: fit * page.ratio
            visible: boundToWindow
            updatedProperties: WindowProperty.Size | WindowProperty.Position | WindowProperty.Visible
        }
        // A tap shows or hides the bars; our bar, above, takes its own taps.
        Container {
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            gestureHandlers: TapHandler {
                onTapped: page.tapped()
            }
        }
        // Our bar over the picture, above the stock bar: the wrapper holds the stock bar's place as padding (a docked control's margin isn't honoured).
        Container {
            id: bar
            property real h: 0
            visible: !page.gif
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Bottom
            bottomPadding: page.abar
            attachedObjects: LayoutUpdateHandler {
                onLayoutFrameChanged: bar.h = layoutFrame.height
            }
            animations: [
                TranslateTransition {
                    id: slideOut
                    toY: bar.h
                    duration: 250
                    // Not if a tap brought the bars back meanwhile.
                    onEnded: {
                        if (!page.barShown) {
                            page.stockShown = false
                        }
                    }
                },
                TranslateTransition {
                    id: slideIn
                    toY: 0
                    duration: 200
                }
            ]
            // Inset as padding: the timeline's children are docked and a margin there is ignored.
            Container {
                horizontalAlignment: HorizontalAlignment.Fill
                leftPadding: page.side
                rightPadding: page.side
                background: Color.create(0.0, 0.0, 0.0, 0.55)
                // The whole band takes the touch. The finger's x is a window x, the bar's own as it spans the screen.
                Container {
                    id: line
                    property real w: 0
                    visible: !page.fragmented
                    horizontalAlignment: HorizontalAlignment.Fill
                    preferredHeight: ui.du(8)
                    layout: DockLayout {}
                    attachedObjects: LayoutUpdateHandler {
                        onLayoutFrameChanged: line.w = layoutFrame.width
                    }
                    onTouch: page.scrub(event, line.w)
                    onTouchExit: console.log("video scrub: the finger left the bar")
                    Container {
                        horizontalAlignment: HorizontalAlignment.Fill
                        verticalAlignment: VerticalAlignment.Center
                        preferredHeight: ui.px(6)
                        background: Color.create(1.0, 1.0, 1.0, 0.25)
                    }
                    // Fill, dot and the rest share the width by quotas, the dot's own width taken first. No implicit layout animations:
                    // a quota change animates by default and the dot trailed the finger.
                    Container {
                        horizontalAlignment: HorizontalAlignment.Fill
                        verticalAlignment: VerticalAlignment.Center
                        implicitLayoutAnimationsEnabled: false
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }
                        Container {
                            verticalAlignment: VerticalAlignment.Center
                            preferredHeight: ui.px(6)
                            implicitLayoutAnimationsEnabled: false
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: Math.max(page.frac, 0.001)
                            }
                            background: ui.palette.primary
                        }
                        ImageView {
                            visible: page.canSeek
                            verticalAlignment: VerticalAlignment.Center
                            preferredWidth: page.dot
                            preferredHeight: page.dot
                            implicitLayoutAnimationsEnabled: false
                            imageSource: "asset:///images/dot.png"
                            filterColor: ui.palette.primary
                        }
                        Container {
                            implicitLayoutAnimationsEnabled: false
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: Math.max(1 - page.frac, 0.001)
                            }
                        }
                    }
                }
                Container {
                    horizontalAlignment: HorizontalAlignment.Fill
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }
                    // Trackpad: takes the focus under a pale veil; Enter plays or pauses.
                    TapArea {
                        id: playBtn
                        verticalAlignment: VerticalAlignment.Center
                        preferredWidth: ui.du(10)
                        preferredHeight: ui.du(10)
                        layout: DockLayout {}
                        focusPolicy: FocusPolicy.KeyAndTouch
                        background: playBtn.focused ? Color.create("#33ffffff") : Color.Transparent
                        ImageView {
                            horizontalAlignment: HorizontalAlignment.Center
                            verticalAlignment: VerticalAlignment.Center
                            preferredWidth: ui.du(5)
                            preferredHeight: ui.du(5)
                            imageSource: page.playing ? "asset:///images/pause.png" : "asset:///images/play.png"
                            filterColor: ui.palette.primary
                        }
                        onClicked: page.toggle()
                    }
                    Label {
                        verticalAlignment: VerticalAlignment.Center
                        text: page.clock(page.frac * page.dur) + " / " + page.clock(page.dur)
                        textStyle.color: Color.White
                    }
                    Container {
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                    }
                    TapArea {
                        id: openBtn
                        visible: page.fragmented && !page.once
                        verticalAlignment: VerticalAlignment.Center
                        rightMargin: ui.du(1)
                        focusPolicy: FocusPolicy.Key
                        background: settings.round ? Color.Transparent : Color.create(openBtn.focused ? "#80808080" : "#33808080")
                        layout: DockLayout {}
                        onClicked: page.openOut()
                        RoundFill {
                            pill: true
                            filterColor: Color.create(openBtn.focused ? "#80808080" : "#33808080")
                        }
                        Container {
                            leftPadding: ui.du(1.5)
                            rightPadding: ui.du(1.5)
                            topPadding: ui.du(1)
                            bottomPadding: ui.du(1)
                            Label {
                                text: qsTr("Open in player")
                                textFormat: TextFormat.Plain
                                textStyle.fontSize: FontSize.PercentageValue
                                textStyle.fontSizeValue: nav.smallSize
                                textStyle.color: Color.White
                            }
                        }
                    }
                }
            }
        }
    }
}
