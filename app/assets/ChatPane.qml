import bb.cascades 1.4

// The pane chat pages live in: what they and the pages they push ask of `nav`. The app's root (main.qml) and the Hub card's
// (HubChat.qml) are each one; each adds what only it does.
NavigationPane {
    id: nav
    // The Hub card: what needs the whole app opens it (HubChat.openInApp).
    property bool inHub: false
    // One shared emoji style: a FontFaceRule's font reaches only styles built on it, and each rule loads the font again.
    property variant emojiStyle: emoji.style
    // Off while a page that needs every horizontal drag (noPeek) is on top: peeking slid the page away under the finger.
    property bool noPeek: false
    property bool peekWas: true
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
    attachedObjects: [
        ComponentDefinition {
            id: chatDef
            source: "ChatPage.qml"
        },
        ComponentDefinition {
            id: topicsDef
            source: "TopicsPage.qml"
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
            id: reactionsDef
            source: "ReactionsPage.qml"
        },
        TextStyleDefinition {
            id: emoji
            fontFamily: "sans-serif, HBEmoji"
            rules: FontFaceRule {
                source: "asset:///fonts/HyperBerryEmoji.ttf"
                fontFamily: "HBEmoji"
            }
        }
    ]

    // Every video call we place goes through here. Ahead of the first one the camera patch is offered, once (main.qml), and the call follows.
    signal patchOffer(string jid)
    function videoCall(jid) {
        if (!inHub && memPatch.cameraOffered && memPatch.rootAvailable && !memPatch.busy && !settings.cameraPatchAsked) {
            settings.cameraPatchAsked = true
            nav.patchOffer(jid)
        } else {
            engine.request("call.start", {"chat": jid, "video": true})
        }
    }

    // Called from each pane's own onTopChanged.
    function topMoved() {
        nav.noPeek = !!nav.top && !!nav.top.noPeek
        settings.coverStickers(!(nav.top && nav.top.playsStickers))
        if (nav.top && nav.top.uncovered) {
            nav.top.uncovered()
        }
    }

    // A page's own back arrow, only while that page is on top: a second tap during the slide-out popped the page under it too.
    // The Hub card's first page has nothing under it: Back closes the card.
    function backFrom(page) {
        if (nav.top != page) {
            return
        }
        if (nav.inHub && nav.count() == 1) {
            hubCard.done()
        } else {
            nav.pop()
        }
    }

    // A chat page, chat not set yet: the chat list's spare one in the app (ChatsPage.takeChatPage), a new one in the Hub card.
    function takeChatPage() {
        return nav.inHub ? chatDef.createObject() : at(0).takeChatPage()
    }

    // A chat's first page, not shown yet, as the chat list opens one: a group with topics shows its topics first.
    function chatPage(row) {
        var page = row.forum ? topicsDef.createObject() : takeChatPage()
        page.chat = row
        return page
    }

    function sharePicker() {
        return shareDef.createObject()
    }

    // A group's chat page over what is on screen (a channel's discussion group, or one post's comments).
    // Thread and title are set before chat: its change opens the controller.
    function openGroup(jid, name, thread, title) {
        var row = chats.chat(jid)
        if (!row.jid) {
            row = {"kind": 1, "jid": jid, "name": name, "initials": name.charAt(0).toUpperCase() || "#", "color": "#087099"}
        }
        var p = takeChatPage()
        p.thread = thread
        p.topicName = title
        p.chat = row
        push(p)
    }

    function forwardPick(fwd) {
        var picker = sharePicker()
        picker.forward = fwd
        push(picker)
        picker.focusSearch()
    }

    // Who reacted to a message, or how far one of ours got (info). message is set last: its change asks.
    function showReactions(jid, id, info) {
        var page = reactionsDef.createObject()
        page.info = !!info
        page.chat = jid
        page.message = id
        push(page)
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
}
