import bb.cascades 1.4
import tengram 1.0

// Shortcodes above the composer, as MentionBar lists members: ":" and two letters at the end of the text list the emoji that name
// finds (emojis.search); a tap writes the emoji in its place. A whole ":heart:" turns into its emoji by itself.
// field: the composer's TextArea.
// ponytail: only at the end of the text, as MentionBar.
Container {
    id: bar
    property variant field
    property int count: 0
    // The name the rows answer, "" for none.
    property string shown: ""
    visible: count > 0
    horizontalAlignment: HorizontalAlignment.Fill
    background: ui.palette.plain
    attachedObjects: [
        ArrayDataModel {
            id: matches
        },
        // The text can't be changed while the field tells of a change of it.
        Timer {
            id: swap
            interval: 1
            singleShot: true
            onTimeout: bar.finish()
        }
    ]
    // Not after a letter or a digit ("10:30", "a:b"), nor after another ":".
    function find(text) {
        if (/(^|[^A-Za-z0-9_:]):[A-Za-z0-9_+\-]+:$/.test(text)) {
            swap.start()
        }
        var m = /(^|[^A-Za-z0-9_:]):([A-Za-z0-9_+\-]{2,})$/.exec(text)
        var name = m ? m[2].toLowerCase() : ""
        if (name == shown) {
            return
        }
        shown = name
        var rows = name == "" ? [] : emojis.search(name, 20)
        if (rows.length == 0 && count == 0) {
            return
        }
        matches.clear()
        if (rows.length > 0) {
            matches.append(rows)
        }
        count = rows.length
    }
    // ":heart:" at the end: its emoji, if it is one's.
    function finish() {
        var m = /:([A-Za-z0-9_+\-]+):$/.exec(field.text)
        var emoji = m ? emojis.byCode(m[1]) : ""
        if (emoji != "") {
            put(m[0].length, emoji)
        }
    }
    function pick(emoji) {
        var m = /:[A-Za-z0-9_+\-]*$/.exec(field.text)
        if (m) {
            put(m[0].length, emoji)
        }
    }
    // The text's last n characters become the emoji.
    function put(n, emoji) {
        field.text = field.text.substring(0, field.text.length - n) + emoji
        find("")
        emojis.use(emoji)
        field.requestFocus()
        field.editor.cursorPosition = field.text.length
    }
    ListView {
        property int bodySize: nav.bodySize
        property string pressColor: nav.pressColor
        preferredHeight: Math.min(bar.count, 4) * (ui.du(9.4) + ui.px(2))
        dataModel: matches
        onTriggered: bar.pick(matches.data(indexPath).emoji)
        listItemComponents: ListItemComponent {
            type: ""
            Container {
                id: row
                horizontalAlignment: HorizontalAlignment.Fill
                background: row.ListItem.active ? Color.create(row.ListItem.view.pressColor) : Color.Transparent
                Container {
                    horizontalAlignment: HorizontalAlignment.Fill
                    minHeight: ui.du(9.4)
                    leftPadding: ui.du(1.5)
                    rightPadding: ui.du(1.5)
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }
                    ImageView {
                        verticalAlignment: VerticalAlignment.Center
                        preferredWidth: ui.du(6)
                        preferredHeight: ui.du(6)
                        imageSource: ListItemData.image
                        loadEffect: ImageViewLoadEffect.None
                    }
                    Label {
                        verticalAlignment: VerticalAlignment.Center
                        leftMargin: ui.du(1.5)
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                        text: ":" + ListItemData.code + ":"
                        textFormat: TextFormat.Plain
                        textStyle.fontSize: FontSize.PercentageValue
                        textStyle.fontSizeValue: row.ListItem.view.bodySize
                    }
                }
                Container {
                    horizontalAlignment: HorizontalAlignment.Fill
                    preferredHeight: ui.px(2)
                    background: ui.palette.plain
                }
            }
        }
    }
}
