import QtQuick
import Vetra
import Vetra.System

// Pulled down over the phone screen, like the iPhone's Control Center: brightness, volume, audio
// output and quick actions. Tapping outside the panel or dragging it back up closes it.
Item {
    id: root
    property Engine engine
    property bool open: false
    signal home()

    anchors.fill: parent
    visible: open || panel.y > -panel.height
    onOpenChanged: if (open) Audio.refreshOutputs()

    // Dim the phone and catch every touch while open, so nothing reaches the phone underneath.
    Rectangle {
        anchors.fill: parent
        color: "black"
        opacity: root.open ? 0.5 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.normal } }
        MouseArea { anchors.fill: parent; enabled: root.open; onClicked: root.open = false }
    }

    Rectangle {
        id: panel
        width: Math.min(parent.width - Theme.dp(32), Theme.dp(620))
        height: content.height + Theme.dp(40)
        anchors.horizontalCenter: parent.horizontalCenter
        y: root.open ? Theme.dp(12) : -height - Theme.dp(20)
        Behavior on y { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }
        radius: Theme.radiusLarge
        color: "#e6141722"
        border.width: 1
        border.color: Theme.glassBorder

        MouseArea { anchors.fill: parent }   // taps on the panel do not close it

        Column {
            id: content
            anchors.top: parent.top
            anchors.topMargin: Theme.dp(20)
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width - Theme.dp(40)
            spacing: Theme.dp(14)

            Row {
                id: tiles
                width: parent.width
                spacing: Theme.dp(12)
                readonly property real tileWidth: (width - spacing * 2) / 3

                Repeater {
                    model: [
                        { key: "home", icon: "home", label: "Menü" },
                        { key: "mute", icon: "volume", label: Settings.audioMuted ? "Némítva" : "Némítás" },
                        { key: "disconnect", icon: "phone", label: "Telefon bontása" },
                    ]
                    Glass {
                        required property var modelData
                        width: tiles.tileWidth
                        height: Theme.dp(76)
                        radius: Theme.radius
                        pressed: tileArea.pressed
                        color: modelData.key === "mute" && Settings.audioMuted ? Theme.accent : (pressed ? Theme.glassPressed : Theme.glass)
                        Column {
                            anchors.centerIn: parent
                            spacing: Theme.dp(6)
                            Icon { anchors.horizontalCenter: parent.horizontalCenter; name: modelData.icon; size: Theme.dp(24) }
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: modelData.label
                                color: Theme.text
                                font.family: Theme.font
                                font.pixelSize: Theme.dp(13)
                                font.weight: Font.Medium
                            }
                        }
                        MouseArea {
                            id: tileArea
                            anchors.fill: parent
                            onClicked: {
                                if (modelData.key === "home") { root.open = false; root.home() }
                                else if (modelData.key === "mute") Settings.audioMuted = !Settings.audioMuted
                                else if (modelData.key === "disconnect") { root.open = false; root.engine.command("disconnect") }
                            }
                        }
                    }
                }
            }

            VSlider {
                width: parent.width
                height: Theme.dp(52)
                icon: "sun"
                from: 5
                value: Settings.displayBrightness
                suffix: " %"
                visible: Display.hasBacklight
                onMoved: (v) => Settings.displayBrightness = v
            }
            VSlider {
                width: parent.width
                height: Theme.dp(52)
                icon: "volume"
                value: Settings.audioVolume
                suffix: " %"
                onMoved: (v) => Settings.audioVolume = v
            }

            // Audio output, as chips (only worth showing when there is a choice).
            Flow {
                width: parent.width
                spacing: Theme.dp(8)
                visible: Audio.outputs.length > 1
                Repeater {
                    model: Audio.outputs
                    Rectangle {
                        required property var modelData
                        width: chipText.width + Theme.dp(28)
                        height: Theme.dp(36)
                        radius: height / 2
                        color: modelData.active ? Theme.accent : Theme.glass
                        border.width: 1
                        border.color: Theme.glassBorder
                        Text {
                            id: chipText
                            anchors.centerIn: parent
                            text: modelData.label
                            color: Theme.text
                            font.family: Theme.font
                            font.pixelSize: Theme.dp(13)
                        }
                        MouseArea { anchors.fill: parent; onClicked: Audio.setOutput(modelData.name) }
                    }
                }
            }

            // Grab handle: drag up (or tap) to close.
            Item {
                width: parent.width
                height: Theme.dp(18)
                Rectangle {
                    anchors.centerIn: parent
                    width: Theme.dp(48)
                    height: Theme.dp(5)
                    radius: height / 2
                    color: Qt.rgba(1, 1, 1, 0.35)
                }
                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -Theme.dp(10)
                    onReleased: root.open = false
                }
            }
        }
    }
}
