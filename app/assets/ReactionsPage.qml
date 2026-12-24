import bb.cascades 1.4
import tengram 1.0

// Who reacted to a message, or with info how far one of ours got: asks the engine itself (msg.reactors, msg.info) through its own
// Reactors.
Page {
    id: page
    property string chat
    property bool info: false
    // Set after chat and info: its change asks.
    property string message
    property bool loaded: reactors.loaded
    property bool failed: reactors.failed
    onMessageChanged: {
        if (page.info) {
            reactors.askInfo(page.chat, page.message)
        } else {
            reactors.ask(page.chat, page.message)
        }
    }
    titleBar: PageBar {
        title: page.info ? qsTr("Message info") : page.loaded ? qsTr("Reactions (%1)").arg(reactors.total) : qsTr("Reactions")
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
            function itemType(data, indexPath) {
                return data.line ? "line" : "person"
            }
            onTriggered: {
                var person = dataModel.data(indexPath)
                if (person.kind == "user" && !person.me) {
                    nav.showPerson(person.jid, person.name)
                }
            }
            listItemComponents: [
                ListItemComponent {
                    type: "person"
                    ContactRow {
                        contact: ListItemData
                    }
                },
                // "Read" and when, the heading of the people under it, or a note.
                ListItemComponent {
                    type: "line"
                    Container {
                        id: line
                        horizontalAlignment: HorizontalAlignment.Fill
                        topPadding: ui.du(1.5)
                        bottomPadding: ui.du(1.5)
                        leftPadding: ui.du(1.5)
                        rightPadding: ui.du(1.5)
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }
                        Label {
                            verticalAlignment: VerticalAlignment.Center
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }
                            multiline: true
                            text: ListItemData.line
                            textFormat: TextFormat.Plain
                            textStyle.fontSize: FontSize.PercentageValue
                            textStyle.fontSizeValue: line.ListItem.view.bodySize
                        }
                        Label {
                            visible: !!ListItemData.time
                            verticalAlignment: VerticalAlignment.Center
                            text: ListItemData.time
                            textFormat: TextFormat.Plain
                            textStyle.fontSize: FontSize.PercentageValue
                            textStyle.fontSizeValue: line.ListItem.view.smallSize
                            textStyle.color: ui.palette.secondaryTextOnPlain
                        }
                    }
                }
            ]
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
            text: page.info ? qsTr("Couldn't load the message's info. Check the connection and try again.") : qsTr("Couldn't load the reactions. Check the connection and try again.")
        }
    }
}
