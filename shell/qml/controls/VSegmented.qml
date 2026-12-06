import QtQuick
import Vetra

// Segmented choice: options = [{label, value}], current = value.
Item {
    id: root
    property var options: []
    property var current
    signal selected(var value)

    implicitWidth: Math.max(Theme.dp(80) * options.length, row.implicitWidth)
    implicitHeight: Theme.dp(38)

    Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: Qt.rgba(1, 1, 1, 0.08)
        border.width: 1
        border.color: Theme.glassBorder
    }
    Rectangle {
        readonly property int index: {
            for (let i = 0; i < root.options.length; ++i) if (root.options[i].value === root.current) return i
            return -1
        }
        visible: index >= 0
        width: root.width / Math.max(1, root.options.length) - Theme.dp(4)
        height: root.height - Theme.dp(4)
        y: Theme.dp(2)
        x: Theme.dp(2) + index * (root.width / Math.max(1, root.options.length))
        radius: height / 2
        color: Qt.rgba(1, 1, 1, 0.18)
        Behavior on x { NumberAnimation { duration: Theme.fast; easing.type: Easing.OutCubic } }
    }
    Row {
        id: row
        anchors.fill: parent
        Repeater {
            model: root.options
            Item {
                required property var modelData
                width: root.width / Math.max(1, root.options.length)
                height: root.height
                Text {
                    anchors.centerIn: parent
                    text: parent.modelData.label
                    color: parent.modelData.value === root.current ? Theme.text : Theme.textSecondary
                    font.family: Theme.font
                    font.pixelSize: Theme.dp(14)
                    font.weight: Font.Medium
                }
                MouseArea { anchors.fill: parent; onClicked: root.selected(parent.modelData.value) }
            }
        }
    }
}
