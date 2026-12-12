import bb.cascades 1.4
import bb.system 1.2

// ctl is the chat page's ChatController (asked group.info); the chat page stays under, so ctl outlives this page.
Page {
    id: page
    property variant chat
    property variant ctl
    property variant info: ctl ? ctl.groupInfo : {}
    property bool loaded: info.participants !== undefined
    // All the group's members (the engine lists at most 200 of them), else the ones listed.
    property int total: !loaded ? 0 : info.count !== undefined ? info.count : info.participants.length
    property bool failed: !loaded && engine.failure.cmd == "group.info"
    // The full-size picture fetched with the info.
    property bool hasPicture: !!info.picture
    // We are one of the group's admins; set by fill().
    property bool amAdmin: false
    property bool canAdd: amAdmin || !!info.membersAdd
    property variant target
    onInfoChanged: fill()
    onCtlChanged: fill()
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
    // Same people in the same places: only the changed rows are replaced, so the list keeps its scroll.
    function fill() {
        var ps = info && info.participants ? info.participants : []
        var same = people.size() == ps.length
        var i
        for (i = 0; same && i < ps.length; i++) {
            same = people.value(i).jid == ps[i].jid
        }
        if (same) {
            for (i = 0; i < ps.length; i++) {
                var old = people.value(i)
                if ((old.photo || "") != (ps[i].photo || "") || old.admin != ps[i].admin || old.name != ps[i].name) {
                    people.replace(i, ps[i])
                }
            }
        } else {
            people.clear()
            if (ps.length > 0) {
                people.append(ps)
            }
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
            Container {
                horizontalAlignment: HorizontalAlignment.Fill
                leftPadding: ui.du(1.5)
                rightPadding: ui.du(1.5)
                topPadding: ui.du(1.5)
                bottomPadding: ui.du(1.5)
                layout: StackLayout {
                    orientation: LayoutOrientation.LeftToRight
                }
                // Opens full size on a tap or the trackpad: focusable only when there is one.
                Tile {
                    id: groupPhoto
                    verticalAlignment: VerticalAlignment.Center
                    preferredWidth: ui.du(7)
                    preferredHeight: ui.du(7)
                    focusPolicy: page.hasPicture ? FocusPolicy.KeyAndTouch : FocusPolicy.None
                    opacity: groupPhoto.focused ? 0.6 : 1
                    tint: page.chat ? page.chat.color : ""
                    initials: page.chat ? page.chat.initials : ""
                    photo: page.hasPicture ? page.info.picture : ""
                    emojiStyle: nav.emojiStyle
                    gestureHandlers: TapHandler {
                        onTapped: {
                            if (page.hasPicture) {
                                nav.showPhoto(page.info.picture)
                            }
                        }
                    }
                    keyListeners: KeyListener {
                        onKeyReleased: {
                            if (event.key == 13 || event.key == 10) { // Enter: the trackpad's click
                                nav.showPhoto(page.info.picture)
                            }
                        }
                    }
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
                    text: page.info.subject || (page.chat ? page.chat.name : "")
                    textFormat: TextFormat.Plain
                    textStyle.base: nav.emojiStyle
                    textStyle.fontSize: FontSize.PercentageValue
                    textStyle.fontSizeValue: nav.bodySize
                }
            }
            // Padding, not margins: margins never space from the container's edge.
            Container {
                visible: !!page.info.description
                horizontalAlignment: HorizontalAlignment.Fill
                leftPadding: ui.du(1.5)
                rightPadding: ui.du(1.5)
                bottomPadding: ui.du(1.5)
                Label {
                    horizontalAlignment: HorizontalAlignment.Fill
                    multiline: true
                    text: page.info.description || ""
                    textFormat: TextFormat.Plain
                    textStyle.base: nav.emojiStyle
                    textStyle.fontSize: FontSize.PercentageValue
                    textStyle.fontSizeValue: nav.smallSize
                    textStyle.color: ui.palette.secondaryTextOnPlain
                }
            }
            SharedSection {
                chat: page.chat
                compact: true
            }
            // From info, not people.size(): a method call in a binding isn't re-read when the model fills.
            Header {
                visible: page.loaded
                title: !page.loaded ? "" : page.total == 1 ? qsTr("1 participant") : qsTr("%1 participants").arg(page.total)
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
                onTriggered: page.openPerson(people.data(indexPath))
                listItemComponents: ListItemComponent {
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
