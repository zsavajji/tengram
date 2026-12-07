import bb.cascades 1.4

// Passport touch keyboard: a swipe scrolls `list`. TouchKeyboardEvents go from the focused control up to the page's root.
// One finger at a time (fingerId): following all made the list jump. Up (speed carries on) or Cancel ends a swipe.
TouchKeyboardHandler {
    property variant list
    property bool on: true
    property bool bottomToTop: false
    // ponytail: gain and fling are guesses, tune them on the Passport.
    property real gain: 3        // list px per finger px
    property real flingMs: 150   // how far a fling carries: the lift's speed (finger px/ms) times this
    property int finger: -1      // the finger followed, -1 none
    property real lastX
    property real lastY
    property double lastT
    property real speed: 0       // finger px/ms, smoothed, above 0 up
    property bool moving: false
    onTouch: {
        var now = Date.now()
        if (event.touchType == TouchType.Down) {
            if (finger != -1 && now - lastT < 500) {
                return // another finger while one is followed (one silent for 0.5 s lost its Up: let go)
            }
            finger = event.fingerId
            lastX = event.screenX
            lastY = event.screenY
            lastT = now
            speed = 0
            moving = false
            return
        }
        if (event.fingerId != finger) {
            return
        }
        if (event.touchType == TouchType.Up || event.touchType == TouchType.Cancel) {
            finger = -1
            if (on && moving && event.touchType == TouchType.Up && now - lastT < 80 && Math.abs(speed) > 0.3) {
                var px = Math.max(-500, Math.min(500, speed * flingMs))
                list.scroll(px * gain * (bottomToTop ? -1 : 1), ScrollAnimation.Smooth)
            }
            moving = false
            return
        }
        if (!on || event.touchType != TouchType.Move) {
            return
        }
        var dy = lastY - event.screenY // above 0: the finger went up
        if (!moving) {
            if (Math.abs(dy) < 20 || Math.abs(dy) < Math.abs(lastX - event.screenX)) {
                return
            }
            moving = true
        } else {
            speed = 0.5 * dy / Math.max(8, now - lastT) + 0.5 * speed
        }
        lastY = event.screenY
        lastT = now
        list.scroll(dy * gain * (bottomToTop ? -1 : 1), ScrollAnimation.None)
    }
}
