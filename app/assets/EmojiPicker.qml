import bb.cascades 1.4

// A strip of the categories over a grid of three rows. Cells are PNGs, never text: scrolling shows unseen emoji, which churned the glyph cache.
// emojis is the EmojiModel; picked is emitted per tap. The magnifier turns the strip into a field that searches by name or shortcode
// (emojis.search), its results in the grid's place; the cross, or the panel closing (endSearch), brings the groups back.
Container {
    id: picker
    signal picked(string emoji)
    signal stickers()
    // The cross was tapped: the page takes the focus back from the field.
    signal searchClosed()
    property bool searching: false
    property bool nothing: false
    // The field has the focus: its keys reach the page's KeyListener too, which would type them into the composer.
    property bool typing: searchField.focused
    function startSearch() {
        searching = true
        searchField.requestFocus()
    }
    function endSearch() {
        if (!searching) {
            return
        }
        searching = false
        searchField.text = ""
        find("")
    }
    function find(text) {
        var rows = text.trim() == "" ? [] : emojis.search(text, 300)
        found.clear()
        if (rows.length > 0) {
            found.append(rows)
        }
        nothing = text.trim() != "" && rows.length == 0
        finds = rows.length
    }
    property int finds: 0
    horizontalAlignment: HorizontalAlignment.Fill
    layout: StackLayout {
        orientation: LayoutOrientation.TopToBottom
    }
    // Passport (1440 px): 14 columns of 103 px at 150 %; nine 160 px cells looked small.
    property real k: screenWidth >= 1440 ? 1.5 : 1
    // The ten groups, the magnifier and the stickers fit a 720 px row.
    property real cellW: screenWidth >= 1440 ? 64 : 58
    property variant cells: []
    function go(k) {
        list.scrollToItem([k], ScrollAnimation.None)
    }
    function mark(k) {
        for (var i = 0; i < cells.length; i++) {
            cells[i].marked = (i == k)
        }
    }
    onCreationCompleted: {
        var groups = emojis.groups()
        var made = []
        for (var i = 0; i < groups.length; i++) {
            var c = cellDef.createObject()
            c.index = i
            c.image = groups[i].image
            c.tapped.connect(picker.go)
            strip.add(c)
            made.push(c)
        }
        cells = made
        mark(0)
    }
    attachedObjects: [
        ArrayDataModel {
            id: found
        },
        ComponentDefinition {
            id: cellDef
            // FocusPolicy.Key, not KeyAndTouch: a touch keeps the composer's keyboard; the focused cell is lit as pressed and Enter taps.
            TapArea {
                id: cell
                property int index
                property alias image: icon.imageSource
                property alias marked: underline.visible
                signal tapped(int index)
                preferredWidth: ui.px(picker.cellW * picker.k)
                preferredHeight: ui.px(72 * picker.k)
                layout: DockLayout {}
                focusPolicy: FocusPolicy.Key
                background: cell.focused ? Color.create(nav.pressColor) : Color.Transparent
                onClicked: cell.tapped(cell.index)
                ImageView {
                    id: icon
                    horizontalAlignment: HorizontalAlignment.Center
                    verticalAlignment: VerticalAlignment.Center
                    preferredWidth: ui.px(54 * picker.k)
                    preferredHeight: ui.px(54 * picker.k)
                }
                Container {
                    id: underline
                    visible: false
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Bottom
                    preferredHeight: ui.px(5)
                    background: ui.palette.primary
                }
            }
        }
    ]
    // Fixed at the end of the first row: the search, and the sticker page.
    Container {
        horizontalAlignment: HorizontalAlignment.Fill
        layout: StackLayout {
            orientation: LayoutOrientation.LeftToRight
        }
        Container {
            id: strip
            visible: !picker.searching
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            layout: StackLayout {
                orientation: LayoutOrientation.LeftToRight
            }
        }
        Container {
            visible: picker.searching
            verticalAlignment: VerticalAlignment.Center
            leftPadding: ui.du(1)
            rightPadding: ui.du(1)
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            TextField {
                id: searchField
                hintText: qsTr("Search emoji")
                input {
                    submitKey: SubmitKey.Done
                    submitKeyFocusBehavior: SubmitKeyFocusBehavior.Keep
                    // Enter takes the first one.
                    onSubmitted: {
                        if (picker.finds > 0) {
                            picker.picked(found.value(0).emoji)
                        }
                    }
                }
                onTextChanging: picker.find(text)
            }
        }
        Container {
            preferredWidth: ui.px(2)
            preferredHeight: ui.px(48 * picker.k)
            verticalAlignment: VerticalAlignment.Center
            background: ui.palette.secondaryTextOnPlain
            opacity: 0.4
        }
        TapArea {
            id: searchBtn
            preferredWidth: ui.px(64 * picker.k)
            preferredHeight: ui.px(72 * picker.k)
            layout: DockLayout {}
            focusPolicy: FocusPolicy.Key
            background: searchBtn.focused ? Color.create(nav.pressColor) : Color.Transparent
            onClicked: {
                if (picker.searching) {
                    picker.endSearch()
                    picker.searchClosed()
                } else {
                    picker.startSearch()
                }
            }
            ImageView {
                visible: !picker.searching
                horizontalAlignment: HorizontalAlignment.Center
                verticalAlignment: VerticalAlignment.Center
                preferredWidth: ui.px(46 * picker.k)
                preferredHeight: ui.px(46 * picker.k)
                imageSource: "asset:///images/search.png"
                filterColor: ui.palette.secondaryTextOnPlain
            }
            Label {
                visible: picker.searching
                horizontalAlignment: HorizontalAlignment.Center
                verticalAlignment: VerticalAlignment.Center
                text: "✕"
                textFormat: TextFormat.Plain
                textStyle.color: ui.palette.secondaryTextOnPlain
            }
        }
        TapArea {
            id: stickersBtn
            visible: !picker.searching
            preferredWidth: ui.px(64 * picker.k)
            preferredHeight: ui.px(72 * picker.k)
            layout: DockLayout {}
            focusPolicy: FocusPolicy.Key
            background: stickersBtn.focused ? Color.create(nav.pressColor) : Color.Transparent
            onClicked: picker.stickers()
            ImageView {
                horizontalAlignment: HorizontalAlignment.Center
                verticalAlignment: VerticalAlignment.Center
                preferredWidth: ui.px(54 * picker.k)
                preferredHeight: ui.px(54 * picker.k)
                imageSource: "asset:///images/stickers.png"
                filterColor: ui.palette.secondaryTextOnPlain
            }
        }
    }
    Container {
        visible: picker.searching && picker.finds == 0
        horizontalAlignment: HorizontalAlignment.Fill
        preferredHeight: list.preferredHeight
        minHeight: list.preferredHeight
        layout: DockLayout {}
        Label {
            visible: picker.nothing
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            text: qsTr("No emoji found")
            textFormat: TextFormat.Plain
            textStyle.color: ui.palette.secondaryTextOnPlain
        }
    }
    ListView {
        visible: picker.searching && picker.finds > 0
        preferredHeight: list.preferredHeight
        property int emojiPx: list.emojiPx
        dataModel: found
        layout: GridListLayout {
            columnCount: screenWidth >= 1440 ? 14 : 9
            cellAspectRatio: 1.0
        }
        listItemComponents: ListItemComponent {
            type: ""
            EmojiCell {
                id: hit
                side: hit.ListItem.view.emojiPx
                source: ListItemData.image
            }
        }
        onTriggered: picker.picked(found.data(indexPath).emoji)
    }
    ListView {
        id: list
        visible: !picker.searching
        preferredHeight: ui.px(screenWidth >= 1440 ? 308 : 240)
        // The emoji's side: 81 px on the Passport, the PNGs' own size; 54 on the Q10, scaled down. Here for the cells: list items can't see context properties.
        property int emojiPx: screenWidth >= 1440 ? 81 : 54
        dataModel: emojis
        // headerMode must be set: a grid's default (None) shows only the groups, as cells, never their emoji.
        layout: GridListLayout {
            columnCount: screenWidth >= 1440 ? 14 : 9
            cellAspectRatio: 1.0
            headerMode: ListHeaderMode.Standard
        }
        attachedObjects: ListScrollStateHandler {
            onFirstVisibleItemChanged: {
                if (firstVisibleItem.length > 0) {
                    picker.mark(firstVisibleItem[0])
                }
            }
        }
        listItemComponents: [
            ListItemComponent {
                type: "header"
                Header {
                    title: ListItemData
                }
            },
            ListItemComponent {
                type: "item"
                EmojiCell {
                    id: item
                    side: item.ListItem.view.emojiPx
                    source: ListItemData.image
                }
            }
        ]
        onTriggered: {
            if (indexPath.length == 2) {
                picker.picked(dataModel.data(indexPath).emoji)
            }
        }
    }
}
