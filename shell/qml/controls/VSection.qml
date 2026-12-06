import QtQuick
import Vetra

// Small uppercase heading between groups of rows.
Text {
    width: parent ? parent.width : 0
    topPadding: Theme.dp(18)
    bottomPadding: Theme.dp(6)
    leftPadding: Theme.dp(4)
    color: Theme.textTertiary
    font.family: Theme.font
    font.pixelSize: Theme.dp(12)
    font.weight: Font.DemiBold
    font.letterSpacing: Theme.dp(1)
    font.capitalization: Font.AllUppercase
}
