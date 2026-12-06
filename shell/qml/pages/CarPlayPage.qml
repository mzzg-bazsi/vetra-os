import QtQuick
import Vetra
import Vetra.System

Column {
    width: parent ? parent.width : 0
    spacing: Theme.dp(6)

    VRow {
        label: "CarPlay"
        description: !SystemInfo.mfiInstalled ? "Hiányoznak az MFi-fájlok (boot/mfi/identity.pk8 és certificate.p7b)"
                     : Engines.carplay.connected ? "Csatlakoztatva: " + Engines.carplay.phone
                     : Engines.carplay.online ? "Fut, iPhone-ra vár" : "Nem fut"
        VSwitch { checked: Settings.carplayEnabled; onToggled: (c) => Settings.carplayEnabled = c }
    }
    VRow {
        label: "Automatikus váltás"
        description: "Ha egy telefon csatlakozik, rögtön megjelenik a képe"
        VSwitch { checked: Settings.autoSwitch; onToggled: (c) => Settings.autoSwitch = c }
    }

    VSection { text: "Megjelenés" }
    VRow {
        label: "Téma"
        VSegmented {
            width: Theme.dp(260)
            options: [{ label: "Sötét", value: "dark" }, { label: "Világos", value: "light" }, { label: "Auto", value: "auto" }]
            current: Settings.carplayTheme
            onSelected: (v) => Settings.carplayTheme = v
        }
    }
    VRow {
        label: "Dokk oldala"
        description: "A CarPlay oldalsávja (az iPhone újracsatlakozásakor érvényes)"
        VSegmented {
            width: Theme.dp(200)
            options: [{ label: "Bal", value: false }, { label: "Jobb", value: true }]
            current: Settings.carplayRightHand
            onSelected: (v) => Settings.carplayRightHand = v
        }
    }

    VSection { text: "Kapcsolat" }
    Row {
        spacing: Theme.dp(10)
        VButton { text: "Kapcsolat bontása"; enabled: Engines.carplay.connected; onClicked: Engines.carplay.command("disconnect") }
        VButton { text: "Párosítás törlése"; destructive: true; onClicked: Engines.carplay.command("forget") }
    }
}
