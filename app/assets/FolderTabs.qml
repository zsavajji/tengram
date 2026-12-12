import bb.cascades 1.4
import bb.system 1.2

// The chat folders' strip under the chat list's title bar: a tab for All chats and one for each folder, in Telegram's order. A tap is picked(id);
// the page opens the editors (editFolder, openFolders). Rebuilt when the folders change, as DevicesPage does its rows.
Container {
    id: strip
    // The id of the tab shown, 0 for All chats.
    property int selected: 0
    // Room around the tabs and inside them, to tap: the strip is 8 du with 1 du above and under the row (the user, on the Passport and
    // then on the Classic: "the pills are too small here, add more padding"). On the Passport (1440 px) the words are a little smaller.
    property bool big: screenWidth >= 1440
    property int bodySize: Math.round(nav.bodySize * (big ? 0.9 : 1))
    property int smallSize: Math.round(nav.smallSize * (big ? 0.9 : 1))
    property variant tabs: folders.tabs
    signal picked(int id)
    signal editFolder(int id)
    signal openFolders()
    horizontalAlignment: HorizontalAlignment.Fill
    preferredHeight: ui.du(8 * settings.textScale)
    background: Color.create(nav.headerColor)
    onTabsChanged: fill()
    onCreationCompleted: fill()
    // The same folders in the same order only get their new counts: a rebuild would take the trackpad's focus away at every message.
    function fill() {
        var same = row.count() == tabs.length
        for (var k = 0; same && k < tabs.length; k++) {
            same = row.at(k).info.id == tabs[k].id
        }
        if (same) {
            for (var j = 0; j < tabs.length; j++) {
                row.at(j).info = tabs[j]
            }
            return
        }
        row.removeAll()
        for (var i = 0; i < tabs.length; i++) {
            var tab = (tabs[i].id == 0 ? allDef : folderDef).createObject()
            tab.info = tabs[i]
            row.add(tab)
        }
    }
    // A shared folder is left through its editor, which offers to leave its chats.
    function askDelete(info) {
        if (info.shareable) {
            strip.editFolder(info.id)
            return
        }
        deleteDialog.folder = info.id
        deleteDialog.show()
    }
    ScrollView {
        scrollViewProperties.scrollMode: ScrollMode.Horizontal
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        Container {
            id: row
            verticalAlignment: VerticalAlignment.Fill
            leftPadding: ui.du(1)
            rightPadding: ui.du(1)
            topPadding: ui.du(1)
            bottomPadding: ui.du(1)
            layout: StackLayout {
                orientation: LayoutOrientation.LeftToRight
            }
        }
    }
    attachedObjects: [
        ComponentDefinition {
            id: allDef
            FolderTab {
                id: allTab
                on: !!allTab.info && strip.selected == allTab.info.id
                bodySize: strip.bodySize
                smallSize: strip.smallSize
                onClicked: strip.picked(allTab.info.id)
                contextActions: [
                    ActionSet {
                        title: qsTr("All chats")
                        ActionItem {
                            title: qsTr("Mark as read")
                            imageSource: "file:///usr/share/icons/bb_action_markread.png"
                            onTriggered: folders.readAll(0)
                        }
                        ActionItem {
                            title: qsTr("Edit folders")
                            imageSource: "asset:///images/folder_action.png"
                            onTriggered: strip.openFolders()
                        }
                    }
                ]
            }
        },
        ComponentDefinition {
            id: folderDef
            FolderTab {
                id: folderTab
                on: !!folderTab.info && strip.selected == folderTab.info.id
                bodySize: strip.bodySize
                smallSize: strip.smallSize
                onClicked: strip.picked(folderTab.info.id)
                contextActions: [
                    ActionSet {
                        title: folderTab.info ? folderTab.info.name : ""
                        ActionItem {
                            title: qsTr("Mark as read")
                            imageSource: "file:///usr/share/icons/bb_action_markread.png"
                            onTriggered: folders.readAll(folderTab.info.id)
                        }
                        ActionItem {
                            title: qsTr("Edit folder")
                            imageSource: "file:///usr/share/icons/ic_edit.png"
                            onTriggered: strip.editFolder(folderTab.info.id)
                        }
                        DeleteActionItem {
                            title: qsTr("Delete folder")
                            onTriggered: strip.askDelete(folderTab.info)
                        }
                    }
                ]
            }
        },
        SystemDialog {
            id: deleteDialog
            property int folder
            title: qsTr("Delete this folder?")
            body: qsTr("Its chats stay in your chat list.")
            confirmButton.label: qsTr("Delete")
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection) {
                    folders.remove(folder)
                }
            }
        }
    ]
}
