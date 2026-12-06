cmake_minimum_required(VERSION 3.25)
project(vetra-shell VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Quick DBus Network ShaderTools Svg)
find_package(PkgConfig REQUIRED)
pkg_check_modules(GST REQUIRED IMPORTED_TARGET gstreamer-1.0 gstreamer-app-1.0)

qt_standard_project_setup(REQUIRES 6.5)

qt_add_executable(vetra-shell
    src/main.cpp
    src/Settings.cpp src/Settings.h
    src/EngineServer.cpp src/EngineServer.h
    src/Media.cpp src/Media.h
    src/SystemControl.cpp src/SystemControl.h
    src/Bluetooth.cpp src/Bluetooth.h
)
target_include_directories(vetra-shell PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../protocol)
if(NOT VETRA_VERSION)
    set(VETRA_VERSION dev)
endif()
target_compile_definitions(vetra-shell PRIVATE VETRA_VERSION="${VETRA_VERSION}")

set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(vetra-shell
    URI Vetra
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/Theme.qml
        qml/Aurora.qml
        qml/BootCover.qml
        qml/HomeScreen.qml
        qml/StatusBar.qml
        qml/Tile.qml
        qml/Glass.qml
        qml/Icon.qml
        qml/PhoneView.qml
        qml/ControlCenter.qml
        qml/SettingsScreen.qml
        qml/PairingDialog.qml
        qml/controls/VSlider.qml
        qml/controls/VSwitch.qml
        qml/controls/VSegmented.qml
        qml/controls/VButton.qml
        qml/controls/VRow.qml
        qml/controls/VSection.qml
        qml/controls/VTextField.qml
        qml/pages/SoundPage.qml
        qml/pages/DisplayPage.qml
        qml/pages/PhonesPage.qml
        qml/pages/NetworkPage.qml
        qml/pages/CarPlayPage.qml
        qml/pages/AndroidAutoPage.qml
        qml/pages/SystemPage.qml
        qml/pages/AboutPage.qml
    RESOURCES
        assets/logo.svg
        assets/icons/carplay.svg
        assets/icons/androidauto.svg
        assets/icons/settings.svg
        assets/icons/wifi.svg
        assets/icons/bluetooth.svg
        assets/icons/phone.svg
        assets/icons/volume.svg
        assets/icons/sun.svg
        assets/icons/network.svg
        assets/icons/chip.svg
        assets/icons/info.svg
        assets/icons/home.svg
        assets/icons/back.svg
        assets/icons/check.svg
        assets/icons/lock.svg
)

qt_add_shaders(vetra-shell "shaders"
    PREFIX "/"
    FILES shaders/aurora.frag
)

target_link_libraries(vetra-shell PRIVATE
    Qt6::Core Qt6::Gui Qt6::Quick Qt6::DBus Qt6::Network Qt6::Svg PkgConfig::GST)

install(TARGETS vetra-shell RUNTIME DESTINATION bin)
