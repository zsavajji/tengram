import bb.cascades 1.4
import bb.system 1.2
import tengram 1.0
import "errors.js" as Errors

// Privacy and security > Connected websites: a tap asks to disconnect one, the action disconnects all.
// The page asks the engine itself (websites.list) through its own Privacy.
Page {
    id: page
    property variant list: privacy.websites
    property bool loaded: privacy.websitesLoaded
    property bool failed: !loaded && engine.failure.cmd == "websites.list"
    // The website the disconnect dialog asks about, held until the answer.
    property variant pending: ({})
    titleBar: PageBar {
        title: qsTr("Connected websites")
    }
    onListChanged: fill()
    onCreationCompleted: {
        // Cascades' QML has no Connections: the signal lives and dies with the page.
        privacy.failed.connect(page.actionFailed)
        if (engine.linked) {
            privacy.askWebsites()
        }
    }
    function actionFailed(cmd) {
        if (cmd != "websites.list") {
            failedToast.body = Errors.errorText(engine.failure)
            failedToast.show()
        }
    }
    function askDisconnect(site) {
        pending = site
        disconnectDialog.title = qsTr("Disconnect %1?").arg(site.domain)
        disconnectDialog.show()
    }
    function fill() {
        rows.clear()
        rows.append(list)
    }
    actions: [
        DeleteActionItem {
            title: qsTr("Disconnect all")
            enabled: page.list.length > 0
            ActionBar.placement: ActionBarPlacement.InOverflow
            onTriggered: disconnectAllDialog.show()
        }
    ]
    attachedObjects: [
        Privacy {
            id: privacy
            link: engine
        },
        SystemDialog {
            id: disconnectDialog
            confirmButton.label: qsTr("Disconnect")
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection) {
                    privacy.disconnectSite(page.pending.id)
                }
            }
        },
        SystemDialog {
            id: disconnectAllDialog
            title: qsTr("Disconnect all websites?")
            body: qsTr("You will be signed out of every website you logged in to with Telegram.")
            confirmButton.label: qsTr("Disconnect all")
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection) {
                    privacy.disconnectAll()
                }
            }
        },
        SystemToast {
            id: failedToast
        }
    ]
    Container {
        background: Color.create(nav.pageColor)
        layout: DockLayout {}
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        ListView {
            // Filling the page: in a dock, a list without an alignment sat small in its corner.
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            property string pressColor: nav.pressColor
            dataModel: ArrayDataModel {
                id: rows
            }
            onTriggered: page.askDisconnect(dataModel.data(indexPath))
            listItemComponents: ListItemComponent {
                type: ""
                Container {
                    id: item
                    horizontalAlignment: HorizontalAlignment.Fill
                    background: item.ListItem.active ? Color.create(item.ListItem.view.pressColor) : Color.Transparent
                    Container {
                        horizontalAlignment: HorizontalAlignment.Fill
                        topPadding: ui.du(1.2)
                        bottomPadding: ui.du(1.2)
                        leftPadding: ui.du(1.5)
                        rightPadding: ui.du(1.5)
                        layout: StackLayout {
                            orientation: LayoutOrientation.LeftToRight
                        }
                        // Takes the row's width: a list item is otherwise as wide as its words, and so is its press.
                        Container {
                            layoutProperties: StackLayoutProperties {
                                spaceQuota: 1
                            }
                            Label {
                                text: ListItemData.domain
                                textFormat: TextFormat.Plain
                                textStyle.fontWeight: FontWeight.Bold
                                topMargin: 0
                                bottomMargin: 0
                            }
                            Label {
                                visible: ListItemData.bot != ""
                                text: ListItemData.bot
                                textFormat: TextFormat.Plain
                                multiline: true
                                topMargin: 0
                                bottomMargin: 0
                                textStyle.base: SystemDefaults.TextStyles.SubtitleText
                                textStyle.color: ui.palette.secondaryTextOnPlain
                            }
                            Label {
                                visible: ListItemData.device != ""
                                text: ListItemData.device
                                textFormat: TextFormat.Plain
                                multiline: true
                                topMargin: 0
                                bottomMargin: 0
                                textStyle.base: SystemDefaults.TextStyles.SubtitleText
                                textStyle.color: ui.palette.secondaryTextOnPlain
                            }
                            Label {
                                visible: ListItemData.place != ""
                                text: ListItemData.place
                                textFormat: TextFormat.Plain
                                multiline: true
                                topMargin: 0
                                bottomMargin: 0
                                textStyle.base: SystemDefaults.TextStyles.SubtitleText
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
        }
        Busy {
            running: !page.loaded && !page.failed
            text: qsTr("Loading…")
        }
        Label {
            visible: page.failed
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            multiline: true
            textStyle.textAlign: TextAlign.Center
            textStyle.color: ui.palette.secondaryTextOnPlain
            text: qsTr("Couldn't load the websites. Check the connection and try again.")
        }
        Label {
            visible: page.loaded && page.list.length == 0
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            multiline: true
            textStyle.textAlign: TextAlign.Center
            textStyle.color: ui.palette.secondaryTextOnPlain
            text: qsTr("No websites")
        }
    }
}
