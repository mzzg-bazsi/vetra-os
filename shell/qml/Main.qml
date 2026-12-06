import QtQuick
import QtQuick.Window
import QtQuick.VirtualKeyboard
import QtQuick.VirtualKeyboard.Settings
import Vetra.System

Window {
    id: win
    visible: true
    width: 800
    height: 480
    visibility: Qt.platform.pluginName === "xcb" ? Window.Windowed : Window.FullScreen
    color: Theme.background
    title: "Vetra"

    // "home", "carplay", "androidauto" or "settings"
    property string screen: "home"
    property string settingsPage: ""

    Component.onCompleted: {
        Theme.scale = Math.min(width / 800, height / 480)
        VirtualKeyboardSettings.activeLocales = ["hu_HU", "en_US"]
        VirtualKeyboardSettings.locale = "hu_HU"
    }
    onWidthChanged: Theme.scale = Math.min(width / 800, height / 480)
    onHeightChanged: Theme.scale = Math.min(width / 800, height / 480)

    onScreenChanged: Display.setKeepAwake(screen === "carplay" || screen === "androidauto")

    function engineFor(name) { return name === "carplay" ? Engines.carplay : Engines.androidAuto }
    function show(name) {
        if (name === "carplay" || name === "androidauto") Settings.lastPhone = name
        screen = name
    }
    function openSettings(page) {
        settingsPage = page || ""
        screen = "settings"
    }

    // Phones ask to be shown when they connect and to be hidden from their own "home" button.
    Connections {
        target: Engines.carplay
        function onFocusRequested(focus) {
            if (focus && Settings.autoSwitch && win.screen !== "androidauto") win.show("carplay")
            else if (!focus && win.screen === "carplay") win.show("home")
        }
        function onStateChanged() {
            if (!Engines.carplay.connected && win.screen === "carplay" && !Engines.carplay.hasVideo) leaveTimer.restart()
        }
    }
    Connections {
        target: Engines.androidAuto
        function onFocusRequested(focus) {
            if (focus && Settings.autoSwitch && win.screen !== "carplay") win.show("androidauto")
            else if (!focus && win.screen === "androidauto") win.show("home")
        }
        function onStateChanged() {
            if (!Engines.androidAuto.connected && win.screen === "androidauto" && !Engines.androidAuto.hasVideo) leaveTimer.restart()
        }
    }
    // A phone that drops out leaves its view after a moment (time to read the message).
    Timer {
        id: leaveTimer
        interval: 2500
        onTriggered: {
            const e = win.engineFor(win.screen)
            if ((win.screen === "carplay" || win.screen === "androidauto") && !e.connected) win.show("home")
        }
    }

    Aurora {
        anchors.fill: parent
        // Hidden only while a phone's video covers the whole screen (saves GPU time).
        visible: !((win.screen === "carplay" && Engines.carplay.hasVideo)
                   || (win.screen === "androidauto" && Engines.androidAuto.hasVideo))
    }

    HomeScreen {
        id: home
        anchors.fill: parent
        active: win.screen === "home"
        onOpen: (name) => name === "settings" ? win.openSettings("") : win.show(name)
        onOpenSettings: (page) => win.openSettings(page)
    }

    SettingsScreen {
        id: settings
        anchors.fill: parent
        active: win.screen === "settings"
        page: win.settingsPage
        onClose: win.show("home")
    }

    PhoneView {
        anchors.fill: parent
        engine: Engines.carplay
        title: "CarPlay"
        icon: "carplay"
        hue: Theme.carplay
        active: win.screen === "carplay"
        onHome: win.show("home")
        hint: SystemInfo.mfiInstalled
              ? "Az iPhone-on: Beállítások → Általános → CarPlay. Ha még nincs párosítva, nyisd meg a Beállítások → Telefonok oldalt."
              : "Hiányoznak az MFi-fájlok. Másold az identity.pk8 és certificate.p7b fájlt az SD-kártya boot partíciójának mfi mappájába, majd indítsd újra."
    }

    PhoneView {
        anchors.fill: parent
        engine: Engines.androidAuto
        title: "Android Auto"
        icon: "androidauto"
        hue: Theme.androidAuto
        active: win.screen === "androidauto"
        onHome: win.show("home")
        hint: "Csatlakoztasd a telefont USB-kábellel, vagy párosítsd Bluetooth-on a vezeték nélküli kapcsolathoz (Beállítások → Telefonok)."
    }

    PairingDialog { anchors.fill: parent }

    InputPanel {
        id: keyboard
        z: 100
        width: parent.width
        y: Qt.inputMethod.visible ? parent.height - height : parent.height
        Behavior on y { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }
    }

    // Screen asleep: black, the first touch only wakes it (see main.cpp).
    Rectangle {
        anchors.fill: parent
        color: "black"
        z: 200
        visible: opacity > 0
        opacity: Display.asleep ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 400 } }
    }

    BootCover { anchors.fill: parent; z: 300 }
}
