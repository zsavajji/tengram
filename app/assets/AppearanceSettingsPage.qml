import bb.cascades 1.4

Page {
    id: page
    titleBar: PageBar {
        title: qsTr("Appearance")
    }
    Container {
        background: Color.create(nav.pageColor)
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        ScrollView {
            horizontalAlignment: HorizontalAlignment.Fill // Fill from the start: a content-sized view opens narrow and grows.
            verticalAlignment: VerticalAlignment.Fill
            Container {
                topPadding: ui.du(2)
                leftPadding: ui.du(2)
                rightPadding: ui.du(2)
                bottomPadding: ui.du(2)
                DropDown {
                    title: qsTr("Theme")
                    options: [
                        Option { text: qsTr("Dark"); selected: settings.theme == 0 },
                        Option { text: qsTr("Bright"); selected: settings.theme == 1 }
                    ]
                    onSelectedIndexChanged: settings.theme = selectedIndex
                }
                Label {
                    multiline: true
                    topMargin: 0
                    bottomMargin: ui.du(2)
                    text: qsTr("Dark or bright colours for the whole app.")
                    textFormat: TextFormat.Plain
                    textStyle.fontSize: FontSize.PercentageValue
                    textStyle.fontSizeValue: nav.smallSize
                    textStyle.color: ui.palette.secondaryTextOnPlain
                }
                // The Bright theme has one page colour, so the choice is not offered there.
                DropDown {
                    visible: settings.theme == 0
                    title: qsTr("Dark background")
                    options: [
                        Option { text: qsTr("Black"); selected: !settings.darkGrey },
                        Option { text: qsTr("Grey"); selected: settings.darkGrey }
                    ]
                    onSelectedIndexChanged: settings.darkGrey = selectedIndex == 1
                }
                Label {
                    visible: settings.theme == 0
                    multiline: true
                    topMargin: 0
                    bottomMargin: ui.du(2)
                    text: qsTr("The colour behind chats and lists: pure black, or a softer dark grey.")
                    textFormat: TextFormat.Plain
                    textStyle.fontSize: FontSize.PercentageValue
                    textStyle.fontSizeValue: nav.smallSize
                    textStyle.color: ui.palette.secondaryTextOnPlain
                }
                DropDown {
                    title: qsTr("Text size")
                    options: [
                        Option { text: qsTr("Small"); selected: settings.textSize == 0 },
                        Option { text: qsTr("Normal"); selected: settings.textSize == 1 },
                        Option { text: qsTr("Large"); selected: settings.textSize == 2 }
                    ]
                    onSelectedIndexChanged: settings.textSize = selectedIndex
                }
                Label {
                    multiline: true
                    topMargin: 0
                    bottomMargin: ui.du(2)
                    text: qsTr("The size of the text in chats and in the chat list.")
                    textFormat: TextFormat.Plain
                    textStyle.fontSize: FontSize.PercentageValue
                    textStyle.fontSizeValue: nav.smallSize
                    textStyle.color: ui.palette.secondaryTextOnPlain
                }
                DropDown {
                    title: qsTr("Interface")
                    options: [
                        Option { text: qsTr("Normal"); selected: !settings.compact },
                        Option { text: qsTr("Compact"); selected: settings.compact }
                    ]
                    onSelectedIndexChanged: settings.compact = selectedIndex == 1
                }
                Label {
                    multiline: true
                    topMargin: 0
                    bottomMargin: ui.du(2)
                    text: qsTr("Compact fits more chats on the screen, with smaller pictures and rows.")
                    textFormat: TextFormat.Plain
                    textStyle.fontSize: FontSize.PercentageValue
                    textStyle.fontSizeValue: nav.smallSize
                    textStyle.color: ui.palette.secondaryTextOnPlain
                }
                DropDown {
                    title: qsTr("Shape")
                    options: [
                        Option { text: qsTr("Square"); selected: !settings.round },
                        Option { text: qsTr("Round"); selected: settings.round }
                    ]
                    onSelectedIndexChanged: settings.round = selectedIndex == 1
                }
                Label {
                    multiline: true
                    topMargin: 0
                    bottomMargin: ui.du(2)
                    text: qsTr("Square or rounded pictures, buttons and message bubbles.")
                    textFormat: TextFormat.Plain
                    textStyle.fontSize: FontSize.PercentageValue
                    textStyle.fontSizeValue: nav.smallSize
                    textStyle.color: ui.palette.secondaryTextOnPlain
                }
            }
        }
    }
}
