import bb.cascades 1.4

// A Container tapped by a finger, or by the trackpad click (Enter) while it has the focus; both are clicked().
// The caller sets the focus policy and the focused look (Key in the composer, so a touch leaves the keyboard up; KeyAndTouch elsewhere).
Container {
    id: area
    signal clicked()
    gestureHandlers: TapHandler {
        onTapped: area.clicked()
    }
    keyListeners: KeyListener {
        onKeyReleased: {
            if (event.key == 13 || event.key == 10) {
                area.clicked()
            }
        }
    }
}
