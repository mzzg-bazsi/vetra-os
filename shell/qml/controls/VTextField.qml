import QtQuick
import Vetra

// Single-line input for the on-screen keyboard.
Item {
    id: root
    property alias text: input.text
    property string placeholder
    property bool password: false
    signal accepted()

    implicitHeight: Theme.dp(46)
    function focusInput() { input.forceActiveFocus() }

    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusSmall
        color: Qt.rgba(1, 1, 1, 0.08)
        border.width: 1
        border.color: input.activeFocus ? Theme.accent : Theme.glassBorder
    }
    TextInput {
        id: input
        anchors.fill: parent
        anchors.leftMargin: Theme.dp(14)
        anchors.rightMargin: Theme.dp(14)
        verticalAlignment: TextInput.AlignVCenter
        color: Theme.text
        font.family: Theme.font
        font.pixelSize: Theme.dp(16)
        echoMode: root.password ? TextInput.Password : TextInput.Normal
        inputMethodHints: root.password ? Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase : Qt.ImhNone
        clip: true
        onAccepted: root.accepted()
        Text {
            anchors.fill: parent
            verticalAlignment: Text.AlignVCenter
            visible: !input.text && !input.activeFocus
            text: root.placeholder
            color: Theme.textTertiary
            font: input.font
        }
    }
}
