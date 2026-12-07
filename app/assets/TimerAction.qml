import bb.cascades 1.4
import bb.system 1.2

// ⋮ → Self-destruct timer, in a secret chat: a tap on a time sets it for the messages sent from then on, 0 turns it off.
// Added by the page for secret chats only (ActionItem has no visible), enabled while the chat is ready.
ActionItem {
    id: action
    property string jid
    property bool ready: false
    title: qsTr("Self-destruct timer")
    imageSource: "asset:///images/timer_action.png"
    ActionBar.placement: ActionBarPlacement.InOverflow
    enabled: ready
    property variant times: [0, 1, 2, 3, 4, 5, 10, 15, 30, 60, 3600, 86400, 604800]
    property bool filled: false
    onTriggered: {
        if (!filled) {
            filled = true
            chooser.appendItem(qsTr("Off"))
            for (var i = 1; i < times.length; i++) {
                var t = times[i]
                chooser.appendItem(t < 60 ? qsTr("%1 s").arg(t) : t < 3600 ? qsTr("%1 min").arg(t / 60)
                                   : t < 86400 ? qsTr("%1 h").arg(t / 3600) : qsTr("%1 d").arg(t / 86400))
            }
        }
        chooser.show()
    }
    property string failedCmd: engine.freshFailure.cmd || ""
    onFailedCmdChanged: {
        if (failedCmd == "chat.ttl") {
            ttlFailed.show()
        }
    }
    attachedObjects: [
        SystemToast {
            id: ttlFailed
            body: qsTr("Couldn't set the timer")
        },
        // A tap chooses (dismissOnSelection): no confirm button.
        SystemListDialog {
            id: chooser
            title: qsTr("Self-destruct timer")
            confirmButton.label: ""
            cancelButton.label: qsTr("Cancel")
            dismissOnSelection: true
            onFinished: {
                if ((value == SystemUiResult.ItemSelection || value == SystemUiResult.ConfirmButtonSelection)
                        && selectedIndices.length > 0) {
                    engine.request("chat.ttl", {"chat": action.jid, "secs": action.times[selectedIndices[0]]})
                }
            }
        }
    ]
}
