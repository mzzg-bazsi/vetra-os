import QtQuick

// Large launcher card: gradient badge with icon, title and a live status line.
Item {
    id: root
    property string title
    property string subtitle
    property string icon
    property var hue: Theme.settings
    property bool live: false          // a phone is connected: show the green dot
    signal clicked()

    scale: area.pressed ? 0.965 : 1
    Behavior on scale { NumberAnimation { duration: Theme.fast; easing.type: Easing.OutCubic } }

    Glass {
        anchors.fill: parent
        radius: Theme.radiusLarge
        pressed: area.pressed
    }

    Rectangle {
        id: badge
        x: Theme.dp(18)
        y: Theme.dp(18)
        width: Theme.dp(56)
        height: width
        radius: Theme.dp(17)
        gradient: Gradient {
            orientation: Gradient.Vertical
            GradientStop { position: 0; color: root.hue[0] }
            GradientStop { position: 1; color: root.hue[1] }
        }
        Rectangle {   // gloss
            anchors.fill: parent
            radius: parent.radius
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.rgba(1, 1, 1, 0.28) }
                GradientStop { position: 0.5; color: Qt.rgba(1, 1, 1, 0) }
            }
        }
        Icon {
            anchors.centerIn: parent
            name: root.icon
            size: Theme.dp(30)
        }
    }

    Rectangle {
        visible: root.live
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.dp(20)
        width: Theme.dp(10)
        height: width
        radius: width / 2
        color: Theme.positive
        SequentialAnimation on opacity {
            running: root.live && root.visible
            loops: Animation.Infinite
            NumberAnimation { to: 0.35; duration: 1100; easing.type: Easing.InOutSine }
            NumberAnimation { to: 1; duration: 1100; easing.type: Easing.InOutSine }
        }
    }

    Column {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: Theme.dp(18)
        spacing: Theme.dp(3)
        Text {
            text: root.title
            color: Theme.text
            font.family: Theme.font
            font.pixelSize: Theme.dp(21)
            font.weight: Font.DemiBold
            elide: Text.ElideRight
            width: parent.width
        }
        Text {
            text: root.subtitle
            color: root.live ? Theme.positive : Theme.textSecondary
            font.family: Theme.font
            font.pixelSize: Theme.dp(13)
            elide: Text.ElideRight
            width: parent.width
        }
    }

    MouseArea {
        id: area
        anchors.fill: parent
        onClicked: root.clicked()
    }
}
