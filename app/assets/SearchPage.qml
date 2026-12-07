import bb.cascades 1.4
import bb.system 1.2
import tengram 1.0

// Telegram's own search in place of the chat list's filter, with tabs Chats, Channels and Apps in the title bar. No text: the people written to most and recent chats;
// with text: the chats Tengram knows, then "Global search". On Chats, message search follows and loads more at the list's end.
Page {
    id: page
    // The text in the field: the field's own `text` doesn't notify a binding while typing.
    property string typed: ""
    // Declared before the title bar, so `search` exists when the bar first says which tab is selected.
    attachedObjects: [
        ChatSearch {
            id: search
            link: engine
        },
        SystemToast {
            id: noOpen
            body: qsTr("This chat can't be opened from here")
        }
    ]
    // A stock Segmented bar takes no colour, so a FreeForm bar holds a SegmentedControl on the app's bar colour.
    titleBar: TitleBar {
        kind: TitleBarKind.FreeForm
        scrollBehavior: TitleBarScrollBehavior.Sticky
        kindProperties: FreeFormTitleBarKindProperties {
            Container {
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: VerticalAlignment.Fill
                background: Color.create(nav.headerColor)
                leftPadding: ui.du(1)
                rightPadding: ui.du(1)
                layout: DockLayout {}
                SegmentedControl {
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Center
                    options: [
                        Option { text: qsTr("Chats"); value: "chats"; selected: true },
                        Option { text: qsTr("Channels"); value: "channels" },
                        Option { text: qsTr("Apps"); value: "apps" }
                    ]
                    onSelectedValueChanged: search.tab = selectedValue
                }
            }
        }
    }
    onCreationCompleted: search.ask()
    // Called after the push, so on the Q10 typing searches at once.
    function focusSearch() {
        field.requestFocus()
    }
    // A person or bot opens as a contact page's Message does (the chat may not exist yet); a public group or channel not joined opens with Join.
    function open(r) {
        // A message found: its chat opens over this page and jumps to it; a forum opens its topics page, which has no jump.
        // Not remembered: a message is not a found chat.
        if (r.msg) {
            var chat = chats.chat(r.jid)
            if (!chat.jid) {
                noOpen.show()
                return
            }
            var opened = nav.at(0).openChat(chat)
            if (opened.jump) {
                opened.jump(r.id)
            }
            return
        }
        search.remember(r.jid)
        if (r.member) {
            nav.openRequested(r.jid)
        } else if (r.kind == "person" || r.kind == "bot") {
            nav.openRow({"jid": r.jid, "kind": 0, "name": r.name, "initials": r.initials, "color": r.color,
                         "photo": r.photo || ""})
        } else if (r.username) {
            // A public group or channel not joined: read-only with Join in the composer's place (ChatPage.notJoined).
            nav.at(0).openChat({"jid": r.jid, "kind": r.kind == "channel" ? 3 : 1, "name": r.name, "initials": r.initials,
                                "color": r.color, "photo": r.photo || ""})
        } else {
            noOpen.show()
        }
    }
    Container {
        background: Color.create(nav.pageColor)
        layout: DockLayout {}
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        Container {
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            TextField {
                id: field
                hintText: qsTr("Search")
                input.submitKey: SubmitKey.Search
                // The Passport: Enter hands the focus to the results so the keyboard's swipes scroll them; a tap on the field takes it back.
                input.onSubmitted: if (screenWidth >= 1440) results.requestFocus()
                onTextChanging: {
                    page.typed = text
                    search.query = text
                }
            }
            // The strip's height comes from a hidden copy of a cell behind it: the text size varies, and a height made of the parts squeezed the tiles.
            Container {
                visible: page.typed == "" && search.hasTop
                horizontalAlignment: HorizontalAlignment.Fill
                minHeight: cellProbe.measured
                layout: DockLayout {}
                Container {
                    id: cellProbe
                    property real measured: ui.du(19)
                    opacity: 0
                    topPadding: ui.du(1)
                    bottomPadding: ui.du(1)
                    Tile {
                        minWidth: ui.du(11)
                        maxWidth: ui.du(11)
                        minHeight: ui.du(11)
                        maxHeight: ui.du(11)
                        bottomMargin: ui.du(0.5)
                    }
                    Label {
                        text: "Mg"
                        textStyle.base: nav.emojiStyle
                        textStyle.fontSize: FontSize.PercentageValue
                        textStyle.fontSizeValue: nav.smallSize
                    }
                    attachedObjects: LayoutUpdateHandler {
                        onLayoutFrameChanged: cellProbe.measured = layoutFrame.height
                    }
                }
                ListView {
                    property variant emojiStyle: nav.emojiStyle
                    property int smallSize: nav.smallSize
                    property string pressColor: nav.pressColor
                    property variant look: settings
                    horizontalAlignment: HorizontalAlignment.Fill
                    preferredHeight: cellProbe.measured
                    minHeight: cellProbe.measured
                    dataModel: search.top
                    layout: StackListLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }
                    scrollIndicatorMode: ScrollIndicatorMode.None
                    onTriggered: page.open(dataModel.data(indexPath))
                    listItemComponents: ListItemComponent {
                        type: ""
                        Container {
                            id: cell
                            preferredWidth: ui.du(15)
                            topPadding: ui.du(1)
                            bottomPadding: ui.du(1)
                            background: cell.ListItem.active ? Color.create(cell.ListItem.view.pressColor) : Color.Transparent
                            Tile {
                                horizontalAlignment: HorizontalAlignment.Center
                                minWidth: ui.du(11)
                                maxWidth: ui.du(11)
                                minHeight: ui.du(11)
                                maxHeight: ui.du(11)
                                bottomMargin: ui.du(0.5)
                                look: cell.ListItem.view.look
                                tint: ListItemData.color
                                initials: ListItemData.initials
                                photo: ListItemData.photo || ""
                                emojiStyle: cell.ListItem.view.emojiStyle
                            }
                            Label {
                                horizontalAlignment: HorizontalAlignment.Fill
                                text: ListItemData.first
                                textFormat: TextFormat.Plain
                                textStyle.base: cell.ListItem.view.emojiStyle
                                textStyle.fontSize: FontSize.PercentageValue
                                textStyle.fontSizeValue: cell.ListItem.view.smallSize
                                textStyle.textAlign: TextAlign.Center
                            }
                        }
                    }
                }
            }
            ListView {
                id: results
                focusPolicy: screenWidth >= 1440 ? FocusPolicy.Key : FocusPolicy.Default
                eventHandlers: KeyboardScroll {
                    list: results
                }
                property variant emojiStyle: nav.emojiStyle
                property int bodySize: nav.bodySize
                property int smallSize: nav.smallSize
                property string pressColor: nav.pressColor
                property variant look: settings
                dataModel: search.results
                attachedObjects: [
                    ListScrollStateHandler {
                        onAtEndChanged: {
                            if (atEnd) {
                                search.more()
                            }
                        }
                    }
                ]
                // A list item doesn't see the page's ids: "Clear all" comes through the view.
                function clearRecent() {
                    search.clearRecent()
                }
                function itemType(data, indexPath) {
                    return data.header ? "header" : ""
                }
                onTriggered: {
                    var r = dataModel.data(indexPath)
                    if (!r.header) {
                        page.open(r)
                    }
                }
                listItemComponents: [
                    ListItemComponent {
                        type: "header"
                        Container {
                            id: head
                            horizontalAlignment: HorizontalAlignment.Fill
                            leftPadding: ui.du(1.5)
                            rightPadding: ui.du(1.5)
                            topPadding: ui.du(1.5)
                            bottomPadding: ui.du(0.5)
                            layout: StackLayout {
                                orientation: LayoutOrientation.LeftToRight
                            }
                            Label {
                                verticalAlignment: VerticalAlignment.Center
                                layoutProperties: StackLayoutProperties {
                                    spaceQuota: 1
                                }
                                text: ListItemData.header
                                textFormat: TextFormat.Plain
                                textStyle.fontSize: FontSize.PercentageValue
                                textStyle.fontSizeValue: head.ListItem.view.smallSize
                                textStyle.color: ui.palette.secondaryTextOnPlain
                            }
                            // A separate button so the trackpad reaches it (FocusPolicy.Key: a touch leaves the search field's focus alone); dimmed with the focus, Enter taps.
                            Label {
                                id: clearBtn
                                visible: !!ListItemData.clear
                                verticalAlignment: VerticalAlignment.Center
                                focusPolicy: FocusPolicy.Key
                                opacity: clearBtn.focused ? 0.5 : 1
                                text: qsTr("Clear all")
                                textFormat: TextFormat.Plain
                                textStyle.fontSize: FontSize.PercentageValue
                                textStyle.fontSizeValue: head.ListItem.view.smallSize
                                textStyle.color: ui.palette.primary
                                gestureHandlers: TapHandler {
                                    onTapped: head.ListItem.view.clearRecent()
                                }
                                keyListeners: KeyListener {
                                    onKeyReleased: {
                                        if (event.key == 13 || event.key == 10) {
                                            head.ListItem.view.clearRecent()
                                        }
                                    }
                                }
                            }
                        }
                    },
                    ListItemComponent {
                        type: ""
                        ContactRow {
                            contact: ListItemData
                        }
                    }
                ]
            }
        }
        Busy {
            running: search.busy && search.empty && !search.hasTop
            text: qsTr("Searching…")
        }
        Label {
            visible: search.searched && page.typed != "" && search.empty
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            multiline: true
            textStyle.textAlign: TextAlign.Center
            textStyle.color: ui.palette.secondaryTextOnPlain
            text: qsTr("No results")
        }
    }
}
