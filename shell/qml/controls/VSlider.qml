import QtQuick
import Vetra

// Thick touch slider: drag anywhere on the track. Emits moved(value) while dragging.
Item {
    id: root
    property real from: 0
    property real to: 100
    property real stepSize: 1
    property real value: 0
    property string icon
    property string suffix: ""
    property bool showValue: true
    property bool centered: false   // fill grows from the middle (EQ gain)
    signal moved(real value)

    implicitHeight: Theme.dp(44)
    readonly property real pos: (value - from) / (to - from)

    Rectangle {
        id: track
        anchors.fill: parent
        radius: height / 2
        color: Qt.rgba(1, 1, 1, 0.08)
        border.width: 1
        border.color: Theme.glassBorder
        clip: true

        Rectangle {
            readonly property real mid: root.centered ? track.width / 2 : 0
            readonly property real end: track.width * root.pos
            x: Math.min(mid, end)
            width: Math.max(root.centered ? 2 : track.height, Math.abs(end - mid))
            height: parent.height
            radius: root.centered ? 0 : height / 2
            color: Theme.accent
            opacity: 0.85
        }
    }
    Icon {
        visible: root.icon.length > 0
        name: root.icon
        size: Theme.dp(18)
        anchors.left: parent.left
        anchors.leftMargin: Theme.dp(14)
        anchors.verticalCenter: parent.verticalCenter
    }
    Text {
        visible: root.showValue
        anchors.right: parent.right
        anchors.rightMargin: Theme.dp(16)
        anchors.verticalCenter: parent.verticalCenter
        text: (root.centered && root.value > 0 ? "+" : "") + Math.round(root.value) + root.suffix
        color: Theme.text
        font.family: Theme.font
        font.pixelSize: Theme.dp(14)
        font.weight: Font.Medium
    }
    MouseArea {
        anchors.fill: parent
        preventStealing: true
        function update(mx) {
            const raw = root.from + Math.max(0, Math.min(1, mx / width)) * (root.to - root.from)
            const v = Math.round(raw / root.stepSize) * root.stepSize
            if (v !== root.value) root.moved(v)
        }
        onPressed: (m) => update(m.x)
        onPositionChanged: (m) => update(m.x)
    }
}
