import bb.cascades 1.4
import bb.system 1.2
import "errors.js" as Errors

// The app's root: the NavigationPane `nav` every page reaches by id. Shows the chat list when linked, else the welcome page.
NavigationPane {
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
    // One shared emoji style: a FontFaceRule's font reaches only styles built on it, and each rule loads the font again.
    property variant emojiStyle: emoji.style
    // Off while a page that needs every horizontal drag (noPeek) is on top: peeking slid the page away under the finger.
    property bool noPeek: false
    property bool peekWas: true
    onTopChanged: {
        nav.noPeek = !!nav.top && !!nav.top.noPeek
        settings.coverStickers(!(nav.top && nav.top.playsStickers))
        if (nav.top && nav.top.uncovered) {
            nav.top.uncovered()
        }
    }
    onNoPeekChanged: {
        if (nav.noPeek) {
            nav.peekWas = nav.peekEnabled
        }
        nav.peekEnabled = nav.noPeek ? false : nav.peekWas
    }
    // Text sizes in percent of the emoji style at 100 %, scaled by the text size setting.
    property int bodySize: Math.round(105 * settings.textScale)
    property int smallSize: Math.round(85 * settings.textScale)
    property string pressColor: settings.theme == 1 ? "#DCDCDC" : "#464646"
    // White on Bright; on Dark black, or #181818 with Dark background on Grey. The C++ cards read it to round picture corners.
    property string pageColor: settings.theme == 1 ? "#ffffff" : settings.darkGrey ? "#181818" : "#000000"
    // A secret chat's lock and name: green on Dark, a darker one on Bright for contrast.
    property string secretColor: settings.theme == 1 ? "#00874A" : "#00A65A"
    // Telegram's chat colours; the C++ card helpers read them through the chat list.
    property string inColor: settings.theme == 1 ? "#E3E8ED" : "#182533"
    property string outColor: settings.theme == 1 ? "#D5E6F8" : "#2B5278"
    property string outMeta: settings.theme == 1 ? "#386392" : "#7DA8D3"
    property string serviceColor: settings.theme == 1 ? "#806E8A9C" : "#CC1D2B3A"
    property string headerColor: "#254666"
    property string headerQuiet: "#D7E6F2"
    property string headerSecret: "#A6F0BC"
    // The chat a notification tap asked for, until the chat list is up; pendingMsg is the message a Telegram link named, "" for none.
    property string pendingChat
    property string pendingMsg
    // The Share menu's {path, text}, or {paths} for several files, held like pendingChat.
    property variant pendingShare: ({})
    // The sheet's own `call` reads the event that made it, so it opens for it.
    property variant callSheet
    property variant liveCall: engine.call
    onLiveCallChanged: {
        if (!callSheet && engine.call.state) {
            callSheet = callSheetDef.createObject(nav)
        }
    }
    attachedObjects: [
        // Made at the first call event with a state: its QML would otherwise be built before the first frame.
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
            id: viewerDef
            source: "PhotoViewer.qml"
        },
        ComponentDefinition {
            id: videoDef
            source: "VideoViewer.qml"
        },
        ComponentDefinition {
            id: albumDef
            source: "AlbumPage.qml"
        },
        ComponentDefinition {
            id: shareDef
            source: "SharePage.qml"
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
        TextStyleDefinition {
            id: emoji
            fontFamily: "sans-serif, HBEmoji"
            rules: FontFaceRule {
                source: "asset:///fonts/HyperBerryEmoji.ttf"
                fontFamily: "HBEmoji"
            }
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
        if (!callSheet && engine.call.state) {
            callSheet = callSheetDef.createObject(nav)
        }
        // Not a Connections: Cascades' QML has none.
        openRequests.openChat.connect(nav.openRequested)
        openRequests.shared.connect(nav.shareRequested)
        openRequests.sharedFiles.connect(nav.sharedFilesRequested)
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

    function memFinished(ok) {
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

    // A group's chat page over what is on screen (a channel's discussion group, or one post's comments).
    // Thread and title are set before chat: its change opens the controller.
    function openGroup(jid, name, thread, title) {
        var row = chats.chat(jid)
        if (!row.jid) {
            row = {"kind": 1, "jid": jid, "name": name, "initials": name.charAt(0).toUpperCase() || "#", "color": "#087099"}
        }
        var p = at(0).takeChatPage()
        p.thread = thread
        p.topicName = title
        p.chat = row
        push(p)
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
            var picker = shareDef.createObject()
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

    // A contact page's Message: a chat list row for a chat that may not exist yet (openRequested opens existing chats only).
    function openRow(row) {
        backToList()
        at(0).openChat(row)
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

    function forwardPick(fwd) {
        var picker = shareDef.createObject()
        picker.forward = fwd
        push(picker)
        picker.focusSearch()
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

    function showPhoto(path) {
        var viewer = viewerDef.createObject()
        viewer.path = path
        push(viewer)
    }

    // ratio is the video's height over its width, gif one that plays by itself.
    function showVideo(path, ratio, gif) {
        var viewer = videoDef.createObject()
        viewer.path = path
        viewer.ratio = ratio
        viewer.gif = gif
        push(viewer)
        viewer.start()
    }

    // An album's page: members are its messages' maps, list the chat's ListView. Here, not in the card: a recycled card would lose the page's bindings.
    function showAlbum(list, members) {
        var album = albumDef.createObject()
        album.view = list
        album.members = members
        push(album)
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
