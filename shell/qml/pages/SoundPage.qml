import QtQuick
import Vetra
import Vetra.System

Column {
    width: parent ? parent.width : 0
    spacing: Theme.dp(10)

    Component.onCompleted: Audio.refreshOutputs()

    VSection { text: "Kimenet" }
    Repeater {
        model: Audio.outputs
        VRow {
            required property var modelData
            label: modelData.label
            clickable: true
            onClicked: Audio.setOutput(modelData.name)
            Icon { name: "check"; size: Theme.dp(20); visible: modelData.active }
        }
    }
    Text {
        width: parent.width
        visible: Audio.outputs.length === 0
        leftPadding: Theme.dp(4)
        text: "Nem található hangkimenet."
        color: Theme.textSecondary
        font.family: Theme.font
        font.pixelSize: Theme.dp(14)
    }

    VSection { text: "Hangerő" }
    VSlider {
        width: parent.width
        icon: "volume"
        value: Settings.audioVolume
        suffix: " %"
        onMoved: (v) => Settings.audioVolume = v
    }
    VRow {
        label: "Némítás"
        VSwitch { checked: Settings.audioMuted; onToggled: (c) => Settings.audioMuted = c }
    }

    VSection { text: "Hangszínszabályzó" }
    Repeater {
        model: [{ key: "eqLow", label: "Mély" }, { key: "eqMid", label: "Közép" }, { key: "eqHigh", label: "Magas" }]
        Row {
            required property var modelData
            width: parent.width
            spacing: Theme.dp(12)
            Text {
                width: Theme.dp(70)
                anchors.verticalCenter: parent.verticalCenter
                text: modelData.label
                color: Theme.textSecondary
                font.family: Theme.font
                font.pixelSize: Theme.dp(15)
            }
            VSlider {
                width: parent.width - Theme.dp(82)
                from: -12
                to: 12
                centered: true
                suffix: " dB"
                value: Settings[modelData.key]
                onMoved: (v) => Settings[modelData.key] = v
            }
        }
    }
    Flow {
        width: parent.width
        spacing: Theme.dp(8)
        topPadding: Theme.dp(4)
        Repeater {
            model: [{ label: "Semleges", v: [0, 0, 0] }, { label: "Basszus+", v: [6, 0, 1] },
                    { label: "Beszéd", v: [-3, 3, 2] }, { label: "Magas+", v: [0, 0, 5] }]
            VButton {
                required property var modelData
                text: modelData.label
                onClicked: {
                    Settings.eqLow = modelData.v[0]
                    Settings.eqMid = modelData.v[1]
                    Settings.eqHigh = modelData.v[2]
                }
            }
        }
    }
}
