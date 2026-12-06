import QtQuick
import Vetra.System

// Clock, status and the three launcher tiles.
Item {
    id: root
    property bool active: true
    signal open(string name)
    signal openSettings(string page)

    visible: opacity > 0
    opacity: active ? 1 : 0
    scale: active ? 1 : 0.96
    Behavior on opacity { OpacityAnimator { duration: Theme.normal; easing.type: Easing.OutCubic } }
    Behavior on scale { ScaleAnimator { duration: Theme.normal; easing.type: Easing.OutCubic } }

    readonly property var months: ["január", "február", "március", "április", "május", "június", "július",
                                   "augusztus", "szeptember", "október", "november", "december"]
    readonly property var days: ["vasárnap", "hétfő", "kedd", "szerda", "csütörtök", "péntek", "szombat"]
    property date now: new Date()
    Timer {
        interval: 1000
        repeat: true
        running: root.visible
        triggeredOnStart: true
        onTriggered: root.now = new Date()
    }

    function phoneStatus(engine, waitingText) {
        if (!engine.online) return "Nem fut"
        switch (engine.state) {
        case "connected": return engine.phone ? engine.phone : "Csatlakoztatva"
        case "connecting": return "Kapcsolódás…"
        case "error": return engine.message || "Hiba"
        default: return waitingText
        }
    }

    Column {
        x: Theme.dp(36)
        y: Theme.dp(34)
        spacing: Theme.dp(2)
        Text {
            text: Qt.formatTime(root.now, "HH:mm")
            color: Theme.text
            font.family: Theme.font
            font.pixelSize: Theme.dp(92)
            font.weight: Font.Light
            font.letterSpacing: -Theme.dp(3)
        }
        Text {
            text: root.now.getFullYear() + ". " + root.months[root.now.getMonth()] + " " + root.now.getDate() + "., "
                  + root.days[root.now.getDay()]
            color: Theme.textSecondary
            font.family: Theme.font
            font.pixelSize: Theme.dp(19)
            leftPadding: Theme.dp(4)
        }
    }

    StatusBar {
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.dp(28)
        onOpenSettings: (page) => root.openSettings(page)
    }

    Row {
        id: tiles
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: Theme.dp(28)
        height: Theme.dp(176)
        spacing: Theme.dp(16)
        readonly property real tileWidth: (width - 2 * spacing) / 3

        Tile {
            width: tiles.tileWidth
            height: tiles.height
            title: "CarPlay"
            icon: "carplay"
            hue: Theme.carplay
            live: Engines.carplay.connected
            subtitle: root.phoneStatus(Engines.carplay, SystemInfo.mfiInstalled ? "iPhone-ra vár" : "MFi-fájlok hiányoznak")
            onClicked: root.open("carplay")
        }
        Tile {
            width: tiles.tileWidth
            height: tiles.height
            title: "Android Auto"
            icon: "androidauto"
            hue: Theme.androidAuto
            live: Engines.androidAuto.connected
            subtitle: root.phoneStatus(Engines.androidAuto, "Androidra vár")
            onClicked: root.open("androidauto")
        }
        Tile {
            width: tiles.tileWidth
            height: tiles.height
            title: "Beállítások"
            icon: "settings"
            hue: Theme.settings
            subtitle: "Hang, kijelző, telefonok"
            onClicked: root.open("settings")
        }
    }
}
