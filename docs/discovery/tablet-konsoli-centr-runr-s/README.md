# Tablet konsoli Centr Runr-S — rozpoznanie i dostęp

Dokument zbiera całą wiedzę o tablecie konsoli bieżni Centr Runr-S zebraną do
2026-12-29: sprzęt, oprogramowanie, blokady kiosku, drogi dostępu i plan
wejścia przez UART. Cel nadrzędny: dostać się do systemu, by rozgryźć
**dlaczego start bieżni przez BLE jest niemożliwy** oraz móc modyfikować
tablet.

## Sprzęt

### Tablet (SoM / moduł Android)

- Etykieta modułu: **AC00551-52T-18** (`PR:AC00551-52T-18`,
  `BN:A512-2505260012/182`, `SN:CGS26AC00551-52T-180042`).
- SoC: **Allwinner A133** (opis „QUAD-CORE A133 c3”).
- RAM/flash: nieustalone; storage widoczny jako „QUAD-CORE A133 c3” 7,39 GB.
- WiFi/BT: moduł ekranowany SDIO na SoM (naklejka `WiFi 20220714 REV1.0`).
- Konstrukcja: moduł Android (SoM) wlutowany/wpięty na **carrier** sterownika
  bieżni — płyta **AC0055_V3.1** z 25/10/2022.

### Płyta nośna (carrier sterownika bieżni)

- Oznaczenie: **AC0055_V3.1** (25/10/2022), nadruki `T3S-110.2 / T3S-220.2
  Authorized Z8`, `QC PASS 02`.
- Łączy moduł Android z elektroniką silnika bieżni.

### Porty fizyczne

- **USB-A (zewnętrzny, dostępny z zewnątrz)**: **HOST-ONLY**. Podaje VBUS,
  oczekuje urządzenia (pendrive, mysz, klawiatura). Gniazdo bez pinu ID → nie
  przełączy się w tryb device. **To nie jest OTG.**
- **ADB przez ten port = fizycznie niemożliwy** (patrz niżej).

### Nagłówki na płycie (gołe piny/pady 2.54 mm, zdjęcia wnętrza 2026-12-26/29)

1. **UART debug Androida** — przy module AC00551. Rząd 8 padów:
   - lewa czwórka: `GND  M-RST  SDA  SCL` (reset + I2C),
   - **prawa czwórka: `GND  TX  RX  VCC`** ← **główny cel dla konsoli/ADB**.
   - Obok oznaczenia `RST`, `J13`.
   - **UWAGA:** na zdjęciu to **gołe pady, bez wlutowanego headera od góry**.
     Do rozstrzygnięcia: czy piny są wlutowane **od spodu płyty**, czy to
     otwory na wylot (trzeba wlutować goldpin), czy pady SMD. → zweryfikować
     zdjęciem spodu pod tym nagłówkiem.
2. **UART7** — na płycie AC0055. 3-pin `RX7  TX7  GND` (obok `RES/PWR/GND`,
   `U17`). Prawdopodobnie link **Android ↔ MCU silnika**. Podsłuch tego łącza
   powinien pokazać komendę START wysyłaną przy ręcznym starcie z konsoli —
   klucz do zagadki „start przez BLE niemożliwy”.

### Parametry UART (standard Allwinner)

- 115200 8N1, 3.3 V TTL, konsola na `ttyS0`.

## Oprogramowanie

- **Android 10**, Build `QP1A.191105.004`.
- **Chrome 159.0.8154.58** (Official Build, 32-bit), V8 15.9.128.52, UA
  `Chrome/159.0.0.0`. Aktualizuje się ze sklepu → nowoczesny JS/CSS.
  **Web Bluetooth działa** (flaga `unsafely-treat-insecure-origin-as-secure`).
- Pakiety: **AC00551-52T-18** (konsola = launcher-kiosk), **OtaMcu** (updater
  MCU silnika), **Kinomap**, `com.run.treadmill` (apka bieżni).
- **USB debugging: ON** (da się włączyć w Developer options).
- Developer options: **włączone (On)**. Jest „Bug report” i „Enable Bluetooth
  HCI snoop log”.

## Blokady (kiosk producenta)

- Launcher producenta (pakiet AC00551-52T-18) wymusza **tryb kiosk**:
  globalnie ukryty **status bar i notification shade** (immersive).
- Nakładka producenta CENTR (pływający przycisk → QUICK START / Home / MEDIA /
  PROGRAM / SETTING) jest **bezużyteczna** — nie daje powiadomień ani dostępu
  do systemu.
- **Restart SystemUI nie przywraca pasków** (immersive wymuszany globalnie).
  Zatrzymanie usługi SystemUI też nie pomaga.
- **Instalacja APK zablokowana**: KISS, Activity Launcher → „App not
  installed” mimo Chrome=Allowed w „Install unknown apps”. Firefox=Not allowed
  (dlatego Firefox się nie instalował wcześniej).
- „Default home app” odblokowany, ale **brak drugiego launchera** do wyboru.

## Obejścia (co działa)

### Dostęp do ukrytych ekranów ustawień

- **Settings Search działa**: wpisz `system` → Developer options; `storage`,
  `backup`, `default home app` itd. Sięga ekranów ukrytych przez launcher.
- „Build number 7×” bezpośrednio **nie** zadziałało, ale dostęp jest przez
  Search.
- **Factory test menu** (Key / CTP / Fast Sleep testing) — po kilku
  tapnięciach zegara w rogu.

### Menedżer plików i wyciąganie danych

- **DocumentsUI**: Settings → Storage → **Storage manager** otwiera menedżer
  plików z dostępem do `/sdcard`.
- Hamburger (≡) → rooty: **„Bug reports”** (BugreportStorageProvider
  `com.android.shell`), „System traces”, pendrive, „QUAD-CORE A133 c3”
  (7,39 GB), „ANPLUS” (pendrive 31,82 GB).
- **Kopiowanie** „Copy to…” między rootami — **bez Share, bez powiadomienia,
  omija kiosk**.
- Na `/sdcard`: foldery `treadmill`, `com.run.treadmill`, pliki `install.sh`
  (2,98 kB) + `ret2.txt` (zawartość „1”).

### Nawigacja wstecz (kiosk ukrywa nav bar, gesty nie działają)

- **Mysz USB w port host → prawy przycisk myszy = Back.** Potwierdzone.

### install.sh na /sdcard (instalator bloatware producenta)

- Skrypt `#!/system/bin/sh`, `#ver=5#`. Instaluje split-APK/XAPK przez
  `pm install-create -r` / `pm install-write` / `pm install-commit` — **omija
  UI „Install unknown apps”**. Zapisuje „1” do `retN.txt` przy Success.
- To mechanizm apki-instalatora bloatware (Netflix/Disney/Twitter) wgranej na
  tablet przez producenta. **Nie nasz plik.** Kopia zgrana do repo `tmp/`.

## Droga do przechwycenia BLE startu (bez ADB)

- W Developer options włączony **HCI snoop log** → btsnoop zapisywany w
  bugreporcie.
- Bugreport ZIP zawiera `FS/data/misc/bluetooth/logs/btsnoop_hci.log` (gdy
  HCI snoop ON). Snoop = bufor kołowy.
- **Jedyna działająca droga**: DocumentsUI → root „Bug reports”
  (pary `.txt` + `.zip` `bugreport-ceres_...`) → long-press **ZIP** (nie
  `.txt`!) → menu 3-kropki „Copy to…” → pendrive (partycja FAT32) → Copy.
- **Uwaga pendrive**: Android montuje pierwszą partycję. Jeśli to bootowalna
  ISO (np. Fedora) → **read-only**, brak przycisku „Copy” na nią. Rozwiązanie:
  dodatkowa partycja FAT32 na pendrive (zrobione) albo Quick Share na telefon.
- Alternatywa wyjścia danych: **Quick Share / Nearby Share** (GMS) na telefon
  (Pixel 8 Pro, widoczność „Everyone”).
- Bugreporty 18:05 / 18:10 są PO przebiegu 17:32 (snoop był ON).

## Dlaczego ADB przez USB nie działa

- Test 2026-12-23: kabel **USB-A ↔ USB-A** (dwa różne egzemplarze) — komputer
  nie widzi tabletu (`adb devices` pusty, brak w `lsusb`, zero reakcji
  tabletu), mimo „Default USB config = File Transfer”.
- Przyczyna: port USB-A tabletu jest **host-only** (dwa hosty na kablu A↔A =
  konflikt VBUS, brak strony device).
- OTG SoC (A133 ma jeden kontroler USB OTG, device-capable) **nie jest
  wyprowadzony czytelnie** na dostępne gniazdo.
- `adbd` **nie słucha na TCP 5555** (skan `192.168.0.0/24` pusty).
- **Brak Wireless debugging** (to funkcja Android 11+, tu Android 10).
- Wniosek: **ADB przez USB fizycznie niemożliwy**; jedyna droga do powłoki to
  **UART**.

## Plan dostępu przez UART

### Sprzęt

- Adapter **USB-UART 3.3 V** (CH343P / CH340 / CP2102). Preferencja: CH343P
  USB-C (nowszy, wsparcie Linux, zworka 3.3/5 V, wyprowadzenia
  `TXD/RXD/GND/RTS/DTR`).
- **Zworka na 3.3 V.** Przed wpięciem zmierzyć multimetrem `TXD–GND ≈ 3.3 V`.
- Przewody **Dupont żeńsko-żeńskie** (F-F) 20–30 cm — jeśli piny modułu i
  płyty są męskie. **Jeśli nagłówek to gołe otwory** → wlutować męski goldpin
  4-pin (lutownica jest) i dopiero F-F.
- Wyprowadzenie na zewnątrz: moduł mocowany na zewnątrz obok portu USB-A,
  3 przewody przez szczelinę do nagłówka (USB-C modułu dostępny dla laptopa).

### Podłączenie (KRZYŻOWO) do `GND TX RX VCC`

| Płyta | Adapter |
|-------|---------|
| GND   | GND     |
| TX    | RXD     |
| RX    | TXD     |
| VCC   | **nie podłączać** (płyta ma własne zasilanie) |

- **Start bezpieczny**: najpierw tylko 2 przewody — `GND` + płyta `TX` →
  adapter `RXD` (sam odczyt bootlogu, nadajnik adaptera odłączony, więc nawet
  5 V logika nie zaszkodzi). Do pisania komend dopiąć `TXD → RX`.

### Terminal i cel

- `screen /dev/ttyUSB0 115200` (lub `ttyACM0` dla CH343P — sprawdzić `dmesg`
  po wpięciu).
- Cel: zobaczyć boot / U-Boot / shell → włączyć **ADB po WiFi**:
  ```
  setprop service.adb.tcp.port 5555
  stop adbd
  start adbd
  ```
  → pełny `adb connect <ip>:5555` bezprzewodowo.

## Narzędzia (komputer)

- `adb`: `~/android-platform-tools/platform-tools/adb` (v1.0.41, 37.0.3,
  działa).
- `tshark`/`wireshark`: **BRAK** — doinstalować przy analizie snoopa:
  `sudo dnf install wireshark-cli`.
- Narzędzie **tools/tablet-probe/**: serwer (`tmp/probe_server.py` :8000)
  serwuje stronę z intent-linkami do ustawień + sekcja Firefox + instrukcja
  instalacji APK przez Chrome.

## Otwarte wątki

- Fizyka nagłówka UART: piny od spodu płyty vs otwory na wylot vs pady SMD →
  zdjęcie spodu pod `GND TX RX VCC`.
- Czy UART Androida wypuści interaktywny shell (czasem producent blokuje
  konsolę po boot — wtedy przerwać autoboot w U-Boot).
- Podsłuch UART7 (Android ↔ MCU): jaka komenda leci przy ręcznym starcie z
  konsoli, a nie leci przy starcie z BLE.
- Rozbieżność do weryfikacji: subagent opisał port z krawędzi obudowy
  (`media/tablet-port-usb-krawedz-obudowy.jpg`) jako **micro-USB**, a wcześniej
  ustaliliśmy USB-A host-only — sprawdzić na żywo, który to port i jakiego
  typu.

## Materiał (media/)

Zdjęcia z sesji (fotki wnętrza/płyty i zrzuty ekranów tabletu).

### Płyta / sprzęt

- `plyta-naglowek-gnd-tx-rx-vcc-i2c.jpg` — nagłówek UART Androida
  `GND TX RX VCC` + grupa `M-RST/SDA/SCL`, `RST`, `J13` (główny cel).
- `plyta-naglowek-uart-gnd-tx-rx-vcc-oznaczony.jpg` — to samo z naniesioną
  ramką i opisem podłączenia krzyżowego.
- `plyta-naglowek-uart-rx7-tx7-gnd.jpg` — UART7 `RX7 TX7 GND` (link
  Android ↔ MCU silnika), obok `U17`, `RES/PWR/GND`.
- `plyta-modul-qcpass-zlacza-ac00551.jpg` — moduł ekranowany, etykieta
  AC00551-52T-18, `QC PASS 02`, `REV1.0 20220714`.
- `plyta-widok-calosci-t3s-authorized-z8.jpg` — szeroki widok płyty
  w obudowie, `T3S-110.2 / T3S-220.2 Authorized Z8`.
- `tablet-port-usb-krawedz-obudowy.jpg` — port USB na krawędzi obudowy.

### Dostęp / obejścia kiosku

- `tablet-boot-android-10.jpg` — ekran rozruchu Android 10.
- `tablet-default-home-app-ac00551.jpg` — AC00551-52T-18 jako Default home app.
- `tablet-running-services-lista.jpg` — Running services (Bluetooth, Shell,
  System UI, Google Play services, Android Auto).
- `tablet-usb-mode-no-data-transfer.jpg` — wybór trybu USB (zaznaczone „No
  data transfer”).
- `tablet-install-unknown-apps-lista.jpg` — Install unknown apps:
  AC00551/Bluetooth/Chrome=Allowed, Firefox/Kinomap/OtaMcu=Not allowed.
- `tablet-kiss-launcher-not-installed.jpg`,
  `tablet-activity-launcher-not-installed.jpg` — „App not installed”
  (blokada instalacji APK).
- `tablet-backup-google-account.jpg` — ekran Backup.

### Menedżer plików / dane

- `tablet-files-sidebar-anplus-storage.jpg` — boczne menu DocumentsUI:
  QUAD-CORE A133 c3 (7,39 GB), ANPLUS 31,82 GB, Bug reports.
- `tablet-files-install-sh-ret2-treadmill.jpg` — `/sdcard`: `install.sh`,
  `ret2.txt`, folder `treadmill`.
- `tablet-bug-reports-ceres-lista.jpg` — root „Bug reports”, pliki
  `bugreport-ceres_...` (3,53 / 35 / 38,49 MB).
- `centr-device-memory-ram-usage.jpg` — nakładka CENTR: pamięć/RAM
  (508 MB sys / 527 MB apps / ~1 GB free), data 2026.12.22.

### Developer options (zrzuty, dla referencji ustawień)

- `devopts-usb-debugging-enabled.jpg`, `devopts-usb-debugging-mock-location.jpg`
  — USB debugging ON.
- `devopts-memory-bugreport-stayawake.jpg`,
  `devopts-memory-hci-snoop-disabled.jpg`,
  `devopts-memory-stayawake-rozmyte.jpg` — sekcja z Bug report i HCI snoop log.
- `devopts-oem-unlock-running-services.jpg` — OEM unlocking, Running services.
- `devopts-default-usb-config-bluetooth.jpg`, `devopts-usb-audio-strict-mode.jpg`,
  `devopts-wait-debugger-logger-buffer.jpg`, `devopts-crash-dialog-anr-standby.jpg`,
  `devopts-freeform-desktop-mode-bubbles.jpg`,
  `devopts-networking-wifi-system-tracing.jpg`,
  `devopts-trust-agents-debugging.jpg` — pozostałe ekrany Developer options.
