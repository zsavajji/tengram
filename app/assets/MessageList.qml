import bb.cascades 1.4
import tengram 1.0

// The messages of one chat: scrolling, aiming, the slide of a new message, the reveal and jumping to a message.
ListView {
    id: list
    property variant chatCtl
    property string jid
    property variant opener
    property variant voice
    property alias scrollHandler: scrollState
    property bool watchMentions: false
    property bool checkMentions: watchMentions && placed && !listHidden && !slidePin && aimAt == ""
    onCheckMentionsChanged: if (checkMentions) mentionTimer.start()
    signal replyRequested()
    signal copied()
    signal translateRequested(variant msg)
    signal editRequested(variant msg)
    signal personRequested(string person, string name)
    signal reactRequested(variant msg)
    signal commentsNotSent()
    signal reactionToggled(string id, string emoji, bool mine)
    signal votersRequested(string text)
    signal voiceToggled(string id)
    signal voiceSought(string id, variant ms)
    signal liveMenuRequested(variant msg)
    signal deleted()
    signal revokeRequested(string id)
    // A bot's inline button (KeyboardBubble) and a /command tapped in a message (MessageCard::onLink).
    signal buttonPressed(variant msg, int row, int col)
    signal commandTapped(string command, string bot)
    // Set by a send until our row goes in at the bottom.
    property bool followOwn: false
    // coming() unpins the list so a new message at the bottom lands below the screen and slides in.
    // Not in a window of history nor over another aim.
    property bool slidePin: false
    function coming() {
        var inWindow = list.chatCtl.messages && list.chatCtl.messages.window
        if (list.placed && scrollState.atBeginning && !inWindow && (aimAt == "" || aimAt == "bottom")) {
            slideAnim.stop()
            list.translationY = 0
            slidePin = true
            slideGuard.start()
        }
    }
    function added(indexPath) {
        if (indexPath[0] != 0) {
            return
        }
        if (slidePin) {
            followOwn = false
            list.slideId = list.chatCtl.messages.idAt(indexPath[0])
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
            var i = aimAt == "unread" ? list.chatCtl.messages.unreadEntry() : list.chatCtl.messages.reveal(aimId)
            console.log("chat: aim " + aimAt + " at entry " + i + " of " + list.chatCtl.messages.childCount([]))
            if (i >= 0) {
                list.scrollToItem([i], ScrollAnimation.None)
            }
        }
    }
    function endAim() {
        reaim.stop()
        if (aimAt != "" && aimAt != "bottom" && !list.placed) {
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
    function opened() {
        revealGuard.start()
    }
    // A list exactly at its edge keeps the divider in view when rows are appended, so it is moved a few pixels off first;
    // a run shorter than the screen ends at the bottom.
    function releaseUnread() {
        console.log("chat: release, atBeginning " + scrollState.atBeginning + ", atEnd " + scrollState.atEnd)
        if (scrollState.atBeginning) {
            list.chatCtl.messages.releaseOlder()
            startAim("bottom", "")
        } else {
            list.scroll(4, ScrollAnimation.None)
            release.start()
        }
    }
    function jump(id) {
        list.foundId = id
        if (list.chatCtl.messages.loading) {
            list.jumpPending = id
            return
        }
        var i = list.chatCtl.messages.reveal(id)
        if (i >= 0) {
            list.scrollToItem([i], ScrollAnimation.None)
            startAim("item", id)
        } else if (i == -2 || list.chatCtl.messages.loading) {
            // chats.db is asked (revealDone follows), or a window of history opens at the message (loaded() jumps once it arrives).
            list.jumpPending = id
        } else {
            revealList()
        }
    }
    property string jumpPending: ""
    // The model has looked for a message reveal() didn't have: the jump waiting for it goes on (a newer jump replaced an older one).
    function revealDone(id) {
        if (list.jumpPending == id && !list.chatCtl.messages.loading) {
            list.jumpPending = ""
            list.jump(id)
        }
    }
    property bool firstLoaded: false
    // True once settle has reported the list's place: before that atBeginningChanged may mark the chat read at once.
    property bool placed: false
    function loaded() {
        if (list.chatCtl.messages.loading) {
            return
        }
        var first = !list.firstLoaded
        list.firstLoaded = true
        if (list.jumpPending != "") {
            var id = list.jumpPending
            list.jumpPending = ""
            list.jump(id)
        } else {
            var u = list.chatCtl.messages.unreadEntry()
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
        list.chatCtl.reply(msg)
        list.replyRequested()
    }
    function copy(text) {
        list.chatCtl.copy(text)
    }
    function copyCode(text) {
        list.chatCtl.copy(text)
        list.copied()
    }
    function translate(msg) {
        list.translateRequested(msg)
    }
    function forward(msg) {
        nav.forwardPick({"chat": list.jid, "id": msg.id})
    }
    function showReactors(id) {
        nav.showReactions(list.jid, id)
    }
    function showInfo(id) {
        nav.showReactions(list.jid, id, true)
    }
    function edit(msg) {
        list.editRequested(msg)
    }
    function openQuote(msg) {
        if (!msg.quoteId) return // a quote from another chat has nothing here to jump to
        list.jump(msg.quoteId)
        quoteFlash.target = msg.quoteId
        quoteFlash.start()
    }
    function openPerson(jid, name) {
        list.personRequested(jid, name)
    }
    function react(msg) {
        list.reactRequested(msg)
    }
    // Comments: the page asks which thread; a request not sent (engine down) toasts at once.
    // openingId: the post being asked for; its line shows a spinner until the page opens or fails.
    property string openingId: ""
    function openComments(id) {
        if (openingId == id) {
            return
        }
        if (!list.chatCtl.openThread(id)) {
            list.commentsNotSent()
        } else {
            openingId = id
        }
    }
    function toggleReaction(id, emoji, mine) {
        list.reactionToggled(id, emoji, mine)
    }
    function pressButton(msg, row, col) {
        list.buttonPressed(msg, row, col)
    }
    // bot: in a group, the username of the bot that sent the message ("" none).
    function sendCommand(command, bot) {
        list.commandTapped(command, bot)
    }
    // The inline button whose answer is awaited, "<id>:<row>:<col>": its spinner.
    property string pressingKey: list.chatCtl ? list.chatCtl.pressing : ""
    function vote(id, options) {
        engine.request("poll.vote", {"chat": list.jid, "id": id, "options": options})
    }
    function showVoters(text) {
        list.votersRequested(text)
    }
    property string playingId: list.voice ? list.voice.playingId : ""
    property string foundId
    property string loadingId: list.voice ? list.voice.loadingId : ""
    property bool paused: list.voice ? list.voice.paused : false
    property int posMs: list.voice ? list.voice.posMs : 0
    property int durMs: list.voice ? list.voice.durMs : 0
    function playVoice(msg) { list.voiceToggled(msg.id) }
    function seekVoice(msg, ms) { list.voiceSought(msg.id, ms) }
    function playedWave(data, bars) { return list.chatCtl.playedWave(data, bars) }
    // The message being fetched, through media.get (answers at once when the file is here). A location and a contact have no file.
    property string mediaLoadingId: list.opener ? list.opener.loadingId : ""
    // Fetch progress: 0 until bytes arrive, and its text ("1.2 MB / 23 MB"), for the ring.
    property real mediaProgress: list.opener ? list.opener.progress : 0
    property string mediaProgressText: list.opener ? list.opener.progressText : ""
    // The same for our messages' files being sent, by message id: {progress, text}.
    property variant mediaUploads: list.opener ? list.opener.uploads : ({})
    property variant joiner: invites // for the cards, which see no context objects
    function openMedia(msg) {
        if (msg.media == "location") {
            maps.choose(msg.lat, msg.lon, msg.place)
        } else if (msg.media == "contact") {
            list.opener.importContact(msg.vcard)
        } else if (mediaUploads[msg.id]) {
            list.chatCtl.deleteForMe(msg.id) // a tap on one being sent cancels it
        } else if (list.opener.loadingId == msg.id) {
            list.opener.cancel()
        } else {
            list.videoRatio = msg.ratio > 0 ? msg.ratio : 0.75
            list.videoGif = !!msg.gif
            list.opener.get(list.jid, msg.id, msg.media)
        }
    }
    function download(msg) {
        list.opener.get(list.jid, msg.id, msg.media, true)
    }
    function liveMenu(msg) {
        list.liveMenuRequested(msg)
    }
    function showAlbum(members) {
        nav.showAlbum(list, members)
    }
    function deleteForMe(id) {
        list.chatCtl.deleteForMe(id)
        list.deleted()
    }
    function deleteForEveryone(id) {
        list.revokeRequested(id)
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
    dataModel: list.chatCtl ? list.chatCtl.messages : null
    opacity: 0
    onTouch: {
        if (list.aimAt != "") {
            list.endAim()
        }
    }
    // The model is newest first: the list opens at the newest, and an older page appends at the top without moving rows.
    layout: StackListLayout {
        orientation: LayoutOrientation.BottomToTop
    }
    bottomPadding: ui.du(1.5)
    // A new message is followed only when the list was at the beginning; not in a window of history,
    // whose newer pages insert at index 0.
    stickToEdgePolicy: (list.chatCtl && list.chatCtl.messages && list.chatCtl.messages.window) || list.slidePin ? ListViewStickToEdgePolicy.None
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
        LayoutUpdateHandler {
            id: viewport
            onLayoutFrameChanged: if (list.checkMentions) mentionTimer.start()
        },
        Timer {
            id: mentionTimer
            interval: 180
            singleShot: true
            onTimeout: if (list.checkMentions) cardsProvider.checkMentions(scrollState.firstVisibleItem,
                viewport.layoutFrame.height - list.bottomPadding, scrollState.atEnd)
        },
        // atBeginningChanged alone never fires when all rows fit: this reports the list's state to the controller.
        Timer {
            id: settle
            interval: 300
            singleShot: true
            onTimeout: {
                list.placed = true
                list.chatCtl.setAtBottom(scrollState.atBeginning)
            }
        },
        Timer {
            id: reaim
            interval: 150
            singleShot: false
            onTimeout: {
                // Not for "bottom": a sent photo's card can grow after its first layout.
                var at = scrollState.firstVisibleItem.length > 0 ? "" + scrollState.firstVisibleItem[0] : ""
                if (list.aimAt == "unread" && list.aims >= 1 && at == list.aimHeld) {
                    list.endAim()
                    return
                }
                if (list.listHidden && list.aimAt == "bottom" && list.aims >= 1 && scrollState.atBeginning) {
                    list.endAim()
                    return
                }
                list.aimHeld = at
                list.aim()
                list.aims = list.aims + 1
                if (list.aims >= 3) {
                    list.endAim()
                }
            }
        },
        Timer {
            id: release
            interval: 100
            singleShot: true
            onTimeout: {
                console.log("chat: released off the edge, atEnd " + scrollState.atEnd)
                list.chatCtl.messages.releaseOlder()
                list.revealList()
            }
        },
        MapChooser { id: maps },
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
        FadeTransition {
            id: revealAnim
            target: list
            fromOpacity: 0
            toOpacity: 1
            duration: 120
            onEnded: list.revealing = false
        },
        Timer {
            id: revealGuard
            interval: 1500
            singleShot: true
            // A model still loading has no rows: the list stays hidden so a slow first page isn't seen at the bottom.
            onTimeout: {
                if (list.chatCtl.messages && list.chatCtl.messages.loading) {
                    revealGuard.start()
                } else {
                    list.revealList()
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
                list.slidePin = false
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
                list.slidePin = false
            }
        },
        ListScrollStateHandler {
            id: scrollState
            onAtEndChanged: if (list.checkMentions) mentionTimer.start()
            onFirstVisibleItemChanged: {
                if (list.checkMentions) mentionTimer.start()
                if (list.chatCtl) {
                    list.chatCtl.nearTop(firstVisibleItem)
                }
            }
            // Once placed (see settle): the controller starts out not at the bottom.
            onAtBeginningChanged: {
                if (list.placed) {
                    list.chatCtl.setAtBottom(atBeginning)
                }
            }
        }
    ]
    listItemProvider: MessageCards {
        id: cardsProvider
        onRowsChanged: if (list.checkMentions) mentionTimer.start()
        onMentionVisible: list.chatCtl.viewMention(id)
    }
}
