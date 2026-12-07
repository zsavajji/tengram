import bb.cascades 1.4
import bb.system 1.2

// On ours: stop, add time, proximity alert; on theirs only the alert (refused while we share none there). Not in a channel or Saved Messages.
// An invisible Container in the page's hidden partSlot: a bb.system dialog has no attachedObjects for the second dialog and the toasts.
Container {
    id: live
    property variant chat
    visible: false
    property string msgId
    // Per item: 0 stops, -1 opens the distances, else adds that many seconds. Assigned whole: a variant's array is copied at each read.
    property variant picks: []
    // The distances, in metres; 0 turns the alert off.
    property variant radii: [0, 100, 250, 500, 1000, 2000, 5000, 10000]
    property bool filled: false
    function open(msg) {
        msgId = msg.id
        var alerts = !!chat && chat.kind != 3 && String(engine.link.me) != String(chat.jid)
        if (!msg.out) {
            if (alerts) {
                alertMenu()
            }
            return
        }
        var p = [0]
        actions.clearList()
        actions.appendItem(qsTr("Stop sharing"))
        if (msg.liveUntil > 0) {
            actions.appendItem(qsTr("Add 15 minutes"))
            actions.appendItem(qsTr("Add 1 hour"))
            actions.appendItem(qsTr("Add 8 hours"))
            p.push(900)
            p.push(3600)
            p.push(28800)
        }
        if (alerts) {
            actions.appendItem(qsTr("Proximity alert…"))
            p.push(-1)
        }
        picks = p
        actions.show()
    }
    // Filled at the first show: a SystemListDialog has no onCreationCompleted.
    function alertMenu() {
        if (!filled) {
            filled = true
            for (var i = 0; i < radii.length; i++) {
                var r = radii[i]
                distances.appendItem(r == 0 ? qsTr("Off") : r < 1000 ? qsTr("%1 m").arg(r) : qsTr("%1 km").arg(r / 1000))
            }
        }
        distances.show()
    }
    // The engine ends it at once; without a connection Telegram hears later, which the toast says.
    function stop(id) {
        engine.request("location.stop", {"chat": chat.jid, "id": id})
        if (engine.conn != "ready") {
            stopLater.show()
        }
    }
    function pick(what) {
        if (what == 0) {
            stop(msgId)
        } else if (what > 0) {
            engine.request("location.extend", {"chat": chat.jid, "id": msgId, "add": what})
        } else {
            alertMenu()
        }
    }
    property string failedCmd: engine.freshFailure.cmd || ""
    onFailedCmdChanged: {
        if (failedCmd == "location.alert" && engine.failure.code == "not_sharing") {
            notSharing.show()
        } else if (failedCmd == "location.stop" || failedCmd == "location.extend" || failedCmd == "location.alert") {
            changeFailed.body = qsTr("Couldn't change the live location: %1").arg(engine.failure.message)
            changeFailed.show()
        }
    }
    attachedObjects: [
        // A tap chooses (dismissOnSelection), so no confirm button.
        SystemListDialog {
            id: actions
            title: qsTr("Live location")
            confirmButton.label: ""
            cancelButton.label: qsTr("Cancel")
            dismissOnSelection: true
            onFinished: {
                if ((value == SystemUiResult.ItemSelection || value == SystemUiResult.ConfirmButtonSelection)
                        && selectedIndices.length > 0) {
                    live.pick(live.picks[selectedIndices[0]])
                }
            }
        },
        SystemListDialog {
            id: distances
            title: qsTr("Proximity alert")
            confirmButton.label: ""
            cancelButton.label: qsTr("Cancel")
            dismissOnSelection: true
            onFinished: {
                if ((value == SystemUiResult.ItemSelection || value == SystemUiResult.ConfirmButtonSelection)
                        && selectedIndices.length > 0) {
                    engine.request("location.alert", {"chat": live.chat.jid, "radius": live.radii[selectedIndices[0]]})
                }
            }
        },
        SystemToast {
            id: notSharing
            body: qsTr("Share your live location in this chat first")
        },
        SystemToast {
            id: changeFailed
        },
        SystemToast {
            id: stopLater
            body: qsTr("Your live location stops when you're back online")
        }
    ]
}
