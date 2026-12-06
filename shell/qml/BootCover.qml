import QtQuick

// The first frame looks exactly like the boot splash (os/plymouth/vetra), then dissolves,
// so the hand-over from Plymouth to the menu is invisible.
Rectangle {
    id: root
    color: Theme.background
    visible: opacity > 0

    Image {
        id: logo
        anchors.centerIn: parent
        // Same proportion as the Plymouth theme: logo height = 28 % of screen height.
        width: Math.round(root.height * 0.28)
        height: width
        sourceSize: Qt.size(width, height)
        source: "qrc:/qt/qml/Vetra/assets/logo.svg"
    }

    SequentialAnimation {
        running: true
        PauseAnimation { duration: 350 }
        ParallelAnimation {
            OpacityAnimator { target: root; to: 0; duration: 450; easing.type: Easing.OutCubic }
            ScaleAnimator { target: logo; to: 0.86; duration: 450; easing.type: Easing.OutCubic }
        }
    }
}
