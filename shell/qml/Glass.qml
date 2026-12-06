import QtQuick

// Frosted panel: translucent fill, hairline border and a soft highlight along the top edge.
// No real blur: the background is already soft, and blur would cost a full-screen pass.
Rectangle {
    id: root
    property bool pressed: false
    radius: Theme.radius
    color: pressed ? Theme.glassPressed : Theme.glass
    border.width: 1
    border.color: Theme.glassBorder
    Behavior on color { ColorAnimation { duration: Theme.fast } }

    Rectangle {
        anchors.fill: parent
        anchors.margins: 1
        radius: root.radius - 1
        gradient: Gradient {
            GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, 0.07) }
            GradientStop { position: 0.45; color: Qt.rgba(1, 1, 1, 0.0) }
        }
    }
}
