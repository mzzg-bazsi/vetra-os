import QtQuick
import Vetra
import Vetra.System

Column {
    width: parent ? parent.width : 0
    spacing: Theme.dp(6)

    VRow {
        label: "Android Auto"
        description: Engines.androidAuto.connected
                     ? "Csatlakoztatva: " + Engines.androidAuto.phone + (Engines.androidAuto.transport === "usb" ? " (USB)" : " (vezeték nélkül)")
                     : Engines.androidAuto.online ? "Fut, telefonra vár" : "Nem fut"
        VSwitch { checked: Settings.aaEnabled; onToggled: (c) => Settings.aaEnabled = c }
    }
    VRow {
        label: "Vezetékes (USB)"
        VSwitch { checked: Settings.aaWired; onToggled: (c) => Settings.aaWired = c }
    }
    VRow {
        label: "Vezeték nélküli"
        description: "Bluetooth-on párosított telefon, a kép WiFi-n jön"
        VSwitch { checked: Settings.aaWireless; onToggled: (c) => Settings.aaWireless = c }
    }
    VRow {
        label: "Saját WiFi-hozzáférési pont"
        description: "Ha az otthoni WiFi-n nem megy a vezeték nélküli kapcsolat. Bekapcsolva a Pi nem csatlakozik az otthoni WiFi-hez."
        VSwitch {
            checked: Settings.aaHotspot
            enabled: Settings.aaWireless
            onToggled: (c) => { Settings.aaHotspot = c; SystemInfo.setHotspot(c) }
        }
    }
    VRow {
        label: "Éjszakai mód"
        description: "Sötét térkép és felület"
        VSwitch { checked: Settings.aaNightMode; onToggled: (c) => Settings.aaNightMode = c }
    }
    VSection { text: "Kapcsolat" }
    VButton { text: "Kapcsolat bontása"; enabled: Engines.androidAuto.connected; onClicked: Engines.androidAuto.command("disconnect") }
}
