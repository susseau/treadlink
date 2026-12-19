# Ustalenia: tl-9i4

## Obszary

### Skąd firmware bierze wersję dziś

- `CMakeLists.txt` nie ustawia `PROJECT_VER`; `project(treadlink)` po
  `include(project.cmake)` (`CMakeLists.txt:5-6`)
- ESP-IDF 5.5: gdy `PROJECT_VER` nie jest zdefiniowane przed `project()`, bierze
  `version.txt`, potem `git describe`
  (`~/.platformio/packages/framework-espidf/tools/cmake/project.cmake:686-733`)
- `PROJECT_VER` ustawione przed `project()` ma pierwszeństwo
  (`project.cmake:695`, `project.cmake:731-732`)
- `esp_app_format` obcina wersję do 31 znaków i loguje `App "<name>" version:
  <ver>` (`components/esp_app_format/CMakeLists.txt:28-38` w framework-espidf)
- `CONFIG_APP_PROJECT_VER_FROM_CONFIG` wyłączone
  (`sdkconfig.seeed_xiao_esp32s3:505`)
- PlatformIO buduje przez CMake file API; nie nadpisuje wersji aplikacji
  (`~/.platformio/platforms/espressif32/builder/frameworks/espidf.py:1103` czyta
  tylko `version.txt` frameworka)
- `VERSION` zawiera `0.1.11`; bump robi commit `chore: bump patch … [auto]`
  (`VERSION:1`, `git log -- VERSION`)

### Cache wersji przy buildzie

- Wersja liczona przy konfiguracji CMake; `clean_build.sh` robi `pio run -t
  clean` przed `pio run`, by ją odświeżyć (`tools/flash/clean_build.sh:6-8`)
- `wifi.sh` i `usb.sh` wołają `clean_build.sh` (`tools/flash/wifi.sh:22`)

### Gdzie wersja jest widoczna

- `/api/status` pole `version` z `esp_app_get_description()->version`
  (`components/web_server/web_server.c:68`, `components/api_json/api_json.c:51`)
- Panel ma wpisane `v1.0.0` (`components/web_server/web/index.html:99`), styl
  `.version` (`index.html:14`)
- Panel odpytuje `/api/status` w `poll()` i renderuje w `updateStatus(d)`
  (`index.html:528-538`, `index.html:606-622`); pola `version` nie używa

### Weryfikacja OTA

- `ota_upload.sh` czyta wersję z obrazu (offset 48, 32 bajty) i odmawia, gdy
  urządzenie ma tę samą (`tools/flash/ota_upload.sh:20-22`,
  `tools/flash/ota_upload.sh:64-70`)
- Komunikat odmowy odsyła do `version.txt` (`tools/flash/ota_upload.sh:68`)
- Testy skryptów w CI: `bash tools/flash/ota_upload.test.sh && bash
  tools/flash/wifi.test.sh` (`.github/workflows/build.yml:26-27`)

### Tagi i release

- Lokalny tag `v1.0.0`; `git ls-remote --tags origin` pusty
- Push tagu `v*` odpala Release (`.github/workflows/release.yml:3-6`)
- CI checkout bez `fetch-depth` → płytki klon 1 commita
  (`.github/workflows/build.yml:12`)

## Zmieniane frazy

- `version.txt` — `README.md:115`, `tools/flash/ota_upload.sh:68`
- `git describe` — `tools/flash/clean_build.sh:6`
- `v1.0.0` — `components/web_server/web/index.html:99`
- `git describe`/`version.txt` w archiwum planów —
  `docs/archive/plans/2026-12-16-tl-6r7-wgrywanie-firmware-przez-wi-fi.md:1698-1706`
  (archiwum, bez zmian)

## Istniejące odpowiedniki

- `tools/panel_gzip.py` — pre-skrypt PlatformIO generujący plik przed
  konfiguracją CMake; wzorzec dla logiki builda (`tools/panel_gzip.py:1-17`)
- `components/web_server/gzip_file.cmake` — skrypt `cmake -P`; wzorzec osobnego
  pliku CMake (`tools/panel_gzip.py:11`)
- brak istniejącej logiki wersji w repo

## Reguły

- `clean-code` — kod CMake, JS i shell
- `documentation` — README opisuje `version.txt` i cache wersji
- `tdd` — logika wyboru napisu wersji (bump/sha/dirty) do przetestowania
- `languages` — komentarze i komunikaty po angielsku jak w otoczeniu

## Luki

- Zachowanie `git log -1 -- VERSION` w płytkim klonie CI nie sprawdzone na żywo;
  w klonie 1 commita HEAD „dodaje” `VERSION`

## Otwarte decyzje

- Wykrycie commita bumpa: `git log -1 --format=%H -- VERSION` == HEAD albo `git
  diff --quiet HEAD~1 HEAD -- VERSION`
- Miejsce logiki: inline w `CMakeLists.txt` albo osobny `cmake/*.cmake`
  testowalny przez `cmake -P` (wzorzec `gzip_file.cmake`)
- Zachowanie bez gita (archiwum źródeł): sama `VERSION`
- Panel: wersja z `/api/status` przy każdym `poll()` czy raz
