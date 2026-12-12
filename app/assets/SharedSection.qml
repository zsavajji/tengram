import bb.cascades 1.4
import tengram 1.0

// What a chat's info page embeds to reach its shared media: it asks the counts itself (chat is a chat list row) and shows nothing until
// a tab has something. Under a Header, a row for each tab with its count, lettered as a line of Settings; a tap opens SharedMediaPage on that
// tab. The group's page keeps it hidden and makes the rows in its own list (counts, open).
Container {
    id: section
    property variant chat
    property variant counts: shared.counts
    property bool any: !!(counts.media || counts.files || counts.links || counts.music || counts.voice)
    visible: any
    horizontalAlignment: HorizontalAlignment.Fill
    onChatChanged: {
        if (chat && chat.jid) {
            shared.count(chat.jid)
        }
    }
    function number(n) {
        return n > 0 ? String(n) : ""
    }
    // The page above went: its tab may have gained or lost messages.
    function recount() {
        if (chat && chat.jid) {
            shared.count(chat.jid)
        }
    }
    // chat last: its change loads the page.
    function open(tab) {
        var p = pageDef.createObject()
        p.counts = section.counts
        p.tab = tab
        p.origin = section
        p.chat = section.chat
        nav.push(p)
    }
    Header {
        title: qsTr("Shared media")
    }
    SettingRow {
        large: true
        visible: !!section.counts.media
        title: qsTranslate("SharedTabs", "Media")
        subtitle: section.number(section.counts.media)
        onTapped: section.open("media")
    }
    SettingRow {
        large: true
        visible: !!section.counts.files
        title: qsTranslate("SharedTabs", "Files")
        subtitle: section.number(section.counts.files)
        onTapped: section.open("files")
    }
    SettingRow {
        large: true
        visible: !!section.counts.links
        title: qsTranslate("SharedTabs", "Links")
        subtitle: section.number(section.counts.links)
        onTapped: section.open("links")
    }
    SettingRow {
        large: true
        visible: !!section.counts.music
        title: qsTranslate("SharedTabs", "Music")
        subtitle: section.number(section.counts.music)
        onTapped: section.open("music")
    }
    SettingRow {
        large: true
        visible: !!section.counts.voice
        title: qsTranslate("SharedTabs", "Voice")
        subtitle: section.number(section.counts.voice)
        onTapped: section.open("voice")
    }
    attachedObjects: [
        SharedMedia {
            id: shared
            link: engine
        },
        ComponentDefinition {
            id: pageDef
            source: "SharedMediaPage.qml"
        }
    ]
}
