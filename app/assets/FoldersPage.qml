import bb.cascades 1.4
import bb.system 1.2
import tengram 1.0
import "errors.js" as Errors

// Chat folders as one list: an intro, "Your folders" (All chats first, as Telegram places it, then each folder), and Telegram's
// recommended ones. A tap opens a folder or adds a recommended one; a long press moves or deletes a folder, or starts rearranging: then the
// list holds only the folders, which are dragged, and each drop sends the order (All chats keeps its place).
Page {
    id: page
    property variant tabs: folders.tabs
    property variant recs: editor.recommended
    property bool reordering: false
    property bool barSwapped: false
    // The rows now in the list, as types and ids: the same shape is updated in place (the tabs change with every unread count).
    property string shape: ""
    // Where All chats is among the tabs, and whether a drag moved something not yet sent.
    property int allAt: 0
    property bool dirty: false
    titleBar: PageBar {
        title: qsTr("Chat folders")
    }
    onTabsChanged: fill()
    onRecsChanged: fill()
    onReorderingChanged: {
        shape = ""
        dirty = false
        // New folder leaves the bar meanwhile, so Done takes the signature place; the page keeps the action. Only on a real
        // change: a handler also runs for a property's first value, and New folder would be added twice.
        if (reordering != barSwapped) {
            barSwapped = reordering
            if (reordering) {
                removeAction(newFolderAction)
                addAction(doneAction, ActionBarPlacement.Signature)
            } else {
                removeAction(doneAction)
                addAction(newFolderAction, ActionBarPlacement.Signature)
            }
        }
        fill()
    }
    onCreationCompleted: {
        // Cascades' QML has no Connections: the signals live and die with the page.
        editor.failed.connect(page.actionFailed)
        editor.saved.connect(page.recommendedAdded)
        fill()
        editor.askRecommended()
    }
    function actionFailed(cmd) {
        if (cmd == "folder.recommended") {
            return
        }
        failedToast.body = Errors.errorText(engine.failure)
        failedToast.show()
    }
    function recommendedAdded() {
        editor.askRecommended()
    }
    // The rows to show. In the rearrange mode only the folders, in their order; All chats keeps its place (allAt).
    function rowsNow() {
        var out = []
        if (!reordering) {
            out.push({"type": "intro"})
            out.push({"type": "head", "title": qsTr("Your folders")})
        }
        // first and last are among the folders: Move up and Move down skip All chats.
        var folderCount = 0
        for (var c = 0; c < tabs.length; c++) {
            folderCount += tabs[c].id != 0 ? 1 : 0
        }
        var nth = 0
        for (var i = 0; i < tabs.length; i++) {
            if (tabs[i].id == 0) {
                allAt = i
                if (reordering) {
                    continue
                }
            }
            out.push({"type": "folder", "id": tabs[i].id, "name": tabs[i].name, "shareable": !!tabs[i].shareable, "pos": i,
                      "first": tabs[i].id == 0 || nth == 0, "last": tabs[i].id == 0 || nth == folderCount - 1})
            nth += tabs[i].id != 0 ? 1 : 0
        }
        if (!reordering && recs.length > 0) {
            out.push({"type": "head", "title": qsTr("Recommended folders")})
            for (var j = 0; j < recs.length; j++) {
                out.push({"type": "rec", "n": recs[j].n, "title": recs[j].name, "desc": recs[j].desc})
            }
        }
        return out
    }
    function shapeOf(rows) {
        var s = []
        for (var i = 0; i < rows.length; i++) {
            s.push(rows[i].type + (rows[i].id !== undefined ? rows[i].id : rows[i].n !== undefined ? rows[i].n : ""))
        }
        return s.join(",")
    }
    function fill() {
        // A handler can run before the page's bindings have their first values (a TypeError on tabs in the log, 1.1.0.239).
        if (!tabs || !recs) {
            return
        }
        if (reordering && shape != "") {
            return // a drag is on: the tabs are read again when it ends
        }
        var rows = rowsNow()
        var now = shapeOf(rows)
        if (now == shape) {
            for (var k = 0; k < rows.length; k++) {
                var old = model.value(k)
                if (old.name != rows[k].name || old.shareable != rows[k].shareable || old.first != rows[k].first || old.last != rows[k].last || old.pos != rows[k].pos || old.title != rows[k].title || old.desc != rows[k].desc) {
                    model.replace(k, rows[k])
                }
            }
            return
        }
        shape = now
        model.clear()
        for (var i = 0; i < rows.length; i++) {
            model.append(rows[i])
        }
    }
    function toggleReorder() {
        reordering = !reordering
    }
    function move(index, delta) {
        var m = folders.moved(index, delta)
        if (m.ids) {
            editor.order(m.ids, m.main)
        }
    }
    // After a drop: the folders' ids as the list holds them, with All chats where it was.
    function sendOrder() {
        if (!dirty) {
            return
        }
        dirty = false
        var ids = []
        for (var i = 0; i < model.size(); i++) {
            ids.push(model.value(i).id)
        }
        editor.order(ids, allAt)
    }
    function openFolder(id) {
        var edit = editDef.createObject()
        edit.folder = id
        nav.push(edit)
    }
    actions: ActionItem {
        id: newFolderAction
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
        ArrayDataModel {
            id: model
        },
        // ActionItem has no visible: it is on the bar only while rearranging.
        ActionItem {
            id: doneAction
            title: qsTranslate("ChatList", "Done")
            imageSource: "asset:///images/tick_action.png"
            onTriggered: page.reordering = false
        },
        SystemToast {
            id: failedToast
        }
    ]
    Container {
        background: Color.create(nav.pageColor)
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        layout: DockLayout {
        }
        ListView {
            property variant emojiStyle: nav.emojiStyle
            property int bodySize: nav.bodySize
            property int smallSize: nav.smallSize
            property string pressColor: nav.pressColor
            property bool wide: screenWidth >= 1440 // the rows can't see screenWidth
            property bool reordering: page.reordering
            function toggleReorder() {
                page.toggleReorder()
            }
            function moveFolder(item, delta) {
                page.move(item.pos, delta)
            }
            function askDelete(item) {
                deleter.start(item.id, item.shareable)
            }
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            dataModel: model
            function itemType(data, indexPath) {
                return data.type
            }
            onTriggered: {
                var d = dataModel.data(indexPath)
                if (page.reordering) {
                    return
                }
                if (d.type == "folder" && d.id != 0) {
                    page.openFolder(d.id)
                } else if (d.type == "rec") {
                    editor.addRecommended(d.n)
                }
            }
            rearrangeHandler {
                active: page.reordering
                onMoveStarted: console.log("reorder: folders start " + event.startIndexPath)
                onMoveUpdated: {
                    model.move(event.fromIndexPath[0], event.toIndexPath[0])
                    page.dirty = true
                    console.log("reorder: folders " + event.fromIndexPath + " to " + event.toIndexPath + " accepted")
                }
                onMoveEnded: {
                    console.log("reorder: folders ended at " + event.endIndexPath)
                    page.sendOrder()
                }
                onMoveAborted: {
                    console.log("reorder: folders aborted at " + event.endIndexPath)
                    page.sendOrder()
                }
            }
            listItemComponents: [
                ListItemComponent {
                    type: "intro"
                    Container {
                        horizontalAlignment: HorizontalAlignment.Fill
                        leftPadding: ui.du(2)
                        rightPadding: ui.du(2)
                        topPadding: ui.du(2)
                        bottomPadding: ui.du(1)
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }
                        Label {
                            // Takes the row's width: a list item is otherwise as wide as its text, and so is the
                            // trackpad's highlight on it (the Classic).
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }
                            multiline: true
                            text: qsTr("Create folders for different groups of chats and switch between them quickly.")
                            textStyle.base: SystemDefaults.TextStyles.SubtitleText
                            textStyle.color: ui.palette.secondaryTextOnPlain
                        }
                    }
                },
                ListItemComponent {
                    type: "head"
                    Header {
                        title: ListItemData.title
                    }
                },
                ListItemComponent {
                    type: "folder"
                    FolderRow {
                        item: ListItemData
                    }
                },
                ListItemComponent {
                    type: "rec"
                    Container {
                        id: rec
                        horizontalAlignment: HorizontalAlignment.Fill
                        background: rec.ListItem.active ? Color.create(rec.ListItem.view.pressColor) : Color.Transparent
                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            topPadding: ui.du(1.2)
                            bottomPadding: ui.du(1.2)
                            leftPadding: ui.du(2)
                            rightPadding: ui.du(2)
                            layout: StackLayout {
                                orientation: LayoutOrientation.LeftToRight
                            }
                            // Takes the row's width: a list item is otherwise as wide as its words, and so are its press and
                            // the trackpad's highlight.
                            Container {
                                layoutProperties: StackLayoutProperties {
                                    spaceQuota: 1
                                }
                                Label {
                                    text: ListItemData.title
                                    textFormat: TextFormat.Plain
                                    multiline: true
                                    topMargin: 0
                                    bottomMargin: 0
                                }
                                Label {
                                    visible: ListItemData.desc != ""
                                    text: ListItemData.desc
                                    textFormat: TextFormat.Plain
                                    multiline: true
                                    topMargin: 0
                                    bottomMargin: 0
                                    textStyle.base: SystemDefaults.TextStyles.SubtitleText
                                    textStyle.color: ui.palette.secondaryTextOnPlain
                                }
                            }
                        }
                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            preferredHeight: ui.px(2)
                            background: ui.palette.plain
                        }
                    }
                }
            ]
        }
    }
}
