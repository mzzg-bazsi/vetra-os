import QtQuick
import Vetra
import Vetra.System

Column {
    id: page
    width: parent ? parent.width : 0
    spacing: Theme.dp(10)
    property string status: ""

    Connections {
        target: SystemInfo
        function onHelperFinished(action, ok, message) {
            if (action.startsWith("splash"))
                page.status = ok ? "Kész. Az új bootkép a következő indításkor látszik." : "Nem sikerült: " + message
        }
    }

    VSection { text: "Fényerő" }
    VSlider {
        width: parent.width
        icon: "sun"
        from: 5
        value: Settings.displayBrightness
        suffix: " %"
        enabled: Display.hasBacklight
        onMoved: (v) => Settings.displayBrightness = v
    }

    VSection { text: "Képernyő kikapcsolása" }
    VSegmented {
        width: parent.width
        options: [{ label: "Soha", value: 0 }, { label: "5 perc", value: 5 }, { label: "15 perc", value: 15 }, { label: "1 óra", value: 60 }]
        current: Settings.displaySleepMinutes
        onSelected: (v) => Settings.displaySleepMinutes = v
    }
    Text {
        width: parent.width
        text: "Amíg telefon képe látszik, a kijelző nem kapcsol ki. Egy érintés felébreszti."
        color: Theme.textTertiary
        font.family: Theme.font
        font.pixelSize: Theme.dp(13)
        wrapMode: Text.Wrap
    }

    VSection { text: "Bootkép" }
    Text {
        width: parent.width
        text: "Saját képet választhatsz USB-kulcsról vagy az SD-kártya boot partíciójáról (PNG vagy JPG). "
              + "A kép kitölti a képernyőt; a következő indítástól ez látszik betöltéskor."
        color: Theme.textSecondary
        font.family: Theme.font
        font.pixelSize: Theme.dp(14)
        wrapMode: Text.Wrap
    }
    Row {
        spacing: Theme.dp(10)
        VButton { text: "Képek keresése"; onClicked: { page.status = "Keresés…"; SystemInfo.findSplashImages() } }
        VButton {
            text: "Alapértelmezett"
            enabled: Settings.customSplash
            onClicked: { page.status = "Visszaállítás…"; Settings.customSplash = false; SystemInfo.resetSplash() }
        }
    }
    Connections {
        target: SystemInfo
        function onSplashCandidatesChanged() {
            if (page.status === "Keresés…")
                page.status = SystemInfo.splashCandidates.length ? "" : "Nem találtam képet. Dugj be egy USB-kulcsot képekkel."
        }
    }
    Grid {
        width: parent.width
        columns: 3
        spacing: Theme.dp(10)
        Repeater {
            model: SystemInfo.splashCandidates
            Item {
                required property var modelData
                width: (page.width - 2 * Theme.dp(10)) / 3
                height: width * 0.6 + Theme.dp(24)
                Rectangle {
                    id: thumbFrame
                    width: parent.width
                    height: width * 0.6
                    radius: Theme.radiusSmall
                    color: "black"
                    clip: true
                    border.width: 1
                    border.color: Theme.glassBorder
                    Image {
                        anchors.fill: parent
                        anchors.margins: 1
                        source: "file://" + modelData.path
                        sourceSize.width: width
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                    }
                }
                Text {
                    anchors.top: thumbFrame.bottom
                    anchors.topMargin: Theme.dp(4)
                    width: parent.width
                    text: modelData.name + " · " + modelData.source
                    color: Theme.textSecondary
                    font.family: Theme.font
                    font.pixelSize: Theme.dp(11)
                    elide: Text.ElideMiddle
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        page.status = "Beállítás… (fél perc is lehet)"
                        Settings.customSplash = true
                        SystemInfo.applySplash(modelData.path, Window.width, Window.height)
                    }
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
