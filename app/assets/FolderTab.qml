import bb.cascades 1.4

// One tab of FolderTabs: the folder's name (or "All chats") and its unread count. FolderTabs sets info, {id, name, unread, loud, shareable}, and on;
// a long press's actions are given to each by FolderTabs. The trackpad reaches it: it takes the focus and is lit with it, Enter selects.
TapArea {
    id: tab
    property variant info
    property bool on: false
    property bool pressed: false
    property int bodySize: nav.bodySize
    property int smallSize: nav.smallSize
    // The Passport (1440 px): a larger button around the words, to tap (the pill was only as tall as its line of text), and room
    // between the tabs. The strips are 8 du there with 1 du above and under the row.
    property bool big: screenWidth >= 1440
    leftMargin: ui.du(big ? 1 : 0)
    minHeight: ui.du(big ? 6 * settings.textScale : 0)
    verticalAlignment: VerticalAlignment.Fill
    layout: DockLayout {}
    focusPolicy: FocusPolicy.KeyAndTouch
    // A pill in Round mode (the RoundFill below), else a plain background.
    background: settings.round ? Color.Transparent : tab.on ? Color.create("#33FFFFFF") : tab.pressed || tab.focused ? Color.create("#1FFFFFFF") : Color.Transparent
    onTouch: tab.pressed = event.isDown() || event.isMove()
    onTouchExit: tab.pressed = false
    RoundFill {
        pill: true
        visible: settings.round && (tab.on || tab.pressed || tab.focused)
        filterColor: Color.White
        opacity: tab.on ? 0.2 : 0.12
    }
    Container {
        verticalAlignment: VerticalAlignment.Center
        leftPadding: ui.du(tab.big ? 3.2 : 1.6)
        rightPadding: ui.du(tab.big ? 3.2 : 1.6)
        layout: StackLayout {
            orientation: LayoutOrientation.LeftToRight
        }
        Label {
            verticalAlignment: VerticalAlignment.Center
            text: !tab.info ? "" : tab.info.id == 0 ? qsTr("All chats") : tab.info.name
            textFormat: TextFormat.Plain
            topMargin: 0
            bottomMargin: 0
            rightMargin: 0
            opacity: tab.on ? 1 : 0.7
            textStyle.base: nav.emojiStyle
            textStyle.fontSize: FontSize.PercentageValue
            textStyle.fontSizeValue: tab.bodySize
            textStyle.color: Color.White
        }
        // White with the bar's colour for the count when something loud is unread, else dimmed.
        Container {
            visible: !!tab.info && tab.info.unread > 0
            verticalAlignment: VerticalAlignment.Center
            leftMargin: ui.du(0.8)
            minWidth: ui.du(2.8)
            minHeight: ui.du(2.8)
            layout: DockLayout {}
            background: settings.round ? Color.Transparent : !!tab.info && tab.info.loud ? Color.White : Color.create("#59FFFFFF")
            RoundFill {
                pill: true
                filterColor: Color.White
                opacity: !!tab.info && tab.info.loud ? 1 : 0.35
            }
            Container {
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Center
                leftPadding: ui.du(0.8)
                rightPadding: ui.du(0.8)
                Label {
                    horizontalAlignment: HorizontalAlignment.Center
                    text: tab.info ? tab.info.unread : ""
                    topMargin: 0
                    bottomMargin: 0
                    textStyle.base: SystemDefaults.TextStyles.SmallText
                    textStyle.fontSize: FontSize.PercentageValue
                    textStyle.fontSizeValue: tab.smallSize
                    textStyle.fontWeight: FontWeight.Bold
                    textStyle.textAlign: TextAlign.Center
                    textStyle.color: !!tab.info && tab.info.loud ? Color.create(nav.headerColor) : Color.White
                }
            }
        }
    }
}
