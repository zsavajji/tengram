import bb.cascades 1.4
import bb.system 1.2
import "errors.js" as Errors

// The app's root: the pane `nav` every page reaches by id (ChatPane.qml has what chat pages ask of it). Shows the chat list when
// linked, else the welcome page.
ChatPane {
    id: nav
    Menu.definition: MenuDefinition {
        settingsAction: SettingsActionItem {
            onTriggered: nav.push(settingsDef.createObject())
        }
        // Off while unlinked: there is no profile to show.
        actions: [
            ActionItem {
                title: qsTr("Profile")
                imageSource: "asset:///images/contacts_action.png"
                enabled: engine.linked
                onTriggered: nav.push(profileDef.createObject())
            },
            ActionItem {
                title: qsTr("About")
                imageSource: "asset:///images/help_action.png"
                onTriggered: nav.push(aboutDef.createObject())
            },
            ActionItem {
                title: qsTranslate("TopicsPage", "Mark all read")
                imageSource: "file:///usr/share/icons/bb_action_markread.png"
                enabled: engine.linked
                onTriggered: readAllDialog.show()
            }
        ]
    }
    // A new link stays on the linking page while the engine syncs its recent chats, so the chat list opens full.
    property bool linked: engine.linked && !engine.link.syncing
    onTopChanged: nav.topMoved()
    // The chat a notification tap asked for, until the chat list is up; pendingMsg is the message a Telegram link named, "" for none.
    property string pendingChat
    property string pendingMsg
    // The Share menu's {path, text}, or {paths} for several files, held like pendingChat.
    property variant pendingShare: ({})
    // The sheet's own `call` reads the event that made it, so it opens for it.
    property variant callSheet
    property variant liveCall: engine.call
    onLiveCallChanged: {
        if (engine.call.state) {
            makeCallSheet()
        }
    }
    function makeCallSheet() {
        if (!callSheet) {
            var began = new Date().getTime()
            callSheet = callSheetDef.createObject(nav)
            console.log("call screen: built in " + (new Date().getTime() - began) + " ms")
        }
    }
    property bool inCall: !!engine.call.state && engine.call.state != "ended"
    // The Classic's Call and End keys. A shortcut that is off leaves the key to the system: Call opens the Phone, End puts the app away.
    shortcuts: [
        DeviceShortcut {
            type: DeviceShortcuts.SendTap
            enabled: !!nav.top && !!nav.top.canCall && !nav.inCall
            onTriggered: nav.top.placeCall()
        },
        DeviceShortcut {
            type: DeviceShortcuts.EndTap
            enabled: nav.inCall
            onTriggered: engine.endKey()
        }
    ]
    attachedObjects: [
        // Made after the spare chat page (ChatsPage.makeSpare), or at a call that comes sooner: not before the first frame, and not at
        // the first call either, which would wait for it.
        ComponentDefinition {
            id: callSheetDef
            source: "CallSheet.qml"
        },
        SystemToast {
            id: callFailed
        },
        SystemDialog {
            id: readAllDialog
            title: qsTr("Mark all chats as read?")
            body: qsTr("Every chat, archived ones included, will show no unread messages.")
            confirmButton.label: qsTranslate("TopicsPage", "Mark all read")
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection) {
                    engine.request("chat.readAll", {})
                }
            }
        },
        ComponentDefinition {
            id: chatsDef
            source: "ChatsPage.qml"
        },
        ComponentDefinition {
            id: welcomeDef
            source: "WelcomePage.qml"
        },
        ComponentDefinition {
            id: settingsDef
            source: "SettingsPage.qml"
        },
        ComponentDefinition {
            id: profileDef
            source: "ProfilePage.qml"
        },
        ComponentDefinition {
            id: aboutDef
            source: "AboutPage.qml"
        },
        ComponentDefinition {
            id: coverDef
            source: screenWidth >= 1440 ? "PassportCover.qml" : "Cover.qml"
        },
        ComponentDefinition {
            id: personDef
            source: "ContactInfoPage.qml"
        },
        ComponentDefinition {
            id: folderJoinDef
            source: "FolderJoinPage.qml"
        },
        SystemToast {
            id: haveFolder
            body: qsTr("You already have this folder")
        },
        SystemDialog {
            id: joinDialog
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection) {
                    invites.accept()
                }
            }
        },
        SystemToast {
            id: inviteFailed
        },
        // memMB is the stock 30 MB headless cap: offer the headless-mem addon. An empty label leaves a SystemDialog button out.
        // Closed any other way, it returns at the next link event.
        SystemDialog {
            id: memDialog
            title: qsTr("More memory for Tengram")
            body: qsTr("BlackBerry 10 gives an app's background service at most 30 MB of memory. Tengram's service, which keeps your chats in sync and brings your notifications, needs more.\n\nThis patch raises that limit to 128 MB. Each time the phone starts, a few minutes in, it changes that one number in the system's memory. No system file is changed, and it only affects apps that ask for the largest background size. Only the patch runs as root.\n\nAfter the install, Tengram closes once: open it again. Without the patch, Tengram can't work.")
            confirmButton.label: qsTr("Install")
            cancelButton.label: ""
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection) {
                    memToast.body = qsTr("Installing the memory addon…")
                    memToast.show()
                    memPatch.install()
                } else {
                    nav.memAsked = false
                }
            }
        },
        SystemDialog {
            id: rootDialog
            title: qsTr("More memory for Tengram")
            body: memPatch.headline
            cancelButton.label: ""
        },
        // After an install the navigator keeps the 30 MB limit until no process of the app is left: Tengram closes once.
        SystemDialog {
            id: closeDialog
            title: qsTr("More memory for Tengram")
            body: memPatch.headline
            confirmButton.label: qsTr("Close Tengram")
            cancelButton.label: ""
            onFinished: memPatch.closeAll()
        },
        // The camera-log addon, offered in Settings > Data and storage and once ahead of the first video call.
        SystemDialog {
            id: cameraDialog
            title: qsTr("Lighter video calls")
            body: qsTr("In a video call, BlackBerry 10's camera service encrypts its own debug messages for every picture. That takes processor time away from the call, and nobody reads them.\n\nThis patch switches those messages off. Each time the phone starts, it changes that one setting in the system's memory. No system file is changed, your calls stay encrypted as before, and every app that uses the camera gains from it. Only the patch runs as root.") + (nav.patchCall ? "\n\n" + qsTr("Your call starts right after.") : "")
            confirmButton.label: qsTr("Install")
            cancelButton.label: nav.patchCall ? qsTr("Not now") : qsTr("Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection) {
                    // Nothing else shows while the root shell works (about 5 s, up to 25).
                    memToast.body = qsTr("Installing…")
                    memToast.show()
                    nav.patchCamera = true
                    memPatch.installCamera()
                } else if (value == SystemUiResult.CancelButtonSelection) {
                    nav.placePatchCall()
                } else {
                    nav.patchCall = "" // gone without an answer: no call nobody expects
                }
            }
        },
        SystemToast {
            id: memToast
        },
        SystemToast {
            id: hubToast
            body: qsTr("The Hub crashed: you may need to restart your phone to see notifications.")
        }
    ]
    onPopTransitionEnded: {
        if (page) {
            if (page.filtersChats) {
                at(0).closeSearch()
            }
            if (page.leaving) {
                page.leaving()
            }
            page.destroy()
        }
        if (nav.top && nav.top.refocus) {
            nav.top.refocus()
        }
    }
    onLinkedChanged: show()
    onCreationCompleted: {
        // A call already known when the QML was built (the app opened for a ringing call).
        if (engine.call.state) {
            makeCallSheet()
        }
        // Not a Connections: Cascades' QML has none.
        openRequests.openChat.connect(nav.openRequested)
        openRequests.shared.connect(nav.shareRequested)
        openRequests.sharedFiles.connect(nav.sharedFilesRequested)
        openRequests.link.connect(nav.linkRequested)
        engine.connectedChanged.connect(nav.askLink)
        invites.offered.connect(nav.askToJoin)
        invites.joined.connect(nav.openRequested)
        invites.person.connect(nav.showPerson)
        invites.botStart.connect(nav.openBot)
        invites.folderOffered.connect(nav.offerFolder)
        engine.linkChanged.connect(nav.checkMemory)
        engine.linkChanged.connect(nav.checkHub)
        memPatch.finished.connect(nav.memFinished)
        // cover belongs to Application, not to a page.
        Application.setCover(coverDef.createObject())
        show()
        checkMemory()
        checkHub()
    }

    // The Hub restarted without Tengram's account (hubLost): the engine stops writing to it until its next start. Asked once a run.
    property bool hubTold: false
    function checkHub() {
        if (engine.link.hubLost && !hubTold) {
            hubTold = true
            hubToast.show()
        }
    }

    property bool memAsked: false
    property bool rootAsked: false
    // memMB is the engine's RLIMIT_DATA at its start (30: the stock cap); nothing for 0, for 128 and up, or with
    // the addon installed: after a reboot it patches authman late, so an earlier engine reports 30.
    function checkMemory() {
        var mb = engine.link.memMB
        if (!engine.connected || !(mb > 0 && mb < 128) || memPatch.installed || memPatch.busy) {
            return
        }
        if (!memPatch.rootAvailable) {
            if (!rootAsked) {
                rootAsked = true
                rootDialog.show()
            }
        } else if (!memAsked) {
            memAsked = true
            memDialog.show()
        }
    }

    // Who the video call that waits for the camera patch's dialog, or its install, goes to; "" for none.
    property string patchCall: ""
    property bool patchCamera: false // the root run under way is the camera patch's
    onPatchOffer: {
        patchCall = jid
        askCamera()
    }
    function askCamera() {
        if (memPatch.rootAvailable) {
            cameraDialog.show()
        } else {
            memToast.body = memPatch.headline
            memToast.show()
        }
    }
    function placePatchCall() {
        var jid = patchCall
        patchCall = ""
        if (jid) {
            videoCall(jid)
        }
    }

    function memFinished(ok) {
        if (patchCamera) {
            patchCamera = false
            memToast.body = memPatch.headline
            memToast.show()
            placePatchCall()
            return
        }
        if (ok) {
            closeDialog.show()
            return
        }
        memToast.body = memPatch.headline
        memToast.show()
        memAsked = false
    }

    property string failedCmd: engine.freshFailure.cmd || ""
    onFailedCmdChanged: {
        if (failedCmd == "invite.info" || failedCmd == "invite.accept" || failedCmd == "group.join" || failedCmd == "link.open") {
            var code = engine.failure.code
            inviteFailed.body = code == "invite_invalid" ? qsTr("This invite doesn't work any more")
                              : code == "link_invalid" ? qsTr("This link doesn't lead anywhere")
                              : code == "invite_not_allowed" ? qsTr("Telegram won't let this number join by link. If an admin removed it, an admin has to add it back.")
                              : code == "request_sent" ? qsTr("Request sent: an admin of the group has to let you in.")
                              : qsTr("Couldn't open this invite. Try again in a moment.")
            inviteFailed.show()
        }
    }

    property string callFailure: engine.freshFailure.cmd || ""
    onCallFailureChanged: {
        if (callFailure == "call.start") {
            callFailed.body = Errors.callError(engine.failure)
            callFailed.show()
        }
    }

    // A shared folder's link: nothing to add when we have the folder and every chat of it.
    function offerFolder(addlist) {
        if (addlist.missing.length == 0 && addlist.folder != 0) {
            haveFolder.show()
            return
        }
        var join = folderJoinDef.createObject()
        join.offer = addlist
        push(join)
    }

    function askToJoin(kind, name, count) {
        var channel = kind == "channel"
        joinDialog.title = channel ? qsTr("Follow this channel?") : qsTr("Join this group?")
        var size = count > 0 ? (channel ? qsTr("%1 followers") : qsTr("%1 members")).arg(count) : ""
        joinDialog.body = size == "" ? name : name + "\n" + size
        joinDialog.confirmButton.label = channel ? qsTr("Follow") : qsTr("Join")
        joinDialog.show()
    }

    // A page swap: the new page goes in at the bottom and every page above it goes out. Asked twice at a start: the second finds its page there.
    property bool shownLinked: false
    function show() {
        if (count() > 0 && shownLinked == linked) {
            openPending()
            return
        }
        shownLinked = linked
        var page = (linked ? chatsDef : welcomeDef).createObject()
        if (count() == 0) {
            push(page)
            return
        }
        insert(0, page)
        while (count() > 1) {
            var old = at(1)
            remove(old)
            old.destroy()
        }
        openPending()
    }

    // msg: a message of the chat to scroll to; a notification gives none.
    function openRequested(jid, msg) {
        pendingChat = jid
        pendingMsg = msg || ""
        openPending()
    }

    function showPerson(jid, name) {
        var row = chats.chat(jid)
        if (!row.jid) {
            row = {"kind": 0, "jid": jid, "name": name, "initials": name.charAt(0).toUpperCase() || "#",
                   "color": "#087099"}
        }
        var c = personDef.createObject()
        c.chat = row
        push(c)
    }

    // A Telegram link tapped in the Hub card, which passed it here: asked once the engine is up, as the app may have just started
    // for it.
    property string pendingLink
    function linkRequested(url) {
        pendingLink = url
        askLink()
    }
    function askLink() {
        if (pendingLink != "" && invites.openLink(pendingLink)) {
            pendingLink = ""
        }
    }

    function shareRequested(path, text) {
        pendingShare = {"path": path, "text": text}
        openPending()
    }

    function sharedFilesRequested(paths) {
        pendingShare = {"paths": paths}
        openPending()
    }

    // A share opens the Send to page over the list; a chat replaces whatever is above the list, so Back goes to the list.
    function openPending() {
        if (!linked || count() == 0)
            return
        if (pendingShare.path || pendingShare.paths || pendingShare.text) {
            var picker = nav.sharePicker()
            picker.share = pendingShare
            pendingShare = {}
            backToList()
            push(picker)
            picker.focusSearch()
        }
        if (pendingChat == "")
            return
        var chat = chats.chat(pendingChat)
        var msg = pendingMsg
        pendingChat = ""
        pendingMsg = ""
        if (!chat.jid)
            return
        backToList()
        var opened = at(0).openChat(chat)
        if (msg != "" && opened.jump) {
            opened.jump(msg)
        }
    }

    // A contact page's Message, a bot's switch to another chat: a chat list row for a chat that may not exist yet (openRequested
    // opens existing chats only). Returns the page.
    function openRow(row) {
        backToList()
        return at(0).openChat(row)
    }

    function shareTo(chat, share) {
        backToList()
        var opened = at(0).openChat(chat)
        if (share.paths) {
            opened.openFiles(share.paths)
        } else {
            opened.share(share.path, share.text)
        }
    }

    // A forward's pick: the engine sends the message and the chat opens as after a share. A forum has no chat to open yet:
    // its topics page goes over the Forward to page, and openTopic comes back here.
    function forwardTo(chat, fwd, topic) {
        if (chat.forum && !topic) {
            at(0).openChat(chat).forward(fwd)
            return
        }
        var args = {"chat": fwd.chat, "id": fwd.id, "to": chat.jid}
        if (topic) {
            args.topic = topic.topic
        }
        if (fwd.copy) {
            args.copy = true
        }
        engine.request("msg.forward", args)
        backToList()
        var opened = at(0).openChat(chat)
        if (topic) {
            opened.openTopic(topic)
        }
    }

    // A bot's start link: its chat (a bare row when the list hasn't it yet) with Start armed for the parameter, or sent at once.
    function openBot(jid, name, start, now) {
        var row = chats.chat(jid)
        if (!row.jid) {
            row = {"kind": 0, "jid": jid, "name": name, "initials": name.charAt(0).toUpperCase() || "#", "color": "#087099"}
        }
        backToList()
        var opened = at(0).openChat(row)
        if (opened.armStart) {
            opened.armStart(start, now)
        }
    }

    function backToList() {
        while (count() > 1) {
            var old = at(count() - 1)
            remove(old)
            if (old.filtersChats) {
                at(0).closeSearch()
            }
            old.destroy()
        }
    }
}
