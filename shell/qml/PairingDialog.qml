import QtQuick
import Vetra
import Vetra.System

// Bluetooth pairing confirmation, shown over everything when a phone wants to pair.
Item {
    id: root
    property string device
    property string code
    property bool open: false
    z: 150
    visible: opacity > 0
    opacity: open ? 1 : 0
    Behavior on opacity { OpacityAnimator { duration: Theme.fast } }

    Connections {
        target: Bluetooth
        function onPairingRequested(device, code) {
            root.device = device
            root.code = code
            root.open = true
        }
        function onPairingCancelled() { root.open = false }
    }
    function answer(ok) {
        Bluetooth.answerPairing(ok)
        open = false
    }

    Rectangle { anchors.fill: parent; color: Qt.rgba(0, 0, 0, 0.55) }
    MouseArea { anchors.fill: parent }   // modal

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(parent.width - Theme.dp(80), Theme.dp(440))
        height: col.height + Theme.dp(48)
        radius: Theme.radiusLarge
        color: "#171a22"
        border.width: 1
        border.color: Theme.glassBorder
        scale: root.open ? 1 : 0.92
        Behavior on scale { ScaleAnimator { duration: Theme.normal; easing.type: Easing.OutBack } }

        Column {
            id: col
            anchors.centerIn: parent
            width: parent.width - Theme.dp(48)
            spacing: Theme.dp(12)
            Icon { name: "bluetooth"; size: Theme.dp(34); anchors.horizontalCenter: parent.horizontalCenter }
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: "Párosítás: " + root.device
                color: Theme.text
                font.family: Theme.font
                font.pixelSize: Theme.dp(20)
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
            }
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: root.code ? "Ellenőrizd, hogy a telefonon is ez a kód látszik:" : "Engedélyezed a kapcsolatot?"
                color: Theme.textSecondary
                font.family: Theme.font
                font.pixelSize: Theme.dp(14)
                wrapMode: Text.Wrap
            }
            Text {
                visible: root.code.length > 0
                anchors.horizontalCenter: parent.horizontalCenter
                text: root.code
                color: Theme.text
                font.family: Theme.font
                font.pixelSize: Theme.dp(40)
                font.weight: Font.Medium
                font.letterSpacing: Theme.dp(6)
            }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: Theme.dp(12)
                topPadding: Theme.dp(6)
                VButton { text: "Elutasítás"; onClicked: root.answer(false) }
                VButton { text: "Párosítás"; primary: true; icon: "check"; onClicked: root.answer(true) }
            }
        }
    }
}
