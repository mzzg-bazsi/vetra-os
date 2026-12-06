import QtQuick
import Vetra
import Vetra.System

Column {
    id: page
    width: parent ? parent.width : 0
    spacing: Theme.dp(6)
    property string status: ""
    property string confirm: ""   // "reboot" / "poweroff" waiting for a second tap

    Connections {
        target: SystemInfo
        function onHelperFinished(action, ok, message) {
            if (action === "export-logs") page.status = ok ? message : "Naplómentés sikertelen: " + message
            if (action === "restart-engines") page.status = ok ? "Telefonmotorok újraindítva" : message
        }
    }

    VSection { text: "Állapot" }
    Repeater {
        model: [
            { label: "Eszköz", key: "model" }, { label: "IP-cím", key: "ip" }, { label: "Hőmérséklet", key: "temperature" },
            { label: "Memória", key: "memory" }, { label: "Tárhely", key: "disk" }, { label: "Bekapcsolva", key: "uptime" }
        ]
        VRow {
            required property var modelData
            label: modelData.label
            Text {
                text: SystemInfo.info[modelData.key] || "–"
                color: Theme.textSecondary
                font.family: Theme.font
                font.pixelSize: Theme.dp(14)
            }
        }
    }

    VSection { text: "Műveletek" }
    Flow {
        width: parent.width
        spacing: Theme.dp(10)
        VButton { text: "Telefonmotorok újraindítása"; onClicked: SystemInfo.restartEngines() }
        VButton { text: "Naplók mentése USB-re"; onClicked: { page.status = "Mentés…"; SystemInfo.exportLogs() } }
        VButton {
            text: page.confirm === "reboot" ? "Biztos? Újraindítás" : "Újraindítás"
            onClicked: page.confirm === "reboot" ? SystemInfo.reboot() : page.confirm = "reboot"
        }
        VButton {
            text: page.confirm === "poweroff" ? "Biztos? Kikapcsolás" : "Kikapcsolás"
            destructive: true
            onClicked: page.confirm === "poweroff" ? SystemInfo.powerOff() : page.confirm = "poweroff"
        }
    }
    Timer { running: page.confirm !== ""; interval: 4000; onTriggered: page.confirm = "" }
    Text {
        width: parent.width
        visible: page.status.length > 0
        text: page.status
        color: Theme.textSecondary
        font.family: Theme.font
        font.pixelSize: Theme.dp(14)
        wrapMode: Text.Wrap
    }

    VSection { text: "Napló" }
    Rectangle {
        width: parent.width
        height: Theme.dp(180)
        radius: Theme.radiusSmall
        color: Qt.rgba(0, 0, 0, 0.3)
        ListView {
            anchors.fill: parent
            anchors.margins: Theme.dp(10)
            clip: true
            model: Engines.log
            verticalLayoutDirection: ListView.BottomToTop
            delegate: Text {
                required property string modelData
                width: ListView.view.width
                text: modelData
                color: Theme.textSecondary
                font.family: "monospace"
                font.pixelSize: Theme.dp(11)
                wrapMode: Text.WrapAnywhere
            }
        }
    }
}
