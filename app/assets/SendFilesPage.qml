import bb.cascades 1.4

// Several files picked to send: a carousel (one large at a time, the next peeking) with a cross that drops each and a tap that opens the system's editor,
// then the Album and As files toggles and the caption. No title bar: it didn't fit with one.
// The page only collects: send() goes to ChatPage.sendFiles, which sends and pops it. items are {path, png, info} (png: the PNG a JPEG was made from, "" for none;
// info: MediaOpener.fileInfo), caption the composer's text, media the chat page's MediaOpener. Set after createObject(), media first.
Page {
    id: page
    property variant items
    property string caption: ""
    property variant media
    // The cell the editor was opened on, until it hands a file back.
    property int editing: -1
    signal send(variant items, bool group, bool asFile, string caption)
    // kind: 0 a picture (with its preview), 1 a video, 2 anything else. info keeps no image: the model holds plain maps.
    function entry(path, png, info) {
        var ext = path.substring(path.lastIndexOf(".") + 1).toLowerCase()
        var preview = ext == "jpg" || ext == "jpeg" ? media.composePreview(path) : ""
        var video = ext == "mp4" || ext == "3gp" || ext == "mov"
        return {"path": path, "png": png, "preview": preview, "kind": preview != "" ? 0 : video ? 1 : 2,
                "info": {"name": info.name, "sizeText": info.sizeText, "picture": info.picture}}
    }
    onItemsChanged: {
        files.clear()
        for (var i = 0; i < items.length; i++) {
            files.append(entry(items[i].path, items[i].png, items[i].info))
        }
    }
    function drop(index) {
        files.removeAt(index)
        if (files.size() == 0 && nav.top == page) {
            nav.pop()
        }
    }
    function edit(index) {
        editing = index
        var item = files.value(index)
        media.editPicture(item.png != "" ? item.png : item.path)
    }
    function edited(path) {
        if (editing < 0 || editing >= files.size()) {
            return
        }
        var png = ""
        if (/\.png$/i.test(path)) {
            var jpg = media.asJpeg(path)
            if (jpg) {
                png = path
                path = jpg
            }
        }
        var info = media.fileInfo(path)
        if (info.name) {
            files.replace(editing, entry(path, png, info))
        }
        editing = -1
    }
    function all() {
        var list = []
        for (var i = 0; i < files.size(); i++) {
            list.push(files.value(i))
        }
        return list
    }
    // `lit` is the trackpad focus.
    function chipColor(on, lit) {
        return on ? ui.palette.primary : Color.create(lit ? "#80808080" : "#40808080")
    }
    property bool group: true
    property bool asFile: false
    Container {
        background: Color.create(nav.pageColor)
        attachedObjects: LayoutUpdateHandler {
            onLayoutFrameChanged: carousel.preferredHeight = Math.round(layoutFrame.height * 0.72)
        }
        ListView {
            id: carousel
            // The last cell is wider by the strip where the next file shows, so it can line up with the leading edge: narrower, the snap pulled it back.
            property real peek: ui.du(7)
            // A list item has its own context without nav (ReferenceError): the cells read these.
            property variant emojiStyle: nav.emojiStyle
            property real bodySize: nav.bodySize
            property real smallSize: nav.smallSize
            property real cellWidth: 0
            property int count: 0
            // A list item reaches settings only through its view.
            property bool round: settings.round
            attachedObjects: LayoutUpdateHandler {
                onLayoutFrameChanged: carousel.cellWidth = layoutFrame.width - carousel.peek
            }
            function drop(index) {
                page.drop(index)
            }
            function edit(index) {
                page.edit(index)
            }
            dataModel: ArrayDataModel {
                id: files
                onItemAdded: carousel.count = size()
                onItemRemoved: carousel.count = size()
                onItemsChanged: carousel.count = size()
            }
            layout: StackListLayout {
                orientation: LayoutOrientation.LeftToRight
            }
            snapMode: SnapMode.LeadingEdge
            flickMode: FlickMode.SingleItem
            scrollIndicatorMode: ScrollIndicatorMode.None
            listItemComponents: [
                ListItemComponent {
                    Container {
                        id: cell
                        property bool last: cell.ListItem.indexPath[0] == cell.ListItem.view.count - 1
                        preferredWidth: cell.ListItem.view.cellWidth + (cell.last ? cell.ListItem.view.peek : 0)
                        preferredHeight: cell.ListItem.view.preferredHeight
                        topPadding: ui.du(1)
                        bottomPadding: ui.du(1)
                        leftPadding: ui.du(1)
                        rightPadding: cell.last ? cell.ListItem.view.peek : 0
                        Container {
                            horizontalAlignment: HorizontalAlignment.Fill
                            verticalAlignment: VerticalAlignment.Fill
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }
                            layout: DockLayout {
                            }
                            background: Color.create("#20808080")
                            ImageView {
                                visible: ListItemData.kind == 0
                                horizontalAlignment: HorizontalAlignment.Fill
                                verticalAlignment: VerticalAlignment.Fill
                                imageSource: ListItemData.preview != "" ? "file://" + ListItemData.preview : ""
                                scalingMethod: ScalingMethod.AspectFit
                                loadEffect: ImageViewLoadEffect.None
                                gestureHandlers: TapHandler {
                                    onTapped: cell.ListItem.view.edit(cell.ListItem.indexPath[0])
                                }
                            }
                            Container {
                                visible: ListItemData.kind != 0
                                gestureHandlers: TapHandler {
                                    onTapped: if (ListItemData.kind == 1) cell.ListItem.view.edit(cell.ListItem.indexPath[0])
                                }
                                horizontalAlignment: HorizontalAlignment.Fill
                                verticalAlignment: VerticalAlignment.Center
                                leftPadding: ui.du(2)
                                rightPadding: ui.du(2)
                                Label {
                                    horizontalAlignment: HorizontalAlignment.Center
                                    text: ListItemData.kind == 1 ? "🎬" : "📎"
                                    textFormat: TextFormat.Plain
                                    textStyle.base: cell.ListItem.view.emojiStyle
                                    textStyle.fontSize: FontSize.PercentageValue
                                    textStyle.fontSizeValue: 300
                                }
                                Label {
                                    horizontalAlignment: HorizontalAlignment.Center
                                    multiline: true
                                    text: ListItemData.info.name
                                    textFormat: TextFormat.Plain
                                    textStyle.base: cell.ListItem.view.emojiStyle
                                    textStyle.textAlign: TextAlign.Center
                                    textStyle.fontSize: FontSize.PercentageValue
                                    textStyle.fontSizeValue: cell.ListItem.view.bodySize
                                }
                                Label {
                                    horizontalAlignment: HorizontalAlignment.Center
                                    multiline: false
                                    text: ListItemData.info.sizeText
                                    textFormat: TextFormat.Plain
                                    textStyle.base: cell.ListItem.view.emojiStyle
                                    textStyle.fontSize: FontSize.PercentageValue
                                    textStyle.fontSizeValue: cell.ListItem.view.smallSize
                                    textStyle.color: ui.palette.secondaryTextOnPlain
                                }
                            }
                            Container {
                                horizontalAlignment: HorizontalAlignment.Left
                                verticalAlignment: VerticalAlignment.Bottom
                                leftPadding: ui.du(1)
                                rightPadding: ui.du(1)
                                background: Color.create("#99000000")
                                Label {
                                    text: (cell.ListItem.indexPath[0] + 1) + " / " + cell.ListItem.view.count
                                    textFormat: TextFormat.Plain
                                    textStyle.color: Color.White
                                    textStyle.fontSize: FontSize.PercentageValue
                                    textStyle.fontSizeValue: cell.ListItem.view.bodySize
                                }
                            }
                            // A separate button so the trackpad reaches it: FocusPolicy.Key (a touch leaves the focus and the caption's keyboard alone), lit in the primary colour, Enter taps.
                            // The padded box is its own Container so Round mode's disc covers the padding; both boxes need a size: circle.png's disc made each 256 px.
                            TapArea {
                                id: editBtn
                                visible: ListItemData.kind <= 1
                                preferredWidth: ui.du(7)
                                preferredHeight: ui.du(7)
                                horizontalAlignment: HorizontalAlignment.Right
                                verticalAlignment: VerticalAlignment.Bottom
                                focusPolicy: FocusPolicy.Key
                                background: cell.ListItem.view.round ? Color.Transparent : editBtn.focused ? ui.palette.primary : Color.create("#99000000")
                                layout: DockLayout {}
                                onClicked: cell.ListItem.view.edit(cell.ListItem.indexPath[0])
                                RoundFill {
                                    visible: cell.ListItem.view.round
                                    filterColor: editBtn.focused ? ui.palette.primary : Color.create("#99000000")
                                }
                                Container {
                                    leftPadding: ui.du(1)
                                    rightPadding: ui.du(1)
                                    topPadding: ui.du(1)
                                    bottomPadding: ui.du(1)
                                    ImageView {
                                        imageSource: "file:///usr/share/icons/ic_edit.png"
                                        preferredWidth: ui.du(5)
                                        preferredHeight: ui.du(5)
                                        scalingMethod: ScalingMethod.AspectFit
                                        filterColor: Color.White
                                    }
                                }
                            }
                            // The cross is a sibling of the picture so its tap isn't the picture's.
                            TapArea {
                                id: dropBtn
                                preferredWidth: ui.du(7)
                                preferredHeight: ui.du(7)
                                horizontalAlignment: HorizontalAlignment.Right
                                verticalAlignment: VerticalAlignment.Top
                                focusPolicy: FocusPolicy.Key
                                background: cell.ListItem.view.round ? Color.Transparent : dropBtn.focused ? ui.palette.primary : Color.create("#99000000")
                                layout: DockLayout {}
                                onClicked: cell.ListItem.view.drop(cell.ListItem.indexPath[0])
                                RoundFill {
                                    visible: cell.ListItem.view.round
                                    filterColor: dropBtn.focused ? ui.palette.primary : Color.create("#99000000")
                                }
                                Container {
                                    horizontalAlignment: HorizontalAlignment.Center
                                    verticalAlignment: VerticalAlignment.Center
                                    Label {
                                        text: "✕"
                                        textFormat: TextFormat.Plain
                                        textStyle.color: Color.White
                                    }
                                }
                            }
                        }
                    }
                }
            ]
        }
        Container {
            horizontalAlignment: HorizontalAlignment.Fill
            leftPadding: ui.du(1)
            rightPadding: ui.du(1)
            topPadding: ui.du(1)
            layout: StackLayout {
                orientation: LayoutOrientation.LeftToRight
            }
            // FocusPolicy.Key, not KeyAndTouch: a touch leaves the focus (and the keyboard) in the caption.
            TapArea {
                id: albumChip
                rightMargin: ui.du(1)
                focusPolicy: FocusPolicy.Key
                opacity: page.group && albumChip.focused ? 0.7 : 1
                background: settings.round ? Color.Transparent : page.chipColor(page.group, albumChip.focused)
                layout: DockLayout {}
                onClicked: page.group = !page.group
                RoundFill {
                    pill: true
                    filterColor: page.chipColor(page.group, albumChip.focused)
                }
                Container {
                    leftPadding: ui.du(2)
                    rightPadding: ui.du(2)
                    topPadding: ui.du(1)
                    bottomPadding: ui.du(1)
                    Label {
                        text: (page.group ? "✓ " : "") + qsTr("Album")
                        textFormat: TextFormat.Plain
                        textStyle.color: page.group ? Color.White : ui.palette.textOnPlain
                        textStyle.fontSize: FontSize.PercentageValue
                        textStyle.fontSizeValue: nav.bodySize
                    }
                }
            }
            TapArea {
                id: filesChip
                focusPolicy: FocusPolicy.Key
                opacity: page.asFile && filesChip.focused ? 0.7 : 1
                background: settings.round ? Color.Transparent : page.chipColor(page.asFile, filesChip.focused)
                layout: DockLayout {}
                onClicked: page.asFile = !page.asFile
                RoundFill {
                    pill: true
                    filterColor: page.chipColor(page.asFile, filesChip.focused)
                }
                Container {
                    leftPadding: ui.du(2)
                    rightPadding: ui.du(2)
                    topPadding: ui.du(1)
                    bottomPadding: ui.du(1)
                    Label {
                        text: (page.asFile ? "✓ " : "") + qsTr("As files")
                        textFormat: TextFormat.Plain
                        textStyle.color: page.asFile ? Color.White : ui.palette.textOnPlain
                        textStyle.fontSize: FontSize.PercentageValue
                        textStyle.fontSizeValue: nav.bodySize
                    }
                }
            }
        }
        Container {
            horizontalAlignment: HorizontalAlignment.Fill
            leftPadding: ui.du(1)
            rightPadding: ui.du(1)
            topPadding: ui.du(1)
            bottomPadding: ui.du(1)
            TextArea {
                id: captionField
                hintText: qsTr("Caption")
                text: page.caption
                textFormat: TextFormat.Plain
                textStyle.base: nav.emojiStyle
                autoSize.maxLineCount: 2
            }
        }
    }
    actions: [
        ActionItem {
            title: qsTr("Send")
            imageSource: "file:///usr/share/icons/bb_action_sendtextmessage.png"
            ActionBar.placement: ActionBarPlacement.Signature
            onTriggered: page.send(page.all(), page.group, page.asFile, captionField.text.trim())
        }
    ]
}
