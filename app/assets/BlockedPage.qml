import bb.cascades 1.4
import bb.system 1.2
import tengram 1.0
import "errors.js" as Errors

// Asks the engine itself (blocked.list) through its own Privacy.
Page {
    id: page
    property bool loaded: privacy.blockedLoaded
    property bool failed: !loaded && engine.failure.cmd == "blocked.list"
    property variant pending: ({})
    titleBar: PageBar {
        title: page.loaded ? qsTr("Blocked users (%1)").arg(privacy.blockedTotal) : qsTr("Blocked users")
    }
    onCreationCompleted: {
        // Cascades' QML has no Connections: the signal lives and dies with the page.
        privacy.failed.connect(page.actionFailed)
        if (engine.linked) {
            privacy.askBlocked()
        }
    }
    function actionFailed(cmd) {
        if (cmd != "blocked.list") {
            failedToast.body = Errors.errorText(engine.failure)
            failedToast.show()
        }
    }
    function askUnblock(person) {
        pending = person
        unblockDialog.title = qsTr("Unblock %1?").arg(person.name)
        unblockDialog.show()
    }
    attachedObjects: [
        Privacy {
            id: privacy
            link: engine
        },
        SystemDialog {
            id: unblockDialog
            confirmButton.label: qsTr("Unblock")
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection) {
                    privacy.unblock(page.pending.jid, page.pending.kind)
                }
            }
        },
        SystemToast {
            id: failedToast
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
            dataModel: privacy.blocked
            onTriggered: page.askUnblock(dataModel.data(indexPath))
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
            text: qsTr("Couldn't load the blocked users. Check the connection and try again.")
        }
        Label {
            visible: page.loaded && privacy.blockedTotal == 0
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            multiline: true
            textStyle.textAlign: TextAlign.Center
            textStyle.color: ui.palette.secondaryTextOnPlain
            text: qsTr("Nobody is blocked")
        }
    }
}
