import bb.cascades 1.4
import bb.system 1.2
import tengram 1.0

// A bot's "choose users" button (a reply keyboard's `users`): tick up to `limit` contacts, then Share hands their ids to picked()
// and the page goes. The words are New group's.
Page {
    id: page
    property int limit: 1
    signal picked(variant users)
    titleBar: PageBar {
        title: qsTr("Choose people")
    }
    actions: ActionItem {
        title: qsTranslate("PhotoViewer", "Share")
        imageSource: "asset:///images/tick_action.png"
        ActionBar.placement: ActionBarPlacement.OnBar
        enabled: picker.chosenCount > 0
        onTriggered: {
            page.picked(picker.chosen())
            nav.pop()
        }
    }
    attachedObjects: ContactPicker {
        id: picker
        link: engine
        limit: page.limit
    }
    onCreationCompleted: picker.load()
    Container {
        background: Color.create(nav.pageColor)
        layout: DockLayout {}
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        Container {
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            Container {
                horizontalAlignment: HorizontalAlignment.Fill
                leftPadding: ui.du(1.5)
                rightPadding: ui.du(1.5)
                topPadding: ui.du(1.5)
                bottomPadding: ui.du(1.5)
                TextField {
                    hintText: qsTranslate("NewGroupPage", "Search contacts")
                    input.submitKey: SubmitKey.Search
                    onTextChanging: picker.filter(text)
                }
                Label {
                    visible: picker.chosenCount > 0
                    textStyle.color: ui.palette.secondaryTextOnPlain
                    text: qsTranslate("NewGroupPage", "%1 chosen").arg(picker.chosenCount)
                }
            }
            ListView {
                property variant emojiStyle: nav.emojiStyle
                property int bodySize: nav.bodySize
                property int smallSize: nav.smallSize
                property string pressColor: nav.pressColor
                property variant look: settings
                dataModel: picker.model
                onTriggered: picker.toggle(indexPath)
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
            text: qsTranslate("NewGroupPage", "Loading…")
        }
        Label {
            visible: picker.loaded && picker.shown == 0
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            multiline: true
            textStyle.textAlign: TextAlign.Center
            textStyle.color: ui.palette.secondaryTextOnPlain
            text: picker.total == 0 ? qsTranslate("NewGroupPage", "No contacts yet. Your phone sends them shortly after linking.") : qsTranslate("NewGroupPage", "No contact matches.")
        }
    }
}
