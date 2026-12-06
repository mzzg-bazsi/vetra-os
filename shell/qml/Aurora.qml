import QtQuick

// Animated background (shaders/aurora.frag). Stops animating while hidden.
ShaderEffect {
    id: root
    property real time: 0
    property real aspect: width / Math.max(1, height)
    property color colorA: Theme.auroraA
    property color colorB: Theme.auroraB
    property color colorC: Theme.auroraC
    fragmentShader: "qrc:/shaders/aurora.frag.qsb"

    NumberAnimation on time {
        from: 0
        to: 6283   // ~105 minutes before it wraps; the blobs drift too slowly to notice
        duration: 6283 * 1000
        loops: Animation.Infinite
        running: root.visible
    }
}
