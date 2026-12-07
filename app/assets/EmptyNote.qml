import bb.cascades 1.4

// model is the chat's MessageModel, null until the chat opens. placing: the list is placed out of sight; the spinner stays until it shows.
// Pending chat.open or chat.history keeps the spinner, not "No messages here".
Container {
    id: note
    property variant model
    property bool placing: false
    property bool loading: !model || model.loading || placing || (model.empty && (model.awaitingOpen || model.awaitingOlder))
    visible: loading || model.empty
    horizontalAlignment: HorizontalAlignment.Center
    verticalAlignment: VerticalAlignment.Center
    ActivityIndicator {
        visible: note.loading
        running: note.loading
        preferredWidth: ui.du(8)
        preferredHeight: ui.du(8)
    }
    Label {
        visible: !note.loading
        multiline: false
        text: qsTr("No messages here")
        textFormat: TextFormat.Plain
        textStyle.base: nav.emojiStyle
        textStyle.fontSize: FontSize.PercentageValue
        textStyle.fontSizeValue: nav.bodySize
        textStyle.color: ui.palette.secondaryTextOnPlain
    }
}
