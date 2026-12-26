import bb.cascades 1.4
import bb.cascades.pickers 1.0
import tengram 1.0

// The chat's input area: composing and sending a message, below the reaction bar.
Container {
    id: input
    property variant chat
    property variant chatCtl
    property variant opener
    property variant messages
    property int topic
    property string thread
    property int secret
    property bool notJoined
    property variant discussion
    property variant composer: composerBar.field
    property alias readOnly: composerBar.readOnly
    signal offline()
    signal menu()
    signal search()
    // A bot's reply keyboard: a button pressed (the page's BotActions acts), arg as the `keyboard` event gives it.
    signal keyPressed(int row, int col, string text, string kind, string arg)
    // A command of the command list: sent at once. Typed as "/cmd" it takes the composer's place (cleared) and its reply; listed
    // by the / key over other text it leaves both alone.
    function sendCommand(text) {
        var typed = /^\/[A-Za-z0-9_]*$/.test(composer.text)
        messages.followOwn = true
        if (!chatCtl.sendPlain(text, typed ? chatCtl.quoteId() : "")) {
            messages.followOwn = false
            input.offline()
            return
        }
        if (typed) {
            composer.text = ""
            chatCtl.forcedReplySent()
            chatCtl.cancelReply()
        }
    }
    // A bot's switch inline: "@bot query" in the composer.
    function putText(text) {
        composer.text = text
        composer.requestFocus()
        composer.editor.cursorPosition = text.length
    }
    horizontalAlignment: HorizontalAlignment.Fill
    property bool picking: false
    property string staged: ""
    property variant stagedInfo: ({})
    // The PNG a staged JPEG was made from ("" for none): Send as file sends it instead.
    property string stagedPng: ""
    property bool stagedJpeg: stagedPng == "" && /\.jpe?g$/i.test(staged)
    // A staged file is made ready on a worker (opener.prepare): its ticket until prepared() (0 then), and its photo info for media.send.
    property int stageTicket: 0
    property variant stagedPhoto: ({})
    // Send pressed while the file was being made ready: it goes once prepared() comes, if the caption, reply and file mode are still
    // those it was pressed with; a new file, unstage or another chat drop it.
    property bool sendWhenReady: false
    property string pendingText: ""
    property string pendingQuote: ""
    property bool pendingAsFile: false
    property bool pendingOnce: false
    // Telegram takes view-once photos and videos only in a person's chat: not a secret one, a bot's or Saved Messages.
    property bool onceChat: !!chat && chat.kind == 0 && !chat.secret && secret == 0 && !(chatCtl && chatCtl.bot.bot) && String(chat.jid) != String(engine.link.me)
    onChatChanged: sendWhenReady = false
    onTopicChanged: sendWhenReady = false
    onThreadChanged: sendWhenReady = false
    attachedObjects: [
        FilePicker {
            id: attachPicker
            type: FileType.Picture | FileType.Video | FileType.Music | FileType.Document | FileType.Other
            mode: FilePickerMode.PickerMultiple
            title: qsTr("Attach")
            onFileSelected: selectedFiles.length > 1 ? input.openFiles(selectedFiles) : input.stage(selectedFiles[0])
        },
        // Each sits in a hidden Container: a definition's root must be a Cascades BaseObject, which MediaPlayer and AudioRecorder aren't.
        ComponentDefinition {
            id: recorderDef
            Container {
                property alias part: voiceRecorder
                visible: false
                attachedObjects: Recorder {
                    id: voiceRecorder
                    chatCtl: input.chatCtl
                    onFailed: input.offline()
                }
            }
        },
        ComponentDefinition {
            id: stagedDef
            StagedBar {
                info: input.stagedInfo
                canFile: input.stagedPng != "" || input.stagedJpeg
                canEdit: input.stagedPng != "" || /\.(jpe?g|png|gif|bmp|mp4|3gp|mov)$/i.test(input.staged)
                canOnce: input.onceChat && /\.(jpe?g|png|mp4|3gp|mov)$/i.test(input.staged)
                onEdit: input.opener.editPicture(input.stagedPng != "" ? input.stagedPng : input.staged)
                onCancelled: input.unstage()
            }
        },
        ComponentDefinition {
            id: filesDef
            source: "SendFilesPage.qml"
        },
        ComponentDefinition {
            id: stickersDef
            source: "StickersPage.qml"
        }
    ]
    onPickingChanged: {
        if (!picking) {
            if (pickerSlot.control) {
                pickerSlot.control.endSearch()
            }
            return
        }
        if (!pickerSlot.delegateActive) {
            pickerSlot.delegateActive = true
        }
        emojis.refresh()
    }
    function focusField() {
        composer.requestFocus()
    }
    // The panel's search field has the keys (ChatPage.typeKey).
    function searchTyping() {
        return picking && !!pickerSlot.control && pickerSlot.control.typing
    }
    // Keeps the field focused so the Q10 keyboard still types into it.
    function picked(emoji) {
        composer.editor.insertPlainText(emoji)
        emojis.use(emoji)
        composer.requestFocus()
    }
    property variant recorderObj
    property variant stagedObj
    property variant filesPage
    function recorder() {
        if (!recorderObj) {
            var holder = recorderDef.createObject()
            recorderSlot.add(holder)
            var r = holder.part
            chatCtl.voiceCancelled.connect(r.dropped)
            recorderObj = r
        }
        return recorderObj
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
        if (staged != "" && stageTicket != 0) {
            sendWhenReady = true
            pendingText = composer.text
            pendingQuote = chatCtl.quoteId()
            pendingAsFile = stagedBar().asFile
            pendingOnce = stagedBar().once
            return
        }
        var editing = chatCtl.editing
        // A text's row is added inside ctl.send, so followOwn is set before; a staged file's row comes later, so after.
        var plain = staged == ""
        var followed = messages.followOwn
        if (plain) {
            messages.followOwn = !editing
        }
        if (!(plain ? chatCtl.send(composer.text, mentionBar.take(composer.text), true) : input.sendStaged(text))) {
            messages.followOwn = followed
            input.offline()
            return
        }
        composer.text = ""
        input.picking = false
        input.unstage()
        chatCtl.forcedReplySent() // a text's send did it already; a staged file's not
        chatCtl.cancelReply()
        if (!plain) {
            messages.followOwn = !editing
        }
    }
    // media.send arguments for one file, minus chat, topic, quote and caption. info: the photo info prepare() gave.
    function fileArgs(path, png, asFile, info) {
        var args = {"path": asFile && png != "" ? png : path}
        if (asFile && png == "") {
            args.file = true
        }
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
            var poster = opener.videoPoster()
            if (poster) {
                args.thumb = poster
            }
        }
        return args
    }
    function sendStaged(text) {
        // From a window of history our row would be dropped: go to the newest first.
        chatCtl.messages.toLiveEnd()
        var asFile = input.stagedBar().asFile && (stagedPng != "" || stagedJpeg)
        var args = fileArgs(staged, stagedPng, asFile, stagedPhoto)
        args.chat = chat.jid
        if (input.stagedBar().once) {
            args.once = true
        }
        if (topic) {
            args.topic = topic
        }
        if (thread != "") {
            args.thread = thread
        }
        if (chatCtl.quoteId()) {
            args.quote = chatCtl.quoteId()
        }
        if (text) {
            args.caption = text
        }
        return engine.request("media.send", args)
    }
    // items are {path, png, info}. Class 0 photo/video, 1 audio, 2 document: with group, each class goes as albums of at most 10,
    // classes in order of first appearance; without it, one message each. once: every photo and video goes view-once, one message
    // each (an album can't be). The first request carries topic, quote and caption.
    function sendFiles(items, group, asFile, caption, once) {
        if (items.length == 0) {
            return
        }
        chatCtl.messages.toLiveEnd()
        var sends = []
        var order = []
        for (var i = 0; i < items.length; i++) {
            var audio = /\.(mp3|m4a|aac|amr|ogg|wav)$/i.test(items[i].path)
            var kind = !asFile && items[i].info.picture ? 0 : !asFile && audio ? 1 : 2
            var args = fileArgs(items[i].path, items[i].png, asFile, items[i].photo)
            if (once && kind == 0) {
                args.once = true
            }
            sends.push({"kind": kind, "item": i, "args": args})
            if (order.indexOf(kind) < 0) {
                order.push(kind)
            }
        }
        var chunks = []
        if (!group || once) {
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
        var quote = chatCtl.quoteId()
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
                // The chunks that went are not sent again by the next Send: their files leave the page, with the caption and reply.
                if (r > 0 && filesPage && nav.top == filesPage) {
                    var went = []
                    for (var w = 0; w < r; w++) {
                        for (var x = 0; x < chunks[w].length; x++) {
                            went.push(chunks[w][x].item)
                        }
                    }
                    filesPage.sent(went)
                    chatCtl.cancelReply()
                }
                input.offline()
                return
            }
        }
        composer.text = ""
        chatCtl.forcedReplySent()
        chatCtl.cancelReply()
        messages.followOwn = true
        if (filesPage && nav.top == filesPage) {
            nav.pop()
        }
        filesPage = null
    }
    function edited(path) {
        if (filesPage && nav.top == filesPage) {
            filesPage.edited(path)
        } else {
            var once = stagedBar().once // the edited photo stays view-once
            stage(path)
            stagedBar().once = once
        }
    }
    function openFiles(paths) {
        if (paths.length == 1) {
            stage(paths[0])
        } else if (paths.length > 1) {
            var files = filesDef.createObject()
            files.media = opener
            files.caption = composer.text
            files.canOnce = onceChat
            files.paths = paths
            files.send.connect(input.sendFiles)
            filesPage = files
            nav.push(files)
        }
    }
    function openStickers() {
        var stickers = stickersDef.createObject()
        stickers.picked.connect(input.sendSticker)
        nav.push(stickers)
    }
    // A request that did not go out leaves the pages open.
    function sendSticker(file) {
        chatCtl.messages.toLiveEnd()
        var args = {"chat": chat.jid, "file": file}
        if (topic) {
            args.topic = topic
        }
        if (thread != "") {
            args.thread = thread
        }
        if (chatCtl.quoteId()) {
            args.quote = chatCtl.quoteId()
        }
        if (!engine.request("sticker.send", args)) {
            input.offline()
            return
        }
        chatCtl.forcedReplySent()
        chatCtl.cancelReply()
        messages.followOwn = true
        nav.pop()
        input.picking = false
    }
    // The bar shows the file at once; prepared() puts in what the worker made: a PNG as a JPEG (the engine sends a .png as a file),
    // the original in stagedPng, its size, thumbnail and photo info. An unreadable file goes again.
    // The picker can't say which tab a file came from, so every PNG is converted.
    function stage(path) {
        unstage()
        staged = path
        stagedInfo = {"name": path.substring(path.lastIndexOf("/") + 1)}
        input.stagedBar().asFile = false
        input.stagedBar().once = false
        stageTicket = opener.prepare(path, false)
        composer.requestFocus()
    }
    function prepared(ticket, item) {
        if (filesPage && nav.top == filesPage) {
            filesPage.prepared(ticket, item)
        }
        if (ticket != stageTicket) {
            return
        }
        stageTicket = 0
        if (!item.path) {
            unstage()
            return
        }
        staged = item.path
        stagedPng = item.png
        stagedInfo = item.info
        stagedPhoto = item.photo
        if (sendWhenReady) {
            sendWhenReady = false
            if (pendingText == composer.text && pendingQuote == chatCtl.quoteId() && pendingAsFile == input.stagedBar().asFile
                    && pendingOnce == input.stagedBar().once) {
                send()
            }
        }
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
        if (stageTicket != 0) {
            opener.dropPrepared(stageTicket)
            stageTicket = 0
        }
        sendWhenReady = false
        staged = ""
        stagedPng = ""
        stagedInfo = {}
        stagedPhoto = {}
    }
    Container {
        id: recorderSlot
        visible: false
    }
    CommandBar {
        id: commandBar
        commands: input.chatCtl && input.chatCtl.bot.commands ? input.chatCtl.bot.commands : []
        group: input.chat ? input.chat.kind == 1 : false
        onPicked: input.sendCommand(text)
    }
    InlineResults {
        id: inlineResults
        chatCtl: input.chatCtl
        onSending: input.messages.followOwn = true
        onSent: input.composer.text = ""
        onFailed: {
            input.messages.followOwn = false
            input.offline()
        }
    }
    MentionBar {
        id: mentionBar
        people: input.chat && input.chat.kind == 1 && input.chatCtl.groupInfo.participants ? input.chatCtl.groupInfo.participants : []
        bots: input.chatCtl ? input.chatCtl.recentBots : []
        field: input.composer
    }
    EmojiBar {
        id: emojiBar
        field: input.composer
    }
    ReplyBar {
        name: input.chatCtl ? input.chatCtl.replyName : ""
        quote: input.chatCtl ? input.chatCtl.replyText : ""
        editing: input.chatCtl ? input.chatCtl.editing : false
        onCancelled: {
            if (input.chatCtl.editing) {
                input.composer.text = ""
            }
            input.chatCtl.cancelReply()
        }
    }
    Container {
        id: stagedSlot
        horizontalAlignment: HorizontalAlignment.Fill
    }
    // Typing while recording leaves it alone; Send finishes it first.
    RecordingBar {
        visible: input.recording
        clock: input.recorderObj ? input.recorderObj.clock : ""
    }
    ControlDelegate {
        id: pickerSlot
        source: "EmojiPicker.qml"
        delegateActive: false
        visible: input.picking
        horizontalAlignment: HorizontalAlignment.Fill
        onControlChanged: {
            if (control) {
                control.picked.connect(input.picked)
                control.stickers.connect(input.openStickers)
                control.searchClosed.connect(input.focusField)
            }
        }
    }
    ReplyKeyboard {
        id: replyKeys
        chatCtl: input.chatCtl
        covered: input.picking
        onOpened: input.picking = false
        onPressed: input.keyPressed(row, col, text, kind, arg)
    }
    Composer {
        id: composerBar
        mic: input.mic
        recording: input.recording
        // A channel, or a secret chat that can't take a message: pending or closed.
        readOnly: input.chat ? input.chat.kind == 3 || input.secret == 1 || input.secret == 3 || input.notJoined || start : false
        join: input.notJoined
        onJoinTapped: engine.request("group.join", {"chat": input.chat.jid})
        start: !!input.chatCtl && input.chatCtl.startShown
        startText: !!input.chatCtl && input.chatCtl.bot.blocked ? qsTr("Restart") : qsTr("Start")
        onStartTapped: {
            input.messages.followOwn = true
            input.chatCtl.startBot()
        }
        commands: !!input.chatCtl && !!input.chatCtl.bot.bot && !!input.chatCtl.bot.commands && input.chatCtl.bot.commands.length > 0
        // "/" in an empty composer (the list follows it); over text, the whole list and the text untouched.
        onSlashTapped: input.composer.text == "" ? input.putText("/") : commandBar.showAll()
        keys: replyKeys.hasKeys
        keysShown: replyKeys.visible
        onKeysTapped: replyKeys.toggle()
        hint: input.chatCtl ? input.chatCtl.botHint : ""
        notice: input.secret == 1 ? qsTr("Waiting for %1 to get online…").arg(input.chat ? (chats.revision >= 0 && chats.chat(input.chat.jid).name) || input.chat.name : "")
              : input.secret == 3 ? qsTr("Secret chat cancelled") : ""
        onEmoji: input.picking = !input.picking
        onDiscard: input.recorder().discard()
        onAttach: attachPicker.open()
        onSend: input.mic ? input.recorder().start() : input.recording ? input.recorder().finish() : inlineResults.sendPreview() || input.send()
        // Off, Enter is a new line: the key still submits, so the field keeps its focus.
        // A previewed GIF goes on Enter whatever the setting: the text is the bot's query, not a message.
        // The emoji row's first goes in on Enter too, as its light says.
        onSubmitted: emojiBar.takeFirst() || inlineResults.sendPreview() || (settings.enterSends ? input.send() : input.composer.editor.insertPlainText("\n"))
        // The field's text notifies only when committed, so mic follows this.
        onChanging: {
            input.typed = /\S/.test(text)
            mentionBar.find(text)
            emojiBar.find(text)
            commandBar.find(input.chatCtl.editing ? "" : text)
            input.chatCtl.inlineText(mentionBar.leads(text) ? "" : text)
            input.chatCtl.composing(text)
        }
        onMenu: input.menu()
        // The field has the focus, so a swipe moves its cursor; with nothing typed, up and down swipes scroll the messages.
        eventHandlers: TrackpadScroll {
            list: input.messages
            bottomToTop: true
            on: !input.typed
        }
        channel: input.chat ? input.chat.kind == 3 : false
        muted: input.chat ? chats.revision >= 0 && !!chats.chat(input.chat.jid).muted : false
        discuss: !!(input.discussion && input.discussion.info.jid)
        onDiscussTapped: nav.openGroup(input.discussion.info.jid, input.discussion.info.name, "", "")
        onSearchTapped: input.search()
        // On for good, or off; the chat list's menu has the timed mutes.
        onMuteTapped: engine.request("chat.set", {"chat": input.chat.jid, "mute": muted ? 0 : -1})
    }
}
