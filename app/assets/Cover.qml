import bb.cascades 1.4

// Idle: the app's glyph; active: three rows (CoverRow.qml) of what the Hub notifies. Takes no touch; created by main.qml.
// Nothing may run past the 310 x 211 px bottom: margins are set (unset ones put about 20 px between labels), type is in percent.
SceneCover {
    id: cover
    // Written out: a cover's scene may not share the app's palette.
    property bool bright: settings.theme == 1
    property variant ink: bright ? Color.create("#111111") : Color.White
    property variant quiet: bright ? Color.create("#5E5E5E") : Color.Gray
    property variant accent: Color.create(bright ? "#168ACD" : "#24A1DE")
    property variant panel: bright ? Color.White : Color.create("#2B2B2B")
    // Dark with Dark background on Grey: the frame is the app's grey #181818, idle or not.
    property bool grey: !bright && settings.darkGrey
    property variant line: bright ? Color.create("#D0D0D0") : Color.create("#464646")
    property bool idle: chats.unreadTotal == 0
    // Passport (1440 px) frame: 440 x 486 (195 high when short); sizes are k times the Q10's, k = 1 elsewhere.
    property real k: screenWidth >= 1440 ? 1.35 : 1
    property real kt: k > 1 ? 1.2 : 1
    content: Container {
        background: grey ? Color.create("#181818") : idle ? (bright ? Color.White : Color.Black) : panel
        preferredWidth: 310
        preferredHeight: 211
        layout: DockLayout {
        }
        // Padding, not margins: margins never space from a container's edge.
        Container {
            visible: idle
            horizontalAlignment: HorizontalAlignment.Left
            verticalAlignment: VerticalAlignment.Top
            leftPadding: 18 * k
            topPadding: 17 * k
            ImageView {
                imageSource: "asset:///images/cover_glyph.png"
                filterColor: accent
                preferredWidth: 64 * k
                preferredHeight: 64 * k
            }
        }
        Container {
            visible: idle
            horizontalAlignment: HorizontalAlignment.Left
            verticalAlignment: VerticalAlignment.Bottom
            leftPadding: 18 * k
            bottomPadding: 20 * k
            Label {
                text: engine.linked ? qsTr("All caught up") : "Tengram"
                textStyle.base: SystemDefaults.TextStyles.BodyText
                textStyle.fontSize: FontSize.PercentageValue
                textStyle.fontSizeValue: 95 * kt
                textStyle.color: ink
                topMargin: 0
                bottomMargin: 0
            }
            Label {
                text: engine.linked ? qsTr("No new messages") : qsTr("Not logged in")
                textStyle.base: SystemDefaults.TextStyles.SmallText
                textStyle.fontSize: FontSize.PercentageValue
                // At 55 the Italian line ran to the frame's edge.
                textStyle.fontSizeValue: 47 * kt
                textStyle.fontWeight: FontWeight.Bold
                textStyle.color: quiet
                topMargin: 4 * k
                bottomMargin: 0
            }
        }
        Container {
            visible: !idle
            preferredWidth: 310
            preferredHeight: 211
            horizontalAlignment: k > 1 ? HorizontalAlignment.Fill : HorizontalAlignment.Left
            verticalAlignment: k > 1 ? VerticalAlignment.Fill : VerticalAlignment.Top
            layout: StackLayout {
            }
            CoverRow {
                count: chats.frameCounts[0]
                label: qsTr("Private chats")
                detail: chats.frameNames[0]
                ink: cover.ink
                quiet: cover.quiet
                accent: cover.accent
                emojiStyle: nav.emojiStyle
                k: cover.k
                kt: cover.kt
            }
            Container {
                horizontalAlignment: HorizontalAlignment.Fill
                // Fixed: the rows' share of the height squeezed it away.
                minHeight: 2
                maxHeight: 2
                background: line
                topMargin: 0
                bottomMargin: 0
            }
            CoverRow {
                count: chats.frameCounts[1]
                label: qsTr("Groups")
                detail: chats.frameNames[1]
                ink: cover.ink
                quiet: cover.quiet
                accent: cover.accent
                emojiStyle: nav.emojiStyle
                k: cover.k
                kt: cover.kt
            }
            Container {
                horizontalAlignment: HorizontalAlignment.Fill
                // Fixed: the rows' share of the height squeezed it away.
                minHeight: 2
                maxHeight: 2
                background: line
                topMargin: 0
                bottomMargin: 0
            }
            CoverRow {
                count: chats.frameCounts[2]
                label: qsTr("Channels")
                detail: chats.frameNames[2]
                ink: cover.ink
                quiet: cover.quiet
                accent: cover.accent
                emojiStyle: nav.emojiStyle
                k: cover.k
                kt: cover.kt
            }
            // The Passport's frame has room for a fourth: missed calls not yet read.
            Container {
                visible: k > 1
                horizontalAlignment: HorizontalAlignment.Fill
                minHeight: 2
                maxHeight: 2
                background: line
                topMargin: 0
                bottomMargin: 0
            }
            CoverRow {
                visible: k > 1
                count: chats.frameCounts[3]
                label: qsTr("Calls")
                detail: chats.frameNames[3]
                ink: cover.ink
                quiet: cover.quiet
                accent: cover.accent
                emojiStyle: nav.emojiStyle
                k: cover.k
                kt: cover.kt
            }
        }
    }
}
