import bb.cascades 1.4

// The info page of a person, group or channel; the page sets the title. Added to the menu for those (ActionItem has no visible).
// In the Hub card it is Open in Tengram: the info pages, and a person's, are the app's.
ActionItem {
    id: action
    property variant chat
    property variant chatCtl
    imageSource: nav.inHub ? "asset:///images/message.png" : "asset:///images/contacts_action.png"
    onTriggered: showInfo()
    attachedObjects: [
        ComponentDefinition {
            id: infoDef
            source: "GroupInfoPage.qml"
        },
        ComponentDefinition {
            id: contactDef
            source: "ContactInfoPage.qml"
        },
        ComponentDefinition {
            id: channelDef
            source: "ChannelInfoPage.qml"
        }
    ]
    // A person's page asks the engine itself, with a fresh row for the mute state; a group's gets the chat page's controller.
    function showInfo() {
        if (nav.inHub) {
            nav.openInApp()
            return
        }
        if (!chat || chat.kind == 2) {
            return
        }
        if (chat.kind == 0 || chat.kind == 3) {
            var c = (chat.kind == 0 ? contactDef : channelDef).createObject()
            var row = chats.chat(chat.jid)
            c.chat = row.jid ? row : chat
            nav.push(c)
            return
        }
        // The topics list's controller has opened no chat: it asks for the group's info alone.
        if (!chatCtl.messages) {
            chatCtl.openInfo(chat)
        }
        var p = infoDef.createObject()
        p.chat = chat
        p.ctl = chatCtl
        nav.push(p)
    }
    // A mention's link: the person's page, the row built as GroupInfoPage's openPerson does.
    // ponytail: that tile is plain; the controller's initials() and pickColor() if it shows.
    function showPerson(jid, name) {
        if (nav.inHub) {
            nav.openInApp()
            return
        }
        var row = chats.chat(jid)
        if (!row.jid) {
            var ps = chatCtl && chatCtl.groupInfo.participants ? chatCtl.groupInfo.participants : []
            var p = {}
            for (var i = 0; i < ps.length; i++) {
                if (ps[i].jid == jid) {
                    p = ps[i]
                }
            }
            var n = p.name || name.replace(/^@/, "")
            row = {"kind": 0, "jid": jid, "name": n, "initials": p.initials || n.charAt(0).toUpperCase() || "#",
                   "color": p.color || "#087099"}
        }
        var c = contactDef.createObject()
        c.chat = row
        nav.push(c)
    }
}
