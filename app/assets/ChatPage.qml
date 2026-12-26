import bb.cascades 1.4
import bb.system 1.2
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
    property variant composer: input.composer
    // The Classic's Call key (main.qml) does what the title bar's call button does.
    property bool canCall: title.canCall
    function placeCall() {
        title.placeCall()
    }
    // openActionMenu() still opens the ⋮ menu with the bar hidden.
    actionBarVisibility: ChromeVisibility.Hidden
    paneProperties: NavigationPaneProperties {
        // The Classic's Back key: in the Hub card a pop left an empty, black pane (backFrom closes the card there).
        backButton: ActionItem {
            onTriggered: {
                if (input.picking) {
                    input.picking = false
                } else {
                    nav.backFrom(page)
                }
            }
        }
    }
    // A secret chat's state: 0 none, 1 pending, 2 ready, 3 closed.
    property int secret: page.chat ? (chats.revision >= 0 && chats.chat(page.chat.jid).secret) || page.chat.secret || 0 : 0
    property string failedCmd: engine.freshFailure.cmd || ""
    onFailedCmdChanged: {
        if (failedCmd == "msg.delete") {
            deleteFailed.show()
        } else if (failedCmd == "voice.play") {
            if (playerObj) playerObj.fail(engine.failure.code)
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
        if (input.readOnly || composer.text != "" || ctl.editing || ctl.quoteId() != "") {
            return
        }
        composer.text = text
        composer.editor.cursorPosition = text.length
        if (reply.id) ctl.reply(reply)
    }
    // The draft is kept at the pop and when backgrounded: an app closed from the background never pops.
    function keepDraft() {
        if (!input.readOnly) ctl.saveDraft(composer.text)
    }
    function leaving() {
        keepDraft()
    }
    onChatChanged: {
        ctl.draftFound.connect(page.fillDraft) // before open(), which asks for it
        ctl.minimised.connect(page.keepDraft)
        ctl.open(chat, topic, thread)
        list.opened()
        if (!chat.secret && thread == "") addAction(pinnedAction, ActionBarPlacement.InOverflow)
        if (!chat.secret) addAction(translateAction, ActionBarPlacement.InOverflow)
        if (chat.kind != 2) addAction(infoAction, ActionBarPlacement.InOverflow)
        if (chat.kind == 1 && thread == "") addAction(pollAction, ActionBarPlacement.InOverflow)
        if (chat.secret) addAction(timerAction, ActionBarPlacement.InOverflow)
        // notJoined's test is repeated: that binding may lag chat here.
        if (chat.kind != 3 && !(chat.kind == 1 && thread == "" && !chats.chat(chat.jid).jid)) addAction(locationAction, ActionBarPlacement.InOverflow)
        ctl.messages.itemAdded.connect(list.added)
        ctl.messages.newestComing.connect(list.coming)
        ctl.messages.loadingChanged.connect(list.loaded)
        ctl.messages.revealed.connect(list.revealDone)
        ctl.messages.translateStalled.connect(page.translateStalled)
        ctl.mentionsChanged.connect(page.jumpCounts)
        ctl.unreadFound.connect(list.jump)
        if (chat.kind == 3) discussInfo.ask(chat.jid)
        ctl.threadFound.connect(page.commentsFound)
        ctl.threadFailed.connect(commentsFailed.show)
        ctl.threadFailed.connect(page.commentsOver)
        media.ready.connect(page.mediaReady)
        media.failed.connect(page.mediaFailure)
        media.openFailed.connect(mediaFailed.show)
        media.saved.connect(savedToast.show)
        media.pictureEdited.connect(input.edited)
        media.prepared.connect(input.prepared)
    }
    attachedObjects: [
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
        // A photo opens in our viewer (nav.showPhoto); other files go to the system.
        MediaOpener {
            id: media
            link: engine
        },
        // ActionItem has no visible: actions are added per chat kind.
        InfoAction {
            id: infoAction
            title: nav.inHub ? qsTr("Open in Tengram")
                 : !page.chat ? "" : page.chat.kind == 0 ? (page.chat.bot ? qsTranslate("ContactInfoPage", "Bot info") : qsTr("Contact info")) : page.chat.kind == 3 ? qsTr("Channel info") : qsTr("Group info")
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
                ctl.forcedReplySent()
                ctl.cancelReply()
                list.followOwn = true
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
    property variant playerObj
    property bool atEar: page.playerObj ? page.playerObj.covered : false
    property variant searchObj
    property variant reactObj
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
    function openFiles(paths) {
        input.openFiles(paths)
    }
    function share(path, text) {
        input.share(path, text)
    }
    // A start link (main.qml's openBot), and a bot's switch inline into this chat.
    function armStart(param, now) { ctl.armStart(param, now) }
    function putText(text) { input.putText(text) }
    function nextReaction() { ctl.nextReaction() }
    function nextMention() { ctl.nextMention() }
    // Assigned, not bound: the delegates are made late.
    function jumpCounts() {
        if (heartSlot.control) { heartSlot.control.count = ctl.reactions }
        if (atSlot.control) { atSlot.control.count = ctl.mentions }
    }
    function jump(id) {
        list.jump(id)
    }
    function mediaFailure(saving) { if (saving) { saveFailed.show() } else { mediaFailed.show() } }
    function mediaReady(msgId, kind, path) {
        if (kind == "photo") {
            nav.showPhoto(path)
        } else if (kind == "video") {
            nav.showVideo(path, list.videoRatio, list.videoGif)
        } else if (!media.openFile(path)) {
            mediaFailed.show()
        }
    }
    // Every key goes through the input method (auto-capitals, Alt, Shift), which a KeyListener bypasses.
    // The Passport with keyboard scrolling focuses the list instead; typeKey still reaches the composer.
    function focusComposer() {
        if (screenWidth >= 1440 && settings.keyboardScroll) {
            list.requestFocus()
        } else if (!input.readOnly) {
            composer.requestFocus()
        }
    }
    // Q10: a key reaches the page only when the field has no focus. Modifiers, Sym and Delete arrive cut to their low byte
    // with a keycap of 0xE000 or more; control characters and Ctrl shortcuts aren't text.
    function typeKey(event) {
        // The search field and composer are inside the page, so their keys come here too (the composer typed letters twice).
        if ((searchObj && searchObj.typing) || input.searchTyping() || (reactObj && reactObj.searchTyping()) || composer.focused || input.readOnly) {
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
        id: title
        visibility: page.atEar ? ChromeVisibility.Hidden : ChromeVisibility.Visible
        chat: page.chat
        topicName: page.topicName
        status: ctl.messages && ctl.messages.translating ? qsTr("Translating…") : ctl.status
        secret: page.secret
        members: ctl.groupInfo.participants ? ctl.groupInfo.participants.length : 0
        onTapped: infoAction.showInfo()
        onBack: nav.backFrom(page)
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
                BotActions {
                    id: bots
                    chat: page.chat
                    chatCtl: ctl
                    messages: list
                    inputArea: input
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
                MessageList {
                    id: list
                    chatCtl: ctl
                    watchMentions: nav.top == page && engine.fullscreen && engine.connected && ctl.mentions > 0
                    jid: page.chat ? page.chat.jid : ""
                    opener: media
                    voice: page.playerObj
                    onReplyRequested: composer.requestFocus()
                    onCopied: copiedToast.show()
                    onTranslateRequested: {
                        if (msg.translated) {
                            page.translateDialog().showOriginal(msg)
                        } else {
                            page.translateDialog().ask(msg)
                        }
                    }
                    onEditRequested: {
                        input.unstage()
                        var text = ctl.edit(msg)
                        composer.text = text
                        composer.requestFocus()
                        composer.editor.cursorPosition = text.length
                    }
                    onPersonRequested: infoAction.showPerson(person, name)
                    onReactRequested: page.reactBar().open(msg)
                    onCommentsNotSent: commentsFailed.show()
                    onReactionToggled: page.reactBar().toggle(id, emoji, mine)
                    onVotersRequested: page.reactBar().say(text)
                    onVoiceToggled: page.player().toggle(id)
                    onVoiceSought: page.player().seek(id, ms)
                    onLiveMenuRequested: liveActions.open(msg)
                    onButtonPressed: bots.press(msg, row, col)
                    onCommandTapped: bots.command(command, bot)
                    onDeleted: deletedToast.show()
                    onRevokeRequested: {
                        revokeDialog.msgId = id
                        revokeDialog.show()
                    }
                }
                // ctl.messages is null until the page opens the chat, hence the first test.
                EmptyNote {
                    model: ctl.messages
                    placing: list.listHidden
                    about: ctl.bot.desc || ""
                }
                // A window of history waiting for its newer page: a spinner at the bottom edge; the padding is the gap (a docked control's margins are ignored).
                Container {
                    horizontalAlignment: HorizontalAlignment.Center
                    verticalAlignment: VerticalAlignment.Bottom
                    bottomPadding: ui.du(1)
                    ActivityIndicator {
                        running: !!ctl.messages && ctl.messages.awaitingNewer && list.scrollHandler.atBeginning && !list.listHidden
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
                    property bool far: list.scrollHandler.firstVisibleItem.length > 0 && list.scrollHandler.firstVisibleItem[0] > 12
                    // Hidden while the list is out of sight: the aims flip `far` and the button blinked over the spinner.
                    visible: !list.listHidden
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
                            list.startAim("bottom", "")
                        }
                    }
                }
            }
            Container {
                id: reactSlot
                horizontalAlignment: HorizontalAlignment.Fill
            }
            ChatInput {
                id: input
                chat: page.chat
                chatCtl: ctl
                opener: media
                messages: list
                topic: page.topic
                thread: page.thread
                secret: page.secret
                notJoined: page.notJoined
                discussion: discussInfo
                onOffline: notSent.show()
                onKeyPressed: bots.key(row, col, text, kind, arg)
                onMenu: page.openActionMenu()
                onSearch: page.searchBar().open()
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
