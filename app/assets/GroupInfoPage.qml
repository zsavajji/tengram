import bb.cascades 1.4
import bb.system 1.2

// ctl is the chat page's ChatController (asked group.info); the chat page stays under, so ctl outlives this page.
Page {
    id: page
    property variant chat
    property variant ctl
    property variant info: ctl ? ctl.groupInfo : {}
    property bool loaded: info.participants !== undefined
    property bool failed: !loaded && engine.failure.cmd == "group.info"
    // The shared media tabs' counts, for the list's rows.
    property variant mediaCounts: sharedSec.counts
    onMediaCountsChanged: fill()
    // We are one of the group's admins; set by fill().
    property bool amAdmin: false
    property bool canAdd: amAdmin || !!info.membersAdd
    property variant target
    onInfoChanged: fill()
    onCtlChanged: fill()
    onChatChanged: fill()
    // ActionItem has no visible: Add participant is on the bar only for those who may add.
    onCanAddChanged: {
        if (canAdd) {
            addAction(addItem, ActionBarPlacement.OnBar)
        } else {
            removeAction(addItem)
        }
    }
    // A failure of the page's own requests shows once.
    property string failedCmd: engine.freshFailure.cmd || ""
    onFailedCmdChanged: {
        if (failedCmd == "group.participants") {
            changeFailed.body = refusal(engine.failure)
            changeFailed.show()
        }
    }
    titleBar: PageBar {
        title: qsTr("Group info")
    }
    // Leaving is confirmed first: chat.delete leaves a group.
    actions: [
        DeleteActionItem {
            title: qsTr("Leave group")
            ActionBar.placement: ActionBarPlacement.InOverflow
            onTriggered: leaveDialog.show()
        }
    ]
    attachedObjects: [
        ArrayDataModel {
            id: people
        },
        ComponentDefinition {
            id: contactDef
            source: "ContactInfoPage.qml"
        },
        ComponentDefinition {
            id: pickerDef
            source: "NewChatPage.qml"
        },
        ActionItem {
            id: addItem
            title: qsTr("Add participant")
            imageSource: "file:///usr/share/icons/ic_add_contact.png"
            onTriggered: page.addPerson()
        },
        SystemDialog {
            id: removeDialog
            title: qsTr("Remove %1 from the group?").arg(page.target ? page.target.name || qsTr("Unknown") : "")
            confirmButton.label: qsTr("Remove")
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection) {
                    page.ctl.changeParticipant(page.target.jid, "remove")
                }
            }
        },
        SystemToast {
            id: changeFailed
        },
        SystemDialog {
            id: leaveDialog
            title: qsTr("Leave this group?")
            body: qsTr("You'll stop getting its messages, and it leaves your chat list.")
            confirmButton.label: qsTr("Leave")
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection) {
                    engine.request("chat.delete", {"chat": page.chat.jid})
                    // The chat page under this one goes too: the chat is gone.
                    nav.backToList()
                }
            }
        }
    ]
    // Adding fails per person: 403 is their privacy settings, 409 that they're already in.
    function refusal(f) {
        if (f.code == "refused" && f.message == "403") {
            return qsTr("Their privacy settings don't let you add them. Invite them with the group's link from your main phone.")
        }
        if (f.code == "refused" && f.message == "409") {
            return qsTr("They're already in the group.")
        }
        if (f.code == "refused") {
            return qsTr("Telegram refused that (%1).").arg(f.message)
        }
        return qsTr("Couldn't do that. Check the connection and try again.")
    }
    // The New chat picker under another title; it goes on the pick.
    function addPerson() {
        var p = pickerDef.createObject()
        p.title = qsTr("Add participant")
        p.picked.connect(page.personPicked)
        nav.push(p)
        p.focusSearch()
    }
    // main.qml destroys the popped picker.
    function personPicked(person) {
        ctl.changeParticipant(person.jid, "add")
        nav.pop()
    }
    function askRemove(p) {
        target = p
        removeDialog.show()
    }
    // The chat's row for a one-to-one chat (participants are keyed LID first); else a row built like ContactPicker's.
    function openPerson(p) {
        if (p.me) {
            return
        }
        var c = contactDef.createObject()
        var row = chats.chat(p.jid)
        c.chat = row.jid ? row : {"kind": 0, "jid": p.jid, "name": p.name || p.jid.split("@")[0],
                                  "initials": p.initials, "color": p.color}
        nav.push(c)
    }
    // The lines above the members, as rows of the same list (`part` names the row's kind; a member has none): the picture and name,
    // the description, a row for each shared media tab that has something, as the contact's page has them, and the count. One list,
    // so the whole page scrolls and the members get the screen (the user, 2026-12-12: "otherwise i have no space left for group
    // members").
    function topRows() {
        var rows = [{"part": "head", "key": "#head", "photo": info.picture || "", "tint": chat ? chat.color : "",
                     "initials": chat ? chat.initials : "", "name": info.subject || (chat ? chat.name : "")}]
        if (info.description) {
            rows.push({"part": "desc", "key": "#desc", "name": info.description})
        }
        var tabs = [["media", qsTranslate("SharedTabs", "Media")], ["files", qsTranslate("SharedTabs", "Files")],
                    ["links", qsTranslate("SharedTabs", "Links")], ["music", qsTranslate("SharedTabs", "Music")],
                    ["voice", qsTranslate("SharedTabs", "Voice")]]
        var any = false
        for (var i = 0; i < tabs.length; i++) {
            var n = mediaCounts ? mediaCounts[tabs[i][0]] : 0
            if (!n) {
                continue
            }
            if (!any) {
                rows.push({"part": "label", "key": "#shared", "name": qsTranslate("SharedSection", "Shared media")})
                any = true
            }
            rows.push({"part": "media", "key": "#" + tabs[i][0], "tab": tabs[i][0], "name": tabs[i][1], "sub": n > 0 ? String(n) : ""})
        }
        if (info.participants !== undefined) {
            // All the group's members (the engine lists at most 200 of them), else the ones listed.
            var count = info.count !== undefined ? info.count : info.participants.length
            rows.push({"part": "label", "key": "#count",
                       "name": count == 1 ? qsTr("1 participant") : qsTr("%1 participants").arg(count)})
        }
        return rows
    }
    function rowKey(row) {
        return row.key || row.jid
    }
    // Same rows in the same places: only the changed ones are replaced, so the list keeps its scroll.
    function fill() {
        if (!info) {
            return
        }
        var ps = info.participants ? info.participants : []
        var all = topRows().concat(ps)
        var same = people.size() == all.length
        var i
        for (i = 0; same && i < all.length; i++) {
            same = rowKey(people.value(i)) == rowKey(all[i])
        }
        if (same) {
            for (i = 0; i < all.length; i++) {
                var old = people.value(i)
                if ((old.photo || "") != (all[i].photo || "") || old.admin != all[i].admin || old.name != all[i].name
                        || old.sub != all[i].sub) {
                    people.replace(i, all[i])
                }
            }
        } else {
            people.clear()
            people.append(all)
        }
        var admin = false
        for (i = 0; i < ps.length; i++) {
            admin = admin || (ps[i].me && ps[i].admin)
        }
        amAdmin = admin
    }
    Container {
        background: Color.create(nav.pageColor)
        layout: DockLayout {}
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        Container {
            visible: page.loaded || !page.failed
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            // Not shown: it asks the counts for the list's rows and opens the shared media page. It has the chat, and asks, once the
            // group's info is here: asked together, the counts came first and the info, the picture and the members after them (the
            // user, 2026-12-12: "can you load group info first then media counters?").
            SharedSection {
                id: sharedSec
                chat: page.loaded ? page.chat : null
                visible: false
            }
            ListView {
                property variant emojiStyle: nav.emojiStyle
                property int bodySize: nav.bodySize
                property int smallSize: nav.smallSize
                property string pressColor: nav.pressColor
                property variant look: settings
                property bool wide: screenWidth >= 1440 // the rows can't see screenWidth
                property bool admin: page.amAdmin
                function change(p, action) {
                    page.ctl.changeParticipant(p.jid, action)
                }
                function askRemove(p) {
                    page.askRemove(p)
                }
                dataModel: people
                function itemType(data, indexPath) {
                    return data.part || ""
                }
                onTriggered: {
                    var d = people.data(indexPath)
                    if (d.part == "media") {
                        sharedSec.open(d.tab)
                    } else if (d.part == "head") {
                        if (d.photo) {
                            nav.showPhoto(d.photo) // the full-size picture fetched with the info
                        }
                    } else if (!d.part) {
                        page.openPerson(d)
                    }
                }
                listItemComponents: [
                ListItemComponent {
                    type: "head"
                    Container {
                        id: head
                        leftPadding: ui.du(1.5)
                        rightPadding: ui.du(1.5)
                        topPadding: ui.du(1.5)
                        bottomPadding: ui.du(1.5)
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }
                        Tile {
                            verticalAlignment: VerticalAlignment.Center
                            preferredWidth: ui.du(7)
                            preferredHeight: ui.du(7)
                            look: head.ListItem.view.look
                            tint: ListItemData.tint
                            initials: ListItemData.initials
                            photo: ListItemData.photo
                            emojiStyle: head.ListItem.view.emojiStyle
                        }
                        Label {
                            verticalAlignment: VerticalAlignment.Center
                            leftMargin: ui.du(1.5)
                            topMargin: 0
                            bottomMargin: 0
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }
                            multiline: true
                            text: ListItemData.name
                            textFormat: TextFormat.Plain
                            textStyle.base: head.ListItem.view.emojiStyle
                            textStyle.fontSize: FontSize.PercentageValue
                            textStyle.fontSizeValue: head.ListItem.view.bodySize
                        }
                    }
                },
                ListItemComponent {
                    type: "desc"
                    Container {
                        id: desc
                        leftPadding: ui.du(1.5)
                        rightPadding: ui.du(1.5)
                        bottomPadding: ui.du(1.5)
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }
                        Label {
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }
                            multiline: true
                            text: ListItemData.name
                            textFormat: TextFormat.Plain
                            textStyle.base: desc.ListItem.view.emojiStyle
                            textStyle.fontSize: FontSize.PercentageValue
                            textStyle.fontSizeValue: desc.ListItem.view.smallSize
                            textStyle.color: ui.palette.secondaryTextOnPlain
                        }
                    }
                },
                ListItemComponent {
                    type: "label"
                    Header {
                        title: ListItemData.name
                    }
                },
                // As a line of Settings.
                ListItemComponent {
                    type: "media"
                    StandardListItem {
                        title: ListItemData.name
                        description: ListItemData.sub
                    }
                },
                ListItemComponent {
                    type: ""
                    Container {
                        id: row
                        property variant person: ListItemData
                        horizontalAlignment: HorizontalAlignment.Fill
                        background: row.ListItem.active ? Color.create(row.ListItem.view.pressColor) : Color.Transparent
                        // Only an admin changes members, not themselves; the set is the same on every row (rows are recycled).
                        contextMenuHandler: ContextMenuHandler {
                            onPopulating: {
                                if (!row.ListItem.view.admin || row.person.me) {
                                    event.abort()
                                }
                            }
                        }
                        contextActions: [
                            ActionSet {
                                title: row.person.name || qsTr("Unknown")
                                ActionItem {
                                    title: row.person.admin ? qsTr("Dismiss as admin") : qsTr("Make group admin")
                                    imageSource: "file:///usr/share/icons/ic_accept.png"
                                    onTriggered: row.ListItem.view.change(row.person, row.person.admin ? "demote" : "promote")
                                }
                                DeleteActionItem {
                                    title: qsTr("Remove from group")
                                    onTriggered: row.ListItem.view.askRemove(row.person)
                                }
                            }
                        ]
                        // Larger on the Passport (1440 px) unless Compact.
                        Container {
                            id: memberLine
                            property bool big: row.ListItem.view.wide && !(row.ListItem.view.look && row.ListItem.view.look.compact)
                            horizontalAlignment: HorizontalAlignment.Fill
                            minHeight: ui.du(big ? 11.4 : 9.4)
                            leftPadding: ui.du(1.5)
                            rightPadding: ui.du(1.5)
                            layout: StackLayout {
                                orientation: LayoutOrientation.LeftToRight
                            }
                            Tile {
                                verticalAlignment: VerticalAlignment.Center
                                preferredWidth: ui.du(memberLine.big ? 9 : 7)
                                preferredHeight: ui.du(memberLine.big ? 9 : 7)
                                look: row.ListItem.view.look
                                tint: ListItemData.color
                                initials: ListItemData.initials
                                photo: ListItemData.photo || ""
                                emojiStyle: row.ListItem.view.emojiStyle
                            }
                            Label {
                                verticalAlignment: VerticalAlignment.Center
                                leftMargin: ui.du(1.5)
                                layoutProperties: StackLayoutProperties {
                                    spaceQuota: 1
                                }
                                text: ListItemData.me ? qsTr("You") : ListItemData.name || qsTr("Unknown")
                                textFormat: TextFormat.Plain
                                textStyle.base: row.ListItem.view.emojiStyle
                                textStyle.fontSize: FontSize.PercentageValue
                                textStyle.fontSizeValue: row.ListItem.view.bodySize
                            }
                            Label {
                                visible: ListItemData.admin
                                verticalAlignment: VerticalAlignment.Center
                                leftMargin: ui.du(1.5)
                                text: qsTr("Admin")
                                textStyle.base: row.ListItem.view.emojiStyle
                                textStyle.fontSize: FontSize.PercentageValue
                                textStyle.fontSizeValue: row.ListItem.view.smallSize
                                textStyle.color: ui.palette.primary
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
        Busy {
            running: !page.loaded && !page.failed
            text: qsTr("Loading…")
        }
        Label {
            visible: page.failed
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            multiline: true
            textStyle.textAlign: TextAlign.Center
            textStyle.color: ui.palette.secondaryTextOnPlain
            text: qsTr("Couldn't load the group's info. Check the connection and try again.")
        }
    }
}
