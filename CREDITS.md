# Credits / Felhasznált munkák

Vetra OS is built on the work of others. Every component it uses or ships is listed here
with its author and licence. Vetra's own code is GPL-3.0 (see `LICENSE`), which the GPL-3.0
components below also require.

A Vetra OS mások munkájára épül. Itt minden felhasznált vagy a képfájlban szállított összetevő
szerepel, a szerzőjével és a licencével együtt.

## Phone protocols / Telefon-protokollok

| Component | Author | Licence | Used for |
|---|---|---|---|
| [DiPlay](https://github.com/shihabal3amri/DiPlay) v0.2.22 (`engines/carplay/diplay`, git submodule) | shihabal3amri and contributors (original CarPlay core: NumberOneBot) | GPL-3.0 | CarPlay protocol core: iAP2, AirPlay/CarPlay session, pairing and encryption, wireless set-up. The CarPlay engine compiles a subset of its `shared` module unchanged. `Platform.kt` reuses its Bonjour TXT records and connect probe; `VetraIphoneUsbException.kt` and `VetraTcpLiveness.kt` are adapted from its files of the same purpose. |
| Concentus (inside DiPlay, `org/concentus`) | Logan Stromberg; based on Opus by Xiph.Org Foundation, CSIRO, Skype and others | BSD-3-Clause | Opus audio decoding/encoding in pure Java |
| [aasdk](https://github.com/opencardev/aasdk) (`engines/aa/aasdk`, git submodule) | Michal Szwaj (f1x.studio), the OpenCarDev team and contributors | GPL-3.0 | Android Auto protocol: USB accessory mode, TCP transport, TLS, channels, protobuf messages |
| [openauto](https://github.com/opencardev/openauto) (not bundled; used as reference) | Michal Szwaj (f1x.studio), the OpenCarDev team and contributors | GPL-3.0 | The Android Auto engine's session, service and wireless Bluetooth hand-off logic follows openauto's `AndroidAutoEntity`, `Service/*`, `App` and `btservice` (credited in each source file) |
| [ChairPlay](https://github.com/NumberOneBot/ChairPlay) (not bundled, no code used; read as reference) | Oleksiy Strelets (NumberOneBot) | see its repository | Showed that the wireless iPhone opens CarPlay audio only when the receiver offers an Opus microphone format |

## Libraries and system / Könyvtárak és rendszer

| Component | Author | Licence | Used for |
|---|---|---|---|
| [Raspberry Pi OS](https://www.raspberrypi.com/software/) and [pi-gen](https://github.com/RPi-Distro/pi-gen) | Raspberry Pi Ltd, Debian project | various (mostly GPL/BSD/MIT), pi-gen: BSD-3-Clause | Base operating system and image builder |
| [Qt 6](https://www.qt.io/) (Quick, QML, DBus, Network, Svg, ShaderTools, Virtual Keyboard) | The Qt Company and contributors | LGPL-3.0 (Virtual Keyboard: GPL-3.0) | The menu (shell) and its on-screen keyboard |
| [GStreamer](https://gstreamer.freedesktop.org/) incl. `qml6glsink` and FFmpeg/libav plugin | GStreamer developers, FFmpeg developers | LGPL-2.1+ | Video decoding and display, audio decoding |
| [PipeWire](https://pipewire.org/) and WirePlumber | Wim Taymans, Collabora and contributors | MIT | Audio output, volume and the 3-band equaliser |
| [BlueZ](http://www.bluez.org/) | BlueZ project | GPL-2.0+ | Bluetooth pairing and connections |
| [systemd / sd-bus](https://systemd.io/) | systemd project | LGPL-2.1+ | Services, D-Bus client in the Bluetooth helpers |
| [NetworkManager](https://networkmanager.dev/) | NetworkManager project | GPL-2.0+ | Wi-Fi and the optional own hotspot |
| [Avahi](https://avahi.org/) | Avahi project | LGPL-2.1+ | Bonjour (mDNS) for CarPlay |
| [Plymouth](https://gitlab.freedesktop.org/plymouth/plymouth) | Plymouth developers | GPL-2.0+ | Boot screen |
| [Boost](https://www.boost.org/) (Asio, JSON, Log) | Boost authors | BSL-1.0 | Android Auto engine |
| [Protocol Buffers](https://protobuf.dev/) | Google | BSD-3-Clause | Android Auto messages |
| [OpenSSL](https://www.openssl.org/) | OpenSSL project | Apache-2.0 | Android Auto TLS |
| [libusb](https://libusb.info/) | libusb project | LGPL-2.1+ | Android Auto over USB |
| [Bouncy Castle](https://www.bouncycastle.org/) | Legion of the Bouncy Castle | MIT (Bouncy Castle Licence) | Cryptography in the CarPlay engine |
| [Kotlin](https://kotlinlang.org/) standard library | JetBrains and contributors | Apache-2.0 | CarPlay engine |
| [OpenJDK](https://openjdk.org/) 21 runtime | Oracle and OpenJDK contributors | GPL-2.0 with Classpath Exception | Runs the CarPlay engine |
| [Gradle](https://gradle.org/) wrapper (`engines/carplay/gradle`, copied from DiPlay) | Gradle Inc. | Apache-2.0 | Building the CarPlay engine |
| [Inter](https://rsms.me/inter/) typeface | Rasmus Andersson | SIL OFL 1.1 | Menu font |

## Trademarks / Védjegyek

CarPlay, iPhone and Siri are trademarks of Apple Inc. Android and Android Auto are trademarks of
Google LLC. Raspberry Pi is a trademark of Raspberry Pi Ltd. Vetra OS is an independent hobby
project, not affiliated with, endorsed by or certified by any of them.

Vetra OS does not contain any Apple MFi certificate or private key. Wireless CarPlay needs MFi
authentication files that the user supplies themselves (see README).
