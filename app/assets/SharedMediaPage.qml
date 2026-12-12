import bb.cascades 1.4
import bb.system 1.2
import tengram 1.0

// A chat's shared media: the tabs, then the tab's messages, newest first: a grid of photos and videos, or a list of files, links, music
// or voice messages. chat is a chat list row; counts (SharedSection's) and tab are set before it. A tap opens the item; a long press
// saves it (a link is copied) or goes to its message.
Page {
    id: page
    property variant chat
    property variant counts: ({})
    property string tab: "media"
    property string jid: chat ? chat.jid : ""
    property real videoRatio: 0.75
    property bool videoGif: false
    property bool busy: shared.loading
    // The SharedSection that opened the page, to recount when it goes.
    property variant origin
    onChatChanged: {
        load()
        if (chat && chat.jid) {
            shared.count(chat.jid)
        }
    }
    onTabChanged: load()
    // A page that did not fill the screen never scrolls to its end: the next one is asked for once the list has settled.
    onBusyChanged: {
        if (!busy) {
            fillTimer.start()
        }
    }
    property string failedCmd: engine.freshFailure.cmd || ""
    onFailedCmdChanged: {
        if (failedCmd == "voice.play") {
            player.fail(engine.failure.code)
        }
    }
    // Cascades' QML has no Connections: all of these live and die with the page.
    onCreationCompleted: {
        shared.voiceReady.connect(player.ready)
        media.ready.connect(page.mediaReady)
        media.saved.connect(page.saved)
        media.failed.connect(page.mediaFailure)
        media.openFailed.connect(openFailed.show)
    }
    titleBar: PageBar {
        visibility: player.covered ? ChromeVisibility.Hidden : ChromeVisibility.Visible
        title: qsTranslate("SharedSection", "Shared media")
    }
    // main.qml calls it as the page is popped.
    function leaving() {
        if (origin) {
            origin.recount()
        }
    }
    // chat, not jid: a change handler can run before the bindings on the same property.
    function load() {
        if (!chat || !chat.jid) {
            return
        }
        player.stop()
        player.playingId = ""
        player.loadingId = ""
        shared.open(chat.jid, tab)
    }
    function openItem(item) {
        if (item.media == "link") {
            if (item.url != "") {
                invites.openUrl(item.url)
            } else {
                goTo(item)
            }
        } else if (item.media == "voice") {
            player.toggle(item.id)
        } else if (media.loadingId == item.id) {
            media.cancel() // a tap on one being fetched stops it
        } else {
            videoRatio = item.ratio > 0 ? item.ratio : 0.75
            videoGif = item.gif
            media.get(jid, item.id, item.media)
        }
    }
    function mediaReady(id, kind, path) {
        if (kind == "photo") {
            nav.showPhoto(path)
        } else if (kind == "video") {
            nav.showVideo(path, videoRatio, videoGif)
        } else if (!media.openFile(path)) {
            openFailed.show()
        }
    }
    // A link is copied; a file is fetched if need be and copied to where other apps reach it (media.get with save).
    function save(item) {
        if (item.media == "link") {
            shared.copy(item.url)
            copiedToast.show()
        } else {
            media.get(jid, item.id, item.media, true)
        }
    }
    function saved(path) {
        savedToast.body = path.indexOf("/photos/") >= 0 ? qsTranslate("PhotoViewer", "Saved to Pictures") : path.indexOf("/videos/") >= 0 ? qsTr("Saved to Videos") : qsTranslate("ChatPage", "Saved to Downloads")
        savedToast.show()
    }
    function mediaFailure(saving) {
        if (saving) {
            saveFailed.show()
        } else {
            openFailed.show()
        }
    }
    // The chat opens over the list at the message, as a message link does; a forum's opens the message's topic first.
    function goTo(item) {
        var pane = nav
        var row = page.chat
        var id = item.id
        var topic = row.forum ? {"topic": item.topic, "name": shared.topicName(row.jid, item.topic)} : null
        pane.backToList() // this page goes too: nothing of it is used below
        var opened = pane.at(0).openChat(row)
        if (topic) {
            opened.openTopic(topic)
            opened = pane.at(pane.count() - 1)
        }
        opened.jump(id)
    }
    attachedObjects: [
        SharedMedia {
            id: shared
            link: engine
        },
        MediaOpener {
            id: media
            link: engine
        },
        VoicePlayer {
            id: player
            jid: page.jid
            onFailed: voiceFailed.show()
            onOffline: voiceFailed.show()
        },
        Timer {
            id: fillTimer
            interval: 300
            singleShot: true
            onTimeout: {
                if ((page.tab == "media" ? gridScroll : rowsScroll).atEnd) {
                    shared.more()
                }
            }
        },
        SystemToast {
            id: savedToast
        },
        SystemToast {
            id: saveFailed
            body: qsTr("Couldn't save this file")
        },
        SystemToast {
            id: openFailed
            body: qsTranslate("ChatPage", "Couldn't open this file")
        },
        SystemToast {
            id: copiedToast
            body: qsTranslate("ChatPage", "Copied")
        },
        SystemToast {
            id: voiceFailed
            body: qsTranslate("ChatPage", "Couldn't play this voice note")
        }
    ]
    Container {
        background: Color.create(nav.pageColor)
        layout: DockLayout {
        }
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        Container {
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            SharedTabs {
                counts: shared.counts.media !== undefined ? shared.counts : page.counts
                selected: page.tab
                onPicked: page.tab = tab
            }
            ListView {
                id: grid
                property string loadingId: media.loadingId
                function save(item) {
                    page.save(item)
                }
                function goTo(item) {
                    page.goTo(item)
                }
                visible: page.tab == "media"
                dataModel: page.tab == "media" ? shared.model : null
                layout: GridListLayout {
                    columnCount: screenWidth >= 1440 ? 4 : 3
                    cellAspectRatio: 1
                    horizontalCellSpacing: ui.px(4)
                    verticalCellSpacing: ui.px(4)
                }
                onTriggered: page.openItem(dataModel.data(indexPath))
                attachedObjects: ListScrollStateHandler {
                    id: gridScroll
                    onAtEndChanged: {
                        if (atEnd) {
                            shared.more()
                        }
                    }
                }
                listItemComponents: ListItemComponent {
                    type: ""
                    AlbumTile {
                        id: cell
                        member: ListItemData
                        loadingId: cell.ListItem.view.loadingId
                        contextActions: [
                            ActionSet {
                                title: cell.member.media == "video" ? qsTranslate("MediaData", "Video") : qsTranslate("MediaData", "Photo")
                                ActionItem {
                                    title: qsTranslate("PhotoViewer", "Save")
                                    imageSource: "asset:///images/save_action.png"
                                    onTriggered: cell.ListItem.view.save(cell.member)
                                }
                                ActionItem {
                                    title: qsTranslate("SharedRow", "Go to message")
                                    imageSource: "asset:///images/next_action.png"
                                    onTriggered: cell.ListItem.view.goTo(cell.member)
                                }
                            }
                        ]
                    }
                }
            }
            ListView {
                id: rows
                property variant emojiStyle: nav.emojiStyle
                property int bodySize: nav.bodySize
                property int smallSize: nav.smallSize
                property string pressColor: nav.pressColor
                property string loadingId: media.loadingId
                property string progressText: media.progressText
                property string playingId: player.playingId
                property string voiceLoadingId: player.loadingId
                property bool paused: player.paused
                function save(item) {
                    page.save(item)
                }
                function goTo(item) {
                    page.goTo(item)
                }
                visible: page.tab != "media"
                dataModel: page.tab != "media" ? shared.model : null
                onTriggered: page.openItem(dataModel.data(indexPath))
                attachedObjects: ListScrollStateHandler {
                    id: rowsScroll
                    onAtEndChanged: {
                        if (atEnd) {
                            shared.more()
                        }
                    }
                }
                listItemComponents: ListItemComponent {
                    type: ""
                    SharedRow {
                        item: ListItemData
                    }
                }
            }
        }
        Busy {
            running: shared.loading && shared.empty
            text: qsTranslate("GroupInfoPage", "Loading…")
        }
        // An older page on its way: a spinner over the list's end, on a dark disc (a square in Square mode) so it shows on a photo.
        Container {
            visible: shared.loading && !shared.empty
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Bottom
            bottomPadding: ui.du(2)
            Container {
                preferredWidth: ui.du(9)
                preferredHeight: ui.du(9)
                layout: DockLayout {
                }
                background: settings.round ? Color.Transparent : Color.create("#99000000")
                RoundFill {
                    filterColor: Color.Black
                    opacity: 0.6
                }
                ActivityIndicator {
                    running: shared.loading && !shared.empty
                    horizontalAlignment: HorizontalAlignment.Center
                    verticalAlignment: VerticalAlignment.Center
                    preferredWidth: ui.du(6)
                    preferredHeight: ui.du(6)
                }
            }
        }
        Label {
            visible: !shared.loading && shared.empty
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            multiline: true
            textStyle.textAlign: TextAlign.Center
            textStyle.color: ui.palette.secondaryTextOnPlain
            text: shared.failed ? qsTr("Couldn't load this. Check the connection and try again.") : qsTr("Nothing here")
        }
        // A voice message at the ear: the page goes black and takes the cheek's touches, as the chat page does.
        Container {
            visible: player.covered
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            background: Color.Black
            onTouch: {}
        }
    }
}
