import bb.cascades 1.4
import bb.system 1.2

// The first page while not linked: logo, name, what Tengram is. Start messaging opens the phone number page; Log in with QR code is the alternative.
// A login under way at reopening goes to the linking page at once.
// Under the 30 MB headless cap the memory addon is installed first: Start messaging asks until the engine reports 128 MB, so no login runs on an engine that can't hold it.
Page {
    id: page
    property bool memBlocked: (engine.link.memMB || 0) > 0 && engine.link.memMB < 128
    // The logo's animation plays while this page is on top (main.qml's onTopChanged).
    property bool playsStickers: true
    actions: [
        ActionItem {
            title: qsTr("Start messaging")
            imageSource: "asset:///images/next_action.png"
            ActionBar.placement: ActionBarPlacement.Signature
            onTriggered: page.next()
        }
    ]
    attachedObjects: [
        ComponentDefinition {
            id: numberDef
            source: "LinkNumberPage.qml"
        },
        SystemDialog {
            id: installAsk
            title: qsTr("More memory for Tengram")
            body: qsTr("The memory addon isn't installed. Install it now?")
            confirmButton.label: qsTr("Install")
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection)
                    memPatch.install()
            }
        }
    ]
    // Once: a second tap while the linking page slides in would push another.
    function next() {
        if (nav.top != page || memPatch.busy)
            return
        if (memBlocked) {
            if (memPatch.rootAvailable)
                installAsk.show()
            else
                rootDialog.show()
            return
        }
        var number = numberDef.createObject()
        nav.push(number)
        var s = engine.link.state
        if (s == "qr" || s == "code" || s == "password" || s == "email" || s == "emailCode" || s == "register" || s == "premium")
            number.openLink(false)
    }

    Container {
        background: Color.create(nav.pageColor)
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        layout: DockLayout {}
        Container {
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Center
            leftPadding: ui.du(2)
            rightPadding: ui.du(2)
            // The tangram square springs into the icon once (welcome.tgs), drawn at the view's own px; a tap plays it again. icon-288.png, its last frame, shows when it isn't playing.
            ImageView {
                id: logo
                horizontalAlignment: HorizontalAlignment.Center
                preferredWidth: ui.du(32)
                preferredHeight: ui.du(32)
                scalingMethod: ScalingMethod.AspectFit
                loadEffect: ImageViewLoadEffect.None
                onCreationCompleted: settings.playLogo(logo, Math.round(ui.du(32)))
                gestureHandlers: TapHandler {
                    onTapped: settings.playLogo(logo, Math.round(ui.du(32)))
                }
            }
            Label {
                horizontalAlignment: HorizontalAlignment.Center
                topMargin: ui.du(3)
                bottomMargin: 0
                text: "Tengram"
                textFormat: TextFormat.Plain
                textStyle.fontSize: FontSize.PercentageValue
                textStyle.fontSizeValue: nav.bodySize * 2
                textStyle.fontWeight: FontWeight.W500
            }
            Label {
                horizontalAlignment: HorizontalAlignment.Fill
                topMargin: ui.du(1)
                multiline: true
                text: qsTr("A client for Telegram for BlackBerry 10")
                textFormat: TextFormat.Plain
                textStyle.textAlign: TextAlign.Center
                textStyle.fontSize: FontSize.PercentageValue
                textStyle.fontSizeValue: nav.bodySize
                textStyle.color: ui.palette.secondaryTextOnPlain
            }
            Container {
                visible: page.memBlocked
                horizontalAlignment: HorizontalAlignment.Fill
                topMargin: ui.du(4)
                Label {
                    horizontalAlignment: HorizontalAlignment.Fill
                    multiline: true
                    text: memPatch.rootAvailable
                          ? qsTr("Tengram's engine has 30 MB of memory, too little to sign in and load your chats. Install the memory addon first.")
                          : memPatch.headline
                    textStyle.textAlign: TextAlign.Center
                }
                Button {
                    horizontalAlignment: HorizontalAlignment.Center
                    visible: memPatch.rootAvailable
                    enabled: !memPatch.busy
                    text: memPatch.busy ? qsTr("Installing…") : qsTr("Install the memory addon")
                    onClicked: memPatch.install()
                }
            }
        }
    }
}
