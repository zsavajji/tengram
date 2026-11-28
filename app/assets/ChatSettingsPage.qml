import bb.cascades 1.4

// Settings > Chats: saved as they change. Each lives in `settings`.
Page {
    id: page
    titleBar: PageBar {
        title: qsTr("Chats")
    }
    Container {
        // The page colour the user picked (Settings > Appearance > Dark background).
        background: Color.create(nav.pageColor)
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        ScrollView {
            horizontalAlignment: HorizontalAlignment.Fill // filling the page from the start: as wide as its
            verticalAlignment: VerticalAlignment.Fill     // content, it opened narrow and grew (the user, 2026-11-20)
            Container {
                topPadding: ui.du(2)
                leftPadding: ui.du(2)
                rightPadding: ui.du(2)
                bottomPadding: ui.du(2)
                Container {
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }
                    Container {
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                        verticalAlignment: VerticalAlignment.Center
                        Label {
                            text: qsTr("Enter sends")
                            bottomMargin: 0
                        }
                        Label {
                            text: qsTr("Off, Enter starts a new line; the Send action still sends.")
                            multiline: true
                            topMargin: 0
                            textStyle.base: SystemDefaults.TextStyles.SubtitleText
                            textStyle.color: ui.palette.secondaryTextOnPlain
                        }
                    }
                    ToggleButton {
                        verticalAlignment: VerticalAlignment.Center
                        checked: settings.enterSends
                        onCheckedChanged: settings.enterSends = checked
                    }
                }
                // The Passport's keyboard only (ChatPage.qml's focusComposer).
                Container {
                    visible: screenWidth >= 1440
                    topMargin: ui.du(3)
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }
                    Container {
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                        verticalAlignment: VerticalAlignment.Center
                        Label {
                            text: qsTr("Keyboard scrolls messages")
                            bottomMargin: 0
                        }
                        Label {
                            text: qsTr("On, an opened chat leaves the text field alone, so swipes on the keyboard scroll the messages; typing still writes.")
                            multiline: true
                            topMargin: 0
                            textStyle.base: SystemDefaults.TextStyles.SubtitleText
                            textStyle.color: ui.palette.secondaryTextOnPlain
                        }
                    }
                    ToggleButton {
                        verticalAlignment: VerticalAlignment.Center
                        checked: settings.keyboardScroll
                        onCheckedChanged: settings.keyboardScroll = checked
                    }
                }
                Container {
                    topMargin: ui.du(3)
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }
                    Container {
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                        verticalAlignment: VerticalAlignment.Center
                        Label {
                            text: qsTr("Proximity sensor")
                            bottomMargin: 0
                        }
                        Label {
                            text: qsTr("Off, voice notes stay on the speaker and the screen stays on in calls. For a faulty sensor.")
                            multiline: true
                            topMargin: 0
                            textStyle.base: SystemDefaults.TextStyles.SubtitleText
                            textStyle.color: ui.palette.secondaryTextOnPlain
                        }
                    }
                    ToggleButton {
                        verticalAlignment: VerticalAlignment.Center
                        checked: settings.earSensor
                        onCheckedChanged: settings.earSensor = checked
                    }
                }
                Container {
                    topMargin: ui.du(3)
                    Label {
                        text: qsTr("Animated stickers")
                        bottomMargin: 0
                    }
                    Label {
                        text: qsTr("Loop plays them over and over; Play once stops after one go, and a tap plays it again; Off shows them still.")
                        multiline: true
                        topMargin: 0
                        textStyle.base: SystemDefaults.TextStyles.SubtitleText
                        textStyle.color: ui.palette.secondaryTextOnPlain
                    }
                    DropDown {
                        horizontalAlignment: HorizontalAlignment.Fill
                        topMargin: ui.du(1)
                        options: [
                            Option { text: qsTr("Loop"); selected: settings.stickerPlay == 0 },
                            Option { text: qsTr("Play once"); selected: settings.stickerPlay == 1 },
                            Option { text: qsTr("Off"); selected: settings.stickerPlay == 2 }
                        ]
                        onSelectedIndexChanged: {
                            if (selectedIndex >= 0) {
                                settings.stickerPlay = selectedIndex
                            }
                        }
                    }
                }
                Container {
                    topMargin: ui.du(3)
                    Label {
                        text: qsTr("Sticker size")
                        bottomMargin: 0
                    }
                    DropDown {
                        horizontalAlignment: HorizontalAlignment.Fill
                        topMargin: ui.du(1)
                        options: [
                            Option { text: qsTr("Small"); selected: settings.stickerSize == 0 },
                            Option { text: qsTr("Normal"); selected: settings.stickerSize == 1 },
                            Option { text: qsTr("Big"); selected: settings.stickerSize == 2 }
                        ]
                        onSelectedIndexChanged: {
                            if (selectedIndex >= 0) {
                                settings.stickerSize = selectedIndex
                            }
                        }
                    }
                }
            }
        }
    }
}
