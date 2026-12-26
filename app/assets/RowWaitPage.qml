import bb.cascades 1.4

// A tapped row of the phone's Contacts while Telegram looks the number up (main.qml, rowSlow): Back gives it up.
Page {
    id: page
    property bool call: false
    titleBar: PageBar {
        title: "Tengram"
    }
    // Called when it is popped, not when the chat replaces it.
    function leaving() {
        nav.rowLeft(page)
    }
    Container {
        background: Color.create(nav.pageColor)
        layout: DockLayout {}
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        Busy {
            running: true
            text: page.call ? qsTr("Calling…") : qsTr("Opening the chat…")
        }
    }
}
