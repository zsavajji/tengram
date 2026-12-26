import bb.cascades 1.4
import bb.cascades.pickers 1.0
import bb.multimedia 1.4

// Settings > Notifications > Call ringtone. A tap chooses a tone and plays it; a tap on the one playing stops it.
Page {
    id: page
    titleBar: PageBar {
        title: qsTr("Call ringtone")
    }
    actions: ActionItem {
        title: qsTr("Choose a file")
        imageSource: "file:///usr/share/icons/bb_action_open.png"
        ActionBar.placement: ActionBarPlacement.OnBar
        onTriggered: picker.open()
    }
    attachedObjects: [
        FilePicker {
            id: picker
            type: FileType.Music
            mode: FilePickerMode.Picker
            title: qsTr("Choose a file")
            onFileSelected: {
                page.choose(selectedFiles[0])
                page.fill()
            }
        },
        MediaPlayer {
            id: player
        }
    ]
    onCreationCompleted: fill()
    function fill() {
        rows.clear()
        rows.append({"title": qsTr("Standard ringtone"), "path": ""})
        section(qsTr("Your ringtones"), settings.ringtones("own"))
        section(qsTr("BlackBerry"), settings.ringtones("phone"))
        section(qsTr("Classic"), settings.ringtones("classic_other"))
    }
    function section(title, tones) {
        if (tones.length > 0) {
            rows.append({"header": title})
        }
        for (var i = 0; i < tones.length; i++) {
            rows.append(tones[i])
        }
    }
    function choose(path) {
        var again = settings.ringtone == path && player.mediaState == MediaState.Started
        player.stop()
        settings.ringtone = path
        if (!again) {
            player.sourceUrl = "file://" + (path || "/usr/share/sounds/notification_phone_ringer.wav") // the engine's own (ring.cpp)
            player.play()
        }
    }
    Container {
        background: Color.create(nav.pageColor)
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        ListView {
            property string chosen: settings.ringtone
            dataModel: ArrayDataModel {
                id: rows
            }
            function itemType(data, indexPath) {
                return data.header ? "header" : "tone"
            }
            listItemComponents: [
                ListItemComponent {
                    type: "header"
                    Header {
                        title: ListItemData.header
                    }
                },
                ListItemComponent {
                    type: "tone"
                    StandardListItem {
                        id: tone
                        title: ListItemData.title
                        status: ListItemData.path == tone.ListItem.view.chosen ? "\u2713" : ""
                    }
                }
            ]
            onTriggered: {
                var row = dataModel.data(indexPath)
                if (!row.header) {
                    page.choose(row.path)
                }
            }
        }
    }
}
