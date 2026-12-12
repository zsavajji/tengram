import bb.cascades 1.4
import tengram 1.0

// Ticks chats: every chat of the chat list (loadAll) or the ones an engine reply names (loadList). The caller sets the titles and
// takes picked(jids, chats): the ticked jids, a ticked one that is not in the list too, and {jid, name, kind} for those the list holds.
Page {
    id: page
    property string title
    property string actionTitle
    signal picked(variant jids, variant chats)
    titleBar: PageBar {
        title: page.title
    }
    actions: ActionItem {
        title: page.actionTitle
        imageSource: "asset:///images/tick_action.png"
        ActionBar.placement: ActionBarPlacement.OnBar
        onTriggered: {
            page.picked(picker.chosen(), picker.chosenChats())
            nav.pop()
        }
    }
    attachedObjects: ChatPicker {
        id: picker
    }
    // Called by whoever made the page, after the titles are set (onCreationCompleted runs before they can be).
    function loadAll(chosen) {
        picker.loadAll(chosen)
    }
    function loadList(chats, chosen) {
        picker.loadList(chats, chosen)
    }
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
                    hintText: qsTr("Search chats")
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
            text: qsTr("No chats")
        }
    }
}
