import bb.cascades 1.4
import tengram 1.0
import "warm.js" as Warm

// The Hub card's root, loaded by main.cpp instead of main.qml when the system starts the UI as a card: one chat in a pane that
// answers what its pages ask of nav. The Hub is under it; the first page's back arrow closes it (ChatPane.backFrom). A closed
// card is pooled, not ended: open() comes again for the next tap.
ChatPane {
    id: nav
    inHub: true
    // The chat the card shows; Open in Tengram opens it in the app.
    property string chatJid: ""
    // The chat page's parts (warm.js) compiled so far in this process. A cold card shows a light page and compiles them a tick at a
    // time before it builds the chat page, which would otherwise block the UI for a second and more.
    property int warmed: 0
    property int warmedNow: 0
    property real warmFrom: 0
    // The light page and the row it waits for, while it does.
    property variant light
    property variant waiting
    onTopChanged: nav.topMoved()
    onPopTransitionEnded: {
        if (page) {
            if (page.filtersChats) {
                nav.unfilter()
            }
            if (page.leaving) {
                page.leaving()
            }
            page.destroy()
        }
    }
    attachedObjects: [
        Timer {
            id: warmTimer
            singleShot: true
            onTimeout: nav.warmStep()
        },
        ComponentDefinition {
            id: warmDef
        },
        // Shown at once while the parts compile: the chat's name and a spinner; Back closes the card.
        ComponentDefinition {
            id: lightDef
            Page {
                id: lightPage
                property string title
                paneProperties: NavigationPaneProperties {
                    backButton: ActionItem {
                        onTriggered: nav.backFrom(lightPage)
                    }
                }
                titleBar: PageBar {
                    title: lightPage.title
                }
                Container {
                    background: Color.create(nav.pageColor)
                    layout: DockLayout {
                    }
                    ActivityIndicator {
                        running: true
                        horizontalAlignment: HorizontalAlignment.Center
                        verticalAlignment: VerticalAlignment.Center
                        preferredWidth: ui.du(12)
                        preferredHeight: ui.du(12)
                    }
                }
            }
        }
    ]
    onCreationCompleted: {
        // Not a Connections: Cascades' QML has none.
        openRequests.openChat.connect(nav.open)
        hubCard.pooled.connect(nav.clear)
        // A Telegram link is the app's to open (Invites hands it on), and an invite card's Join is asked there.
        invites.handedOff.connect(nav.openLink)
        invites.offered.connect(nav.openInApp)
    }

    // The tap's chat, also when the pooled card is asked again: whatever the last one left is dropped first.
    function open(jid) {
        clear()
        settings.reload() // a pooled card is as old as its start otherwise
        var row = chats.chat(jid)
        if (!row.jid) {
            hubCard.done()
            return
        }
        if (warmed >= Warm.parts.length) {
            openRow(row)
            return
        }
        light = lightDef.createObject()
        light.title = row.name || ""
        chatJid = row.jid
        // Inserted, as the real page is: no slide over the card's own.
        insert(0, light)
        waiting = row
        warmedNow = 0
        warmFrom = new Date().getTime()
        // As short as a timer goes: the user is waiting. A tick between two parts is only for the spinner's frames.
        warmTimer.interval = 1
        warmTimer.start()
    }

    // One part a tick (Qt keeps a compiled file by URL); a forum's topics page does not wait for them. Then the real page goes in on
    // top of the light one, which is removed after it: no frame shows an empty pane.
    function warmStep() {
        if (!light || !waiting) {
            return
        }
        if (!waiting.forum && warmed < Warm.parts.length) {
            warmDef.source = "asset:///" + Warm.parts[warmed] + ".qml"
            warmDef.load()
            warmed = warmed + 1
            warmedNow = warmedNow + 1
            warmTimer.start()
            return
        }
        var row = waiting
        var old = light
        waiting = null
        light = null
        var page = nav.chatPage(row)
        insert(count(), page)
        remove(old)
        old.destroy()
        if (page.focusComposer) {
            page.focusComposer()
        }
        if (warmedNow > 0) {
            console.log("warmed " + warmedNow + " parts in " + (new Date().getTime() - warmFrom) + " ms")
        }
    }

    // row's chat as the card's only page, as the app opens one from its list (a forum shows its topics). Returns the page.
    function openRow(row) {
        clear()
        chatJid = row.jid
        var page = nav.chatPage(row)
        // Not push(): its slide ran on top of the card's own slide into the Hub, one sheet opening over another (HyperBerry, the
        // Passport).
        insert(0, page)
        if (page.focusComposer) {
            page.focusComposer()
        }
        return page
    }

    function clear() {
        warmTimer.stop()
        waiting = null
        light = null
        while (count() > 0) {
            var old = at(count() - 1)
            remove(old)
            if (old.filtersChats) {
                unfilter()
            }
            if (old.leaving) {
                old.leaving()
            }
            old.destroy()
        }
        chatJid = ""
        settings.coverStickers(true)
    }

    // The Forward to page filtered this process's chat list model (SharePage).
    function unfilter() {
        chats.setFilter("")
        chats.setKinds("")
        chats.setOnly([])
    }

    function openInApp() {
        if (chatJid != "") {
            hubCard.openApp(chatJid)
        }
    }

    function openLink(url) {
        hubCard.openLink(url)
    }

    // A person's page (a mention, a bot's answer) is the app's, as the info pages are (InfoAction).
    function showPerson(jid, name) {
        openInApp()
    }

    // A forward's pick: the card shows the chat it went to, as the app does. A forum's topics page goes over the Forward to page,
    // and its tap comes back here with the topic.
    function forwardTo(chat, fwd, topic) {
        if (chat.forum && !topic) {
            var topics = nav.chatPage(chat)
            push(topics)
            topics.forward(fwd)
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
        var opened = openRow(chat)
        if (topic) {
            opened.openTopic(topic)
        }
    }

    // SharePage calls it only for a share, which the card never starts.
    function shareTo(chat, share) {
        openRow(chat)
    }
}
