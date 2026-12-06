import QtQuick

// White line icons from assets/icons, rendered once at their display size.
Image {
    property string name
    property int size: Theme.dp(24)
    source: name ? "qrc:/qt/qml/Vetra/assets/icons/" + name + ".svg" : ""
    width: size
    height: size
    sourceSize: Qt.size(size, size)
    fillMode: Image.PreserveAspectFit
    smooth: true
    asynchronous: false
}
