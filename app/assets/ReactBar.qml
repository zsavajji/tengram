import bb.cascades 1.4
import bb.system 1.2

// A bar over the composer, opened by the card's long-press menu: six quick emoji, ＋ for the full picker, ✕ to close.
// The six are TDLib's top reactions for the message (msg.reactions, asked when the bar opens; it shows once the answer is here): TDLib refuses a reaction the chat or message doesn't allow.
// Ours are underlined; tapping one again takes it back, any other adds it; the bar closes either way. The answer arrives as the message changing (extra.reactions).
Container {
    id: bar
    property string jid
    // The page's ChatController: the page connects its reactionsAvailable and reactionsFailed to got and failed.
    property variant chatCtl
    // The message being reacted to (a "msg" row of MessageModel); null when the bar is closed.
    property variant msg
    property bool picking: false
    property variant cells: []
    // Every emoji the message allows, without U+FE0F (plain()); react() refuses the others.
    property variant allowed: []
    property bool ready: false
    visible: !!msg && ready
    horizontalAlignment: HorizontalAlignment.Fill
    layout: StackLayout {
        orientation: LayoutOrientation.TopToBottom
    }
    // Telegram's reactions have no emoji selector (U+FE0F): ours has it ("❤️"), the message's list has not ("❤").
    function plain(emoji) {
        return emoji.replace(/\uFE0F/g, "")
    }
    function open(m) {
        msg = m
        picking = false
        ready = false
        allowed = []
        if (!chatCtl.reactionsFor(m.id)) {
            notSent.show()
            close()
        }
    }
    // The six are the top reactions, the first six of all when it has none.
    function got(msgId, top, all) {
        if (!msg || msg.id != msgId) {
            return
        }
        var shown = top.length > 0 ? top : all
        var n = Math.min(shown.length, cells.length)
        for (var i = 0; i < cells.length; i++) {
            cells[i].visible = i < n
            if (i < n) {
                cells[i].emoji = shown[i]
                cells[i].mine = msg.myReactions.indexOf(plain(shown[i])) >= 0
            }
        }
        var list = []
        for (var j = 0; j < all.length; j++) {
            list.push(plain(all[j]))
        }
        allowed = list
        ready = true
        if (list.length == 0) {
            say(qsTr("Reactions are off for this message"))
            close()
        }
    }
    function failed(msgId) {
        if (!msg || msg.id != msgId) {
            return
        }
        close()
        say(qsTr("Reaction not sent"))
    }
    // The full picker's search field has the keys (ChatPage.typeKey).
    function searchTyping() {
        return picking && !!pickerSlot.control && pickerSlot.control.typing
    }
    function close() {
        msg = null
        picking = false
    }
    // ponytail: the full picker still lists emoji the message refuses; filter it if that is felt.
    function react(emoji) {
        var e = plain(emoji)
        if (allowed.indexOf(e) < 0) {
            say(qsTr("That reaction isn't allowed here"))
            return
        }
        var mine = msg.myReactions.indexOf(e) >= 0
        if (!mine) {
            emojis.use(emoji)
        }
        toggle(msg.id, emoji, mine)
        close()
    }
    // A chip under a card, or react(): `mine` takes our reaction of that emoji back, else it is added.
    function toggle(id, emoji, mine) {
        if (!engine.request("msg.react", {"chat": jid, "id": id, "emoji": emoji, "remove": mine})) {
            notSent.show()
        }
    }
    // A toast with any text: the poll's counts and a vote or reaction that didn't go.
    function say(text) {
        whoToast.body = text
        whoToast.show()
    }
    property string failedCmd: engine.freshFailure.cmd || ""
    onFailedCmdChanged: {
        if (failedCmd == "msg.react") {
            say(qsTr("Reaction not sent"))
        } else if (failedCmd == "poll.vote") {
            say(qsTr("Vote not sent"))
        } else if (failedCmd == "poll.create") {
            say(qsTr("Poll not sent"))
        }
    }
    onPickingChanged: {
        if (!picking) {
            if (pickerSlot.control) {
                pickerSlot.control.endSearch()
            }
            return
        }
        // ponytail: a second picker instance beside the composer's, made when ＋ is used; share the page's if memory or first-open time shows on the Q10.
        pickerSlot.delegateActive = true
        emojis.refresh()
    }
    onCreationCompleted: {
        var all = ["👍", "❤️", "😂", "😮", "😢", "🙏"]
        var made = []
        for (var i = 0; i < all.length; i++) {
            var c = cellDef.createObject()
            c.emoji = all[i]
            c.tapped.connect(bar.react)
            row.insert(i, c)
            made.push(c)
        }
        cells = made
    }
    attachedObjects: [
        ComponentDefinition {
            id: cellDef
            // A touch target the size of an action column. This and the bar's two buttons below are reached by the trackpad: FocusPolicy.Key, so a touch leaves the focus where it is;
            // the focused one is lit, Enter taps.
            TapArea {
                id: cell
                property string emoji
                property alias mine: underline.visible
                signal tapped(string emoji)
                verticalAlignment: VerticalAlignment.Center
                preferredWidth: ui.du(9)
                preferredHeight: ui.du(9)
                layout: DockLayout {
                }
                focusPolicy: FocusPolicy.Key
                background: cell.focused ? Color.create(nav.pressColor) : Color.Transparent
                onClicked: cell.tapped(cell.emoji)
                Label {
                    horizontalAlignment: HorizontalAlignment.Center
                    verticalAlignment: VerticalAlignment.Center
                    text: cell.emoji
                    textFormat: TextFormat.Plain
                    textStyle.base: nav.emojiStyle
                    textStyle.fontSize: FontSize.PercentageValue
                    textStyle.fontSizeValue: Math.round(nav.bodySize * 1.3)
                }
                Container {
                    id: underline
                    visible: false
                    horizontalAlignment: HorizontalAlignment.Center
                    verticalAlignment: VerticalAlignment.Bottom
                    bottomMargin: ui.du(1)
                    preferredWidth: ui.du(5)
                    preferredHeight: ui.px(2)
                    background: ui.palette.primary
                }
            }
        },
        SystemToast {
            id: notSent
            body: qsTr("Not sent: Tengram is reconnecting. Try again in a moment.")
        },
        SystemToast {
            id: whoToast
        }
    ]
    // The row alone is grey: the full picker under it sits on the page, as the composer's does.
    Container {
        id: row
        horizontalAlignment: HorizontalAlignment.Fill
        background: ui.palette.plain
        leftPadding: ui.du(1.5)
        layout: StackLayout {
            orientation: LayoutOrientation.LeftToRight
        }
        TapArea {
            id: plusBtn
            verticalAlignment: VerticalAlignment.Center
            preferredWidth: ui.du(9)
            preferredHeight: ui.du(9)
            layout: DockLayout {
            }
            focusPolicy: FocusPolicy.Key
            background: plusBtn.focused ? Color.create(nav.pressColor) : Color.Transparent
            onClicked: bar.picking = !bar.picking
            Label {
                horizontalAlignment: HorizontalAlignment.Center
                verticalAlignment: VerticalAlignment.Center
                text: "＋"
                textFormat: TextFormat.Plain
                textStyle.color: ui.palette.secondaryTextOnPlain
            }
        }
        TapArea {
            id: closeBtn
            verticalAlignment: VerticalAlignment.Center
            preferredWidth: ui.du(9)
            preferredHeight: ui.du(9)
            layout: DockLayout {
            }
            focusPolicy: FocusPolicy.Key
            background: closeBtn.focused ? Color.create(nav.pressColor) : Color.Transparent
            onClicked: bar.close()
            Label {
                horizontalAlignment: HorizontalAlignment.Center
                verticalAlignment: VerticalAlignment.Center
                text: "✕"
                textFormat: TextFormat.Plain
                textStyle.color: ui.palette.secondaryTextOnPlain
            }
        }
    }
    // Created at the first ＋ and kept.
    ControlDelegate {
        id: pickerSlot
        source: "EmojiPicker.qml"
        delegateActive: false
        visible: bar.picking
        horizontalAlignment: HorizontalAlignment.Fill
        onControlChanged: {
            if (control) {
                control.picked.connect(bar.react)
            }
        }
    }
}
