import bb.cascades 1.4

// The Passport's touch keyboard: an up or down swipe on the keys scrolls `list`, the content following the finger as on
// the screen (the user, 2026-11-25). It sends TouchKeyboardEvents, not trackpad ones, from the focused control up to the
// page's root, so the handler sits on that control or around it. A key's own touch moves less than the slop and scrolls
// nothing; a sideways swipe (the keyboard's delete-word) neither. A list whose layout runs bottom to top (the chat's)
// says so.
// One finger at a time (TouchKeyboardEvent.fingerId): the keyboard reports every finger on the keys, and following them
// all made the list jump up and down between them (the user, 2026-11-28: "no inertia and goes up and down"). A swipe ends
// with Up or Cancel (TouchKeyboardHandler's docs); at an Up, the finger's speed carries the list on (Cascades' smooth
// scroll).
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
        // ponytail: debug log for the up-and-down (the user, 2026-11-28); take it out once it scrolls right.
        console.log("kbscroll: t " + event.touchType + " f " + event.fingerId + " y " + event.screenY + " x " + event.screenX + " at " + (now % 100000))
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
            // A finger that stopped before lifting doesn't fling.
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
        console.log("kbscroll: scroll " + dy * gain * (bottomToTop ? -1 : 1))
        list.scroll(dy * gain * (bottomToTop ? -1 : 1), ScrollAnimation.None)
    }
}
