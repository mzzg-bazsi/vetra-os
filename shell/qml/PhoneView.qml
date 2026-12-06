import QtQuick
import org.freedesktop.gstreamer.Qt6GLVideoItem
import Vetra
import Vetra.System

// Full-screen phone projection. The video item always exists (GStreamer renders into it);
// the view only fades in and out. Touches are mapped into the phone's video pixels.
Item {
    id: root
    property Engine engine
    property string title
    property string icon
    property var hue
    property string hint
    // Shown instead of the hint while no phone is paired yet: step-by-step pairing guide.
    property var pairingSteps: []
    property string pairingNote
    property bool pairingBlocked: false   // e.g. CarPlay without MFi files: the hint matters more
    property bool active: false
    signal home()

    visible: opacity > 0
    opacity: active ? 1 : 0
    scale: active ? 1 : 1.04
    Behavior on opacity { OpacityAnimator { duration: Theme.normal; easing.type: Easing.OutCubic } }
    Behavior on scale { ScaleAnimator { duration: Theme.normal; easing.type: Easing.OutCubic } }
    onActiveChanged: {
        engine.setVisible(active)
        if (!active) control.open = false
    }

    Rectangle { anchors.fill: parent; color: "black"; visible: root.engine.hasVideo }

    GstGLQt6VideoItem {
        id: video
        anchors.fill: parent
        visible: root.engine.hasVideo
        Component.onCompleted: root.engine.attachVideo(video)
    }

    // Where the video actually is on screen (aspect-fit, centred).
    readonly property size videoSize: engine.videoSize.width > 0 ? engine.videoSize : Qt.size(width, height)
    readonly property real fit: Math.min(width / videoSize.width, height / videoSize.height)
    readonly property real offX: (width - videoSize.width * fit) / 2
    readonly property real offY: (height - videoSize.height * fit) / 2

    function toVideo(points) {
        const out = []
        for (let i = 0; i < points.length; ++i) {
            const p = points[i]
            out.push({ id: p.pointId % 256,
                       x: Math.round(Math.max(0, Math.min(videoSize.width - 1, (p.x - offX) / fit))),
                       y: Math.round(Math.max(0, Math.min(videoSize.height - 1, (p.y - offY) / fit))) })
        }
        return out
    }

    MultiPointTouchArea {
        anchors.fill: parent
        enabled: root.active && root.engine.hasVideo
        maximumTouchPoints: 5
        onPressed: (points) => root.engine.touch(0, root.toVideo(points))
        onUpdated: (points) => root.engine.touch(1, root.toVideo(points))
        onReleased: (points) => root.engine.touch(2, root.toVideo(points))
        onCanceled: (points) => root.engine.touch(3, root.toVideo(points))
    }

    // Pull down from the top edge to open the control center (the phone UI keeps the rest of the screen).
    Item {
        id: pull
        anchors.left: parent.left
        anchors.right: parent.right
        height: Theme.dp(24)
        visible: root.engine.hasVideo
        z: 2
        property real drag: 0

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.dp(4) + pull.drag * 0.5
            width: Theme.dp(64)
            height: Theme.dp(5)
            radius: height / 2
            color: "white"
            opacity: 0.4 + Math.min(0.5, pull.drag / Theme.dp(80))
        }
        MouseArea {
            anchors.fill: parent
            anchors.bottomMargin: -Theme.dp(6)
            property real startY: 0
            onPressed: (m) => startY = m.y
            onPositionChanged: (m) => pull.drag = Math.max(0, m.y - startY)
            onReleased: {
                if (pull.drag > Theme.dp(30)) control.open = true
                pull.drag = 0
            }
            onCanceled: pull.drag = 0
        }
    }

    // Pull-down control center (brightness, volume, output, back to the menu).
    ControlCenter {
        id: control
        z: 3
        engine: root.engine
        onHome: root.home()
    }

    readonly property bool hasPairedPhone: {
        const list = Bluetooth.devices
        for (let i = 0; i < list.length; ++i) if (list[i].paired) return true
        return false
    }
    readonly property bool showPairing: active && !engine.hasVideo && !hasPairedPhone && !pairingBlocked
                                        && pairingSteps.length > 0 && engine.state !== "connecting"
    readonly property string btName: Bluetooth.alias || "Vetra"

    // While the guide is on screen the phone must be able to find us: keep Bluetooth on and
    // discoverable (the adapter's own 3-minute window is renewed), and close it when leaving.
    onShowPairingChanged: {
        if (showPairing) {
            if (!Bluetooth.powered) Bluetooth.powered = true
            // Later, so switching straight from the other phone screen (which turns it off) ends "on".
            Qt.callLater(() => { if (root.showPairing) Bluetooth.discoverable = true })
        } else if (Bluetooth.discoverable) {
            Bluetooth.discoverable = false
        }
    }
    Timer {
        interval: 120000
        repeat: true
        running: root.showPairing
        onTriggered: Bluetooth.discoverable = true
    }

    // No video yet: explain what to do, with a way back.
    Item {
        anchors.fill: parent
        visible: !root.engine.hasVideo

        Glass {
            anchors.centerIn: parent
            width: Math.min(parent.width - Theme.dp(80), Theme.dp(560))
            height: waitColumn.height + Theme.dp(56)
            radius: Theme.radiusLarge

            Column {
                id: waitColumn
                anchors.centerIn: parent
                width: parent.width - Theme.dp(56)
                spacing: Theme.dp(14)

                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: !root.showPairing
                    width: Theme.dp(72)
                    height: width
                    radius: Theme.dp(22)
                    gradient: Gradient {
                        GradientStop { position: 0; color: root.hue[0] }
                        GradientStop { position: 1; color: root.hue[1] }
                    }
                    Icon { anchors.centerIn: parent; name: root.icon; size: Theme.dp(38) }
                    // Breathing ring while waiting
                    Rectangle {
                        anchors.centerIn: parent
                        width: parent.width + Theme.dp(18)
                        height: width
                        radius: width / 2
                        color: "transparent"
                        border.width: Theme.dp(2)
                        border.color: root.hue[1]
                        SequentialAnimation on opacity {
                            running: root.visible && !root.engine.hasVideo
                            loops: Animation.Infinite
                            NumberAnimation { from: 0.7; to: 0; duration: 1600; easing.type: Easing.OutCubic }
                        }
                        SequentialAnimation on scale {
                            running: root.visible && !root.engine.hasVideo
                            loops: Animation.Infinite
                            NumberAnimation { from: 0.85; to: 1.25; duration: 1600; easing.type: Easing.OutCubic }
                        }
                    }
                }
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: root.showPairing ? "Párosítsd a telefonod"
                          : !root.engine.online ? root.title + " nem fut"
                          : root.engine.state === "connecting" ? "Kapcsolódás…"
                          : root.engine.state === "error" ? root.engine.message || "Hiba"
                          : "Várakozás telefonra"
                    color: Theme.text
                    font.family: Theme.font
                    font.pixelSize: Theme.dp(22)
                    font.weight: Font.DemiBold
                    wrapMode: Text.Wrap
                }
                Text {
                    width: parent.width
                    visible: !root.showPairing
                    horizontalAlignment: Text.AlignHCenter
                    text: root.hint
                    color: Theme.textSecondary
                    font.family: Theme.font
                    font.pixelSize: Theme.dp(14)
                    lineHeight: 1.25
                    wrapMode: Text.Wrap
                }

                // Pairing guide: numbered steps, our Bluetooth name in bold.
                Column {
                    width: parent.width
                    spacing: Theme.dp(10)
                    visible: root.showPairing

                    Repeater {
                        model: root.pairingSteps
                        Row {
                            required property string modelData
                            required property int index
                            width: parent.width
                            spacing: Theme.dp(12)
                            Rectangle {
                                width: Theme.dp(26)
                                height: width
                                radius: width / 2
                                color: root.hue[0]
                                Text {
                                    anchors.centerIn: parent
                                    text: index + 1
                                    color: "white"
                                    font.family: Theme.font
                                    font.pixelSize: Theme.dp(14)
                                    font.weight: Font.DemiBold
                                }
                            }
                            Text {
                                width: parent.width - Theme.dp(38)
                                anchors.verticalCenter: parent.verticalCenter
                                text: modelData.replace("%NAME%", "<b>" + root.btName + "</b>")
                                textFormat: Text.StyledText
                                color: Theme.text
                                font.family: Theme.font
                                font.pixelSize: Theme.dp(15)
                                lineHeight: 1.15
                                wrapMode: Text.Wrap
                            }
                        }
                    }

                    Text {
                        width: parent.width
                        visible: root.pairingNote.length > 0
                        topPadding: Theme.dp(4)
                        text: root.pairingNote
                        color: Theme.textSecondary
                        font.family: Theme.font
                        font.pixelSize: Theme.dp(13)
                        lineHeight: 1.2
                        wrapMode: Text.Wrap
                    }
                }
            }
        }

        VButton {
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.margins: Theme.dp(24)
            icon: "back"
            text: "Menü"
            onClicked: root.home()
        }
    }
}
