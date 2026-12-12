import bb.cascades 1.4
import bb.system 1.2
import tengram 1.0
import "errors.js" as Errors

// Chat folders: the tabs in their order (a long press moves or deletes one), a new folder, the tags switch and Telegram's recommended folders.
Page {
    id: page
    property variant tabs: folders.tabs
    property variant recs: editor.recommended
    property bool tagsOn: folders.tagsOn
    titleBar: PageBar {
        title: qsTr("Chat folders")
    }
    onTabsChanged: fill()
    onRecsChanged: fillRecs()
    onTagsOnChanged: tagsRow.checked = tagsOn
    onCreationCompleted: {
        // Cascades' QML has no Connections: the signals live and die with the page.
        editor.failed.connect(page.actionFailed)
        editor.saved.connect(page.recommendedAdded)
        tagsRow.checked = folders.tagsOn
        fill()
        editor.askRecommended()
    }
    function actionFailed(cmd) {
        if (cmd == "folder.recommended") {
            return
        }
        if (cmd == "folder.tags") {
            tagsRow.checked = folders.tagsOn
        }
        failedToast.body = Errors.errorText(engine.failure)
        failedToast.show()
    }
    function recommendedAdded() {
        editor.askRecommended()
    }
    // The same folders in the same order keep their rows (the tabs change with every unread count): a rebuild would take the focus away.
    function fill() {
        var same = box.count() == tabs.length
        for (var k = 0; same && k < tabs.length; k++) {
            same = box.at(k).info.id == tabs[k].id
        }
        if (same) {
            for (var j = 0; j < tabs.length; j++) {
                box.at(j).info = tabs[j]
            }
            return
        }
        box.removeAll()
        for (var i = 0; i < tabs.length; i++) {
            var row = (tabs[i].id == 0 ? allDef : folderDef).createObject()
            row.info = tabs[i]
            row.pos = i
            row.first = i == 0
            row.last = i == tabs.length - 1
            box.add(row)
        }
    }
    function fillRecs() {
        recBox.removeAll()
        for (var i = 0; i < recs.length; i++) {
            var row = recDef.createObject()
            row.title = recs[i].name
            row.subtitle = recs[i].desc
            row.n = recs[i].n
            recBox.add(row)
        }
    }
    function move(index, delta) {
        var m = folders.moved(index, delta)
        if (m.ids) {
            editor.order(m.ids, m.main)
        }
    }
    function openFolder(id) {
        var edit = editDef.createObject()
        edit.folder = id
        nav.push(edit)
    }
    actions: ActionItem {
        title: qsTr("New folder")
        imageSource: "asset:///images/plus_action.png"
        ActionBar.placement: ActionBarPlacement.Signature
        onTriggered: page.openFolder(0)
    }
    attachedObjects: [
        FolderEditor {
            id: editor
            link: engine
        },
        FolderDelete {
            id: deleter
            calls: editor
        },
        ComponentDefinition {
            id: editDef
            source: "FolderEditPage.qml"
        },
        ComponentDefinition {
            id: allDef
            FolderRow {
                id: allRow
                property int pos
                property bool first
                property bool last
                contextActions: [
                    ActionSet {
                        title: qsTr("All chats")
                        ActionItem {
                            title: qsTr("Move up")
                            enabled: !allRow.first
                            onTriggered: page.move(allRow.pos, -1)
                        }
                        ActionItem {
                            title: qsTr("Move down")
                            enabled: !allRow.last
                            onTriggered: page.move(allRow.pos, 1)
                        }
                    }
                ]
            }
        },
        ComponentDefinition {
            id: folderDef
            FolderRow {
                id: folderRow
                property int pos
                property bool first
                property bool last
                onTapped: page.openFolder(folderRow.info.id)
                contextActions: [
                    ActionSet {
                        title: folderRow.info ? folderRow.info.name : ""
                        ActionItem {
                            title: qsTr("Move up")
                            enabled: !folderRow.first
                            onTriggered: page.move(folderRow.pos, -1)
                        }
                        ActionItem {
                            title: qsTr("Move down")
                            enabled: !folderRow.last
                            onTriggered: page.move(folderRow.pos, 1)
                        }
                        DeleteActionItem {
                            title: qsTr("Delete folder")
                            onTriggered: deleter.start(folderRow.info.id, folderRow.info.shareable)
                        }
                    }
                ]
            }
        },
        ComponentDefinition {
            id: recDef
            SettingRow {
                id: recRow
                property int n
                onTapped: editor.addRecommended(recRow.n)
            }
        },
        SystemToast {
            id: failedToast
        }
    ]
    Container {
        background: Color.create(nav.pageColor)
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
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
                    text: qsTr("Create folders for different groups of chats and switch between them quickly.")
                    textStyle.base: SystemDefaults.TextStyles.SubtitleText
                    textStyle.color: ui.palette.secondaryTextOnPlain
                }
                Container {
                    id: box
                    topMargin: ui.du(1)
                    horizontalAlignment: HorizontalAlignment.Fill
                }
                Container {
                    horizontalAlignment: HorizontalAlignment.Fill
                    leftPadding: ui.du(2)
                    rightPadding: ui.du(2)
                    bottomPadding: ui.du(1)
                    ToggleRow {
                        id: tagsRow
                        title: qsTr("Show folder tags")
                        // Only what the user did: a change the page made itself (the switch put back) is the folders' own value.
                        onToggled: {
                            if (on != folders.tagsOn) {
                                editor.setTags(on)
                            }
                        }
                    }
                }
                Header {
                    visible: page.recs.length > 0
                    title: qsTr("Recommended folders")
                }
                Container {
                    id: recBox
                    horizontalAlignment: HorizontalAlignment.Fill
                }
            }
        }
    }
}
