import QtQuick
import Vetra.System

// Top-right status icons: Wi-Fi, Bluetooth, connected phone. Tapping opens the matching page.
Row {
    id: root
    spacing: Theme.dp(6)
    signal openSettings(string page)

    component Chip: Item {
        property string icon
        property string label
        property bool dim: false
        property string page
        width: content.width + Theme.dp(20)
        height: Theme.dp(34)
        Glass {
            anchors.fill: parent
            radius: height / 2
            pressed: chipArea.pressed
        }
        Row {
            id: content
            anchors.centerIn: parent
            spacing: Theme.dp(6)
            Icon { name: parent.parent.icon; size: Theme.dp(16); opacity: parent.parent.dim ? 0.4 : 1; anchors.verticalCenter: parent.verticalCenter }
            Text {
                visible: text.length > 0
                text: parent.parent.label
                color: parent.parent.dim ? Theme.textTertiary : Theme.textSecondary
                font.family: Theme.font
                font.pixelSize: Theme.dp(13)
                anchors.verticalCenter: parent.verticalCenter
            }
        }
        MouseArea { id: chipArea; anchors.fill: parent; onClicked: root.openSettings(parent.page) }
    }

    Chip {
        icon: "wifi"
        label: Wifi.current
        dim: Wifi.current.length === 0
        page: "network"
    }
    Chip {
        icon: "bluetooth"
        label: Bluetooth.connectedCount > 0 ? Bluetooth.connectedCount : ""
        dim: !Bluetooth.powered
        page: "phones"
    }
}
