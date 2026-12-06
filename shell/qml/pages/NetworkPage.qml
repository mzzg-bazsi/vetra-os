import QtQuick
import Vetra
import Vetra.System

Column {
    id: page
    width: parent ? parent.width : 0
    spacing: Theme.dp(6)
    property string selected: ""
    property string status: ""

    Component.onCompleted: Wifi.scan()
    Connections {
        target: Wifi
        function onResult(ok, message) {
            page.status = message
            if (ok) page.selected = ""
        }
    }

    VRow {
        label: Wifi.current ? Wifi.current : "Nincs WiFi-kapcsolat"
        description: Wifi.current ? "Csatlakoztatva · jel: " + Wifi.signal + " % · " + (SystemInfo.info.ip || "") : "Válassz hálózatot lent"
        VButton { text: "Keresés"; onClicked: Wifi.scan() }
    }

    VSection { text: "Elérhető hálózatok" }
    Repeater {
        model: Wifi.networks
        Column {
            required property var modelData
            width: page.width
            VRow {
                clickable: !modelData.active
                label: modelData.ssid
                description: (modelData.active ? "Csatlakoztatva" : modelData.known ? "Mentett" : "")
                onClicked: {
                    page.status = ""
                    if (modelData.known || !modelData.secure) Wifi.connectTo(modelData.ssid, "")
                    else page.selected = page.selected === modelData.ssid ? "" : modelData.ssid
                }
                Row {
                    spacing: Theme.dp(8)
                    Icon { visible: modelData.secure; name: "lock"; size: Theme.dp(16); opacity: 0.6; anchors.verticalCenter: parent.verticalCenter }
                    Text {
                        text: modelData.signal + " %"
                        color: Theme.textSecondary
                        font.family: Theme.font
                        font.pixelSize: Theme.dp(13)
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    VButton {
                        visible: modelData.known && !modelData.active
                        text: "Elfelejtés"
                        destructive: true
                        onClicked: Wifi.forget(modelData.ssid)
                    }
                }
            }
            Row {
                visible: page.selected === modelData.ssid
                width: parent.width
                spacing: Theme.dp(8)
                topPadding: Theme.dp(8)
                bottomPadding: Theme.dp(8)
                onVisibleChanged: if (visible) pw.focusInput()
                VTextField {
                    id: pw
                    width: parent.width - join.width - Theme.dp(8)
                    password: true
                    placeholder: "Jelszó"
                    onAccepted: Wifi.connectTo(modelData.ssid, pw.text)
                }
                VButton {
                    id: join
                    text: Wifi.busy ? "Csatlakozás…" : "Csatlakozás"
                    primary: true
                    enabled: !Wifi.busy && pw.text.length >= 8
                    onClicked: Wifi.connectTo(modelData.ssid, pw.text)
                }
            }
        }
    }
    Text {
        width: parent.width
        visible: page.status.length > 0
        text: page.status
        color: Theme.textSecondary
        font.family: Theme.font
        font.pixelSize: Theme.dp(14)
        wrapMode: Text.Wrap
    }
}
