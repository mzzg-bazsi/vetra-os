import QtQuick
import Vetra
import Vetra.System

Column {
    width: parent ? parent.width : 0
    spacing: Theme.dp(10)

    Row {
        spacing: Theme.dp(16)
        topPadding: Theme.dp(10)
        Image {
            width: Theme.dp(64)
            height: width
            sourceSize: Qt.size(width, height)
            source: "qrc:/qt/qml/Vetra/assets/logo.svg"
        }
        Column {
            anchors.verticalCenter: parent.verticalCenter
            Text { text: "Vetra OS"; color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.dp(24); font.weight: Font.DemiBold }
            Text { text: "Verzió " + SystemInfo.version; color: Theme.textSecondary; font.family: Theme.font; font.pixelSize: Theme.dp(14) }
        }
    }
    Text {
        width: parent.width
        wrapMode: Text.Wrap
        color: Theme.textSecondary
        font.family: Theme.font
        font.pixelSize: Theme.dp(14)
        lineHeight: 1.3
        text: "Asztali CarPlay és Android Auto kijelző Raspberry Pi-re. Szabad szoftver, GPL-3.0 licenc.\n"
              + "Forráskód: github.com/mzzg-bazsi/vetra-os"
    }

    VSection { text: "Felhasznált projektek" }
    Repeater {
        // Keep in sync with CREDITS.md (the full texts are in /usr/share/doc/vetra/).
        model: [
            { name: "DiPlay", by: "shihabal3amri és közreműködők (az eredeti CarPlay-mag: NumberOneBot)", lic: "GPL-3.0", use: "CarPlay protokoll" },
            { name: "aasdk", by: "Michal Szwaj (f1xpl) és az OpenCarDev közösség", lic: "GPL-3.0", use: "Android Auto protokoll" },
            { name: "openauto", by: "Michal Szwaj (f1xpl) és az OpenCarDev közösség", lic: "GPL-3.0", use: "Android Auto munkamenet (minta)" },
            { name: "Concentus", by: "Logan Stromberg, Xiph.Org, CSIRO", lic: "BSD-3-Clause", use: "Opus hang" },
            { name: "Qt 6", by: "The Qt Company és a Qt Project", lic: "LGPL-3.0 / GPL-3.0", use: "felület" },
            { name: "GStreamer", by: "a GStreamer fejlesztői", lic: "LGPL-2.1", use: "kép és hang" },
            { name: "PipeWire, WirePlumber", by: "Wim Taymans, a PipeWire fejlesztői", lic: "MIT", use: "hangkezelés" },
            { name: "BlueZ", by: "a BlueZ projekt", lic: "GPL-2.0", use: "Bluetooth" },
            { name: "Raspberry Pi OS, pi-gen", by: "Raspberry Pi Ltd", lic: "BSD-3 / Debian-licencek", use: "rendszeralap" },
            { name: "Plymouth", by: "a freedesktop.org Plymouth fejlesztői", lic: "GPL-2.0", use: "bootkép" },
            { name: "OpenJDK, Kotlin, Bouncy Castle", by: "az OpenJDK, a JetBrains és a Legion of the Bouncy Castle", lic: "GPL-2.0+CE / Apache-2.0 / MIT", use: "CarPlay-motor futtatása" },
            { name: "Boost, Protobuf, OpenSSL, libusb", by: "a projektek fejlesztői", lic: "BSL-1.0 / BSD-3 / Apache-2.0 / LGPL-2.1", use: "Android Auto-motor" },
            { name: "Inter betűtípus", by: "Rasmus Andersson", lic: "SIL OFL 1.1", use: "betűtípus" }
        ]
        VRow {
            required property var modelData
            label: modelData.name + " – " + modelData.use
            description: modelData.by + " · " + modelData.lic
        }
    }
    Text {
        width: parent.width
        wrapMode: Text.Wrap
        color: Theme.textTertiary
        font.family: Theme.font
        font.pixelSize: Theme.dp(12)
        topPadding: Theme.dp(8)
        text: "A CarPlay az Apple Inc., az Android Auto a Google LLC védjegye. A Vetra OS független projekt, "
              + "egyik céghez sem kapcsolódik, és nem tartalmaz Apple-kulcsokat."
    }
}
