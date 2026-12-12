import bb.cascades 1.4

// The "@" picker above the reply bar: typing "@" at the end of the composer's text lists the members whose name or username starts with what follows;
// a tap writes "@username " ("@name " with no username) and remembers who, and ChatPage's send hands the engine the people the text still names (take). people: the group's participants (jid, name, me, ...),
// field: the composer's TextArea (not named composer: `composer: composer` could read as its own).
// ponytail: only an "@" at the end of the text is matched, and a staged file's caption gets no mentions; a cursor-aware match if either is missed.
Container {
    id: bar
    property variant people: []
    // The recent inline bots, [{name, title}] (ChatController.recentBots): listed for a bare "@prefix" in any chat.
    property variant bots: []
    property variant field
    // The {jid, name} picked so far; a variant array doesn't notify on a push, so it is replaced.
    property variant mentioned: []
    property int count: 0
    visible: count > 0
    horizontalAlignment: HorizontalAlignment.Fill
    background: ui.palette.plain
    attachedObjects: [
        ArrayDataModel {
            id: matches
        }
    ]
    // Rows {jid, name, user, bot}: user "" when the member has no username. When the whole text is "@prefix", the recent inline
    // bots whose username starts with it come first (a member with the same username is left out); then the members not us with
    // a word of the name, or the username, starting with what follows the "@", any case; all for a bare "@".
    function find(text) {
        var m = /(^|\s)@([^\s@]*)$/.exec(text)
        matches.clear()
        if (m) {
            var start = m[2].toLowerCase()
            var listed = {}
            if (bots && /^@[^\s@]*$/.test(text)) {
                for (var j = 0; j < bots.length; j++) {
                    var u = String(bots[j].name || "")
                    if (u != "" && u.toLowerCase().indexOf(start) == 0) {
                        listed[u.toLowerCase()] = true
                        matches.append({"jid": "", "name": bots[j].title || "", "user": u, "bot": true})
                    }
                }
            }
            for (var i = 0; people && i < people.length; i++) {
                var p = people[i]
                if (p.me || !p.name || (p.user && listed[String(p.user).toLowerCase()])) {
                    continue
                }
                var words = p.name.split(" ")
                words.push(p.user || "")
                for (var k = 0; k < words.length; k++) {
                    if (words[k] != "" && words[k].toLowerCase().indexOf(start) == 0 || start == "") {
                        matches.append({"jid": p.jid, "name": p.name, "user": p.user || "", "bot": false})
                        break
                    }
                }
            }
        }
        count = matches.size()
        // Nothing typed any more (sent, or cleared): forget who was picked. Not in take: a failed send keeps its text and its mentions.
        if (text == "") {
            mentioned = []
        }
    }
    // A member is written by username when there is one (the engine finds "@" + name in the text); a bot is not remembered, so
    // inlineText sees "@bot " and inline mode starts.
    function pick(p) {
        var written = p.user || p.name
        if (!p.bot) {
            // Remembered before the text changes: the change asks leads() at once.
            var list = mentioned.slice(0)
            list.push({"jid": p.jid, "name": written})
            mentioned = list
        }
        // The function form: a name may hold a "$", which a string would read as a pattern.
        field.text = field.text.replace(/@[^\s@]*$/, function () {
            return "@" + written + " "
        })
        matches.clear()
        count = 0
        field.requestFocus()
        field.editor.cursorPosition = field.text.length
    }
    // The text starts with a name picked here: a mention, never an inline bot's query (ChatController.inlineText).
    function leads(text) {
        for (var i = 0; i < mentioned.length; i++) {
            if (text.indexOf("@" + mentioned[i].name) == 0) {
                return true
            }
        }
        return false
    }
    function take(text) {
        var out = []
        for (var i = 0; i < mentioned.length; i++) {
            if (text.indexOf("@" + mentioned[i].name) >= 0) {
                out.push(mentioned[i])
            }
        }
        return out
    }
    ListView {
        property variant emojiStyle: nav.emojiStyle
        property int bodySize: nav.bodySize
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
                    // "@username", then " - Name" a bit smaller; a member with no username shows the name alone.
                    Label {
                        verticalAlignment: VerticalAlignment.Center
                        rightMargin: 0
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: ListItemData.user != "" && ListItemData.name != "" ? -1 : 1 // one of the two takes the row
                        }
                        text: ListItemData.user != "" ? "@" + ListItemData.user : ListItemData.name
                        textFormat: TextFormat.Plain
                        textStyle.base: row.ListItem.view.emojiStyle
                        textStyle.fontSize: FontSize.PercentageValue
                        textStyle.fontSizeValue: row.ListItem.view.bodySize
                    }
                    Label {
                        visible: ListItemData.user != "" && ListItemData.name != ""
                        verticalAlignment: VerticalAlignment.Center
                        leftMargin: 0
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                        text: "\u00a0- " + ListItemData.name
                        textFormat: TextFormat.Plain
                        textStyle.base: row.ListItem.view.emojiStyle
                        textStyle.fontSize: FontSize.PercentageValue
                        textStyle.fontSizeValue: row.ListItem.view.bodySize * 0.85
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
