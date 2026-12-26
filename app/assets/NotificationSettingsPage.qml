import bb.cascades 1.4

// Settings > Notifications: saved as they change.
Page {
    id: page
    titleBar: PageBar {
        title: qsTr("Notifications")
    }
    attachedObjects: ComponentDefinition {
        id: ringtoneDef
        source: "RingtonePage.qml"
    }
    Container {
        background: Color.create(nav.pageColor)
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        ScrollView {
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill // filled from the start: content-wide, it opened narrow and grew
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
                            text: qsTr("Notification preview")
                            bottomMargin: 0
                        }
                        Label {
                            text: qsTr("Off, a notification says \"New message\" instead of the text.")
                            multiline: true
                            topMargin: 0
                            textStyle.base: SystemDefaults.TextStyles.SubtitleText
                            textStyle.color: ui.palette.secondaryTextOnPlain
                        }
                    }
                    ToggleButton {
                        verticalAlignment: VerticalAlignment.Center
                        checked: settings.notifyPreview
                        onCheckedChanged: settings.notifyPreview = checked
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
                            text: qsTr("Call ringtone")
                            bottomMargin: 0
                        }
                        Label {
                            text: settings.ringtone == "" ? qsTr("Standard ringtone") : settings.ringtoneName(settings.ringtone)
                            topMargin: 0
                            textStyle.base: SystemDefaults.TextStyles.SubtitleText
                            textStyle.color: ui.palette.secondaryTextOnPlain
                        }
                    }
                    Button {
                        verticalAlignment: VerticalAlignment.Center
                        preferredWidth: ui.du(20)
                        text: qsTr("Change")
                        onClicked: nav.push(ringtoneDef.createObject())
                    }
                }
                // What the Hub's own Delete on a Tengram item does (prefs hubDeleteChat).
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
                            text: qsTr("Hub Delete deletes the chat")
                            bottomMargin: 0
                        }
                        Label {
                            text: qsTr("Off, Delete on a Tengram item in the Hub removes only the item. On, it also deletes the conversation, as Delete in the chat list does.")
                            multiline: true
                            topMargin: 0
                            textStyle.base: SystemDefaults.TextStyles.SubtitleText
                            textStyle.color: ui.palette.secondaryTextOnPlain
                        }
                    }
                    ToggleButton {
                        verticalAlignment: VerticalAlignment.Center
                        checked: settings.hubDeleteChat
                        onCheckedChanged: settings.hubDeleteChat = checked
                    }
                }
                // The engine's delivery mode while the app is closed (prefs mode); with the app in front it is always instant.
                DropDown {
                    topMargin: ui.du(3)
                    title: qsTr("Background delivery")
                    options: [
                        Option {
                            text: qsTr("Automatic")
                            description: qsTr("Every 5 minutes while Telegram is open on another device, else instant")
                            selected: settings.deliveryMode == "auto"
                        },
                        Option {
                            text: qsTr("Instant")
                            description: qsTr("Always connected: messages at once, more battery")
                            selected: settings.deliveryMode == "instant"
                        },
                        Option {
                            text: qsTr("Every 5 minutes")
                            description: qsTr("Checks for messages every 5 minutes: less battery")
                            selected: settings.deliveryMode == "batched"
                        }
                    ]
                    onSelectedIndexChanged: {
                        if (selectedIndex >= 0) {
                            settings.deliveryMode = ["auto", "instant", "batched"][selectedIndex]
                        }
                    }
                }
                // The engine's night schedule while the screen is off (prefs nightBatched, nightFrom, nightTo).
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
                            text: qsTr("Save battery at night")
                            bottomMargin: 0
                        }
                        Label {
                            text: qsTr("Between these hours, once the screen has been off for 30 minutes, Tengram checks for messages every 5 minutes instead of staying connected.")
                            multiline: true
                            topMargin: 0
                            textStyle.base: SystemDefaults.TextStyles.SubtitleText
                            textStyle.color: ui.palette.secondaryTextOnPlain
                        }
                    }
                    ToggleButton {
                        verticalAlignment: VerticalAlignment.Center
                        checked: settings.nightBatched
                        onCheckedChanged: settings.nightBatched = checked
                    }
                }
                DateTimePicker {
                    topMargin: ui.du(2)
                    title: qsTr("From")
                    mode: DateTimePickerMode.Time
                    minuteInterval: 15
                    visible: settings.nightBatched
                    // The saved hour goes in once; until then a value the picker reports is its own, not the user's.
                    property bool ready: false
                    onCreationCompleted: {
                        value = new Date(2000, 0, 1, Math.floor(settings.nightFrom / 60), settings.nightFrom % 60)
                        ready = true
                    }
                    onValueChanged: {
                        if (ready) {
                            settings.nightFrom = value.getHours() * 60 + value.getMinutes()
                        }
                    }
                }
                DateTimePicker {
                    topMargin: ui.du(2)
                    title: qsTr("To")
                    mode: DateTimePickerMode.Time
                    minuteInterval: 15
                    visible: settings.nightBatched
                    // The saved hour goes in once; until then a value the picker reports is its own, not the user's.
                    property bool ready: false
                    onCreationCompleted: {
                        value = new Date(2000, 0, 1, Math.floor(settings.nightTo / 60), settings.nightTo % 60)
                        ready = true
                    }
                    onValueChanged: {
                        if (ready) {
                            settings.nightTo = value.getHours() * 60 + value.getMinutes()
                        }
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
                            text: qsTr("Start at boot")
                            bottomMargin: 0
                        }
                        Label {
                            text: qsTr("Brings Tengram back within 6 minutes of a reboot, or if it stops, with the app closed.")
                            multiline: true
                            topMargin: 0
                            textStyle.base: SystemDefaults.TextStyles.SubtitleText
                            textStyle.color: ui.palette.secondaryTextOnPlain
                        }
                    }
                    ToggleButton {
                        verticalAlignment: VerticalAlignment.Center
                        checked: settings.startAtBoot
                        onCheckedChanged: settings.startAtBoot = checked
                    }
                }
            }
        }
    }
}
