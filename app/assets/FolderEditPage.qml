import bb.cascades 1.4
import bb.system 1.2
import tengram 1.0
import "errors.js" as Errors

// One folder: its name, what it includes and leaves out, its colour, its links. The caller sets `folder` after createObject(): 0 for a new
// one, else its id; nothing is asked before. The page works on a copy and sends it all at Save.
Page {
    id: page
    // -1 until the caller says: a load in onCreationCompleted would show a new folder's empty form first for an existing one.
    property int folder: -1
    property bool shareable: false
    property bool nameOk: false
    property bool saving: false
    property bool loadFailed: false
    // The colour index 0..6, -1 none.
    property int color: -1
    // The working lists: [{jid, name, kind, pin?}], replaced as a whole when they change.
    property variant included: []
    property variant excluded: []
    property bool tagsOn: folders.tagsOn
    titleBar: PageBar {
        title: page.folder > 0 ? qsTr("Edit folder") : qsTr("New folder")
    }
    onFolderChanged: {
        if (folder >= 0) {
            editor.load(folder)
        }
        if (folder > 0) {
            page.addAction(deleteActionDef.createObject(), ActionBarPlacement.InOverflow)
        }
    }
    onCreationCompleted: {
        // Cascades' QML has no Connections: the signals live and die with the page.
        editor.folderChanged.connect(page.adopt)
        editor.saved.connect(page.done)
        editor.removed.connect(page.done)
        editor.failed.connect(page.actionFailed)
        swatches.add(swatchDef.createObject())
        for (var i = 0; i < editor.colors.length; i++) {
            var sw = swatchDef.createObject()
            sw.tint = editor.colors[i]
            sw.value = i
            swatches.add(sw)
        }
    }
    function done() {
        nav.pop()
    }
    function actionFailed(cmd) {
        saving = false
        if (cmd == "folder.get") {
            loadFailed = true
        }
        failedToast.body = Errors.errorText(engine.failure)
        failedToast.show()
    }
    // The loaded folder becomes the working copy.
    function adopt() {
        var f = editor.folder
        shareable = f.shareable
        nameField.text = f.name
        nameOk = f.name != ""
        contactsRow.checked = f.contacts
        nonContactsRow.checked = f.nonContacts
        groupsRow.checked = f.groups
        channelsRow.checked = f.channels
        botsRow.checked = f.bots
        mutedRow.checked = f.noMuted
        readRow.checked = f.noRead
        archivedRow.checked = f.noArchived
        color = f.color
        setList("included", f.included)
        setList("excluded", f.excluded)
    }
    function setList(which, list) {
        if (which == "included") {
            included = list
        } else {
            excluded = list
        }
        var box = which == "included" ? includedBox : excludedBox
        box.removeAll()
        for (var i = 0; i < list.length; i++) {
            var row = chatDef.createObject()
            row.name = list[i].name
            row.pinned = !!list[i].pin
            row.jid = list[i].jid
            row.which = which
            box.add(row)
        }
    }
    function listOf(which) {
        return which == "included" ? included : excluded
    }
    function dropChat(which, jid) {
        var old = listOf(which)
        var list = []
        for (var i = 0; i < old.length; i++) {
            if (old[i].jid != jid) {
                list.push(old[i])
            }
        }
        setList(which, list)
    }
    function addChats(which) {
        var jids = []
        var old = listOf(which)
        for (var i = 0; i < old.length; i++) {
            jids.push(old[i].jid)
        }
        var pick = pickDef.createObject()
        pick.title = which == "included" ? qsTr("Included chats") : qsTr("Excluded chats")
        pick.actionTitle = qsTranslate("ChatList", "Done")
        pick.picked.connect(which == "included" ? page.includedPicked : page.excludedPicked)
        nav.push(pick)
        pick.loadAll(jids)
    }
    function includedPicked(jids, chats) {
        setList("included", merge(included, jids, chats))
    }
    function excludedPicked(jids, chats) {
        setList("excluded", merge(excluded, jids, chats))
    }
    // The picked jids as chats: one already in the list stays as it is (a pin too), a new one is the picker's, one the picker doesn't know is its jid.
    function merge(old, jids, chats) {
        var out = []
        for (var i = 0; i < jids.length; i++) {
            var item = null
            for (var j = 0; !item && j < old.length; j++) {
                if (old[j].jid == jids[i]) {
                    item = old[j]
                }
            }
            for (var k = 0; !item && k < chats.length; k++) {
                if (chats[k].jid == jids[i]) {
                    item = {"jid": chats[k].jid, "name": chats[k].name, "kind": chats[k].kind, "pin": false}
                }
            }
            out.push(item ? item : {"jid": jids[i], "name": jids[i], "pin": false})
        }
        return out
    }
    function jidsOf(list) {
        var jids = []
        for (var i = 0; i < list.length; i++) {
            jids.push(list[i].jid)
        }
        return jids
    }
    function save() {
        var d = {
            "name": nameField.text.replace(/^\s+|\s+$/g, ""),
            "contacts": contactsRow.checked,
            "nonContacts": nonContactsRow.checked,
            "groups": groupsRow.checked,
            "channels": channelsRow.checked,
            "bots": botsRow.checked,
            "noMuted": mutedRow.checked,
            "noRead": readRow.checked,
            "noArchived": archivedRow.checked,
            "included": jidsOf(included),
            "excluded": jidsOf(excluded)
        }
        if (folder > 0) {
            d.folder = folder
        }
        // Telegram lets only Premium accounts set one: sent only when the user changed it.
        if (color != editor.folder.color) {
            d.color = color
        }
        saving = true
        editor.save(d)
    }
    function openLinks() {
        var links = linksDef.createObject()
        links.folder = folder
        nav.push(links)
    }
    actions: ActionItem {
        title: qsTr("Save")
        imageSource: "asset:///images/tick_action.png"
        ActionBar.placement: ActionBarPlacement.OnBar
        enabled: editor.loaded && page.nameOk && !page.saving
        onTriggered: page.save()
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
            id: pickDef
            source: "PickChatsPage.qml"
        },
        ComponentDefinition {
            id: linksDef
            source: "FolderLinksPage.qml"
        },
        ComponentDefinition {
            id: deleteActionDef
            DeleteActionItem {
                title: qsTr("Delete folder")
                onTriggered: deleter.start(page.folder, page.shareable)
            }
        },
        ComponentDefinition {
            id: chatDef
            FolderChatRow {
                id: chatRow
                property string jid
                property string which
                onTapped: page.dropChat(chatRow.which, chatRow.jid)
            }
        },
        ComponentDefinition {
            id: swatchDef
            FolderSwatch {
                id: colorSwatch
                // The colour's index; -1 for none.
                property int value: -1
                on: page.color == colorSwatch.value
                onClicked: page.color = colorSwatch.value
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
                bottomPadding: ui.du(2)
                Busy {
                    running: !editor.loaded && !page.loadFailed
                    topPadding: ui.du(4)
                    text: qsTr("Loading…")
                }
                Container {
                    visible: editor.loaded
                    horizontalAlignment: HorizontalAlignment.Fill
                    Container {
                        horizontalAlignment: HorizontalAlignment.Fill
                        topPadding: ui.du(2)
                        leftPadding: ui.du(2)
                        rightPadding: ui.du(2)
                        TextField {
                            id: nameField
                            hintText: qsTr("Folder name")
                            maxLength: 12
                            onTextChanging: page.nameOk = text.replace(/^\s+|\s+$/g, "") != ""
                        }
                    }
                    Header {
                        title: qsTr("Included chats")
                    }
                    // A shared folder takes no kinds and no exclusions (Telegram's rule), so they are not shown.
                    Container {
                        visible: !page.shareable
                        horizontalAlignment: HorizontalAlignment.Fill
                        leftPadding: ui.du(2)
                        rightPadding: ui.du(2)
                        ToggleRow {
                            id: contactsRow
                            title: qsTr("Contacts")
                        }
                        ToggleRow {
                            id: nonContactsRow
                            title: qsTr("Non-contacts")
                        }
                        ToggleRow {
                            id: groupsRow
                            title: qsTr("Groups")
                        }
                        ToggleRow {
                            id: channelsRow
                            title: qsTr("Channels")
                        }
                        ToggleRow {
                            id: botsRow
                            title: qsTr("Bots")
                        }
                    }
                    Container {
                        id: includedBox
                        topMargin: ui.du(1)
                        horizontalAlignment: HorizontalAlignment.Fill
                    }
                    SettingRow {
                        title: qsTr("Add chats…")
                        onTapped: page.addChats("included")
                    }
                    Container {
                        visible: !page.shareable
                        horizontalAlignment: HorizontalAlignment.Fill
                        Header {
                            title: qsTr("Excluded chats")
                        }
                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            leftPadding: ui.du(2)
                            rightPadding: ui.du(2)
                            ToggleRow {
                                id: mutedRow
                                title: qsTr("Muted")
                            }
                            ToggleRow {
                                id: readRow
                                title: qsTr("Read")
                            }
                            ToggleRow {
                                id: archivedRow
                                title: qsTr("Archived")
                            }
                        }
                        Container {
                            id: excludedBox
                            topMargin: ui.du(1)
                            horizontalAlignment: HorizontalAlignment.Fill
                        }
                        SettingRow {
                            title: qsTr("Add chats…")
                            onTapped: page.addChats("excluded")
                        }
                    }
                    Header {
                        visible: page.tagsOn
                        title: qsTr("Colour")
                    }
                    Container {
                        id: swatches
                        visible: page.tagsOn
                        horizontalAlignment: HorizontalAlignment.Fill
                        topPadding: ui.du(1)
                        bottomPadding: ui.du(1)
                        leftPadding: ui.du(1.5)
                        rightPadding: ui.du(1.5)
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }
                    }
                    SettingRow {
                        visible: page.folder > 0
                        topMargin: ui.du(1)
                        title: qsTr("Share folder")
                        subtitle: qsTr("Invite links")
                        onTapped: page.openLinks()
                    }
                }
            }
        }
    }
}
