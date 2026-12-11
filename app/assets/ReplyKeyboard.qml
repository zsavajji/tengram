import bb.cascades 1.4

// A bot's reply keyboard, in the emoji picker's place above the composer: its rows of stock Buttons (the trackpad reaches them),
// about four rows high and scrolling past that; `resize` makes it as high as its rows. Shown when a new keyboard comes and toggled
// from the composer bar; the emoji picker covers it. A press says which button (BotActions acts on it).
Container {
    id: keys
    property variant chatCtl
    // The emoji picker shows in its place.
    property bool covered: false
    // Shown: the panel is wanted (hidden by toggle() or covered); built: the id whose rows are made.
    property bool shown: false
    property string built: ""
    property variant keyboard: chatCtl ? chatCtl.keyboard : ({})
    property bool hasKeys: !!keyboard.rows && keyboard.rows.length > 0
    property int rowCount: 0
    signal pressed(int row, int col, string text, string kind, string arg)
    // The panel shows over the emoji picker: the page closes the picker.
    signal opened()
    visible: shown && hasKeys && !covered
    horizontalAlignment: HorizontalAlignment.Fill
    background: Color.create(settings.theme == 1 ? "#f0f0f0" : "#282828")
    onKeyboardChanged: {
        var id = keyboard.rows ? keyboard.id : ""
        if (id == built) {
            return
        }
        built = id
        rows.removeAll()
        rowCount = 0
        if (id == "") {
            shown = false
            return
        }
        for (var r = 0; r < keyboard.rows.length; r++) {
            var line = rowDef.createObject()
            var buttons = keyboard.rows[r]
            for (var c = 0; c < buttons.length; c++) {
                var b = keyDef.createObject()
                b.text = buttons[c][0]
                b.row = r
                b.col = c
                b.kind = buttons[c][1]
                b.arg = buttons[c].length > 2 ? "" + buttons[c][2] : ""
                b.tapped.connect(keys.pressed)
                line.add(b)
            }
            rows.add(line)
        }
        rowCount = keyboard.rows.length
        shown = true
        opened()
    }
    function toggle() {
        if (visible) {
            shown = false
        } else {
            shown = true
            opened()
        }
    }
    attachedObjects: [
        ComponentDefinition {
            id: rowDef
            Container {
                horizontalAlignment: HorizontalAlignment.Fill
                topMargin: ui.du(0.5)
                bottomMargin: 0
                layout: StackLayout {
                    orientation: LayoutOrientation.LeftToRight
                }
            }
        },
        ComponentDefinition {
            id: keyDef
            Button {
                id: key
                property int row
                property int col
                property string kind
                property string arg
                signal tapped(int row, int col, string text, string kind, string arg)
                layoutProperties: StackLayoutProperties {
                    spaceQuota: 1
                }
                horizontalAlignment: HorizontalAlignment.Fill
                onClicked: key.tapped(key.row, key.col, key.text, key.kind, key.arg)
            }
        }
    ]
    ScrollView {
        horizontalAlignment: HorizontalAlignment.Fill
        // About four rows on the Classic's 720 px; a resizable keyboard is as high as its rows, up to that.
        preferredHeight: (keys.keyboard.resize ? Math.min(Math.max(keys.rowCount, 1), 4) : 4) * ui.du(9) + ui.du(1)
        scrollViewProperties.scrollMode: ScrollMode.Vertical
        Container {
            id: rows
            horizontalAlignment: HorizontalAlignment.Fill
            leftPadding: ui.du(1)
            rightPadding: ui.du(1)
            bottomPadding: ui.du(0.5)
        }
    }
}
