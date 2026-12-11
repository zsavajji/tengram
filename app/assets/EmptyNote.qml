import bb.cascades 1.4

// model is the chat's MessageModel, null until the chat opens. placing: the list is placed out of sight; the spinner stays until it shows.
// Pending chat.open or chat.history keeps the spinner, not "No messages here". about: a bot's description, shown in its place.
Container {
    id: note
    property variant model
    property bool placing: false
    property string about
    property bool loading: !model || model.loading || placing || (model.empty && (model.awaitingOpen || model.awaitingOlder))
    visible: loading || model.empty
    horizontalAlignment: HorizontalAlignment.Center
    verticalAlignment: VerticalAlignment.Center
    leftPadding: ui.du(3)
    rightPadding: ui.du(3)
    ActivityIndicator {
        visible: note.loading
        running: note.loading
        preferredWidth: ui.du(8)
        preferredHeight: ui.du(8)
    }
    Label {
        visible: !note.loading
        horizontalAlignment: HorizontalAlignment.Center
        multiline: false
        text: note.about != "" ? qsTr("What can this bot do?") : qsTr("No messages here")
        textFormat: TextFormat.Plain
        textStyle.base: nav.emojiStyle
        textStyle.fontSize: FontSize.PercentageValue
        textStyle.fontSizeValue: nav.bodySize
        textStyle.fontWeight: note.about != "" ? FontWeight.Bold : FontWeight.Default
        textStyle.color: ui.palette.secondaryTextOnPlain
    }
    Label {
        visible: !note.loading && note.about != ""
        horizontalAlignment: HorizontalAlignment.Center
        topMargin: 0
        multiline: true
        text: note.about
        textFormat: TextFormat.Plain
        textStyle.base: nav.emojiStyle
        textStyle.fontSize: FontSize.PercentageValue
        textStyle.fontSizeValue: nav.smallSize
        textStyle.textAlign: TextAlign.Center
        textStyle.color: ui.palette.secondaryTextOnPlain
    }
}
