# Vetra OS

Asztalra tehető **CarPlay** és **Android Auto** kijelző Raspberry Pi 4-re, a hivatalos 7"-os
DSI érintőkijelzővel. Saját operációs rendszer: bekapcsolás után csak a betöltőkép, majd a
menü látszik, parancssor soha.

- **CarPlay**: vezeték nélkül, az otthoni Wi-Fi-n át (a [DiPlay](https://github.com/shihabal3amri/DiPlay) protokollmagjára épül)
- **Android Auto**: USB-kábellel és vezeték nélkül is (az [aasdk](https://github.com/opencardev/aasdk)-ra épül)
- Hang a 3,5 mm-es jack-en, 3 sávos hangszínszabályzóval
- Saját betöltőkép beállítható
- Opcionálisan saját Wi-Fi hozzáférési pont (Beállítások → Android Auto → Saját WiFi-hozzáférési pont)

Felhasznált munkák és licencek: [CREDITS.md](CREDITS.md). Licenc: GPL-3.0.

## Telepítés

1. Telepítsd a [Raspberry Pi Imager](https://www.raspberrypi.com/software/)-t.
2. Imager → **App Options** (fogaskerék) → **Content Repository** → **Use custom URL**:
   ```
   https://github.com/mzzg-bazsi/vetra-os/releases/latest/download/os_list.json
   ```
3. Eszköz: **Raspberry Pi 4**, operációs rendszer: **Vetra OS**, majd válaszd ki az SD-kártyát.
4. Az Imager testreszabásánál megadhatod az otthoni Wi-Fi nevét és jelszavát (ajánlott),
   így az első indulástól lesz hálózat. Később a menüben is beállítható.
5. Írás után, **mielőtt kivennéd a kártyát**, lásd az MFi-fájlokat lent.

### MFi-fájlok (vezeték nélküli CarPlay-hez kell)

A vezeték nélküli CarPlay-hez az iPhone egy Apple MFi-hitelesítést kér. A Vetra OS **nem
tartalmaz** ilyen fájlokat, neked kell odaadnod őket (két fájl: `identity.pk8` és
`certificate.p7b`):

1. Az SD-kártya `bootfs` nevű partícióján (ezt bármelyik számítógép megnyitja) hozz létre egy
   `mfi` mappát.
2. Másold bele a két fájlt: `mfi/identity.pk8` és `mfi/certificate.p7b`.
3. Az első indításkor a rendszer beolvassa őket a védett helyére, és **törli a boot-partícióról**
   (a privát kulcs nem marad olyan helyen, amit bárki elolvashat).

Ellenőrzés: Beállítások → CarPlay. Ha a fájlok hiányoznak, ott ezt írja: „Hiányoznak az MFi-fájlok”.

### Saját betöltőkép

- A menüből: Beállítások → Kijelző → Bootkép → Képek keresése. USB-pendrive-ról vagy a boot-partícióról
  választhatsz PNG/JPG képet.
- Vagy tegyél egy `splash.png` fájlt a `bootfs` partícióra; a következő indításkor átveszi.

## Első használat

- **iPhone (CarPlay)**: Beállítások → Telefonok → Új telefon, majd az iPhone-on
  Bluetooth → Vetra. Erősítsd meg a kódot mindkét kijelzőn, és engedélyezd a CarPlay-t.
  Az iPhone és a Vetra legyen ugyanazon a Wi-Fi-n.
- **Android (USB)**: dugd be a telefont, és fogadd el az Android Auto kérdéseit a telefonon.
- **Android (vezeték nélkül)**: párosítsd Bluetooth-on (Beállítások → Telefonok), a telefon
  Android Auto beállításaiban kapcsold be a vezeték nélküli módot. A telefon a Vetra Wi-Fi
  hálózatára csatlakozik (otthoni Wi-Fi, vagy ha bekapcsoltad, a Vetra saját hálózata).

## Hibakeresés

- Beállítások → Rendszer → Napló: a motorok üzenetei.
- Beállítások → Rendszer → „Naplók mentése USB-re”: USB-pendrive-ra (ha van), egyébként a
  `bootfs` partícióra ment egy `vetra-logs-….txt` fájlt. Jelszavakat nem tartalmaz.

## Felépítés

| Mappa | Tartalom |
|---|---|
| `shell/` | A menü: Qt 6 Quick (C++/QML), EGLFS-en (X és Wayland nélkül), GStreamer hardveres H.264 dekódolással |
| `engines/carplay/` | CarPlay-motor: Kotlin/JVM, a DiPlay protokollmagjával |
| `engines/aa/` | Android Auto-motor: C++, aasdk |
| `protocol/` | A menü és a motorok közötti protokoll ([PROTOCOL.md](protocol/PROTOCOL.md)) |
| `os/` | Rendszerkép: pi-gen stage, systemd-egységek, Plymouth-téma, segédprogramok |
| `tools/` | Fejlesztői környezet (Docker, Debian Trixie arm64) és build-szkriptek |

### Build

```bash
git clone --recursive https://github.com/mzzg-bazsi/vetra-os.git
```

```bash
docker build -t vetra-dev tools/devenv
```

```bash
docker run --rm -v "$PWD:/src" -w /src vetra-dev tools/build-dist.sh
```

```bash
os/build-image.sh
```

A GitHub Actions egy `v*` tagre automatikusan elkészíti a képfájlt és az `os_list.json`-t
(arm64 runneren), és kiadja Release-ként.

## Védjegyek

A CarPlay, az iPhone és a Siri az Apple Inc., az Android és az Android Auto a Google LLC,
a Raspberry Pi a Raspberry Pi Ltd védjegye. A Vetra OS független hobbiprojekt, egyikükhöz
sem kapcsolódik, és egyikük sem tanúsította.
