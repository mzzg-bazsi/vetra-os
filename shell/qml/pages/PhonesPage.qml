import QtQuick
import Vetra
import Vetra.System

Column {
    width: parent ? parent.width : 0
    spacing: Theme.dp(6)

    VRow {
        label: "Bluetooth"
        description: Bluetooth.available ? "Látható név: " + Bluetooth.alias : "Nem található Bluetooth-adapter"
        VSwitch { checked: Bluetooth.powered; enabled: Bluetooth.available; onToggled: (c) => Bluetooth.powered = c }
    }

    VSection { text: "Új telefon" }
    Text {
        width: parent.width
        wrapMode: Text.Wrap
        color: Theme.textSecondary
        font.family: Theme.font
        font.pixelSize: Theme.dp(14)
        lineHeight: 1.25
        text: Bluetooth.discoverable
              ? "Látható vagyok 3 percig. iPhone: Beállítások → Általános → CarPlay → Elérhető autók. "
                + "Android: Beállítások → Bluetooth → új eszköz, majd \"" + Bluetooth.alias + "\". A kódot itt kell jóváhagyni."
              : "A párosításhoz tedd láthatóvá az eszközt, majd keresd meg a telefonon."
    }
    VButton {
        text: Bluetooth.discoverable ? "Láthatóság kikapcsolása" : "Párosítás indítása"
        primary: !Bluetooth.discoverable
        icon: "bluetooth"
        enabled: Bluetooth.powered
        onClicked: Bluetooth.discoverable = !Bluetooth.discoverable
    }

    VSection { text: "Párosított eszközök" }
    Text {
        visible: Bluetooth.devices.length === 0
        text: "Még nincs párosított telefon."
        color: Theme.textTertiary
        font.family: Theme.font
        font.pixelSize: Theme.dp(14)
    }
    Repeater {
        model: Bluetooth.devices
        VRow {
            required property var modelData
            label: modelData.name
            description: modelData.connected ? "Csatlakoztatva" : "Nincs csatlakoztatva"
            Row {
                spacing: Theme.dp(8)
                VButton {
                    text: modelData.connected ? "Bontás" : "Csatlakozás"
                    onClicked: modelData.connected ? Bluetooth.disconnectDevice(modelData.path) : Bluetooth.connectDevice(modelData.path)
                }
                VButton { text: "Elfelejtés"; destructive: true; onClicked: Bluetooth.forgetDevice(modelData.path) }
            }
        }
    }
}
