# Ustalenia: tl-6r7

## Obszary

### Tablica partycji i konfiguracja flash

- Dziś: `nvs` 0x9000/0x6000, `phy_init` 0xf000/0x1000, `factory`
  0x10000/0x1E0000 (`partitions.csv:2-4`)
- PIO bierze tablicę z `board_build.partitions = partitions.csv`
  (`platformio.ini:12`)
- `sdkconfig.seeed_xiao_esp32s3` jest w repo i ma
  `CONFIG_ESPTOOLPY_FLASHSIZE_2MB=y` (`sdkconfig.seeed_xiao_esp32s3:566`) oraz
  `CONFIG_PARTITION_TABLE_SINGLE_APP=y` (`sdkconfig.seeed_xiao_esp32s3:587`)
- Płytka PIO ma 8 MB
  (`~/.platformio/platforms/espressif32/boards/seeed_xiao_esp32s3.json:46`);
  generator tablicy dostaje rozmiar z płytki
  (`~/.platformio/platforms/espressif32/builder/frameworks/espidf.py:1553`), a
  builder tylko ostrzega o niezgodności z sdkconfig (`espidf.py:2098-2103`)
- Rollback wyłączony: `# CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE is not set`
  (`sdkconfig.seeed_xiao_esp32s3:424`)
- `sdkconfig.defaults` nie ustawia flash ani partycji
  (`sdkconfig.defaults:1-39`)
- Zbudowany `firmware.bin` ma ~1,0 MB
  (`.pio/build/seeed_xiao_esp32s3/firmware.bin` w repo głównym)

### Web flasher i release

- Manifest wgrywa bootloader@0, partitions@32768 (0x8000), firmware@65536
  (0x10000) (`docs/manifest.json:8-10`)
- Release kopiuje te trzy pliki i generuje manifest z tymi samymi offsetami
  (`.github/workflows/release.yml`)
- Build CI: `pio test -e native` i `pio run` (`.github/workflows/build.yml`)

### Serwer HTTP i wzorzec handlerów

- `web_server_start`: `max_uri_handlers = 16`, `stack_size = 6144`, wildcard
  match (`components/web_server/web_server.c:666-670`)
- Rejestrowanych 13 URI łącznie z dwoma z `workout_api_register`
  (`components/web_server/web_server.c:679-695`,
  `components/web_server/workout_api.c:78-84`)
- Osobny plik API z funkcją `*_register(httpd_handle_t)`: `workout_api.c`
  (`components/web_server/workout_api.c:78`), nagłówek `workout_api.h`
- `http_json_send(req, status, body)` ustawia JSON i status
  (`components/web_server/http_json.h:9`)
- `receive_json` jednym `httpd_req_recv` czyta ciało do bufora
  (`components/web_server/web_server.c:146-159`)
- Restart po odpowiedzi: `Connection: close`,
  `vTaskDelay(RESTART_RESPONSE_DELAY_MS)` (1500 ms), `esp_restart()`
  (`components/web_server/web_server.c:24`, `web_server.c:467-481`)
- `REQUIRES esp_http_server json config_store ble_ftms_client data_bridge
  speed_limits workout_service` — brak `app_update`
  (`components/web_server/CMakeLists.txt:4`)

### Blokada w treningu

- `workout_service_is_idle()`
  (`components/workout_service/include/workout_service.h:22`)
- Precedens 409: `handler_config_post` zwraca `409 Conflict`
  `{"error":"workout_active"}` przy aktywnym treningu
  (`components/web_server/web_server.c:407-410`)

### Model konfiguracji i NVS (token)

- `treadlink_config_t` to blob NVS; `treadlink_config_v1_t` (160 B) to zamrożony
  stary layout (`components/config_model/include/config_model.h:7-34`,
  `components/config_model/config_model.c:16`)
- `config_model_from_blob` przyjmuje tylko rozmiar bieżący albo v1, inny →
  defaults (`components/config_model/config_model.c:37-47`)
- README: po zapisie przez ten firmware powrót do starszej wersji resetuje
  konfigurację (`README.md:118-120`)
- `config_store` zapisuje jeden klucz `config` w przestrzeni `treadlink`
  (`components/config_store/config_store.c:6-7`, `config_store.c:55-75`)
- Hasło Wi-Fi: GET `/api/config` go nie zwraca
  (`components/web_server/web_server.c:319-351`), POST z pustym `wifi_pass`
  zostawia zapisane (`web_server.c:446-447`)
- Panel: pole hasła `cfg-pass` czyszczone przy wczytaniu i wysyłane w
  `saveConfig` (`components/web_server/web/index.html:337`, `index.html:707`,
  `index.html:723`)
- Testy natywne `test/test_config_model/test_main.c` (round-trip bloba
  v1/bieżący, nieznany rozmiar)

### Start aplikacji (moment potwierdzenia obrazu)

- `app_main`: NVS+config → LED → Wi-Fi AP/STA → `start_web_server` → BLE →
  advertising → auto-connect → watchdog task → log `TreadLink ready`
  (`main/main.c:154-193`)
- Watchdog task karmi TWDT co 2 s (`main/main.c:114-124`)

### Wersja firmware

- `VERSION` = `0.0.1`; `CMakeLists.txt` nie ustawia `PROJECT_VER`
  (`CMakeLists.txt:1-6`)
- Panel ma na sztywno `v1.0.0` (`components/web_server/web/index.html:99`);
  `/api/status` nie podaje wersji (`components/web_server/web_server.c:84-99`)

## Zmieniane frazy

- `factory` — `partitions.csv:4`
- `CONFIG_ESPTOOLPY_FLASHSIZE` — `sdkconfig.seeed_xiao_esp32s3:566-573`
- `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE` — `sdkconfig.seeed_xiao_esp32s3:424`
- `max_uri_handlers` — `components/web_server/web_server.c:667`
- `pio run -t upload` — `README.md:70`

## Istniejące odpowiedniki

- `components/web_server/workout_api.c` — osobny plik endpointów z
  `workout_api_register`; wzorzec dla `ota_api.c` (`workout_api.c:78-84`)
- `save_config` — restart po odpowiedzi; ten sam wzorzec dla OTA
  (`components/web_server/web_server.c:467-481`)
- `wifi_pass` — sekret niezwracany przez GET, pusty POST nie nadpisuje; wzorzec
  dla tokenu (`components/web_server/web_server.c:446-447`)
- OTA, `esp_ota_*`, `app_update` — brak w repo

## Reguły

- `clean-code` — nowy kod C i bloki kodu w planie
- `tdd` — testy natywne dla logiki czystej (model tokenu), kolejność tasków
- `documentation` — README (sekcja wgrywania)
- `languages` — język kodu i komentarzy (angielski w kodzie, jak w repo)
- `kaizen` — sposób pracy

## Luki

- Brak testów dla `web_server` (tylko `env:native` z komponentami czystymi,
  `platformio.ini:14-27`); endpoint OTA sprawdzany na urządzeniu
- Nie sprawdzono, czy bootloader z `ROLLBACK_ENABLE` mieści się przed 0x8000
  (sprawdzi build)

## Otwarte decyzje

- Przechowanie tokenu — pole w `treadlink_config_t` (nowy layout v2 + migracja,
  downgrade resetuje config) albo osobny klucz NVS w `config_store`
  (`components/config_store/config_store.c:6-7`)
- Rozmiar `ota_0`/`ota_1` przy 8 MB — np. 2×0x1E0000 jak dziś albo większe;
  `ota_0` na 0x10000 zachowuje web flasher (`docs/manifest.json:10`)
- Moment `esp_ota_mark_app_valid_cancel_rollback` — po `start_web_server`, po
  `TreadLink ready` albo po odczekaniu (`main/main.c:154-193`)
- Rozmiar flash w sdkconfig — edycja `sdkconfig.seeed_xiao_esp32s3` czy
  `sdkconfig.defaults` + regeneracja (`sdkconfig.seeed_xiao_esp32s3:566`)
- Nagłówek tokenu i porównanie (stałoczasowe) — brak precedensu w repo
- Wersja po OTA — czy `/api/status` ma zwracać
  `esp_app_get_description()->version`
  (`components/web_server/web_server.c:84-99`)
