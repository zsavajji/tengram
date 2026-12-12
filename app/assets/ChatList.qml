import bb.cascades 1.4
import bb.system 1.2
import tengram 1.0

// The page sets the model and takes chatTapped; the C++ rows (ChatRows.cpp) use the list's functions and properties.
ListView {
    id: list
    // The Passport's keyboard scrolls the list (KeyboardScroll) and needs the focus; the trackpad steps through the rows.
    focusPolicy: screenWidth >= 1440 ? FocusPolicy.KeyAndTouch : FocusPolicy.Default
    // Set by the page while on top; the list retakes the focus after a touch, except once a chat opened over it.
    property bool refocusOnTouch: false
    onTouch: {
        if (refocusOnTouch && (event.isUp() || event.isCancel())) {
            refocusTimer.start()
        }
    }
    eventHandlers: KeyboardScroll {
        list: list
    }
    property variant emojiStyle
    property int bodySize
    property int smallSize
    property real textScale: settings.textScale
    property bool compact: settings.compact
    property bool round: settings.round
    property string pressColor: nav.pressColor
    property string secretColor: nav.secretColor
    // True on the Archived page, where "Archive" reads "Unarchive".
    property bool archivedList: false
    // True on a list of channels only: the row's menu has Unfollow for Archive, and no pin or mute.
    property bool channelList: false
    // False while there is no folder: the row menu's Folders… is off.
    property bool foldersAvailable: folders.count > 0
    // A folder's id on the chat page's list when a folder is shown (its pins are the folder's), else 0.
    property int folder: 0
    // True on a forum's topics (TopicsPage): a flat model with no headers and no long-press menu.
    property bool topicList: false
    // Rearrange mode for the pinned chats (ChatRow's menu toggles it): the model keeps its rows still, and each drop sends the order.
    property bool reordering: false
    onReorderingChanged: {
        if (!topicList && !archivedList && !channelList) {
            dataModel.reordering = reordering
            // The model refuses a mode with nothing pinned to drag: the list follows it.
            reordering = dataModel.reordering
        }
    }
    // Another folder's pins are another list.
    onFolderChanged: reordering = false
    signal chatTapped(variant chat)
    // A failed move of a pin shows as a toast, once per failure.
    property string failedCmd: engine.freshFailure.cmd || ""
    onFailedCmdChanged: {
        if (failedCmd == "chat.pinOrder" && !archivedList && !topicList) {
            moveFailed.show()
            dataModel.reread() // a drag left the rows in the order Telegram refused
        }
        if ((failedCmd == "folder.chat" || failedCmd == "folder.chat.options") && !archivedList && !topicList) {
            removeFailed.body = qsTr("That didn't work: %1").arg(engine.failure.message)
            removeFailed.show()
        }
        if ((failedCmd == "chat.clear" || failedCmd == "chat.delete" || failedCmd == "channel.unfollow") && !topicList) {
            removeFailed.body = engine.failure.code == "cant_clear" ? qsTr("Telegram doesn't let anyone clear this chat's history.")
                                                                    : qsTr("That didn't work: %1").arg(engine.failure.message)
            removeFailed.show()
        }
    }

    function set(jid, args) {
        args.chat = jid
        engine.request("chat.set", args)
    }
    function toggleUnread(chat) {
        set(chat.jid, {"unread": chat.unread == 0})
    }
    function togglePin(chat) {
        var args = {"pin": !chat.pinned}
        if (folder != 0) {
            args.folder = folder
        }
        set(chat.jid, args)
    }
    // Moves a pinned chat one place up (-1) or down (1) among the main list's pins.
    function movePin(chat, step) {
        var jids = dataModel.pinnedJids()
        var i = jids.indexOf(chat.jid)
        var j = i + step
        if (i < 0 || j < 0 || j >= jids.length) {
            return
        }
        jids[i] = jids[j]
        jids[j] = chat.jid
        var args = {"ids": jids}
        if (folder != 0) {
            args.folder = folder
        }
        engine.request("chat.pinOrder", args)
    }
    function toggleReorder() {
        if (!topicList && !archivedList && !channelList) {
            reordering = !reordering
        }
    }
    // A drag moved a pinned chat and its order is not sent yet.
    property bool dirty: false
    // The pinned chats' order as the rows hold it, sent as Move up and Move down do.
    function sendOrder() {
        var jids = dataModel.pinnedShown()
        if (!dirty || jids.length == 0) {
            return
        }
        dirty = false
        var args = {"ids": jids}
        if (folder != 0) {
            args.folder = folder
        }
        engine.request("chat.pinOrder", args)
    }
    function toggleArchive(chat) {
        if (channelList) {
            unfollowDialog.jid = chat.jid
            unfollowDialog.body = chat.name
            unfollowDialog.show()
            return
        }
        set(chat.jid, {"archive": !archivedList})
    }
    function toggleMute(chat) {
        if (chat.muted) {
            set(chat.jid, {"mute": 0})
        } else {
            muteDialog.jid = chat.jid
            // Filled here: a SystemListDialog has no onCreationCompleted, and assigning one failed the page.
            if (!muteDialog.filled) {
                muteDialog.appendItem(qsTr("8 hours"), true, true)
                muteDialog.appendItem(qsTr("1 week"))
                muteDialog.appendItem(qsTr("Always"))
                muteDialog.filled = true
            }
            muteDialog.show()
        }
    }
    // Clear chat and its red item, each confirmed first. A secret chat loses its messages on both sides; deleting one ends it.
    function askClear(chat) {
        var secret = chat.secret == 1 || chat.secret == 2
        confirmDialog.cmd = "chat.clear"
        confirmDialog.jid = chat.jid
        confirmDialog.title = qsTr("Clear this chat?")
        confirmDialog.body = secret ? qsTr("Its messages will be deleted for both of you.")
                                    : qsTr("Its messages will be deleted for you on all your devices. The others in the chat keep theirs.")
        confirmDialog.confirmButton.label = qsTr("Clear")
        confirmDialog.show()
    }
    function askDelete(chat) {
        if (chat.kind == 3) {
            unfollowDialog.jid = chat.jid
            unfollowDialog.body = chat.name
            unfollowDialog.show()
            return
        }
        confirmDialog.cmd = "chat.delete"
        confirmDialog.jid = chat.jid
        if (chat.kind == 1) {
            confirmDialog.title = qsTr("Leave this group?")
            confirmDialog.body = qsTr("You'll stop getting its messages, and it leaves your chat list.")
            confirmDialog.confirmButton.label = qsTr("Leave")
        } else {
            confirmDialog.title = qsTr("Delete this chat?")
            confirmDialog.body = chat.secret == 1 || chat.secret == 2
                    ? qsTr("The secret chat ends, and its messages are deleted for both of you.")
                    : qsTr("Its messages will be deleted for you on all your devices, and the chat leaves your list.")
            confirmDialog.confirmButton.label = qsTr("Delete")
        }
        confirmDialog.show()
    }
    // Folders… : the folders that hold the chat are ticked, the ones that can take it are not; a change is sent for each tick that moved.
    function pickFolders(chat) {
        foldersDialog.jid = chat.jid
        foldersDialog.title = chat.name
        foldersDialog.waiting = true
        folders.askOptions(chat.jid)
    }
    // The answer to pickFolders: the chat's folders and the ones it can join, in the strip's order. Only the list that asked shows it.
    property variant folderAnswer: folders.answer
    onFolderAnswerChanged: fillFolders(folderAnswer.jid, folderAnswer.add)
    function fillFolders(jid, add) {
        if (!foldersDialog.waiting || jid != foldersDialog.jid) {
            return
        }
        foldersDialog.waiting = false
        var held = folders.memberOf(jid)
        var tabs = folders.tabs
        var ids = []
        foldersDialog.clearList()
        for (var i = 0; i < tabs.length; i++) {
            var id = tabs[i].id
            if (id == 0) {
                continue
            }
            var inFolder = held.indexOf(id) >= 0
            if (inFolder || add.indexOf(id) >= 0) {
                foldersDialog.appendItem(tabs[i].name, true, inFolder)
                ids.push(id)
            }
        }
        if (ids.length == 0) {
            noFolder.show()
            return
        }
        foldersDialog.ids = ids
        foldersDialog.held = held
        foldersDialog.show()
    }
    function pickTranslate(chat) {
        translateDialog.pick(chat.jid, chat.translate)
    }
    attachedObjects: [
        Timer {
            id: refocusTimer
            singleShot: true
            interval: 100
            onTimeout: {
                if (list.refocusOnTouch) {
                    list.requestFocus()
                }
            }
        },
        TranslatePicker {
            id: translateDialog
        },
        SystemToast {
            id: moveFailed
            body: qsTr("Couldn't move this chat")
        },
        SystemToast {
            id: removeFailed
        },
        SystemDialog {
            id: confirmDialog
            property string cmd
            property string jid
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection) {
                    engine.request(cmd, {"chat": jid})
                }
            }
        },
        SystemDialog {
            id: unfollowDialog
            property string jid
            title: qsTr("Unfollow this channel?")
            confirmButton.label: qsTr("Unfollow")
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection) {
                    engine.request("channel.unfollow", {"chat": jid})
                }
            }
        },
        SystemToast {
            id: noFolder
            body: qsTr("No folder can take this chat")
        },
        SystemListDialog {
            id: foldersDialog
            property string jid
            property bool waiting: false
            property variant ids: []
            property variant held: []
            selectionMode: ListSelectionMode.Multiple
            confirmButton.label: qsTr("Done")
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (value != SystemUiResult.ConfirmButtonSelection) {
                    return
                }
                for (var i = 0; i < ids.length; i++) {
                    var now = selectedIndices.indexOf(i) >= 0
                    if (now != (held.indexOf(ids[i]) >= 0)) {
                        folders.setChat(ids[i], jid, now)
                    }
                }
            }
        },
        SystemListDialog {
            id: muteDialog
            property string jid
            property bool filled: false
            title: qsTr("Mute for…")
            confirmButton.label: qsTr("Mute")
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (value != SystemUiResult.ConfirmButtonSelection) {
                    return
                }
                var i = selectedIndices[0]
                var now = Math.floor(new Date().getTime() / 1000)
                list.set(jid, {"mute": i == 0 ? now + 8 * 3600 : i == 1 ? now + 7 * 24 * 3600 : -1})
            }
        }
    ]
    rearrangeHandler {
        active: list.reordering
        onMoveStarted: console.log("reorder: chats start " + event.startIndexPath)
        onMoveUpdated: {
            var done = list.dataModel.movePinned(event.fromIndexPath, event.toIndexPath)
            console.log("reorder: chats " + event.fromIndexPath + " to " + event.toIndexPath + (done ? " accepted" : " denied"))
            if (done) {
                list.dirty = true
            } else {
                event.denyMove()
            }
        }
        onMoveEnded: {
            console.log("reorder: chats ended at " + event.endIndexPath)
            list.sendOrder()
        }
        onMoveAborted: {
            console.log("reorder: chats aborted at " + event.endIndexPath)
            list.sendOrder()
        }
    }
    onTriggered: {
        if (reordering || (indexPath.length < 2 && !topicList)) {
            return
        }
        chatTapped(dataModel.data(indexPath))
    }
    listItemProvider: ChatRows {}
}
