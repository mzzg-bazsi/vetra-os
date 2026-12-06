import QtQuick
import Vetra
import Vetra.System

// Settings: category list on the left, the selected page on the right.
Item {
    id: root
    property bool active: false
    property string page: ""
    signal close()

    visible: opacity > 0
    opacity: active ? 1 : 0
    scale: active ? 1 : 1.03
    Behavior on opacity { OpacityAnimator { duration: Theme.normal; easing.type: Easing.OutCubic } }
    Behavior on scale { ScaleAnimator { duration: Theme.normal; easing.type: Easing.OutCubic } }

    readonly property var categories: [
        { key: "sound", label: "Hang", icon: "volume", page: "pages/SoundPage.qml" },
        { key: "display", label: "Kijelző", icon: "sun", page: "pages/DisplayPage.qml" },
        { key: "phones", label: "Telefonok", icon: "bluetooth", page: "pages/PhonesPage.qml" },
        { key: "network", label: "Hálózat", icon: "wifi", page: "pages/NetworkPage.qml" },
        { key: "carplay", label: "CarPlay", icon: "carplay", page: "pages/CarPlayPage.qml" },
        { key: "androidauto", label: "Android Auto", icon: "androidauto", page: "pages/AndroidAutoPage.qml" },
        { key: "system", label: "Rendszer", icon: "chip", page: "pages/SystemPage.qml" },
        { key: "about", label: "Névjegy", icon: "info", page: "pages/AboutPage.qml" }
    ]
    property string current: "sound"
    onActiveChanged: if (active) current = page || current
    onPageChanged: if (page) current = page

    function pageFor(key) {
        for (const c of categories) if (c.key === key) return c
        return categories[0]
    }

    // Left column
    Item {
        id: nav
        width: Theme.dp(230)
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.left: parent.left

        VButton {
            id: back
            x: Theme.dp(20)
            y: Theme.dp(20)
            icon: "back"
            text: "Menü"
            onClicked: root.close()
        }

        Flickable {
            anchors.top: back.bottom
            anchors.topMargin: Theme.dp(14)
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: Theme.dp(14)
            anchors.rightMargin: Theme.dp(6)
            contentHeight: navCol.height + Theme.dp(20)
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            Column {
                id: navCol
                width: parent.width
                spacing: Theme.dp(2)
                Repeater {
                    model: root.categories
                    Item {
                        required property var modelData
                        width: navCol.width
                        height: Theme.dp(46)
                        readonly property bool selected: root.current === modelData.key
                        Rectangle {
                            anchors.fill: parent
                            radius: Theme.radiusSmall
                            color: parent.selected ? Qt.rgba(1, 1, 1, 0.12) : navArea.pressed ? Qt.rgba(1, 1, 1, 0.06) : "transparent"
                            Behavior on color { ColorAnimation { duration: Theme.fast } }
                        }
                        Row {
                            anchors.verticalCenter: parent.verticalCenter
                            x: Theme.dp(12)
                            spacing: Theme.dp(12)
                            Icon { name: modelData.icon; size: Theme.dp(20); opacity: parent.parent.selected ? 1 : 0.7; anchors.verticalCenter: parent.verticalCenter }
                            Text {
                                text: modelData.label
                                color: parent.parent.selected ? Theme.text : Theme.textSecondary
                                font.family: Theme.font
                                font.pixelSize: Theme.dp(16)
                                font.weight: parent.parent.selected ? Font.DemiBold : Font.Normal
                                anchors.verticalCenter: parent.verticalCenter
                            }
                        }
                        MouseArea { id: navArea; anchors.fill: parent; onClicked: root.current = modelData.key }
                    }
                }
            }
        }
    }

    // Right: page panel
    Glass {
        id: panel
        anchors.left: nav.right
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.margins: Theme.dp(16)
        anchors.leftMargin: 0
        radius: Theme.radiusLarge

        Text {
            id: heading
            x: Theme.dp(24)
            y: Theme.dp(18)
            text: root.pageFor(root.current).label
            color: Theme.text
            font.family: Theme.font
            font.pixelSize: Theme.dp(26)
            font.weight: Font.DemiBold
        }

        Flickable {
            id: flick
            anchors.top: heading.bottom
            anchors.topMargin: Theme.dp(6)
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: Theme.dp(20)
            anchors.rightMargin: Theme.dp(20)
            // Room for the keyboard so a focused field can scroll above it.
            contentHeight: loader.height + Theme.dp(24) + (Qt.inputMethod.visible ? Qt.inputMethod.keyboardRectangle.height : 0)
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            Loader {
                id: loader
                width: flick.width
                // Pages are loaded on demand and dropped when hidden (less memory, nothing polls in the background).
                active: root.visible
                source: root.pageFor(root.current).page
                onSourceChanged: flick.contentY = 0
            }
        }
    }
}
