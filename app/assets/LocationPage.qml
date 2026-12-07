import bb.cascades 1.4
import bb.system 1.2
import tengram 1.0

// A Telegram-drawn map (MapPicker, map.get) with a pin at its centre; usable before the GPS fix, which may never come indoors.
// Send location sends the point under the pin; Share live sends the phone's position once found.
Page {
    id: page
    property string jid
    property int topic: 0
    property string thread: ""
    // The message the location replies to, "" for none.
    property string quote: ""
    signal sent()
    // Read by main.qml's nav: no peeking while on top (a map drag read as the swipe that slides the page away).
    property bool noPeek: true
    property real boxW: 0
    property real boxH: 0
    // Drag state: where the finger went down, and the offset kept until the new map takes its place.
    property bool dragging: false
    property real downX: 0
    property real downY: 0
    property real baseX: 0
    property real baseY: 0
    // The map shown now, "" for none: picker.picture once loaded. The pin, chip and box follow it.
    property string shownPicture: ""
    // Status under the map: a problem with its one button, or that the position is still being looked for.
    property string noteText: picker.problem == "location_off" ? qsTr("Location Services are off. Turn them on to send where you are.")
                              : picker.problem == "no_fix" ? qsTr("Couldn't ask for your position. Try again in a moment.")
                              : picker.problem == "map" ? qsTr("Couldn't load the map.")
                              : !picker.searching || picker.located ? ""
                              : picker.slow || page.shownPicture == "" ? qsTr("Looking for your position. It comes from GPS satellites alone, which takes a few minutes and a view of the sky. Meanwhile you can search for an address above, or move the map.")
                              : qsTr("Looking for your position…")
    // The picture goes back at the moment the new map is drawn; earlier, the old map jumped to the middle.
    function settle() {
        page.baseX = 0
        page.baseY = 0
        if (!page.dragging) {
            map.translationX = 0
            map.translationY = 0
        }
    }
    // Filled at the first show: a SystemListDialog has no onCreationCompleted.
    property bool periodsFilled: false
    titleBar: PageBar {
        title: qsTr("Location")
    }
    // Called by LocationAction once jid is set.
    function open() {
        picker.start(page.jid)
    }
    function send() {
        if (!picker.sendPoint(page.jid, page.topic, page.thread, page.quote)) {
            offline.show()
            return
        }
        page.sent()
        nav.pop()
    }
    function sendLive(period) {
        if (!picker.sendLive(page.jid, page.topic, page.thread, page.quote, period)) {
            offline.show()
            return
        }
        page.sent()
        nav.pop()
    }
    function askPeriod() {
        if (!page.periodsFilled) {
            page.periodsFilled = true
            periods.appendItem(qsTr("15 minutes"))
            periods.appendItem(qsTr("1 hour"))
            periods.appendItem(qsTr("8 hours"))
            periods.appendItem(qsTr("Until I turn it off"))
        }
        periods.show()
    }
    actions: [
        ActionItem {
            title: qsTr("Send location")
            imageSource: "file:///usr/share/icons/bb_action_sendtextmessage.png"
            ActionBar.placement: ActionBarPlacement.OnBar
            enabled: page.shownPicture != ""
            onTriggered: page.send()
        },
        ActionItem {
            title: qsTr("Share live")
            imageSource: "file:///usr/share/icons/ic_map_all.png"
            ActionBar.placement: ActionBarPlacement.OnBar
            enabled: picker.located
            onTriggered: page.askPeriod()
        }
    ]
    attachedObjects: [
        MapPicker {
            id: picker
            link: engine
            onPictureChanged: {
                if (picker.picture == page.shownPicture) {
                    page.settle()
                }
            }
            onPlacesChanged: {
                placesModel.clear()
                placesModel.append(picker.places)
            }
        },
        // The view takes the picture only once it loads; a file that fails leaves the old map.
        ImageTracker {
            id: tracker
            imageSource: picker.picture == "" ? "" : "file://" + picker.picture
            onStateChanged: {
                if (state == ResourceState.Loaded) {
                    map.image = tracker.image
                    page.shownPicture = picker.picture
                    page.settle()
                }
            }
        },
        SystemToast {
            id: offline
            body: qsTr("Not sent: Tengram is reconnecting. Try again in a moment.")
        },
        // A tap chooses (dismissOnSelection), so no confirm button.
        SystemListDialog {
            id: periods
            title: qsTr("Share my live location for")
            confirmButton.label: ""
            cancelButton.label: qsTr("Cancel")
            dismissOnSelection: true
            onFinished: {
                if ((value == SystemUiResult.ItemSelection || value == SystemUiResult.ConfirmButtonSelection)
                        && selectedIndices.length > 0) {
                    page.sendLive([900, 3600, 28800, 0][selectedIndices[0]])
                }
            }
        }
    ]
    Container {
        background: Color.create(nav.pageColor)
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        // Enter asks; the places found replace the map until the field is emptied.
        Container {
            horizontalAlignment: HorizontalAlignment.Fill
            leftPadding: ui.du(1)
            rightPadding: ui.du(1)
            topPadding: ui.du(1)
            bottomPadding: ui.du(1)
            TextField {
                id: field
                hintText: qsTr("Search an address or a place")
                input.submitKey: SubmitKey.Search
                input.onSubmitted: picker.find(field.text)
                onTextChanging: {
                    if (text == "") {
                        picker.clearPlaces()
                    }
                }
            }
        }
        Label {
            visible: picker.placesNote != ""
            horizontalAlignment: HorizontalAlignment.Fill
            leftMargin: ui.du(2)
            rightMargin: ui.du(2)
            multiline: true
            text: picker.placesNote == "none" ? qsTr("No place found")
                  : picker.placesNote == "offline" ? qsTr("No answer from the place search. Check the connection.")
                  : qsTr("The place search failed. Try again.")
            textFormat: TextFormat.Plain
            textStyle.textAlign: TextAlign.Center
            textStyle.color: ui.palette.secondaryTextOnPlain
        }
        ListView {
            id: found
            property string pressColor: nav.pressColor
            horizontalAlignment: HorizontalAlignment.Fill
            visible: picker.places.length > 0
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            dataModel: ArrayDataModel {
                id: placesModel
            }
            listItemComponents: ListItemComponent {
                Container {
                    id: item
                    horizontalAlignment: HorizontalAlignment.Fill
                    background: item.ListItem.active ? Color.create(item.ListItem.view.pressColor) : Color.Transparent
                    // A list item is as wide as its content unless it has a quota.
                    Container {
                        horizontalAlignment: HorizontalAlignment.Fill
                        minHeight: ui.du(9)
                        leftPadding: ui.du(2)
                        rightPadding: ui.du(2)
                        topPadding: ui.du(1)
                        bottomPadding: ui.du(1)
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }
                        Container {
                            verticalAlignment: VerticalAlignment.Center
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }
                            Label {
                                bottomMargin: 0
                                multiline: false
                                text: ListItemData.title
                                textFormat: TextFormat.Plain
                            }
                            Label {
                                topMargin: 0
                                visible: ListItemData.detail != ""
                                multiline: true
                                text: ListItemData.detail
                                textFormat: TextFormat.Plain
                                textStyle.base: SystemDefaults.TextStyles.SmallText
                                textStyle.color: ui.palette.secondaryTextOnPlain
                            }
                        }
                    }
                    Container {
                        horizontalAlignment: HorizontalAlignment.Fill
                        preferredHeight: ui.px(2)
                        background: ui.palette.plain
                    }
                }
            }
            onTriggered: picker.goTo(indexPath[0])
        }
        // Nominatim asks to be named where its places show.
        Label {
            visible: picker.places.length > 0
            horizontalAlignment: HorizontalAlignment.Center
            text: "© OpenStreetMap contributors"
            textFormat: TextFormat.Plain
            textStyle.base: SystemDefaults.TextStyles.SmallText
            textStyle.color: ui.palette.secondaryTextOnPlain
        }
        Container {
            visible: picker.places.length == 0
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            horizontalAlignment: HorizontalAlignment.Fill
            layout: DockLayout {}
            // Under the map, so it never covers the map's buttons.
            Container {
                horizontalAlignment: HorizontalAlignment.Fill
                verticalAlignment: page.shownPicture == "" ? VerticalAlignment.Center : VerticalAlignment.Fill
                ActivityIndicator {
                    visible: page.shownPicture == "" && picker.busy
                    running: page.shownPicture == "" && picker.busy
                    horizontalAlignment: HorizontalAlignment.Center
                    preferredWidth: ui.du(12)
                    preferredHeight: ui.du(12)
                }
                Container {
                    id: box
                    visible: page.shownPicture != ""
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1
                    }
                    horizontalAlignment: HorizontalAlignment.Fill
                    layout: DockLayout {}
                    attachedObjects: LayoutUpdateHandler {
                        onLayoutFrameChanged: {
                            page.boxW = layoutFrame.width
                            page.boxH = layoutFrame.height
                        }
                    }
                    // Touches over the map bubble up here; the centre moves on release (MapPicker.moved).
                    // Shares are of the box's longer side (AspectFill). Under 2 du is a tap.
                    onTouch: {
                        if (event.isDown()) {
                            page.dragging = true
                            page.downX = event.windowX
                            page.downY = event.windowY
                        } else if (event.isMove() && page.dragging) {
                            map.translationX = page.baseX + event.windowX - page.downX
                            map.translationY = page.baseY + event.windowY - page.downY
                        } else if ((event.isUp() || event.isCancel()) && page.dragging) {
                            page.dragging = false
                            // The last move's offset, not the up's position: a cancel's may be anywhere.
                            var dx = map.translationX - page.baseX
                            var dy = map.translationY - page.baseY
                            var side = Math.max(page.boxW, page.boxH)
                            if (Math.max(Math.abs(dx), Math.abs(dy)) < ui.du(2) || side <= 0) {
                                map.translationX = page.baseX
                                map.translationY = page.baseY
                            } else {
                                page.baseX = map.translationX
                                page.baseY = map.translationY
                                picker.moved(dx / side, dy / side)
                            }
                        }
                    }
                    // The picture is the tracker's: no imageSource here.
                    ImageView {
                        id: map
                        horizontalAlignment: HorizontalAlignment.Fill
                        verticalAlignment: VerticalAlignment.Fill
                        scalingMethod: ScalingMethod.AspectFill
                        loadEffect: ImageViewLoadEffect.None
                        // No implicit animation: the picture follows the finger.
                        attachedObjects: ImplicitAnimationController {
                            enabled: false
                        }
                    }
                    // The pin's tip is the image's centre.
                    ImageView {
                        horizontalAlignment: HorizontalAlignment.Center
                        verticalAlignment: VerticalAlignment.Center
                        preferredWidth: ui.du(12)
                        preferredHeight: ui.du(12)
                        scalingMethod: ScalingMethod.AspectFit
                        loadEffect: ImageViewLoadEffect.None
                        imageSource: "asset:///images/map_pin.png"
                    }
                    // Padding: a docked control's margins are ignored.
                    Container {
                        horizontalAlignment: HorizontalAlignment.Left
                        verticalAlignment: VerticalAlignment.Top
                        leftPadding: ui.du(1)
                        topPadding: ui.du(1)
                        Container {
                            background: Color.create("#80000000")
                            leftPadding: ui.du(1)
                            rightPadding: ui.du(1)
                            topPadding: ui.du(1)
                            bottomPadding: ui.du(1)
                            Label {
                                multiline: false
                                text: picker.mine ? qsTr("Your position") + (picker.accuracyText != "" ? " · " + qsTr("accurate to %1").arg(picker.accuracyText) : "")
                                                  : qsTr("The point under the pin")
                                textFormat: TextFormat.Plain
                                textStyle.base: SystemDefaults.TextStyles.SmallText
                                textStyle.color: Color.White
                            }
                        }
                    }
                    Container {
                        horizontalAlignment: HorizontalAlignment.Right
                        verticalAlignment: VerticalAlignment.Center
                        rightPadding: ui.du(1)
                        JumpButton {
                            glyph: "+"
                            onTapped: picker.zoomBy(1)
                        }
                        JumpButton {
                            glyph: "−"
                            onTapped: picker.zoomBy(-1)
                        }
                        JumpButton {
                            image: "asset:///images/locate.png"
                            onTapped: picker.locate()
                        }
                    }
                    Container {
                        horizontalAlignment: HorizontalAlignment.Right
                        verticalAlignment: VerticalAlignment.Top
                        rightPadding: ui.du(1)
                        topPadding: ui.du(1)
                        ActivityIndicator {
                            running: page.shownPicture != "" && picker.busy
                            preferredWidth: ui.du(6)
                            preferredHeight: ui.du(6)
                        }
                    }
                }
                Container {
                    visible: page.noteText != ""
                    horizontalAlignment: HorizontalAlignment.Fill
                    leftPadding: ui.du(2)
                    rightPadding: ui.du(2)
                    topPadding: ui.du(1)
                    bottomPadding: ui.du(1)
                    Label {
                        horizontalAlignment: HorizontalAlignment.Fill
                        multiline: true
                        text: page.noteText
                        textFormat: TextFormat.Plain
                        textStyle.base: SystemDefaults.TextStyles.SmallText
                        textStyle.textAlign: TextAlign.Center
                        textStyle.color: ui.palette.textOnPlain
                    }
                    Button {
                        visible: picker.problem != ""
                        horizontalAlignment: HorizontalAlignment.Center
                        text: picker.problem == "location_off" ? qsTr("Location settings") : qsTr("Try again")
                        onClicked: picker.problem == "location_off" ? picker.openSettings()
                                   : picker.problem == "map" ? picker.reload() : picker.locate()
                    }
                }
            }
        }
    }
}
