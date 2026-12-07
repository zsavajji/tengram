import bb.cascades 1.4
import bb.system 1.2
import bb.cascades.pickers 1.0
import tengram 1.0

// One chat's page. chat is a ChatListModel row, set right after createObject().
Page {
    id: page
    property variant chat
    // Animated stickers play only while this page is on top.
    property bool playsStickers: true
    // A forum topic's id, set before chat (ChatController.open); 0 for any other chat.
    property int topic: 0
    property string topicName: ""
    // A comment thread's root id (a string: ids exceed QML's numbers), set before chat; "" for any other chat.
    property string thread: ""
    // Not a member: Join replaces the composer. A comment thread stays writable.
    property bool notJoined: page.chat ? (page.chat.kind == 1 || page.chat.kind == 3) && thread == "" && !(chats.revision >= 0 && chats.chat(page.chat.jid).jid) : false
    property variant composer: composerBar.field
    // openActionMenu() still opens the ⋮ menu with the bar hidden.
    actionBarVisibility: ChromeVisibility.Hidden
    paneProperties: NavigationPaneProperties {
        backButton: ActionItem {
            onTriggered: {
                if (page.picking) {
                    page.picking = false
                } else {
                    nav.pop()
                }
            }
        }
    }
    // Set by a send until our row goes in at the bottom.
    property bool followOwn: false
    property bool picking: false
    property string staged: ""
    property variant stagedInfo: ({})
    // The PNG a staged JPEG was made from ("" for none): Send as file sends it instead.
    property string stagedPng: ""
    property bool stagedJpeg: stagedPng == "" && /\.jpe?g$/i.test(staged)
    // A secret chat's state: 0 none, 1 pending, 2 ready, 3 closed.
    property int secret: page.chat ? (chats.revision >= 0 && chats.chat(page.chat.jid).secret) || page.chat.secret || 0 : 0
    property string failedCmd: engine.freshFailure.cmd || ""
    onFailedCmdChanged: {
        if (failedCmd == "msg.delete") {
            deleteFailed.show()
        } else if (failedCmd == "voice.play") {
            if (playerObj) playerObj.fail(engine.failure.code)
        } else if (failedCmd == "media.get") {
            if (engine.failure.code != "cancelled") {
                media.saving() ? saveFailed.show() : mediaFailed.show()
            }
        } else if (failedCmd == "msg.edit") {
            editFailed.show()
        } else if (failedCmd == "msg.forward") {
            forwardFailed.show()
        } else if (failedCmd == "poll.vote" || failedCmd == "poll.create") {
            page.reactBar()
        } else if (failedCmd == "location.send" || failedCmd == "location.live") {
            locationFailed.show() // sent from the location page, which is gone by then
        }
    }
    function fillDraft(text, reply) {
        if (composerBar.readOnly || composer.text != "" || ctl.editing || ctl.quoteId() != "") {
            return
        }
        composer.text = text
        composer.editor.cursorPosition = text.length
        if (reply.id) ctl.reply(reply)
    }
    // The draft is kept at the pop and when backgrounded: an app closed from the background never pops.
    function keepDraft() {
        if (!composerBar.readOnly) ctl.saveDraft(composer.text)
    }
    function leaving() {
        keepDraft()
    }
    onChatChanged: {
        ctl.draftFound.connect(page.fillDraft) // before open(), which asks for it
        ctl.minimised.connect(page.keepDraft)
        ctl.open(chat, topic, thread)
        revealGuard.start()
        if (!chat.secret && thread == "") addAction(pinnedAction, ActionBarPlacement.InOverflow)
        if (!chat.secret) addAction(translateAction, ActionBarPlacement.InOverflow)
        if (chat.kind != 2) addAction(infoAction, ActionBarPlacement.InOverflow)
        if (chat.kind == 1 && thread == "") addAction(pollAction, ActionBarPlacement.InOverflow)
        if (chat.secret) addAction(timerAction, ActionBarPlacement.InOverflow)
        // notJoined's test is repeated: that binding may lag chat here.
        if (chat.kind != 3 && !(chat.kind == 1 && thread == "" && !chats.chat(chat.jid).jid)) addAction(locationAction, ActionBarPlacement.InOverflow)
        ctl.messages.itemAdded.connect(page.added)
        ctl.messages.newestComing.connect(page.coming)
        ctl.messages.loadingChanged.connect(page.loaded)
        ctl.messages.translateStalled.connect(page.translateStalled)
        ctl.mentionsChanged.connect(page.jumpCounts)
        ctl.unreadFound.connect(page.jump)
        if (chat.kind == 3) discussInfo.ask(chat.jid)
        ctl.threadFound.connect(page.commentsFound)
        ctl.threadFailed.connect(commentsFailed.show)
        ctl.threadFailed.connect(page.commentsOver)
        media.ready.connect(page.mediaReady)
        media.openFailed.connect(mediaFailed.show)
        media.saved.connect(savedToast.show)
        media.pictureEdited.connect(page.edited)
    }
    attachedObjects: [
        FilePicker {
            id: attachPicker
            type: FileType.Picture | FileType.Video | FileType.Music | FileType.Document | FileType.Other
            mode: FilePickerMode.PickerMultiple
            title: qsTr("Attach")
            onFileSelected: selectedFiles.length > 1 ? page.openFiles(selectedFiles) : page.stage(selectedFiles[0])
        },
        ChatController {
            id: ctl
            link: engine
        },
        // A channel's discussion group: info.jid and info.name, "" when none.
        ContactInfo {
            id: discussInfo
            link: engine
            command: "channel.discuss"
        },
        // atBeginningChanged alone never fires when all rows fit: this reports the list's state to the controller.
        Timer {
            id: settle
            interval: 300
            singleShot: true
            onTimeout: {
                page.placed = true
                ctl.setAtBottom(scrollState.atBeginning)
            }
        },
        Timer {
            id: reaim
            interval: 150
            singleShot: false
            onTimeout: {
                // Not for "bottom": a sent photo's card can grow after its first layout.
                var at = scrollState.firstVisibleItem.length > 0 ? "" + scrollState.firstVisibleItem[0] : ""
                if (page.aimAt == "unread" && page.aims >= 1 && at == page.aimHeld) {
                    page.endAim()
                    return
                }
                if (page.listHidden && page.aimAt == "bottom" && page.aims >= 1 && scrollState.atBeginning) {
                    page.endAim()
                    return
                }
                page.aimHeld = at
                page.aim()
                page.aims = page.aims + 1
                if (page.aims >= 3) {
                    page.endAim()
                }
            }
        },
        Timer {
            id: release
            interval: 100
            singleShot: true
            onTimeout: {
                console.log("chat: released off the edge, atEnd " + scrollState.atEnd)
                ctl.messages.releaseOlder()
                page.revealList()
            }
        },
        // A photo opens in our viewer (nav.showPhoto); other files go to the system.
        MediaOpener {
            id: media
            link: engine
        },
        MapChooser {
            id: maps
        },
        // ActionItem has no visible: actions are added per chat kind.
        InfoAction {
            id: infoAction
            title: !page.chat ? "" : page.chat.kind == 0 ? qsTr("Contact info") : page.chat.kind == 3 ? qsTr("Channel info") : qsTr("Group info")
            chat: page.chat
            chatCtl: ctl
        },
        PollAction { id: pollAction; jid: page.chat ? page.chat.jid : ""; topic: page.topic },
        LocationAction {
            id: locationAction
            jid: page.chat ? page.chat.jid : ""
            topic: page.topic
            thread: page.thread
            chatCtl: ctl
            onSent: {
                ctl.messages.toLiveEnd()
                ctl.cancelReply()
                page.followOwn = true
            }
        },
        TimerAction { id: timerAction; jid: page.chat ? page.chat.jid : ""; ready: page.secret == 2 },
        PinnedAction {
            id: pinnedAction
            chatCtl: ctl
            onJump: page.jump(id)
        },
        ActionItem {
            id: translateAction
            title: qsTr("Translate…")
            imageSource: "asset:///images/translate_action.png"
            onTriggered: {
                if (!page.pickerObj) {
                    page.pickerObj = pickerDef.createObject(page)
                }
                page.pickerObj.pick(page.chat.jid, ctl.messages ? ctl.messages.translate : "")
            }
        },
        ComponentDefinition {
            id: pickerDef
            TranslatePicker {}
        },
        SystemToast {
            id: translateWarning
        },
        SystemToast {
            id: notSent
            body: qsTr("Not sent: Tengram is reconnecting. Try again in a moment.")
        },
        // Each sits in a hidden Container: a definition's root must be a Cascades BaseObject, which MediaPlayer and AudioRecorder aren't.
        ComponentDefinition {
            id: playerDef
            Container {
                property alias part: voicePlayer
                visible: false
                attachedObjects: VoicePlayer {
                    id: voicePlayer
                    jid: page.chat ? page.chat.jid : ""
                    onFailed: voiceFailed.show()
                    onOffline: notSent.show()
                }
            }
        },
        ComponentDefinition {
            id: recorderDef
            Container {
                property alias part: voiceRecorder
                visible: false
                attachedObjects: Recorder {
                    id: voiceRecorder
                    onFailed: notSent.show()
                }
            }
        },
        Timer {
            id: quoteFlash
            property string target
            interval: 1500
            singleShot: true
            onTimeout: {
                if (list.foundId == target) {
                    list.foundId = ""
                }
            }
        },
        ComponentDefinition {
            id: searchDef
            SearchBar {
                jid: page.chat ? page.chat.jid : ""
                onJump: page.jump(id)
                onFind: ctl.find(text)
                onClosed: list.foundId = ""
            }
        },
        ComponentDefinition {
            id: reactDef
            ReactBar {
                jid: page.chat ? page.chat.jid : ""
                chatCtl: ctl
            }
        },
        ComponentDefinition {
            id: translateDef
            TranslateDialog {
                chatCtl: ctl
                defaultLang: ctl.messages && ctl.messages.translate ? ctl.messages.translate : phoneLocale.language
            }
        },
        ComponentDefinition {
            id: stagedDef
            StagedBar {
                info: page.stagedInfo
                canFile: page.stagedPng != "" || page.stagedJpeg
                canEdit: page.stagedPng != "" || /\.(jpe?g|png|gif|bmp|mp4|3gp|mov)$/i.test(page.staged)
                onEdit: media.editPicture(page.stagedPng != "" ? page.stagedPng : page.staged)
                onCancelled: page.unstage()
            }
        },
        ComponentDefinition {
            id: filesDef
            source: "SendFilesPage.qml"
        },
        ComponentDefinition {
            id: stickersDef
            source: "StickersPage.qml"
        },
        SystemToast {
            id: mediaFailed
            body: qsTr("Couldn't open this file")
        },
        SystemToast {
            id: copiedToast
            body: qsTr("Copied")
        },
        SystemToast {
            id: savedToast
            body: qsTr("Saved to Downloads")
        },
        SystemToast {
            id: saveFailed
            body: qsTr("Couldn't save to Downloads")
        },
        SystemToast {
            id: voiceFailed
            body: qsTr("Couldn't play this voice note")
        },
        SystemToast {
            id: deleteFailed
            body: qsTr("Not deleted: Tengram is reconnecting. Try again in a moment.")
        },
        SystemToast {
            id: editFailed
            body: qsTr("Couldn't edit this message")
        },
        SystemToast {
            id: forwardFailed
            body: qsTr("Couldn't forward this message")
        },
        SystemToast {
            id: commentsFailed
            body: qsTr("Couldn't open the comments")
        },
        SystemToast {
            id: locationFailed
            body: qsTr("Couldn't send the location")
        },
        // The request goes when the toast closes; Undo takes back every delete it covers.
        SystemToast {
            id: deletedToast
            body: qsTr("Message deleted")
            button.label: qsTr("Undo")
            autoUpdateEnabled: true
            onFinished: {
                if (value == SystemUiResult.ButtonSelection) {
                    ctl.undoDelete()
                } else {
                    ctl.commitDelete()
                }
            }
        },
        RevokeDialog {
            id: revokeDialog
            chatCtl: ctl
            onNotSent: deleteFailed.show()
        }
    ]
    actions: [
        ActionItem {
            title: qsTr("Search")
            imageSource: "asset:///images/search.png"
            ActionBar.placement: ActionBarPlacement.InOverflow
            onTriggered: page.searchBar().open()
        }
    ]
    keyListeners: KeyListener {
        onKeyPressed: page.typeKey(event)
    }
    onPickingChanged: {
        if (!picking) {
            return
        }
        if (!pickerSlot.delegateActive) {
            pickerSlot.delegateActive = true
        }
        emojis.refresh()
    }
    // Keeps the field focused so the Q10 keyboard still types into it.
    function picked(emoji) {
        composer.editor.insertPlainText(emoji)
        emojis.use(emoji)
        composer.requestFocus()
    }
    property variant playerObj
    property bool atEar: page.playerObj ? page.playerObj.covered : false
    property variant recorderObj
    property variant searchObj
    property variant reactObj
    property variant stagedObj
    property variant translateObj
    property variant pickerObj
    // Codes warned about in this opening, "|" before each. A string: a variant property copies an object at each read.
    property string warned: ""
    // In-place translation failed (MessageModel retries what may pass); offline and other codes get no toast.
    function translateStalled(code) {
        var words = code == "rate_limited" ? (settings.googleKey == "" ? qsTr("Telegram is limiting translations. The messages will be translated when it answers again, or add a Google API key in Settings > Translation.")
                                                                      : qsTr("The translation service is busy. The messages will be translated when it answers again."))
                  : code == "no_key" ? qsTr("Set up the translation service in Settings")
                  : code == "unsupported" ? qsTr("This service can't translate into this language") : ""
        if (words == "" || warned.indexOf("|" + code) >= 0) {
            return
        }
        warned += "|" + code
        translateWarning.body = words
        translateWarning.show()
    }
    property variant filesPage
    function commentsFound(group, root, name) {
        commentsOver()
        nav.openGroup(group, name, root, qsTr("Comments"))
    }
    function commentsOver() {
        list.openingId = ""
    }
    function player() {
        if (!playerObj) {
            var holder = playerDef.createObject()
            partSlot.add(holder) // the page's, so it goes with the page
            var p = holder.part
            ctl.voiceReady.connect(p.ready)
            playerObj = p
        }
        return playerObj
    }
    function recorder() {
        if (!recorderObj) {
            var holder = recorderDef.createObject()
            partSlot.add(holder)
            var r = holder.part
            ctl.voiceCancelled.connect(r.dropped)
            recorderObj = r
        }
        return recorderObj
    }
    function searchBar() {
        if (!searchObj) {
            var b = searchDef.createObject()
            ctl.found.connect(b.take)
            searchSlot.add(b)
            searchObj = b
        }
        return searchObj
    }
    function reactBar() {
        if (!reactObj) {
            var b = reactDef.createObject()
            ctl.reactionsAvailable.connect(b.got)
            ctl.reactionsFailed.connect(b.failed)
            reactSlot.add(b)
            reactObj = b
        }
        return reactObj
    }
    function translateDialog() {
        if (!translateObj) {
            var d = translateDef.createObject(page)
            ctl.translated.connect(d.got)
            ctl.translateFailed.connect(d.failed)
            translateObj = d
        }
        return translateObj
    }
    function stagedBar() {
        if (!stagedObj) {
            var b = stagedDef.createObject()
            stagedSlot.add(b)
            stagedObj = b
        }
        return stagedObj
    }
    property bool typed: false
    property bool recording: !!recorderObj && recorderObj.recording
    property bool mic: !recording && staged == "" && !typed
    function send() {
        var text = composer.text.trim()
        if (staged == "" && text == "") {
            return
        }
        var editing = ctl.editing
        // A text's row is added inside ctl.send, so followOwn is set before; a staged file's row comes later, so after.
        var plain = staged == ""
        var followed = page.followOwn
        if (plain) {
            page.followOwn = !editing
        }
        if (!(plain ? ctl.send(composer.text, mentionBar.take(composer.text), true) : page.sendStaged(text))) {
            page.followOwn = followed
            notSent.show()
            return
        }
        composer.text = ""
        page.picking = false
        page.unstage()
        ctl.cancelReply()
        if (!plain) {
            page.followOwn = !editing
        }
    }
    // media.send arguments for one file, minus chat, topic, quote and caption.
    function fileArgs(path, png, asFile) {
        var args = {"path": asFile && png != "" ? png : path}
        if (asFile && png == "") {
            args.file = true
        }
        var info = media.photoInfo(path)
        if (info.width) {
            args.width = info.width
            args.height = info.height
        }
        if (info.thumb) {
            args.thumb = info.thumb
        }
        // A video's thumbnail is a play mark on grey, so the receiver sees a video.
        var ext = path.substring(path.lastIndexOf(".") + 1).toLowerCase()
        if (ext == "mp4" || ext == "3gp" || ext == "mov") {
            var poster = media.videoPoster()
            if (poster) {
                args.thumb = poster
            }
        }
        return args
    }
    function sendStaged(text) {
        // From a window of history our row would be dropped: go to the newest first.
        ctl.messages.toLiveEnd()
        var asFile = page.stagedBar().asFile && (stagedPng != "" || stagedJpeg)
        var args = fileArgs(staged, stagedPng, asFile)
        args.chat = chat.jid
        if (topic) {
            args.topic = topic
        }
        if (thread != "") {
            args.thread = thread
        }
        if (ctl.quoteId()) {
            args.quote = ctl.quoteId()
        }
        if (text) {
            args.caption = text
        }
        return engine.request("media.send", args)
    }
    // items are {path, png, info}. Class 0 photo/video, 1 audio, 2 document: with group, each class goes as albums of at most 10,
    // classes in order of first appearance; without it, one message each. The first request carries topic, quote and caption.
    function sendFiles(items, group, asFile, caption) {
        if (items.length == 0) {
            return
        }
        ctl.messages.toLiveEnd()
        var sends = []
        var order = []
        for (var i = 0; i < items.length; i++) {
            var audio = /\.(mp3|m4a|aac|amr|ogg|wav)$/i.test(items[i].path)
            var kind = !asFile && items[i].info.picture ? 0 : !asFile && audio ? 1 : 2
            sends.push({"kind": kind, "args": fileArgs(items[i].path, items[i].png, asFile)})
            if (order.indexOf(kind) < 0) {
                order.push(kind)
            }
        }
        var chunks = []
        if (!group) {
            for (var j = 0; j < sends.length; j++) {
                chunks.push([sends[j]])
            }
        } else {
            for (var c = 0; c < order.length; c++) {
                var chunk = []
                for (var k = 0; k < sends.length; k++) {
                    if (sends[k].kind == order[c]) {
                        chunk.push(sends[k])
                        if (chunk.length == 10) {
                            chunks.push(chunk)
                            chunk = []
                        }
                    }
                }
                if (chunk.length > 0) {
                    chunks.push(chunk)
                }
            }
        }
        var quote = ctl.quoteId()
        for (var r = 0; r < chunks.length; r++) {
            var req
            if (chunks[r].length == 1) {
                req = chunks[r][0].args
            } else {
                req = {"items": []}
                for (var m = 0; m < chunks[r].length; m++) {
                    req.items.push(chunks[r][m].args)
                }
            }
            req.chat = chat.jid
            if (thread != "") {
                req.thread = thread
            }
            if (r == 0) {
                if (topic) {
                    req.topic = topic
                }
                if (quote) {
                    req.quote = quote
                }
                if (caption != "") {
                    req.caption = caption
                }
            }
            if (!engine.request(chunks[r].length == 1 ? "media.send" : "media.album", req)) {
                notSent.show()
                return
            }
        }
        composer.text = ""
        ctl.cancelReply()
        page.followOwn = true
        if (filesPage && nav.top == filesPage) {
            nav.pop()
        }
        filesPage = null
    }
    function edited(path) {
        if (filesPage && nav.top == filesPage) {
            filesPage.edited(path)
        } else {
            stage(path)
        }
    }
    function openFiles(paths) {
        var items = []
        for (var i = 0; i < paths.length; i++) {
            var f = fileItem(paths[i])
            if (f) {
                items.push(f)
            }
        }
        if (items.length == 1) {
            stage(items[0].png != "" ? items[0].png : items[0].path)
        } else if (items.length > 1) {
            var files = filesDef.createObject()
            files.media = media
            files.caption = composer.text
            files.items = items
            files.send.connect(page.sendFiles)
            filesPage = files
            nav.push(files)
        }
    }
    function openStickers() {
        var stickers = stickersDef.createObject()
        stickers.picked.connect(page.sendSticker)
        nav.push(stickers)
    }
    // A request that did not go out leaves the pages open.
    function sendSticker(file) {
        ctl.messages.toLiveEnd()
        var args = {"chat": chat.jid, "file": file}
        if (topic) {
            args.topic = topic
        }
        if (thread != "") {
            args.thread = thread
        }
        if (ctl.quoteId()) {
            args.quote = ctl.quoteId()
        }
        if (!engine.request("sticker.send", args)) {
            notSent.show()
            return
        }
        ctl.cancelReply()
        page.followOwn = true
        nav.pop()
        page.picking = false
    }
    // A PNG goes as a JPEG (the engine sends a .png as a file), the original in png. Null for an unreadable file.
    function fileItem(path) {
        var png = ""
        if (/\.png$/i.test(path)) {
            var jpg = media.asJpeg(path)
            if (jpg) {
                png = path
                path = jpg
            }
        }
        var info = media.fileInfo(path)
        return info.name ? {"path": path, "png": png, "info": info} : null
    }
    function stage(path) {
        // The picker can't say which tab a file came from, so every PNG is converted.
        var f = fileItem(path)
        if (!f) {
            return
        }
        staged = f.path
        stagedPng = f.png
        page.stagedBar().asFile = false
        stagedInfo = f.info
        composer.requestFocus()
    }
    function share(path, text) {
        if (text) {
            composer.text = text
        }
        if (path) {
            stage(path)
        }
    }
    function unstage() {
        staged = ""
        stagedPng = ""
        stagedInfo = {}
    }
    // coming() unpins the list so a new message at the bottom lands below the screen and slides in.
    // Not in a window of history nor over another aim.
    property bool slidePin: false
    function coming() {
        var inWindow = ctl.messages && ctl.messages.window
        if (page.placed && scrollState.atBeginning && !inWindow && (aimAt == "" || aimAt == "bottom")) {
            slideAnim.stop()
            list.translationY = 0
            slidePin = true
            slideGuard.start()
        }
    }
    function nextReaction() { ctl.nextReaction() }
    function nextMention() { ctl.nextMention() }
    // Assigned, not bound: the delegates are made late.
    function jumpCounts() {
        if (heartSlot.control) { heartSlot.control.count = ctl.reactions }
        if (atSlot.control) { atSlot.control.count = ctl.mentions }
    }
    function added(indexPath) {
        if (indexPath[0] != 0) {
            return
        }
        if (slidePin) {
            followOwn = false
            list.slideId = ctl.messages.idAt(indexPath[0])
            cardsProvider.slideRow(list.slideId)
        } else if (followOwn) {
            followOwn = false
            list.scrollToPosition(ScrollPosition.Beginning, ScrollAnimation.None)
            startAim("bottom", "")
        }
    }
    // A scroll right after rows go in stops short (rows sit at estimated heights): it is aimed again every 150 ms, 3 times.
    // aimAt: "bottom" (our sent row), "unread" (the divider), "item" (aimId, a search or pin jump).
    property string aimAt: ""
    property string aimId: ""
    property int aims: 0
    property string aimHeld: ""
    function startAim(what, id) {
        aimAt = what
        aimId = id
        aims = 0
        aimHeld = ""
        reaim.start()
    }
    function aim() {
        if (aimAt == "bottom") {
            list.scrollToPosition(ScrollPosition.Beginning, ScrollAnimation.None)
        } else {
            var i = aimAt == "unread" ? ctl.messages.unreadEntry() : ctl.messages.reveal(aimId)
            console.log("chat: aim " + aimAt + " at entry " + i + " of " + ctl.messages.childCount([]))
            if (i >= 0) {
                list.scrollToItem([i], ScrollAnimation.None)
            }
        }
    }
    function endAim() {
        reaim.stop()
        if (aimAt != "" && aimAt != "bottom" && !page.placed) {
            settle.start()
        }
        var unread = aimAt == "unread"
        aimAt = ""
        if (unread) {
            releaseUnread()
        } else {
            revealList()
        }
    }
    // The list is placed out of sight, then fades in. Shown by loaded(), endAim, the release timer or, at 1.5 s, revealGuard.
    property bool listHidden: true // EmptyNote's spinner stays on meanwhile
    function hideList() {
        revealAnim.stop()
        revealing = false
        listHidden = true
        list.opacity = 0
        revealGuard.start()
    }
    function revealList() {
        revealGuard.stop()
        listHidden = false
        if (list.opacity < 1 && !revealing) {
            revealing = true
            revealAnim.play()
        }
    }
    property bool revealing: false
    // A list exactly at its edge keeps the divider in view when rows are appended, so it is moved a few pixels off first;
    // a run shorter than the screen ends at the bottom.
    function releaseUnread() {
        console.log("chat: release, atBeginning " + scrollState.atBeginning + ", atEnd " + scrollState.atEnd)
        if (scrollState.atBeginning) {
            ctl.messages.releaseOlder()
            startAim("bottom", "")
        } else {
            list.scroll(4, ScrollAnimation.None)
            release.start()
        }
    }
    function jump(id) {
        list.foundId = id
        if (ctl.messages.loading) {
            page.jumpPending = id
            return
        }
        var i = ctl.messages.reveal(id)
        if (i >= 0) {
            list.scrollToItem([i], ScrollAnimation.None)
            startAim("item", id)
        } else if (ctl.messages.loading) {
            // A window of history opens at the message; loaded() jumps once it arrives.
            page.jumpPending = id
        } else {
            revealList()
        }
    }
    property string jumpPending: ""
    property bool firstLoaded: false
    // True once settle has reported the list's place: before that atBeginningChanged may mark the chat read at once.
    property bool placed: false
    function loaded() {
        if (ctl.messages.loading) {
            return
        }
        var first = !page.firstLoaded
        page.firstLoaded = true
        if (page.jumpPending != "") {
            var id = page.jumpPending
            page.jumpPending = ""
            page.jump(id)
        } else {
            var u = ctl.messages.unreadEntry()
            if (u >= 0 && first) {
                hideList()
                list.scrollToItem([u], ScrollAnimation.None)
                startAim("unread", "")
                return
            }
            revealList()
        }
        if (aimAt == "") {
            settle.start()
        }
    }
    property real videoRatio: 0.75
    property bool videoGif: false
    function mediaReady(msgId, kind, path) {
        if (kind == "photo") {
            nav.showPhoto(path)
        } else if (kind == "video") {
            nav.showVideo(path, page.videoRatio, page.videoGif)
        } else if (!media.openFile(path)) {
            mediaFailed.show()
        }
    }
    // Every key goes through the input method (auto-capitals, Alt, Shift), which a KeyListener bypasses.
    // The Passport with keyboard scrolling focuses the list instead; typeKey still reaches the composer.
    function focusComposer() {
        if (screenWidth >= 1440 && settings.keyboardScroll) {
            list.requestFocus()
        } else if (!composerBar.readOnly) {
            composer.requestFocus()
        }
    }
    // Q10: a key reaches the page only when the field has no focus. Modifiers, Sym and Delete arrive cut to their low byte
    // with a keycap of 0xE000 or more; control characters and Ctrl shortcuts aren't text.
    function typeKey(event) {
        // The search field and composer are inside the page, so their keys come here too (the composer typed letters twice).
        if ((searchObj && searchObj.typing) || composer.focused || composerBar.readOnly) {
            return
        }
        var c = event.unicode
        if (event.keycap >= 0xE000 || event.ctrlPressed || c.length == 0 || c < " " || c == "\u007f") {
            return
        }
        composer.text = composer.text + c
        composer.requestFocus()
        composer.editor.cursorPosition = composer.text.length
    }
    titleBar: ChatTitleBar {
        visibility: page.atEar ? ChromeVisibility.Hidden : ChromeVisibility.Visible
        chat: page.chat
        topicName: page.topicName
        status: ctl.messages && ctl.messages.translating ? qsTr("Translating…") : ctl.status
        secret: page.secret
        members: ctl.groupInfo.participants ? ctl.groupInfo.participants.length : 0
        onTapped: infoAction.showInfo()
        // Only while on top: a second tap during the slide-out popped the last page too.
        onBack: {
            if (nav.top == page) {
                nav.pop()
            }
        }
    }
    // A voice note at the ear blacks out the screen and takes no touch; the title bar hides so the black covers it all.
    Container {
        layout: DockLayout {}
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        Container {
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            layout: StackLayout {
                orientation: LayoutOrientation.TopToBottom
            }
            Container {
                id: searchSlot
                horizontalAlignment: HorizontalAlignment.Fill
            }
            LiveBar {
                jid: page.chat ? page.chat.jid : ""
                onStopTapped: liveActions.stop(id)
            }
            Container {
                id: partSlot
                visible: false
                LiveActions {
                    id: liveActions
                    chat: page.chat
                }
            }
            // The page's own colour is painted here so the picture cards' corner masks (MediaBubble) match what is behind them.
            Container {
                layoutProperties: StackLayoutProperties {
                    spaceQuota: 1
                }
                background: Color.create(nav.pageColor)
                layout: DockLayout {}
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill
                ListView {
                    id: list
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Fill
                    focusPolicy: screenWidth >= 1440 && settings.keyboardScroll ? FocusPolicy.KeyAndTouch : FocusPolicy.Default
                    // No bottomToTop: list.scroll() moves the content the screen's way even in this bottom-to-top list.
                    eventHandlers: KeyboardScroll {
                        list: list
                        on: screenWidth >= 1440 && settings.keyboardScroll
                    }
                    // Called by the C++ cards (menu actions, mention tap, reaction chips).
                    function reply(msg) {
                        ctl.reply(msg)
                        composer.requestFocus()
                    }
                    function copy(text) {
                        ctl.copy(text)
                    }
                    function copyCode(text) {
                        ctl.copy(text)
                        copiedToast.show()
                    }
                    function translate(msg) {
                        if (msg.translated) {
                            page.translateDialog().showOriginal(msg)
                        } else {
                            page.translateDialog().ask(msg)
                        }
                    }
                    function forward(msg) {
                        nav.forwardPick({"chat": page.chat.jid, "id": msg.id})
                    }
                    function edit(msg) {
                        page.unstage()
                        var text = ctl.edit(msg)
                        composer.text = text
                        composer.requestFocus()
                        composer.editor.cursorPosition = text.length
                    }
                    function openQuote(msg) {
                        if (!msg.quoteId) return // a quote from another chat has nothing here to jump to
                        page.jump(msg.quoteId)
                        quoteFlash.target = msg.quoteId
                        quoteFlash.start()
                    }
                    function openPerson(jid, name) {
                        infoAction.showPerson(jid, name)
                    }
                    function react(msg) {
                        page.reactBar().open(msg)
                    }
                    // Comments: the page asks which thread; a request not sent (engine down) toasts at once.
                    // openingId: the post being asked for; its line shows a spinner until the page opens or fails.
                    property string openingId: ""
                    function openComments(id) {
                        if (openingId == id) {
                            return
                        }
                        if (!ctl.openThread(id)) {
                            commentsFailed.show()
                        } else {
                            openingId = id
                        }
                    }
                    function toggleReaction(id, emoji, mine) {
                        page.reactBar().toggle(id, emoji, mine)
                    }
                    function vote(id, options) {
                        engine.request("poll.vote", {"chat": page.chat.jid, "id": id, "options": options})
                    }
                    function showVoters(text) {
                        page.reactBar().say(text)
                    }
                    property string playingId: page.playerObj ? page.playerObj.playingId : ""
                    property string foundId
                    property string loadingId: page.playerObj ? page.playerObj.loadingId : ""
                    property bool paused: page.playerObj ? page.playerObj.paused : false
                    property int posMs: page.playerObj ? page.playerObj.posMs : 0
                    property int durMs: page.playerObj ? page.playerObj.durMs : 0
                    function playVoice(msg) {
                        page.player().toggle(msg.id)
                    }
                    function seekVoice(msg, ms) {
                        page.player().seek(msg.id, ms)
                    }
                    function playedWave(data, bars) {
                        return ctl.playedWave(data, bars)
                    }
                    // The message being fetched, through media.get (answers at once when the file is here). A location and a contact have no file.
                    property string mediaLoadingId: media.loadingId
                    // Fetch progress: 0 until bytes arrive, and its text ("1.2 MB / 23 MB"), for the ring.
                    property real mediaProgress: media.progress
                    property string mediaProgressText: media.progressText
                    // The same for our messages' files being sent, by message id: {progress, text}.
                    property variant mediaUploads: media.uploads
                    property variant joiner: invites // for the cards, which see no context objects
                    function openMedia(msg) {
                        if (msg.media == "location") {
                            maps.choose(msg.lat, msg.lon, msg.place)
                        } else if (msg.media == "contact") {
                            media.importContact(msg.vcard)
                        } else if (mediaUploads[msg.id]) {
                            ctl.deleteForMe(msg.id) // a tap on one being sent cancels it
                        } else if (media.loadingId == msg.id) {
                            media.cancel()
                        } else {
                            page.videoRatio = msg.ratio > 0 ? msg.ratio : 0.75
                            page.videoGif = !!msg.gif
                            media.get(page.chat.jid, msg.id, msg.media)
                        }
                    }
                    function download(msg) {
                        media.get(page.chat.jid, msg.id, msg.media, true)
                    }
                    function liveMenu(msg) {
                        liveActions.open(msg)
                    }
                    function showAlbum(members) {
                        nav.showAlbum(list, members)
                    }
                    function deleteForMe(id) {
                        ctl.deleteForMe(id)
                        deletedToast.show()
                    }
                    function deleteForEveryone(id) {
                        revokeDialog.msgId = id
                        revokeDialog.show()
                    }
                    property variant emojiStyle: nav.emojiStyle
                    property int bodySize: nav.bodySize
                    property int smallSize: nav.smallSize
                    property real textScale: settings.textScale
                    property bool round: settings.round
                    property string quoteTint: settings.theme == 1 ? "#0D000000" : "#14FFFFFF"
                    property string pressColor: nav.pressColor
                    property string inColor: nav.inColor
                    property string outColor: nav.outColor
                    property string outMeta: nav.outMeta
                    property string serviceColor: nav.serviceColor
                    property string pageColor: nav.pageColor
                    dataModel: ctl.messages
                    opacity: 0
                    onTouch: {
                        if (page.aimAt != "") {
                            page.endAim()
                        }
                    }
                    // The model is newest first: the list opens at the newest, and an older page appends at the top without moving rows.
                    layout: StackListLayout {
                        orientation: LayoutOrientation.BottomToTop
                    }
                    bottomPadding: ui.du(1.5)
                    // A new message is followed only when the list was at the beginning; not in a window of history,
                    // whose newer pages insert at index 0.
                    stickToEdgePolicy: (ctl.messages && ctl.messages.window) || page.slidePin ? ListViewStickToEdgePolicy.None
                                                                                             : ListViewStickToEdgePolicy.Beginning
                    // The composer covers what the slide moves below the list.
                    property string slideId: ""
                    // The slide starts once the row's height has held 30 ms (slideSettle): a reused card reports its old height first.
                    property real slideH: 0
                    function slideMeasured(h) {
                        slideGuard.stop()
                        slideH = h
                        slideSettle.start()
                        return true
                    }
                    // The foot of the card above, which drops its tail as the slide starts. Summed until a slide uses it.
                    property real slideLoss: 0
                    property bool slideTail: false
                    function slideLost(h, tail) {
                        slideLoss += h
                        slideTail = tail
                        return true
                    }
                    function slideIn(h) {
                        slideGuard.stop()
                        list.scrollToPosition(ScrollPosition.Beginning, ScrollAnimation.None)
                        list.translationY = h + ui.du(1) - slideLoss
                        slideLoss = 0
                        slideAnim.fromY = list.translationY
                        slideAnim.play()
                        return true
                    }
                    attachedObjects: [
                        FadeTransition {
                            id: revealAnim
                            target: list
                            fromOpacity: 0
                            toOpacity: 1
                            duration: 120
                            onEnded: page.revealing = false
                        },
                        Timer {
                            id: revealGuard
                            interval: 1500
                            singleShot: true
                            // A model still loading has no rows: the list stays hidden so a slow first page isn't seen at the bottom.
                            onTimeout: {
                                if (ctl.messages && ctl.messages.loading) {
                                    revealGuard.start()
                                } else {
                                    page.revealList()
                                }
                            }
                        },
                        TranslateTransition {
                            id: slideAnim
                            target: list
                            toY: 0
                            duration: 110
                            easingCurve: StockCurve.CubicOut
                            // Back to the bottom first: a card that grew while pinned left the list a few pixels off.
                            onEnded: {
                                list.scrollToPosition(ScrollPosition.Beginning, ScrollAnimation.None)
                                page.slidePin = false
                            }
                        },
                        Timer {
                            id: slideSettle
                            interval: 30
                            singleShot: true
                            onTimeout: {
                                if (list.slideId == "") {
                                    return
                                }
                                list.slideId = ""
                                list.slideIn(list.slideH)
                            }
                        },
                        // A new row no card measured (a day header, an unmade card): the list goes to it at once.
                        Timer {
                            id: slideGuard
                            interval: 1000
                            singleShot: true
                            onTimeout: {
                                list.slideId = ""
                                list.slideLoss = 0
                                list.scrollToPosition(ScrollPosition.Beginning, ScrollAnimation.None)
                                page.slidePin = false
                            }
                        },
                        ListScrollStateHandler {
                            id: scrollState
                            onFirstVisibleItemChanged: ctl.nearTop(firstVisibleItem)
                            // Once placed (see settle): the controller starts out not at the bottom.
                            onAtBeginningChanged: {
                                if (page.placed) {
                                    ctl.setAtBottom(atBeginning)
                                }
                            }
                        }
                    ]
                    listItemProvider: MessageCards {
                        id: cardsProvider
                    }
                }
                // ctl.messages is null until the page opens the chat, hence the first test.
                EmptyNote {
                    model: ctl.messages
                    placing: page.listHidden
                }
                // A window of history waiting for its newer page: a spinner at the bottom edge; the padding is the gap (a docked control's margins are ignored).
                Container {
                    horizontalAlignment: HorizontalAlignment.Center
                    verticalAlignment: VerticalAlignment.Bottom
                    bottomPadding: ui.du(1)
                    ActivityIndicator {
                        running: !!ctl.messages && ctl.messages.awaitingNewer && scrollState.atBeginning && !page.listHidden
                        preferredWidth: ui.du(6)
                        preferredHeight: ui.du(6)
                    }
                }
                // Jump buttons: newest message, next unread mention (@), next of our messages with unread reactions (heart);
                // the @ and heart ones exist while their count is above 0.
                // ponytail: far counts entries (~2 screens on 720x720), not pixels; measure pixels if it misfires on tall photo runs.
                Container {
                    id: jumps
                    // Entry 0 is the newest; the first visible item is the lowest on screen.
                    property bool far: scrollState.firstVisibleItem.length > 0 && scrollState.firstVisibleItem[0] > 12
                    // Hidden while the list is out of sight: the aims flip `far` and the button blinked over the spinner.
                    visible: !page.listHidden
                    horizontalAlignment: HorizontalAlignment.Right
                    verticalAlignment: VerticalAlignment.Bottom
                    rightPadding: ui.px(5)
                    bottomPadding: ui.px(5)
                    ControlDelegate {
                        id: heartSlot
                        source: "JumpButton.qml"
                        delegateActive: !!ctl.messages && ctl.reactions > 0
                        visible: delegateActive
                        topMargin: ui.du(1)
                        bottomMargin: 0
                        onControlChanged: {
                            if (control) {
                                control.image = "asset:///images/heart.png"
                                control.count = ctl.reactions
                                control.tapped.connect(page.nextReaction)
                            }
                        }
                    }
                    ControlDelegate {
                        id: atSlot
                        source: "JumpButton.qml"
                        delegateActive: !!ctl.messages && ctl.mentions > 0
                        visible: delegateActive
                        topMargin: ui.du(1)
                        bottomMargin: 0
                        onControlChanged: {
                            if (control) {
                                control.glyph = "@"
                                control.count = ctl.mentions
                                control.tapped.connect(page.nextMention)
                            }
                        }
                    }
                    JumpButton {
                        visible: !!ctl.messages && (ctl.messages.window || jumps.far)
                        image: "asset:///images/bottom.png"
                        onTapped: {
                            ctl.messages.toLiveEnd()
                            list.scrollToPosition(ScrollPosition.Beginning, ScrollAnimation.Default)
                            page.startAim("bottom", "")
                        }
                    }
                }
            }
            Container {
                id: reactSlot
                horizontalAlignment: HorizontalAlignment.Fill
            }
            MentionBar {
                id: mentionBar
                people: page.chat && page.chat.kind == 1 && ctl.groupInfo.participants ? ctl.groupInfo.participants : []
                field: composer
            }
            ReplyBar {
                name: ctl.replyName
                quote: ctl.replyText
                editing: ctl.editing
                onCancelled: {
                    if (ctl.editing) {
                        composer.text = ""
                    }
                    ctl.cancelReply()
                }
            }
            Container {
                id: stagedSlot
                horizontalAlignment: HorizontalAlignment.Fill
            }
            // Typing while recording leaves it alone; Send finishes it first.
            RecordingBar {
                visible: page.recording
                clock: page.recorderObj ? page.recorderObj.clock : ""
            }
            ControlDelegate {
                id: pickerSlot
                source: "EmojiPicker.qml"
                delegateActive: false
                visible: page.picking
                horizontalAlignment: HorizontalAlignment.Fill
                onControlChanged: {
                    if (control) {
                        control.picked.connect(page.picked)
                        control.stickers.connect(page.openStickers)
                    }
                }
            }
            Composer {
                id: composerBar
                mic: page.mic
                recording: page.recording
                // A channel, or a secret chat that can't take a message: pending or closed.
                readOnly: page.chat ? page.chat.kind == 3 || page.secret == 1 || page.secret == 3 || page.notJoined : false
                join: page.notJoined
                onJoinTapped: engine.request("group.join", {"chat": page.chat.jid})
                notice: page.secret == 1 ? qsTr("Waiting for %1 to get online…").arg(page.chat ? (chats.revision >= 0 && chats.chat(page.chat.jid).name) || page.chat.name : "")
                      : page.secret == 3 ? qsTr("Secret chat cancelled") : ""
                onEmoji: page.picking = !page.picking
                onDiscard: page.recorder().discard()
                onAttach: attachPicker.open()
                onSend: page.mic ? page.recorder().start() : page.recording ? page.recorder().finish() : page.send()
                // Off, Enter is a new line: the key still submits, so the field keeps its focus.
                onSubmitted: settings.enterSends ? page.send() : composer.editor.insertPlainText("\n")
                // The field's text notifies only when committed, so mic follows this.
                onChanging: {
                    page.typed = /\S/.test(text)
                    mentionBar.find(text)
                    ctl.composing(text)
                }
                onMenu: page.openActionMenu()
                // The field has the focus, so a swipe moves its cursor; with nothing typed, up and down swipes scroll the messages.
                eventHandlers: TrackpadScroll {
                    list: list
                    bottomToTop: true
                    on: !page.typed
                }
                channel: page.chat ? page.chat.kind == 3 : false
                muted: page.chat ? chats.revision >= 0 && !!chats.chat(page.chat.jid).muted : false
                discuss: !!discussInfo.info.jid
                onDiscussTapped: nav.openGroup(discussInfo.info.jid, discussInfo.info.name, "", "")
                onSearchTapped: page.searchBar().open()
                // On for good, or off; the chat list's menu has the timed mutes.
                onMuteTapped: engine.request("chat.set", {"chat": page.chat.jid, "mute": muted ? 0 : -1})
            }
        }
        Container {
            visible: page.atEar
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            background: Color.Black
            onTouch: {}
        }
    }
}
