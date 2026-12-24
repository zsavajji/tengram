import bb.cascades 1.4
import tengram 1.0

// Who reacted to a message: asks the engine itself (msg.reactors) through its own Reactors.
Page {
    id: page
    property string chat
    // Set after chat: its change asks.
    property string message
    property bool loaded: reactors.loaded
    property bool failed: reactors.failed
    onMessageChanged: reactors.ask(page.chat, page.message)
    titleBar: PageBar {
        title: page.loaded ? qsTr("Reactions (%1)").arg(reactors.total) : qsTr("Reactions")
    }
    attachedObjects: [
        Reactors {
            id: reactors
            link: engine
        }
    ]
    Container {
        background: Color.create(nav.pageColor)
        layout: DockLayout {}
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        ListView {
            // Fill: a docked list without an alignment sits small in its corner.
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            property variant emojiStyle: nav.emojiStyle
            property int bodySize: nav.bodySize
            property int smallSize: nav.smallSize
            property string pressColor: nav.pressColor
            property variant look: settings
            dataModel: reactors.model
            onTriggered: {
                var person = dataModel.data(indexPath)
                if (person.kind == "user" && !person.me) {
                    nav.showPerson(person.jid, person.name)
                }
            }
            listItemComponents: ListItemComponent {
                type: ""
                ContactRow {
                    contact: ListItemData
                }
            }
        }
        Busy {
            running: !page.loaded && !page.failed
            text: qsTr("Loading…")
        }
        Label {
            visible: page.failed
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            multiline: true
            textStyle.textAlign: TextAlign.Center
            textStyle.color: ui.palette.secondaryTextOnPlain
            text: qsTr("Couldn't load the reactions. Check the connection and try again.")
        }
    }
}
