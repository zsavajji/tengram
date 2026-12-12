import bb.cascades 1.4
import bb.system 1.2

// Deleting a folder, for FoldersPage and FolderEditPage: a folder of ours is confirmed and deleted; a shared one first asks which of its
// chats Telegram suggests leaving, and offers them in a list when there are any. `calls` is the page's FolderEditor, which this object
// takes leaveOptions from; the page takes removed() and failed() from it. Never in the scene: the page holds it in attachedObjects.
Container {
    id: del
    property variant calls
    property int folder: 0
    visible: false
    // Called by the page: folder is the id, shareable what the tab or the editor says.
    function start(id, shareable) {
        folder = id
        if (shareable) {
            calls.askLeave(id)
        } else {
            confirm.show()
        }
    }
    // calls is set by the page's binding before this runs; the connection ends with the page, which owns both.
    onCreationCompleted: calls.leaveOptions.connect(del.offered)
    function offered(chats) {
        if (chats.length == 0) {
            confirm.show()
            return
        }
        var pick = pickDef.createObject()
        pick.title = qsTr("Leave these chats too?")
        pick.actionTitle = qsTr("Delete folder")
        pick.picked.connect(del.leaving)
        nav.push(pick)
        var all = []
        for (var i = 0; i < chats.length; i++) {
            all.push(chats[i].jid)
        }
        pick.loadList(chats, all)
    }
    function leaving(jids) {
        calls.remove(folder, jids)
    }
    attachedObjects: [
        ComponentDefinition {
            id: pickDef
            source: "PickChatsPage.qml"
        },
        SystemDialog {
            id: confirm
            title: qsTr("Delete this folder?")
            body: qsTr("Its chats stay in your chat list.")
            confirmButton.label: qsTr("Delete")
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection) {
                    del.calls.remove(del.folder, [])
                }
            }
        }
    ]
}
