import bb.cascades 1.4
import bb.system 1.2
import tengram 1.0
import "errors.js" as Errors

// A shared folder's invite links: a tap copies one, a long press copies it, changes its chats or deletes it, New link makes one. The caller
// sets `folder` after createObject().
Page {
    id: page
    property int folder: 0
    property bool loadFailed: false
    property variant list: shared.links
    // The link whose chats are being chosen; null while choosing for a new one.
    property variant editing: null
    // The link asked to be deleted.
    property variant doomed: null
    titleBar: PageBar {
        title: qsTr("Share folder")
    }
    onFolderChanged: {
        if (folder > 0) {
            shared.load(folder)
        }
    }
    onListChanged: fill()
    onCreationCompleted: {
        // Cascades' QML has no Connections: the signals live and die with the page.
        shared.failed.connect(page.actionFailed)
        shared.options.connect(page.offered)
    }
    function actionFailed(cmd) {
        if (cmd == "folder.links") {
            loadFailed = true
        }
        failedToast.body = Errors.errorText(engine.failure)
        failedToast.show()
    }
    function fill() {
        box.removeAll()
        for (var i = 0; i < list.length; i++) {
            var row = linkDef.createObject()
            row.info = list[i]
            box.add(row)
        }
    }
    function copyLink(info) {
        shared.copy(info.link)
        copiedToast.show()
    }
    function newLink() {
        editing = null
        shared.askOptions(folder)
    }
    function chooseChats(info) {
        editing = info
        shared.askOptions(folder)
    }
    function offered(chats) {
        if (chats.length == 0) {
            noChatsToast.show()
            return
        }
        var jids = []
        // A new link starts with every chat ticked.
        var from = editing ? editing.chats : chats
        for (var i = 0; i < from.length; i++) {
            jids.push(from[i].jid)
        }
        var pick = pickDef.createObject()
        pick.title = qsTr("Chats in the link")
        pick.actionTitle = qsTranslate("ChatList", "Done")
        pick.picked.connect(page.chatsPicked)
        nav.push(pick)
        pick.loadList(chats, jids)
    }
    function chatsPicked(jids) {
        shared.save(folder, editing ? editing.link : "", editing ? editing.name : "", jids)
    }
    function askDelete(info) {
        doomed = info
        deleteDialog.show()
    }
    actions: ActionItem {
        title: qsTr("New link")
        imageSource: "asset:///images/plus_action.png"
        ActionBar.placement: ActionBarPlacement.Signature
        onTriggered: page.newLink()
    }
    attachedObjects: [
        FolderLinks {
            id: shared
            link: engine
        },
        ComponentDefinition {
            id: pickDef
            source: "PickChatsPage.qml"
        },
        ComponentDefinition {
            id: linkDef
            SettingRow {
                id: linkRow
                property variant info
                title: !linkRow.info ? "" : linkRow.info.name != "" ? linkRow.info.name : linkRow.info.link
                subtitle: !linkRow.info ? "" : qsTr("%n chats", "", linkRow.info.chats.length)
                onTapped: page.copyLink(linkRow.info)
                contextActions: [
                    ActionSet {
                        title: linkRow.title
                        ActionItem {
                            title: qsTr("Copy link")
                            imageSource: "asset:///images/copy.png"
                            onTriggered: page.copyLink(linkRow.info)
                        }
                        ActionItem {
                            title: qsTr("Choose chats…")
                            onTriggered: page.chooseChats(linkRow.info)
                        }
                        DeleteActionItem {
                            title: qsTr("Delete link")
                            onTriggered: page.askDelete(linkRow.info)
                        }
                    }
                ]
            }
        },
        SystemDialog {
            id: deleteDialog
            title: qsTr("Delete this link?")
            body: qsTr("Anyone who has it can no longer use it. Chats already joined stay.")
            confirmButton.label: qsTr("Delete")
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection) {
                    shared.remove(page.folder, page.doomed.link)
                }
            }
        },
        SystemToast {
            id: copiedToast
            body: qsTr("Link copied")
        },
        SystemToast {
            id: noChatsToast
            body: qsTr("This folder has no chats you can share")
        },
        SystemToast {
            id: failedToast
        }
    ]
    Container {
        background: Color.create(nav.pageColor)
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        layout: DockLayout {}
        ScrollView {
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            Container {
                horizontalAlignment: HorizontalAlignment.Fill
                Label {
                    multiline: true
                    leftMargin: ui.du(2)
                    rightMargin: ui.du(2)
                    topMargin: ui.du(2)
                    text: qsTr("Anyone with the link can add this folder and join the chats you choose.")
                    textStyle.base: SystemDefaults.TextStyles.SubtitleText
                    textStyle.color: ui.palette.secondaryTextOnPlain
                }
                Container {
                    id: box
                    topMargin: ui.du(1)
                    horizontalAlignment: HorizontalAlignment.Fill
                }
            }
        }
        Busy {
            running: !shared.loaded && !page.loadFailed
            text: qsTr("Loading…")
        }
        Label {
            visible: shared.loaded && page.list.length == 0
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            textStyle.color: ui.palette.secondaryTextOnPlain
            text: qsTr("No links yet")
        }
    }
}
