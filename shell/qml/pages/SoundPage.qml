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
        model: ["63 Hz", "125 Hz", "250 Hz", "500 Hz", "1 kHz", "2 kHz", "4 kHz", "8 kHz"]
        Row {
            required property var modelData
            required property int index
            width: parent.width
            spacing: Theme.dp(12)
            Text {
                width: Theme.dp(70)
                anchors.verticalCenter: parent.verticalCenter
                text: modelData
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
                value: Settings["eq" + index]
                onMoved: (v) => Settings["eq" + index] = v
            }
        }
    }
    Flow {
        width: parent.width
        spacing: Theme.dp(8)
        topPadding: Theme.dp(4)
        Repeater {
            model: [{ label: "Semleges", v: [0, 0, 0, 0, 0, 0, 0, 0] },
                    { label: "Basszus+", v: [6, 5, 2, 0, 0, 0, 0, 1] },
                    { label: "Beszéd", v: [-4, -2, 0, 2, 3, 3, 2, 0] },
                    { label: "Magas+", v: [0, 0, 0, 0, 0, 1, 3, 5] },
                    { label: "Rock", v: [4, 3, 0, -2, -1, 1, 3, 4] }]
            VButton {
                required property var modelData
                text: modelData.label
                onClicked: {
                    for (let i = 0; i < modelData.v.length; ++i) Settings["eq" + i] = modelData.v[i]
                }
            }
        }
    }
}
