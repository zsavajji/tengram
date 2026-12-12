import bb.cascades 1.4

// The shared media's tabs in Telegram's order, each with the number of its messages; a tab with none is left out. A tap is picked(tab).
// counts is shared.counts' answer, {media, files, links, music, voice} (-1: not known, the tab shows no number); selected is the tab
// shown, "" for none. The tabs are FolderTab's: its count pill, both shapes and the trackpad come with it.
Container {
    id: strip
    property variant counts: ({})
    property string selected: ""
    signal picked(string tab)
    // Room around the tabs and inside them, to tap: the strip is 8 du with 1 du above and under the row (the user, on the Passport and
    // then on the Classic: "the pills are too small here, add more padding"). On the Passport (1440 px) the words are a little smaller.
    property bool big: screenWidth >= 1440
    horizontalAlignment: HorizontalAlignment.Fill
    preferredHeight: ui.du(8 * settings.textScale)
    background: Color.create(nav.headerColor)
    onCountsChanged: fill()
    onCreationCompleted: fill()
    function fill() {
        var keys = ["media", "files", "links", "music", "voice"]
        var names = [qsTr("Media"), qsTr("Files"), qsTr("Links"), qsTr("Music"), qsTr("Voice")]
        var wanted = []
        for (var i = 0; i < keys.length; i++) {
            var n = counts[keys[i]]
            if (n !== undefined && n != 0) {
                wanted.push({"id": i + 1, "key": keys[i], "name": names[i], "unread": n > 0 ? n : 0, "loud": false})
            }
        }
        // The same tabs in the same order only get their new counts: a rebuild would take the trackpad's focus at every change.
        var same = row.count() == wanted.length
        for (var k = 0; same && k < wanted.length; k++) {
            same = row.at(k).info.key == wanted[k].key
        }
        if (same) {
            for (var j = 0; j < wanted.length; j++) {
                row.at(j).info = wanted[j]
            }
            return
        }
        row.removeAll()
        for (var m = 0; m < wanted.length; m++) {
            var item = tabDef.createObject()
            item.info = wanted[m]
            row.add(item)
        }
    }
    ScrollView {
        scrollViewProperties.scrollMode: ScrollMode.Horizontal
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        Container {
            id: row
            verticalAlignment: VerticalAlignment.Fill
            leftPadding: ui.du(1)
            rightPadding: ui.du(1)
            topPadding: ui.du(1)
            bottomPadding: ui.du(1)
            layout: StackLayout {
                orientation: LayoutOrientation.LeftToRight
            }
        }
    }
    attachedObjects: ComponentDefinition {
        id: tabDef
        FolderTab {
            id: tab
            on: !!tab.info && strip.selected == tab.info.key
            bodySize: Math.round(nav.bodySize * (strip.big ? 0.9 : 1))
            smallSize: Math.round(nav.smallSize * (strip.big ? 0.9 : 1))
            onClicked: strip.picked(tab.info.key)
        }
    }
}
