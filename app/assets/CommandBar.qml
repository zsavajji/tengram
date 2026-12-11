import bb.cascades 1.4

// A bot's commands above the composer, as MentionBar lists members: "/" at the start of the text lists the commands that start
// with what follows ("/" alone: all); the composer's / key lists them all over any text (showAll). A tap sends the command at
// once, as Telegram's apps do; in a group as "/cmd@bot", so the bot it is for gets it. commands: the `bot` event's [{c, d}]
// ({c, d, bot} in a group); a new list (none: []) filters again what the text asks.
Container {
    id: bar
    property variant commands: []
    property bool group: false
    property int count: 0
    property string last // the text last filtered by
    signal picked(string text)
    visible: count > 0
    horizontalAlignment: HorizontalAlignment.Fill
    background: ui.palette.plain
    attachedObjects: [
        ArrayDataModel {
            id: matches
        }
    ]
    onCommandsChanged: find(last)
    // The rows built whole, then one change of the model, and none when they are the ones shown (most keystrokes).
    property string shownKey
    function fill(rows) {
        var key = ""
        for (var i = 0; i < rows.length; i++) {
            key += "/" + rows[i].c + "@" + rows[i].bot + "\n" + rows[i].d + "\n"
        }
        if (key == shownKey) {
            return
        }
        shownKey = key
        if (rows.length == 0) {
            matches.clear()
        } else if (matches.size() == 0) {
            matches.append(rows)
        } else {
            matches.clear()
            matches.append(rows)
        }
        count = rows.length
    }
    // start: what the command starts with, lower case; null for all.
    function rowsOf(start) {
        var rows = []
        for (var i = 0; commands && i < commands.length; i++) {
            var c = commands[i]
            if (c.c && (start == null || c.c.toLowerCase().indexOf(start) == 0)) {
                rows.push({"c": c.c, "d": c.d || "", "bot": group && c.bot ? c.bot : ""})
            }
        }
        return rows
    }
    function find(text) {
        last = text
        var m = /^\/([A-Za-z0-9_]*)$/.exec(text)
        fill(m ? rowsOf(m[1].toLowerCase()) : [])
    }
    function showAll() {
        fill(rowsOf(null))
    }
    function pick(c) {
        fill([])
        bar.picked("/" + c.c + (c.bot != "" ? "@" + c.bot : ""))
    }
    ListView {
        property variant emojiStyle: nav.emojiStyle
        property int bodySize: nav.bodySize
        property int smallSize: nav.smallSize
        property string pressColor: nav.pressColor
        preferredHeight: Math.min(bar.count, 4) * (ui.du(9.4) + ui.px(2))
        dataModel: matches
        onTriggered: bar.pick(matches.data(indexPath))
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
                    Label {
                        verticalAlignment: VerticalAlignment.Center
                        text: "/" + ListItemData.c
                        textFormat: TextFormat.Plain
                        textStyle.base: row.ListItem.view.emojiStyle
                        textStyle.fontSize: FontSize.PercentageValue
                        textStyle.fontSizeValue: row.ListItem.view.bodySize
                        textStyle.fontWeight: FontWeight.Bold
                    }
                    // The description, and in a group the bot it is for.
                    Label {
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                        verticalAlignment: VerticalAlignment.Center
                        leftMargin: ui.du(1.5)
                        text: ListItemData.d + (ListItemData.bot != "" ? " · @" + ListItemData.bot : "")
                        textFormat: TextFormat.Plain
                        textStyle.base: row.ListItem.view.emojiStyle
                        textStyle.fontSize: FontSize.PercentageValue
                        textStyle.fontSizeValue: row.ListItem.view.smallSize
                        textStyle.color: ui.palette.secondaryTextOnPlain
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
