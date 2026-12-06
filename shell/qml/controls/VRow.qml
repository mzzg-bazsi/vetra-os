import QtQuick
import Vetra

// One settings row: label (+ optional description) on the left, any control on the right.
Item {
    id: root
    property string label
    property string description
    property bool clickable: false
    default property alias control: slot.data
    signal clicked()

    width: parent ? parent.width : 0
    implicitHeight: Math.max(Theme.dp(56), texts.height + Theme.dp(22))

    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusSmall
        color: area.pressed ? Qt.rgba(1, 1, 1, 0.06) : "transparent"
    }
    Column {
        id: texts
        anchors.left: parent.left
        anchors.leftMargin: Theme.dp(4)
        anchors.right: slot.left
        anchors.rightMargin: Theme.dp(12)
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.dp(2)
        Text {
            width: parent.width
            text: root.label
            color: Theme.text
            font.family: Theme.font
            font.pixelSize: Theme.dp(16)
            elide: Text.ElideRight
        }
        Text {
            width: parent.width
            visible: text.length > 0
            text: root.description
            color: Theme.textSecondary
            font.family: Theme.font
            font.pixelSize: Theme.dp(13)
            wrapMode: Text.Wrap
        }
    }
    Item {
        id: slot
        anchors.right: parent.right
        anchors.rightMargin: Theme.dp(4)
        anchors.verticalCenter: parent.verticalCenter
        width: childrenRect.width
        height: childrenRect.height
    }
    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: 1
        color: Theme.separator
    }
    MouseArea {
        id: area
        anchors.fill: parent
        enabled: root.clickable
        onClicked: root.clicked()
        z: -1
    }
}
