# Vetra OS – terv

Asztalra tehető CarPlay + Android Auto kijelző Raspberry Pi 4-re (2 GB), hivatalos 7"-os DSI
érintőkijelzővel, 3,5 mm-es jack hangkimenettel. Saját operációs rendszer, saját menü,
RPi Imagerből telepíthető. ChairPlay sehol: a CarPlay a DiPlay protokollmagjára épül,
az Android Auto az aasdk-ra.

> Név: Vetra OS (repo: mzzg-bazsi/vetra-os).

## 1. Rendszerkép (OS)

- **Alap:** Raspberry Pi OS Lite (Debian Trixie, arm64), **pi-gen**nel építve, erősen lecsupaszítva.
  Nincs asztali környezet, nincs X11, nincs Wayland-kompozitor.
- **Soha nem látszik parancssor:**
  - `disable_splash=1` (nincs szivárványkép), `console=tty3 quiet loglevel=0 logo.nologo
    vt.global_cursor_default=0 systemd.show_status=false rd.udev.log_level=0`
  - a tty1 bejelentkező (getty) letiltva, kernelüzenetek a tty3-ra mennek
  - a menü közvetlenül a KMS/DRM-re rajzol, systemd szolgáltatásként indul, a Plymouth
    képe megmarad, amíg a menü első képkockája ki nem rajzolódik (nincs villanás)
  - leálláskor és újraindításkor is a Plymouth-kép látszik
  - ha a menü összeomlik, a systemd 1 mp-en belül újraindítja, közben a háttér fekete marad
- **Bootkép:** saját Plymouth-téma. Alapból egy általam tervezett töltőképernyő (logó + lassan
  pulzáló gyűrű). **Saját bootkép:** a Beállítások → Kijelző → Bootkép menüben választható,
  vagy egyszerűen `splash.png` másolható a `boot` partícióra (a Mac is látja). Első induláskor
  a rendszer átveszi.
- **Imager-testreszabás:** hostname, felhasználó, otthoni WiFi és SSH az RPi Imager saját
  ablakában állítható, ahogy a hivatalos képeknél.
- **MFi-fájlok:** a nyilvános képben nincsenek. Írás után a `boot` partíció `mfi/` mappájába kell
  másolni az `identity.pk8` és `certificate.p7b` fájlt. Első induláskor a rendszer védett helyre
  teszi őket, és törli a `boot` partícióról.

## 2. Menü (shell) – C++20 + Qt 6 Quick, EGLFS/KMS

Miért ez: a GPU-n renderelő Qt Quick jelenetgráf a Pi 4-en is 60 fps-sel animál,
X/Wayland nélkül közvetlenül a kijelzőre rajzol, és a videót hardveres dekóderből
(V4L2 M2M) másolás nélkül tudja textúraként megjeleníteni. Az aasdk is C++.

- **Egyetlen ablak, saját maga jeleníti meg a CarPlay és Android Auto képét.** Nincs
  ablakváltás, ezért az átmenetek simák (a telefon képe animálva csúszik be a menüből).
- **Hardveres H.264-dekódolás** (V4L2 stateful decoder a Pi 4-en), DMA-BUF → EGLImage.
- **Hang:** PipeWire, a 3 sávos EQ megmarad (a régi `20-carplay-eq.conf` mintájára).
- **Érintés:** libinput, többujjas; a CarPlay- és AA-motor felé koordináta-átszámítással.

### Kinézet

Sötét grafit alap, lassan mozgó, elmosott színes „aurora” háttér (egyetlen olcsó shader),
áttetsző üveglapok (a Qt-ban GPU-s blur, nem képekből), nagy óra és dátum,
három nagy csempe: **CarPlay**, **Android Auto**, **Beállítások**. Állapotsor: WiFi,
Bluetooth, csatlakozott telefon, hangerő. Fizikailag pontos rugós animációk, minden érintésre
azonnali vizuális visszajelzés. Magyar felület. Elrendezés 800×480-ra és a 2-es kijelző
720×1280-as felbontására is.

### Beállítások

- **Hang:** hangerő, némítás, 3 sávos EQ, előbeállítások
- **Kijelző:** fényerő, automatikus kikapcsolás, bootkép
- **Telefonok:** Bluetooth-párosítás képernyőn megjelenő kóddal, párosított eszközök, automatikus csatlakozás
- **CarPlay:** téma, dokk helye, jobb-/balkormányos elrendezés
- **Android Auto:** vezetékes/vezeték nélküli, **saját WiFi-hozzáférési pont kapcsoló** (alapból ki)
- **Hálózat:** WiFi-hálózatok
- **Rendszer:** állapot, frissítés, újraindítás, leállítás, naplók exportálása USB-re
- **Névjegy:** verzió, licencek

## 3. CarPlay-motor – Kotlin/JVM, a DiPlay protokollmagjával

A DiPlay egy Android-alkalmazás, de a protokollrésze (AirPlay-munkamenet, iAP2, MFi,
párosítás, titkosítás) szinte platformfüggetlen Kotlin. Ezt git-almodulként használjuk,
fölé saját Linux-gazdaprogramot írok:

- **Bluetooth (iAP2):** BlueZ D-Bus profil, RFCOMM
- **Hálózat:** „meglévő WiFi” mód (ahogy most is: az otthoni WiFi-n keresztül), mDNS/Bonjour
- **Videó/hang:** nem dekódol, a nyers H.264-et és hangcsomagokat helyi socketen átadja a menünek
- **Érintés, gombok, Siri** a menüből jön vissza ugyanazon a socketen
- Az Android-függő részeket (`android.util.Log`, `Context` stb.) vékony helyettesítő réteggel pótolom

A menü és a motorok közös, egyszerű bináris protokollon beszélnek (Unix socket), így a menü
nem tudja, melyik telefon van mögötte.

## 4. Android Auto-motor – C++, aasdk

- **Vezetékes:** USB, AOAP-módba váltás, az aasdk kezeli
- **Vezeték nélküli:** Bluetooth RFCOMM-on átadja a telefonnak a WiFi-adatokat, a telefon TCP-n
  csatlakozik (5288-as port)
  - alapból az **otthoni WiFi**-n keresztül próbálja (ezt élesben ki kell próbálni, nem biztos,
    hogy minden telefon elfogadja)
  - ha nem megy: a beállításokban bekapcsolható a Pi saját WiFi-hozzáférési pontja
- Ugyanazon a socket-protokollon adja át a képet és a hangot a menünek

## 5. Repó és kiadás

```
vetra-os/
  shell/            C++/Qt menü
  engines/carplay/  Kotlin CarPlay-motor (+ DiPlay almodul)
  engines/aa/       C++ Android Auto-motor (+ aasdk almodul)
  os/               pi-gen stage-ek, Plymouth-téma, systemd, configok
  .github/workflows GitHub Actions: build → .img.xz → Release → os_list.json
  os_list.json      RPi Imager tárolólista
```

- A GitHub Actions natív arm64 gépen fordít, ingyenes nyilvános repóhoz
- **Telepítés:** RPi Imager → App Options → Content Repository → Use custom URL →
  `https://github.com/mzzg-bazsi/vetra-os/releases/latest/download/os_list.json` → Vetra OS →
  testreszabás (WiFi, felhasználó) → írás → MFi-fájlok a `boot/mfi/` mappába

## 6. Sorrend (mindegyik lépés végén működő, kipróbálható állapot)

1. Repó, OS-kép váz: csendes boot, alap bootkép, üres menü indul, CI kiadja az image-et
2. Menü: kinézet, kezdőképernyő, beállítások (hang, kijelző, WiFi, Bluetooth)
3. CarPlay-motor DiPlay-jel, videó/hang/érintés a menüben
4. Android Auto vezetékes, majd vezeték nélküli
5. Saját bootkép, AP-kapcsoló, frissítés, finomítás

## Amit innen nem tudok kipróbálni (neked kell majd)

- valódi iPhone- és Android-kapcsolat, érintés, hang a Pi-n
- a vezeték nélküli Android Auto az otthoni WiFi-n
- a teljes kép bootolása a te Pi-den

Ezeknél pontos lépéseket adok, mit futtass és mit küldj vissza (naplókat a menüből USB-re
is ki lehet menteni).

## Kockázatok

- **A CarPlay-motor a legnagyobb munka.** A DiPlay Android-rétegét Linuxra kell átírni
  (Bluetooth, WiFi, időzítés). Több kör tesztelés kell majd a te iPhone-oddal.
- **Az Android Auto vezeték nélkül** az otthoni WiFi-n nem garantált. Az AP-mód a biztos tartalék.
- **A 3,5 mm-es jacken nincs mikrofon**, így Siri, hívás és Google Asszisztens csak később,
  USB-mikrofonnal fog menni.
- A DiPlay és az aasdk GPL-3.0, ezért a Vetra OS is GPL-3.0 lesz.

## Forrásmegjelölés

Mivel a repó nyilvános, minden átvett dolog meg lesz jelölve:

- **`CREDITS.md`** a repó gyökerében: minden felhasznált projekt neve, szerzője, linkje,
  licence és hogy mire használjuk. Ilyenek például a DiPlay (shihabal3amri), az eredeti
  CarPlay-mag (NumberOneBot), az aasdk (f1xpl és az opencardev közösség), a Qt,
  a Raspberry Pi OS és a pi-gen, a Plymouth és a PipeWire.
- A **git-almodulok** (DiPlay, aasdk) változatlanul, saját licencükkel és szerzői
  adataikkal maradnak benne.
- Ahol **kódot veszek át vagy igazítok** (például a régi menü EQ-szűrője, vagy egy minta az
  OpenAutóból), a fájl fejlécében szerepel, honnan származik és ki a szerzője.
- A **kiadott image**-be bekerül a `CREDITS.md` és minden licencszöveg
  (`/usr/share/doc/pult/`), és a menü Névjegy oldalán is megjelenik.
- Ami az én munkám, az GPL-3.0 alatt, a te neveddel mint repótulajdonossal.
