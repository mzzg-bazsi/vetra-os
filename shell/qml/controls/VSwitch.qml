import QtQuick
import Vetra

Item {
    id: root
    property bool checked: false
    property bool enabled: true
    signal toggled(bool checked)

    width: Theme.dp(52)
    height: Theme.dp(30)
    opacity: enabled ? 1 : 0.4

    Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: root.checked ? Theme.positive : Qt.rgba(1, 1, 1, 0.14)
        Behavior on color { ColorAnimation { duration: Theme.fast } }
    }
    Rectangle {
        width: parent.height - Theme.dp(6)
        height: width
        radius: width / 2
        y: Theme.dp(3)
        x: root.checked ? parent.width - width - Theme.dp(3) : Theme.dp(3)
        color: "white"
        Behavior on x { NumberAnimation { duration: Theme.fast; easing.type: Easing.OutCubic } }
    }
    MouseArea {
        anchors.fill: parent
        anchors.margins: -Theme.dp(8)
        enabled: root.enabled
        onClicked: root.toggled(!root.checked)
    }
}
