import bb.cascades 1.4

// The Passport's touch keyboard: an up or down swipe on the keys scrolls `list`, the content following the finger as on
// the screen (the user, 2026-11-25). It sends TouchKeyboardEvents, not trackpad ones, from the focused control up to the
// page's root, so the handler sits on that control or around it. A key's own touch moves less than the slop and scrolls
// nothing; a sideways swipe (the keyboard's delete-word) neither. A list whose layout runs bottom to top (the chat's)
// says so.
// A swipe flings on (the user, 2026-11-28: "there is no inertia and goes up and down"): the finger's speed at the lift
// carries the list on with Cascades' smooth scroll, and a small step back (the finger rolling off the keys) is ignored.
TouchKeyboardHandler {
    property variant list
    property bool on: true
    property bool bottomToTop: false
    // ponytail: gain, fling and the step back are guesses, tune them on the Passport.
    property real gain: 3        // list px per finger px
    property real flingMs: 250   // how far a fling carries: the lift's speed (px/ms) times this
    property real stepBack: 15   // finger px against the swipe's way that are taken as noise
    property real lastX
    property real lastY
    property double lastT
    property real speed: 0       // finger px/ms, smoothed, above 0 up
    property int way: 0          // the swipe's way: 1 up, -1 down, 0 not moving yet
    function move(px, anim) {
        list.scroll(px * gain * (bottomToTop ? -1 : 1), anim)
    }
    onTouch: {
        var now = Date.now()
        if (event.touchType == TouchType.Down) {
            lastX = event.screenX
            lastY = event.screenY
            lastT = now
            speed = 0
            way = 0
            if (on) {
                list.scroll(0, ScrollAnimation.None) // a touch stops a fling
            }
            return
        }
        if (!on) {
            return
        }
        if (event.touchType == TouchType.Up) {
            // A finger that stopped before lifting doesn't fling.
            if (way != 0 && now - lastT < 80 && Math.abs(speed) > 0.2) {
                move(Math.max(-1000, Math.min(1000, speed * flingMs)), ScrollAnimation.Smooth)
            }
            way = 0
            return
        }
        if (event.touchType != TouchType.Move) {
            return
        }
        var dy = lastY - event.screenY // above 0: the finger went up
        if (way == 0) {
            if (Math.abs(dy) < 20 || Math.abs(dy) < Math.abs(lastX - event.screenX)) {
                return
            }
        } else if (dy * way < 0 && -dy * way < stepBack) {
            return // a small step back: kept for later, the list holds
        }
        way = dy > 0 ? 1 : -1
        speed = 0.6 * dy / Math.max(1, now - lastT) + 0.4 * speed
        lastY = event.screenY
        lastT = now
        move(dy, ScrollAnimation.None)
    }
}
