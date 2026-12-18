import bb.cascades 1.4
import bb.system 1.2

// ⋮ → Pinned message. The pins come from the engine (ChatController.askPins, then pinsReady), newest first: none toasts, one is jumped to, several are listed.
// Always in the menu: ActionItem has no visible.
ActionItem {
    id: action
    // The chat page's ChatController. Not named ctl: in `ctl: ctl` QML would read this property.
    property variant chatCtl
    signal jump(string id)
    title: qsTr("Pinned message")
    imageSource: "file:///usr/share/icons/bb_action_flag.png"
    ActionBar.placement: ActionBarPlacement.InOverflow
    // Not a Connections: Cascades' QML has none.
    onCreationCompleted: chatCtl.pinsReady.connect(action.listed)
    onTriggered: chatCtl.askPins()
    property string failedCmd: engine.freshFailure.cmd || ""
    onFailedCmdChanged: {
        if (failedCmd == "chat.pins") {
            pinsFailed.show()
        }
    }
    function listed(pins) {
        if (pins.length == 0) {
            noPins.show()
        } else if (pins.length == 1) {
            go(pins[0])
        } else {
            // Filled here: a SystemListDialog has no onCreationCompleted (ChatList.qml).
            chooser.pins = pins
            chooser.clearList()
            for (var i = 0; i < pins.length; i++) {
                chooser.appendItem(pins[i].preview || "…")
            }
            chooser.show()
        }
    }
    // The preview is "" when chats.db doesn't hold the message; reveal is -1 when it can't be shown (in a window far back the page's jump leaves it first,
    // so -1 there is not "not on this phone"), -2 while chats.db is asked: the jump waits for it.
    function go(pin) {
        if (pin.preview == "" || (!chatCtl.messages.window && chatCtl.messages.reveal(pin.id) == -1)) {
            notHere.show()
        } else {
            jump(pin.id)
        }
    }
    attachedObjects: [
        SystemToast {
            id: noPins
            body: qsTr("No pinned messages")
        },
        SystemToast {
            id: pinsFailed
            body: qsTr("Couldn't load the pinned messages")
        },
        SystemToast {
            id: notHere
            body: qsTr("This pinned message isn't on this phone")
        },
        // A tap chooses (dismissOnSelection): no confirm button, so no label.
        SystemListDialog {
            id: chooser
            property variant pins: []
            title: qsTr("Pinned messages")
            confirmButton.label: ""
            cancelButton.label: qsTr("Cancel")
            dismissOnSelection: true
            onFinished: {
                if ((value == SystemUiResult.ItemSelection || value == SystemUiResult.ConfirmButtonSelection)
                        && selectedIndices.length > 0) {
                    action.go(pins[selectedIndices[0]])
                }
            }
        }
    ]
}
