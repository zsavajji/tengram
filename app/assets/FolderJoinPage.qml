import bb.cascades 1.4
import bb.system 1.2
import tengram 1.0
import "errors.js" as Errors

// Joining a shared folder's chats, two ways; the caller sets one of them after createObject():
// offer: a folder link's {link, folder, name, missing, added} (link.open): add the folder (folder 0) or join what was added to it.
// news: {folder, name, chats} of a folder we have: the chats added to it since, to join.
// The missing or new chats are ticked, all at first. finished(folder) says the folder's request went through, before the page goes.
Page {
    id: page
    property variant offer: null
    property variant news: null
    property bool sending: false
    signal finished(int folder)
    titleBar: PageBar {
        title: page.offer ? page.offer.name : page.news ? page.news.name : ""
    }
    onOfferChanged: {
        if (offer) {
            picker.loadList(offer.missing, jidsOf(offer.missing))
        }
    }
    onNewsChanged: {
        if (news) {
            picker.loadList(news.chats, jidsOf(news.chats))
        }
    }
    onCreationCompleted: {
        // Cascades' QML has no Connections: the signals live and die with the page.
        shared.joined.connect(page.joinedNow)
        shared.failed.connect(page.actionFailed)
    }
    function jidsOf(chats) {
        var jids = []
        for (var i = 0; i < chats.length; i++) {
            jids.push(chats[i].jid)
        }
        return jids
    }
    function joinedNow() {
        finished(page.news ? page.news.folder : page.offer.folder)
        nav.pop()
    }
    function actionFailed() {
        sending = false
        failedToast.body = Errors.errorText(engine.failure)
        failedToast.show()
    }
    function join() {
        sending = true
        if (offer) {
            shared.join(offer.link, picker.chosen())
        } else {
            shared.newsDone(news.folder, picker.chosen())
        }
    }
    actions: ActionItem {
        title: page.news || (page.offer && page.offer.folder != 0) ? qsTr("Join chats") : qsTr("Add folder")
        imageSource: "asset:///images/tick_action.png"
        ActionBar.placement: ActionBarPlacement.OnBar
        enabled: picker.loaded && !page.sending
        onTriggered: page.join()
    }
    attachedObjects: [
        ChatPicker {
            id: picker
        },
        FolderLinks {
            id: shared
            link: engine
        },
        SystemToast {
            id: failedToast
        }
    ]
    Container {
        background: Color.create(nav.pageColor)
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        Label {
            multiline: true
            leftMargin: ui.du(2)
            rightMargin: ui.du(2)
            topMargin: ui.du(2)
            text: page.news ? qsTr("New chats were added to this folder")
                            : page.offer && page.offer.folder != 0 ? qsTr("You already have this folder. Join the chats that were added to it")
                                                                  : qsTr("Add this folder and join its chats")
            textStyle.base: SystemDefaults.TextStyles.SubtitleText
            textStyle.color: ui.palette.secondaryTextOnPlain
        }
        ListView {
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            property variant emojiStyle: nav.emojiStyle
            property int bodySize: nav.bodySize
            property int smallSize: nav.smallSize
            property string pressColor: nav.pressColor
            property variant look: settings
            dataModel: picker.model
            onTriggered: picker.toggle(indexPath)
            listItemComponents: ListItemComponent {
                type: ""
                ContactRow {
                    contact: ListItemData
                }
            }
        }
        Label {
            visible: !!page.offer && page.offer.added.length > 0
            multiline: true
            leftMargin: ui.du(2)
            rightMargin: ui.du(2)
            topMargin: ui.du(1)
            bottomMargin: ui.du(1)
            text: page.offer ? qsTr("%n chats you are already in", "", page.offer.added.length) : ""
            textStyle.base: SystemDefaults.TextStyles.SubtitleText
            textStyle.color: ui.palette.secondaryTextOnPlain
            opacity: 0.7
        }
    }
}
