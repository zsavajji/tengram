import bb.cascades 1.4

// A big count, its label and a line of detail; the text column takes what the count leaves, so a long detail is elided.
// The detail takes the emoji style so names' emoji draw in a cover.
Container {
    property int count: 0
    property string label
    property string detail
    property variant ink
    property variant quiet
    property variant accent
    property variant emojiStyle
    // Sizes are k times the Q10's (the Passport's scale).
    property real k: 1
    property real kt: 1
    layoutProperties: StackLayoutProperties {
        spaceQuota: 1
    }
    leftPadding: 10 * k
    rightPadding: 10 * k
    topMargin: 0
    bottomMargin: 0
    layout: StackLayout {
        orientation: LayoutOrientation.LeftToRight
    }
    Container {
        // On the Passport a gap after the count too.
        preferredWidth: 46 * k + (k > 1 ? 18 : 0)
        verticalAlignment: VerticalAlignment.Center
        leftMargin: 0
        rightMargin: 0
        Label {
            horizontalAlignment: HorizontalAlignment.Center
            text: count
            textStyle.base: SystemDefaults.TextStyles.BodyText
            textStyle.fontSize: FontSize.PercentageValue
            // Three digits would not fit the column.
            textStyle.fontSizeValue: (count > 99 ? 95 : 140) * k
            textStyle.color: count > 0 ? accent : quiet
            topMargin: 0
            bottomMargin: 0
        }
    }
    Container {
        layoutProperties: StackLayoutProperties {
            spaceQuota: 1
        }
        verticalAlignment: VerticalAlignment.Center
        leftMargin: 0
        rightMargin: 0
        Label {
            text: label
            textStyle.base: SystemDefaults.TextStyles.SmallText
            textStyle.fontSize: FontSize.PercentageValue
            textStyle.fontSizeValue: 65 * kt
            textStyle.color: quiet
            topMargin: 0
            bottomMargin: 0
        }
        Label {
            text: count > 0 ? detail : qsTr("None")
            textStyle.base: emojiStyle
            textStyle.fontSize: FontSize.PercentageValue
            textStyle.fontSizeValue: 55 * kt
            textStyle.fontWeight: FontWeight.Bold
            textStyle.color: ink
            multiline: false
            topMargin: 2 * k
            bottomMargin: 0
        }
    }
}
