import bb.cascades 1.4

// The Passport's Active Frame: a MultiCover. The big frame is Cover.qml; the short one (shown with more apps open) is four counts under their icons: private chats, groups, channels, missed calls (ChatListModel::updateFrame).
// Created by main.qml on the Passport only, so nav, chats and settings are in its scope.
MultiCover {
    Cover {
        id: big
        MultiCover.level: CoverDetailLevel.High
    }
    SceneCover {
        MultiCover.level: CoverDetailLevel.Medium
        content: Container {
            background: big.grey ? Color.create("#181818") : big.panel
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            leftPadding: 10
            rightPadding: 10
            layout: StackLayout {
                orientation: LayoutOrientation.LeftToRight
            }
            CoverCount {
                count: chats.frameCounts[0]
                icon: "asset:///images/message.png"
                quiet: big.quiet
                accent: big.accent
            }
            CoverCount {
                count: chats.frameCounts[1]
                icon: "asset:///images/contacts_action.png"
                quiet: big.quiet
                accent: big.accent
            }
            CoverCount {
                count: chats.frameCounts[2]
                icon: "asset:///images/megaphone_action.png"
                quiet: big.quiet
                accent: big.accent
            }
            CoverCount {
                count: chats.frameCounts[3]
                icon: "file:///usr/share/icons/ic_phone.png"
                quiet: big.quiet
                accent: big.accent
            }
        }
    }
}
