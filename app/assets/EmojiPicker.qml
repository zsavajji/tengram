import bb.cascades 1.4

// A strip of the categories over a grid of three rows. Cells are PNGs, never text: scrolling shows unseen emoji, which churned the glyph cache.
// emojis is the EmojiModel; picked is emitted per tap.
Container {
    id: picker
    signal picked(string emoji)
    signal stickers()
    horizontalAlignment: HorizontalAlignment.Fill
    layout: StackLayout {
        orientation: LayoutOrientation.TopToBottom
    }
    // Passport (1440 px): 14 columns of 103 px at 150 %; nine 160 px cells looked small.
    property real k: screenWidth >= 1440 ? 1.5 : 1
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
    attachedObjects: ComponentDefinition {
        id: cellDef
        // FocusPolicy.Key, not KeyAndTouch: a touch keeps the composer's keyboard; the focused cell is lit as pressed and Enter taps.
        TapArea {
            id: cell
            property int index
            property alias image: icon.imageSource
            property alias marked: underline.visible
            signal tapped(int index)
            preferredWidth: ui.px(64 * picker.k)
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
    // Fixed at the end of the first row: it opens the sticker page, it is not a group.
    Container {
        horizontalAlignment: HorizontalAlignment.Fill
        layout: StackLayout {
            orientation: LayoutOrientation.LeftToRight
        }
        Container {
            id: strip
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            layout: StackLayout {
                orientation: LayoutOrientation.LeftToRight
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
            id: stickersBtn
            preferredWidth: ui.px(72 * picker.k)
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
    ListView {
        id: list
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
                Container {
                    id: item
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Fill
                    layout: DockLayout {}
                    ImageView {
                        horizontalAlignment: HorizontalAlignment.Center
                        verticalAlignment: VerticalAlignment.Center
                        preferredWidth: ui.px(item.ListItem.view.emojiPx)
                        preferredHeight: ui.px(item.ListItem.view.emojiPx)
                        imageSource: ListItemData.image
                        // An asset is otherwise read and decoded on the UI thread, a row of cells at a time as the grid scrolls.
                        loadEffect: ImageViewLoadEffect.DefaultDeferred
                    }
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
