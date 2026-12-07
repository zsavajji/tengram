import bb.cascades 1.4
import tengram 1.0

// New chat: the address book with type-to-filter. A tap, or Enter in the search field, picks the first contact shown; ChatsPage opens that chat.
Page {
    id: page
    signal picked(variant chat)
    // Group info's Add participant picks with it too.
    property string title: qsTr("New chat")
    titleBar: PageBar {
        title: page.title
    }
    attachedObjects: ContactPicker {
        id: picker
        link: engine
    }
    onCreationCompleted: picker.load()
    // Called after the push, so on the Q10 typing filters at once.
    function focusSearch() {
        search.requestFocus()
    }
    Container {
        background: Color.create(nav.pageColor)
        layout: DockLayout {}
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        Container {
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            // Padding, not margins: margins never space from the container's edge.
            Container {
                horizontalAlignment: HorizontalAlignment.Fill
                leftPadding: ui.du(1.5)
                rightPadding: ui.du(1.5)
                topPadding: ui.du(1.5)
                bottomPadding: ui.du(1.5)
                TextField {
                    id: search
                    hintText: qsTr("Search contacts")
                    input.submitKey: SubmitKey.Search
                    // Enter opens the first match; on the Passport, with none, it hands the focus to the list so the keyboard's swipes scroll it; a tap on the field takes it back.
                    input.onSubmitted: {
                        if (picker.shown > 0) {
                            page.picked(picker.model.data([0]))
                        } else if (screenWidth >= 1440) {
                            contacts.requestFocus()
                        }
                    }
                    onTextChanging: picker.filter(text)
                }
            }
            ListView {
                id: contacts
                focusPolicy: screenWidth >= 1440 ? FocusPolicy.Key : FocusPolicy.Default
                eventHandlers: KeyboardScroll {
                    list: contacts
                }
                property variant emojiStyle: nav.emojiStyle
                property int bodySize: nav.bodySize
                property int smallSize: nav.smallSize
                property string pressColor: nav.pressColor
                property variant look: settings
                dataModel: picker.model
                onTriggered: page.picked(dataModel.data(indexPath))
                listItemComponents: ListItemComponent {
                    type: ""
                    ContactRow {
                        contact: ListItemData
                    }
                }
            }
        }
        Busy {
            running: !picker.loaded
            text: qsTr("Loading…")
        }
        Label {
            visible: picker.loaded && picker.shown == 0
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            multiline: true
            textStyle.textAlign: TextAlign.Center
            textStyle.color: ui.palette.secondaryTextOnPlain
            text: picker.total == 0 ? qsTr("No contacts yet. Your phone sends them shortly after linking.") : qsTr("No contact matches.")
        }
    }
}
