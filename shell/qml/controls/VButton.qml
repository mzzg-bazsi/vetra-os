import QtQuick
import Vetra

Item {
    id: root
    property string text
    property string icon
    property bool primary: false
    property bool destructive: false
    property bool enabled: true
    signal clicked()

    implicitWidth: row.width + Theme.dp(32)
    implicitHeight: Theme.dp(44)
    width: implicitWidth
    height: implicitHeight
    opacity: enabled ? 1 : 0.4
    scale: area.pressed ? 0.96 : 1
    Behavior on scale { NumberAnimation { duration: Theme.fast; easing.type: Easing.OutCubic } }

    Glass {
        anchors.fill: parent
        radius: height / 2
        pressed: area.pressed
        visible: !root.primary
        color: root.destructive ? Qt.rgba(0.97, 0.44, 0.44, area.pressed ? 0.32 : 0.18) : (area.pressed ? Theme.glassPressed : Theme.glass)
    }
    Rectangle {
        anchors.fill: parent
        radius: height / 2
        visible: root.primary
        color: area.pressed ? Qt.darker(Theme.accent, 1.15) : Theme.accent
    }
    Row {
        id: row
        anchors.centerIn: parent
        spacing: Theme.dp(8)
        Icon { visible: root.icon.length > 0; name: root.icon; size: Theme.dp(18); anchors.verticalCenter: parent.verticalCenter }
        Text {
            text: root.text
            color: Theme.text
            font.family: Theme.font
            font.pixelSize: Theme.dp(15)
            font.weight: Font.Medium
            anchors.verticalCenter: parent.verticalCenter
        }
    }
    MouseArea {
        id: area
        anchors.fill: parent
        enabled: root.enabled
        onClicked: root.clicked()
    }
}
