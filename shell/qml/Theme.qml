pragma Singleton
import QtQuick

// Design tokens. Everything is sized in "dp": 1 dp = 1 px on the 800x480 panel,
// scaled up proportionally on bigger screens.
QtObject {
    property real scale: 1
    function dp(v) { return Math.round(v * scale) }

    readonly property color background: "#07080b"
    readonly property color text: "#f4f6fb"
    readonly property color textSecondary: "#a4abba"
    readonly property color textTertiary: "#6b7386"
    readonly property color glass: Qt.rgba(1, 1, 1, 0.065)
    readonly property color glassPressed: Qt.rgba(1, 1, 1, 0.13)
    readonly property color glassBorder: Qt.rgba(1, 1, 1, 0.11)
    readonly property color separator: Qt.rgba(1, 1, 1, 0.08)
    readonly property color accent: "#6c8cff"
    readonly property color positive: "#34d399"
    readonly property color warning: "#fbbf24"
    readonly property color negative: "#f87171"

    // Tile hues (start, end of the badge gradient)
    readonly property var carplay: ["#ff8a5c", "#ff3d77"]
    readonly property var androidAuto: ["#3ee8b0", "#1c9bff"]
    readonly property var settings: ["#9d8cff", "#5a6bff"]

    // Background light colours
    readonly property color auroraA: "#4a5dff"
    readonly property color auroraB: "#ff4f7d"
    readonly property color auroraC: "#21d4a7"

    readonly property string font: "Inter"
    readonly property int radiusLarge: dp(26)
    readonly property int radius: dp(18)
    readonly property int radiusSmall: dp(12)

    // One spring for everything that moves: quick, no overshoot you can see.
    readonly property int fast: 160
    readonly property int normal: 280
}
