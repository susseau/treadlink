# Wgrywanie firmware przez Wi-Fi (OTA) - plan implementacji (tl-6r7)

<!-- markdownlint-configure-file
{ "MD013": { "code_blocks": false }, "MD029": false }
-->

**Cel:** TreadLink przyjmuje nowy firmware przez Wi-Fi (POST /api/ota z tokenem),
a obraz, który nie wystartuje poprawnie, wraca do poprzedniej wersji.

**Architektura:** Tablica partycji 8 MB z `ota_0`/`ota_1`/`otadata` zachowuje
`nvs` na 0x9000. Nowy plik `ota_api.c` w komponencie `web_server` przyjmuje
obraz porcjami przez `esp_ota_*`, po sprawdzeniu tokenu z NVS i stanu treningu,
a `app_main` potwierdza obraz po starcie. Skrypt `tools/ota_upload.sh` wysyła
plik curl-em i czeka, aż `/api/status` zgłosi wersję zapisaną w obrazie.

**Stack:** C11, ESP-IDF 5 (PlatformIO `espressif32@6.13.0`), `app_update`
(`esp_ota_ops.h`), `esp_http_server`, NVS, Unity (`env:native`), bash + curl.

**Spec:** brak — plan-only z ticketu tl-6r7

**Waga review:** dwójka — T1: nie (`git grep` `/api/status`, `/api/config`,
`receive_json`, `RESTART_RESPONSE_DELAY_MS`: poza zmienianymi plikami tylko
panel `index.html`, który dostaje nowe pola, a istniejące zostają; offset
aplikacji 0x10000 w `docs/manifest.json` i `release.yml` bez zmian); T1z: nie;
T2: tak (nowa tablica partycji na istniejących urządzeniach: `nvs` z zapisaną
konfiguracją musi przetrwać wgranie przez USB)

## Global constraints

- Tablica partycji z otadata + ota_0 + ota_1 (flash 8 MB, firmware ~1 MB),
  zachowany offset nvs 0x9000, żeby nie stracić konfiguracji.
- POST /api/ota przyjmujący firmware.bin (esp_ota_begin/write/end,
  set_boot_partition, restart).
- Komenda/skrypt curl --data-binary
  @.pio/build/seeed_xiao_esp32s3/firmware.bin; README.
- Pierwsze wgranie nowej tablicy jeszcze przez USB.
- POST /api/ota w aktywnym treningu → 409 workout_active, nic nie zapisuje.
- Endpoint chroniony tokenem (nagłówek X-OTA-Token); token ustawiany
  w ustawieniach panelu, zapis w NVS, pusty token = OTA wyłączone,
  GET /api/config nie zwraca tokenu; zły/brak tokenu → odrzucenie bez zapisu.
- Rollback: nowy firmware potwierdza się po udanym starcie, padnięcie przed
  potwierdzeniem → powrót do poprzedniej wersji.
- Wgrywanie tylko skryptem/curl, bez uploadu w panelu (panel: tylko pole
  tokenu).
- /api/status zwraca pole version z esp_app_get_description()->version;
  skrypt OTA po restarcie odpytuje status i wypisuje wersję.
- Klient FTMS wymienia MTU (`ble_gattc_exchange_mtu`) zaraz po połączeniu,
  przed subskrypcją 2ACD (notatki tl-6r7, weryfikacja tl-z8m.1).

## File Structure

- `partitions.csv` — opisuje układ partycji flash 8 MB; → bez kodu: wiersz
  `factory` zastąpiony wierszami `ota_0`, `ota_1`, `otadata`; zależy od: brak
- `sdkconfig.defaults` — ustala opcje ESP-IDF projektu; zależy od: brak
- `sdkconfig.seeed_xiao_esp32s3` — przechowuje pełną konfigurację ESP-IDF
  płytki; → bez kodu: zmiana istniejących opcji flash, tablicy partycji
  i rollbacku; zależy od: `sdkconfig.defaults`
- `components/web_server/http_json.h` — deklaruje pomocniki JSON handlerów
  HTTP; zależy od: brak
- `components/web_server/http_json.c` — implementuje pomocniki JSON handlerów
  HTTP; zależy od: `components/web_server/http_json.h`
- `components/web_server/config_api.h` (nowy) — deklaruje rejestrację API
  konfiguracji; zależy od: brak
- `components/web_server/config_api.c` (nowy) — obsługuje GET/POST
  `/api/config`; zależy od: `components/web_server/http_json.h`,
  `components/config_store/include/config_store.h`,
  `components/config_model/include/config_model.h`
- `components/web_server/ota_api.h` (nowy) — deklaruje rejestrację endpointu
  OTA; zależy od: brak
- `components/web_server/ota_api.c` (nowy) — przyjmuje obraz firmware
  na nieaktywną partycję OTA; zależy od: `components/web_server/http_json.h`,
  `components/config_store/include/config_store.h`,
  `components/config_model/include/config_model.h`
- `components/web_server/web_server.c` — uruchamia serwer HTTP z endpointami
  urządzenia; druga odpowiedzialność: API konfiguracji → podział:
  Task 1; zależy od: `components/web_server/config_api.h`,
  `components/web_server/ota_api.h`, `components/web_server/http_json.h`
- `components/web_server/CMakeLists.txt` — rejestruje komponent `web_server`;
  zależy od: brak
- `components/web_server/web/index.html` — panel WWW; zależy od: brak
- `components/config_model/include/config_model.h` — deklaruje model
  konfiguracji; zależy od: brak
- `components/config_model/config_model.c` — waliduje wartości konfiguracji;
  zależy od: `components/config_model/include/config_model.h`
- `test/test_config_model/test_main.c` — dowodzi reguł modelu konfiguracji;
  zależy od: `components/config_model/include/config_model.h`
- `components/config_store/include/config_store.h` — deklaruje zapis
  ustawień w NVS; zależy od: brak
- `components/config_store/config_store.c` — zapisuje ustawienia w NVS;
  zależy od: `components/config_store/include/config_store.h`
- `components/ble_ftms_client/ble_ftms_client.c` — prowadzi sesję BLE
  z bieżnią FTMS; → jeden moduł: skan, połączenie, odkrywanie GATT
  i komendy dzielą stan jednego połączenia NimBLE, a interfejs
  (`ble_ftms_client.h`) jest mniejszy niż implementacja; Task 4 dokłada
  tylko krok łańcucha odkrywania; zależy od: brak
- `main/main.c` — składa start urządzenia; zależy od: brak
- `main/CMakeLists.txt` — rejestruje komponent `main`; zależy od: brak
- `tools/ota_upload.sh` (nowy) — wysyła firmware na urządzenie i czeka
  na nową wersję; zależy od: brak
- `tools/ota_upload.test.sh` (nowy) — dowodzi zachowania skryptu OTA
  na atrapie curl; zależy od: `tools/ota_upload.sh`
- `README.md` — dokumentuje projekt; zależy od: `tools/ota_upload.sh`

## Odstępstwa

- Źródło: notatki tl-6r7, decyzja autora planu (b): „Token 8-64 znaki
  drukowalne ASCII”. Plan: znaki 0x21-0x7E, bez spacji. Powód: token idzie
  w nagłówku HTTP `X-OTA-Token`, a spacje na początku i końcu wartości
  nagłówka są obcinane, więc token ze spacją mógłby nie pasować. Constraint:
  brak. Taski: Task 2.

---

## Task 1: Wgrywanie przez Wi-Fi bez ochrony

1. Tablica OTA, POST /api/ota zapisujący obraz i restartujący, `version`
   w `/api/status`, skrypt curl z testem, sekcja README; najpierw podział
   API konfiguracji z `web_server.c` — trafienie: `pio run` i
   `bash tools/ota_upload.test.sh` — reguły: clean-code, kaizen, tdd,
   documentation, languages

**Pliki:**

- Utwórz: `components/web_server/config_api.h`
- Utwórz: `components/web_server/config_api.c`
- Utwórz: `components/web_server/ota_api.h`
- Utwórz: `components/web_server/ota_api.c`
- Utwórz: `tools/ota_upload.sh`
- Test: `tools/ota_upload.test.sh`
- Zmodyfikuj: `components/web_server/web_server.c:1-26`
- Zmodyfikuj: `components/web_server/web_server.c:99-160`
- Zmodyfikuj: `components/web_server/web_server.c:315-481`
- Zmodyfikuj: `components/web_server/web_server.c:605-700`
- Zmodyfikuj: `components/web_server/http_json.h:1-11`
- Zmodyfikuj: `components/web_server/http_json.c:1-15`
- Zmodyfikuj: `components/web_server/CMakeLists.txt:1-8`
- Zmodyfikuj: `partitions.csv:1-4`
- Zmodyfikuj: `sdkconfig.defaults:1-39`
- Zmodyfikuj: `sdkconfig.seeed_xiao_esp32s3:560-595`
- Zmodyfikuj: `README.md:60-74`

**Interfejsy:**

- Konsumuje: brak (pierwszy task)
- Produkuje:
  - `cJSON *http_json_receive(httpd_req_t *req, char *buf, size_t buf_size);`
    — czyta ciało JSON, przy błędzie sam odpowiada 400 i zwraca `NULL`
  - `esp_err_t http_json_send_restart(httpd_req_t *req, const char *body);`
    — odpowiada 200 z `Connection: close`, po 1500 ms restartuje
  - `esp_err_t config_api_register(httpd_handle_t server);` — GET/POST
    `/api/config`; `handler_config_get` i `handler_config_post` w
    `components/web_server/config_api.c`
  - `esp_err_t ota_api_register(httpd_handle_t server);` — POST `/api/ota`;
    funkcja `handler_ota` w `components/web_server/ota_api.c`
  - `tools/ota_upload.sh <host> [firmware.bin]`; zmienne testowe
    `OTA_WAIT_ATTEMPTS`, `OTA_WAIT_INTERVAL_S`
  - pole `"version"` w JSON `GET /api/status`

**Wzorce:**

- `components/web_server/workout_api.c` - osobny plik endpointów: statyczne
  `httpd_uri_t`, funkcja `*_register(httpd_handle_t)` zwracająca błąd pierwszej
  nieudanej rejestracji, odpowiedzi przez `http_json_send`.
- `components/web_server/web_server.c:460-479` (`save_config`) - sekwencja
  odpowiedzi przed restartem, przeniesiona do `http_json_send_restart`.

**Reguły stosowalne:**

- `kaizen` — podział `web_server.c` idzie osobnym commitem `refactor:` przed
  zmianą funkcjonalną.
- `tdd` — skrypt OTA dostaje test na atrapie curl przed implementacją; kod
  ESP-IDF bez testów natywnych sprawdza `pio run`.
- `clean-code` — nazwane stałe zamiast liczb, krótkie funkcje handlera OTA.
- `documentation` — README opisuje pierwsze wgranie USB i wgrywanie skryptem.
- `languages` — kod, komentarze i README po angielsku, jak reszta repo.

**Tryb wykonania (rekomendacja):** subagent-per-task — samodzielny slice
od tablicy partycji po skrypt.

**Wykonawca (rekomendacja):** claude / cheap — plan podaje cały kod i testy.

- [ ] **Krok 1: Wydziel API konfiguracji (commit `refactor:`)**

Do `components/web_server/http_json.h` dopisz pod `http_json_is_integer`:

```c
// Reads a JSON request body into buf; on failure answers 400 itself and returns NULL
cJSON *http_json_receive(httpd_req_t *req, char *buf, size_t buf_size);
// Answers 200 with body and Connection: close, then restarts the device
esp_err_t http_json_send_restart(httpd_req_t *req, const char *body);
```

Zastąp cały `components/web_server/http_json.c`:

```c
#include "http_json.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// Lets the response reach the client before the reboot
#define RESTART_RESPONSE_DELAY_MS 1500

esp_err_t http_json_send(httpd_req_t *req, const char *status, const char *body)
{
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_status(req, status);
    httpd_resp_sendstr(req, body);
    return ESP_OK;
}

bool http_json_is_integer(const cJSON *item)
{
    // cJSON saturates valueint, so a fraction or an out-of-int value differs from valuedouble
    return cJSON_IsNumber(item) && (double)item->valueint == item->valuedouble;
}

cJSON *http_json_receive(httpd_req_t *req, char *buf, size_t buf_size)
{
    int len = httpd_req_recv(req, buf, buf_size - 1);
    if (len <= 0) {
        http_json_send(req, "400 Bad Request", "{\"error\":\"no_body\"}");
        return NULL;
    }
    buf[len] = '\0';

    cJSON *json = cJSON_Parse(buf);
    if (!json) {
        http_json_send(req, "400 Bad Request", "{\"error\":\"invalid_json\"}");
    }
    return json;
}

esp_err_t http_json_send_restart(httpd_req_t *req, const char *body)
{
    httpd_resp_set_hdr(req, "Connection", "close");
    http_json_send(req, "200 OK", body);
    vTaskDelay(pdMS_TO_TICKS(RESTART_RESPONSE_DELAY_MS));
    esp_restart();
    return ESP_OK;
}
```

Utwórz `components/web_server/config_api.h`:

```c
#pragma once

#include "esp_err.h"
#include "esp_http_server.h"

// HTTP API of the settings: GET and POST /api/config
esp_err_t config_api_register(httpd_handle_t server);
```

Utwórz `components/web_server/config_api.c` z nagłówkiem i przeniesionymi
liniami 319-480 `web_server.c` (od `handler_config_get` do końca
`save_config`), potem usuń je z `web_server.c`:

```bash
cd components/web_server && cat > config_api.c <<'EOF'
#include "config_api.h"
#include "http_json.h"
#include "web_log.h"
#include "web_server.h"
#include "workout_service.h"
#include "config_store.h"
#include "config_model.h"
#include "data_bridge.h"
#include "cJSON.h"
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

EOF
sed -n '319,480p' web_server.c >> config_api.c && sed -i '319,480d' web_server.c && cd ../..
```

W `config_api.c` zamień wywołanie `receive_json(` na `http_json_receive(`
i zastąp ciało `save_config` (zostaje sygnatura i komentarz nad nią):

```c
// A WiFi change takes effect only after a restart, so the device reboots after the response
static esp_err_t save_config(httpd_req_t *req, const treadlink_config_t *config, bool wifi_changed)
{
    if (config_store_save(config) != ESP_OK) {
        return http_json_send(req, "500 Internal Server Error", "{\"error\":\"save_failed\"}");
    }
    data_bridge_update_config(config);

    if (!wifi_changed) {
        web_log('I', "Config saved");
        return http_json_send(req, "200 OK", "{\"status\":\"saved\"}");
    }
    web_log('I', "WiFi config changed, restarting...");
    return http_json_send_restart(req, "{\"status\":\"saved\",\"restart\":true}");
}
```

Na końcu `config_api.c` dopisz rejestrację:

```c
static const httpd_uri_t uri_config_get = {
    .uri = "/api/config", .method = HTTP_GET, .handler = handler_config_get
};
static const httpd_uri_t uri_config_post = {
    .uri = "/api/config", .method = HTTP_POST, .handler = handler_config_post
};

esp_err_t config_api_register(httpd_handle_t server)
{
    esp_err_t err = httpd_register_uri_handler(server, &uri_config_get);
    if (err != ESP_OK) {
        return err;
    }
    return httpd_register_uri_handler(server, &uri_config_post);
}
```

W `components/web_server/web_server.c`:

- usuń `#include "workout_service.h"`, `#include "esp_system.h"` i linie
  `// Lets the "restarting" response reach the browser before the reboot`
  oraz `#define RESTART_RESPONSE_DELAY_MS 1500`;
- dodaj `#include "config_api.h"` pod `#include "workout_api.h"`;
- usuń funkcję `receive_json` razem z komentarzem nad nią, a jej wywołania
  (`handler_connect`, `handler_control`, `handler_simulate`) zamień na
  `http_json_receive(`;
- usuń `uri_config_get`, `uri_config_post` i ich dwa
  `httpd_register_uri_handler`; po `err = workout_api_register(server);`
  z jego obsługą błędu dopisz:

```c
    err = config_api_register(server);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Config API registration failed: %s", esp_err_to_name(err));
        return err;
    }
```

W `components/web_server/CMakeLists.txt` dopisz `"config_api.c"` do `SRCS`.
Sprawdź build i zacommituj:

```bash
pio run && ! grep -q 'receive_json\|handler_config\|RESTART_RESPONSE_DELAY_MS' components/web_server/web_server.c
```

Oczekiwany output: `[SUCCESS]`, grep bez trafień.

```bash
git add components/web_server && git commit -m "refactor: tl-6r7 API konfiguracji w config_api.c, odbiór JSON i restart w http_json"
```

- [ ] **Krok 2: Napisz failing test skryptu**

Utwórz `tools/ota_upload.test.sh`:

```bash
#!/usr/bin/env bash
# Tests tools/ota_upload.sh against a fake curl. Run: bash tools/ota_upload.test.sh
set -uo pipefail

SCRIPT="$(cd "$(dirname "$0")" && pwd)/ota_upload.sh"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
failures=0

# The fake curl logs its arguments, answers /api/ota with FAKE_OTA_RESPONSE
# (exit 22 when FAKE_OTA_FAIL=1) and /api/status with FAKE_DEVICE_VERSION.
mkdir -p "$WORK/bin"
cat > "$WORK/bin/curl" <<'EOF'
#!/usr/bin/env bash
echo "$*" >> "$FAKE_CURL_LOG"
case "$*" in
  */api/ota*)
    if [[ "${FAKE_OTA_FAIL:-0}" == 1 ]]; then echo '{"error":"invalid_image"}'; exit 22; fi
    echo '{"status":"updated","restart":true}' ;;
  */api/status*)
    echo "{\"speed_kmh\":0.00,\"version\":\"${FAKE_DEVICE_VERSION}\",\"workout\":{}}" ;;
esac
EOF
chmod +x "$WORK/bin/curl"

# App image stand-in: esp_app_desc_t.version (32 bytes) starts at offset 48
make_firmware() {
  local version="$1"
  head -c 48 /dev/zero > "$WORK/fw.bin"
  printf '%s' "$version" >> "$WORK/fw.bin"
  head -c $((32 - ${#version} + 64)) /dev/zero >> "$WORK/fw.bin"
}

run_upload() {
  : > "$WORK/curl.log"
  PATH="$WORK/bin:$PATH" FAKE_CURL_LOG="$WORK/curl.log" OTA_WAIT_ATTEMPTS=2 OTA_WAIT_INTERVAL_S=0 \
    bash "$SCRIPT" "$@" > "$WORK/out" 2>&1
  echo $? > "$WORK/code"
}

check() {
  local name="$1"
  shift
  if "$@"; then
    echo "PASS $name"
  else
    echo "FAIL $name"
    cat "$WORK/out"
    failures=$((failures + 1))
  fi
}

exit_code_is() { [[ "$(cat "$WORK/code")" == "$1" ]]; }
output_has() { grep -qF -- "$1" "$WORK/out"; }
curl_log_has() { grep -qF -- "$1" "$WORK/curl.log"; }
status_polled() { grep -q '/api/status' "$WORK/curl.log"; }

test_new_version_running_succeeds() {
  make_firmware "v1.2.3-4-gabc"
  FAKE_DEVICE_VERSION="v1.2.3-4-gabc" run_upload treadlink.local "$WORK/fw.bin"
  check "new version: exit 0" exit_code_is 0
  check "new version: reports it" output_has "Running v1.2.3-4-gabc"
  check "new version: sends the file" curl_log_has "--data-binary @$WORK/fw.bin"
  check "new version: posts to /api/ota" curl_log_has "http://treadlink.local/api/ota"
}

test_other_version_running_fails() {
  make_firmware "v1.2.3-4-gabc"
  FAKE_DEVICE_VERSION="v1.0.0" run_upload treadlink.local "$WORK/fw.bin"
  check "rollback: exit 1" exit_code_is 1
  check "rollback: names both versions" output_has "does not run v1.2.3-4-gabc (reported: v1.0.0)"
}

test_rejected_upload_fails_without_polling() {
  make_firmware "v1.2.3"
  FAKE_OTA_FAIL=1 FAKE_DEVICE_VERSION="v1.2.3" run_upload treadlink.local "$WORK/fw.bin"
  check "rejected: non-zero exit" bash -c '! [[ "$(cat "$1")" == 0 ]]' _ "$WORK/code"
  check "rejected: shows device error" output_has '"error":"invalid_image"'
  check "rejected: no status polling" bash -c '! grep -q /api/status "$1"' _ "$WORK/curl.log"
}

test_missing_firmware_fails() {
  FAKE_DEVICE_VERSION="v1" run_upload treadlink.local "$WORK/missing.bin"
  check "missing file: exit 1" exit_code_is 1
  check "missing file: message" output_has "Firmware not found: $WORK/missing.bin"
}

test_no_host_prints_usage() {
  FAKE_DEVICE_VERSION="v1" run_upload
  check "no host: exit 2" exit_code_is 2
  check "no host: usage" output_has "Usage:"
}

test_new_version_running_succeeds
test_other_version_running_fails
test_rejected_upload_fails_without_polling
test_missing_firmware_fails
test_no_host_prints_usage

if [[ "$failures" -gt 0 ]]; then
  echo "$failures check(s) failed"
  exit 1
fi
echo "All checks passed"
```

- [ ] **Krok 3: Uruchom, potwierdź fail**

```bash
bash tools/ota_upload.test.sh
```

Oczekiwany output: `FAIL new version: exit 0` (brak `tools/ota_upload.sh`),
na końcu `check(s) failed`, exit 1.

- [ ] **Krok 4: Zaimplementuj skrypt**

Utwórz `tools/ota_upload.sh` i nadaj mu prawo wykonania
(`chmod +x tools/ota_upload.sh`):

```bash
#!/usr/bin/env bash
# Uploads firmware to TreadLink over Wi-Fi and waits until the device runs it.
# Usage: tools/ota_upload.sh <host> [firmware.bin]
set -euo pipefail

readonly DEFAULT_FIRMWARE=".pio/build/seeed_xiao_esp32s3/firmware.bin"
# esp_app_desc_t.version: 32 bytes at offset 48 of an ESP32-S3 app image
readonly VERSION_OFFSET=48
readonly VERSION_LENGTH=32
readonly UPLOAD_TIMEOUT_S=180
readonly STATUS_TIMEOUT_S=3
readonly WAIT_ATTEMPTS="${OTA_WAIT_ATTEMPTS:-30}"
readonly WAIT_INTERVAL_S="${OTA_WAIT_INTERVAL_S:-2}"

usage() {
  echo "Usage: $0 <host> [firmware.bin]" >&2
  exit 2
}

image_version() {
  dd if="$1" bs=1 skip="$VERSION_OFFSET" count="$VERSION_LENGTH" 2>/dev/null | tr -d '\0'
}

device_version() {
  curl -fsS --max-time "$STATUS_TIMEOUT_S" "http://$1/api/status" |
    grep -o '"version":"[^"]*"' | cut -d'"' -f4
}

upload() {
  local host="$1" firmware="$2"
  curl --fail-with-body -sS --max-time "$UPLOAD_TIMEOUT_S" \
    -H "Content-Type: application/octet-stream" \
    --data-binary "@$firmware" "http://$host/api/ota"
  echo
}

# The device answers before it restarts, so the old version may still reply at first
wait_for_version() {
  local host="$1" expected="$2" version=""
  for ((attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)); do
    sleep "$WAIT_INTERVAL_S"
    version="$(device_version "$host" || true)"
    if [[ "$version" == "$expected" ]]; then
      echo "Running $version"
      return 0
    fi
  done
  echo "Device does not run $expected (reported: ${version:-no answer}); boot failed or rolled back" >&2
  return 1
}

main() {
  [[ $# -ge 1 && $# -le 2 ]] || usage
  local host="$1" firmware="${2:-$DEFAULT_FIRMWARE}"
  if [[ ! -f "$firmware" ]]; then
    echo "Firmware not found: $firmware" >&2
    exit 1
  fi
  local expected
  expected="$(image_version "$firmware")"
  echo "Uploading $firmware ($expected) to $host..."
  upload "$host" "$firmware"
  wait_for_version "$host" "$expected"
}

main "$@"
```

- [ ] **Krok 5: Uruchom, potwierdź pass testu skryptu**

```bash
bash tools/ota_upload.test.sh
```

Oczekiwany output: same `PASS`, na końcu `All checks passed`, exit 0.

- [ ] **Krok 6: Tablica partycji i konfiguracja flash**

Zastąp cały `partitions.csv`:

```text
# Name,    Type, SubType, Offset,   Size
# nvs keeps 0x9000 so settings survive the switch from the single-app table
nvs,       data, nvs,     0x9000,   0x6000
phy_init,  data, phy,     0xf000,   0x1000
ota_0,     app,  ota_0,   0x10000,  0x3E0000
ota_1,     app,  ota_1,   0x3F0000, 0x3E0000
otadata,   data, ota,     0x7D0000, 0x2000
```

Na końcu `sdkconfig.defaults` dopisz:

```text

# Flash 8 MB with two OTA slots (partitions.csv)
CONFIG_ESPTOOLPY_FLASHSIZE_8MB=y
CONFIG_PARTITION_TABLE_CUSTOM=y
CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions.csv"
```

`sdkconfig.seeed_xiao_esp32s3` ma już te klucze, więc `sdkconfig.defaults`
ich nie nadpisze; zmień je w miejscu:

```bash
sed -i -e 's/^CONFIG_ESPTOOLPY_FLASHSIZE_2MB=y$/# CONFIG_ESPTOOLPY_FLASHSIZE_2MB is not set/' -e 's/^# CONFIG_ESPTOOLPY_FLASHSIZE_8MB is not set$/CONFIG_ESPTOOLPY_FLASHSIZE_8MB=y/' -e 's/^CONFIG_ESPTOOLPY_FLASHSIZE="2MB"$/CONFIG_ESPTOOLPY_FLASHSIZE="8MB"/' -e 's/^CONFIG_PARTITION_TABLE_SINGLE_APP=y$/# CONFIG_PARTITION_TABLE_SINGLE_APP is not set/' -e 's/^# CONFIG_PARTITION_TABLE_CUSTOM is not set$/CONFIG_PARTITION_TABLE_CUSTOM=y/' -e 's/^CONFIG_PARTITION_TABLE_FILENAME="partitions_singleapp.csv"$/CONFIG_PARTITION_TABLE_FILENAME="partitions.csv"/' sdkconfig.seeed_xiao_esp32s3
```

```bash
grep -qx 'CONFIG_ESPTOOLPY_FLASHSIZE_8MB=y' sdkconfig.seeed_xiao_esp32s3 && grep -qx 'CONFIG_PARTITION_TABLE_CUSTOM=y' sdkconfig.seeed_xiao_esp32s3 && grep -qx 'CONFIG_PARTITION_TABLE_FILENAME="partitions.csv"' sdkconfig.seeed_xiao_esp32s3
```

Oczekiwany output: exit 0.

- [ ] **Krok 7: Endpoint OTA i wersja w statusie**

Utwórz `components/web_server/ota_api.h`:

```c
#pragma once

#include "esp_err.h"
#include "esp_http_server.h"

// HTTP API of the firmware update: POST /api/ota with the raw app image as the body
esp_err_t ota_api_register(httpd_handle_t server);
```

Utwórz `components/web_server/ota_api.c`:

```c
#include "ota_api.h"
#include "http_json.h"
#include "web_server.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include <stdbool.h>
#include <sys/param.h>

static const char *TAG = "ota_api";

#define OTA_CHUNK_SIZE 4096
// httpd_req_recv waits recv_wait_timeout (5 s) per try; a longer stall aborts the upload
#define OTA_MAX_RECV_TIMEOUTS 3

// Static: the httpd task stack is 6 KB and the server runs one handler at a time
static char s_chunk[OTA_CHUNK_SIZE];

// ESP_ERR_TIMEOUT when the client stalls or closes the connection before content_len bytes
static esp_err_t receive_image(httpd_req_t *req, esp_ota_handle_t handle)
{
    size_t remaining = req->content_len;
    int timeouts = 0;
    while (remaining > 0) {
        int len = httpd_req_recv(req, s_chunk, MIN(remaining, sizeof(s_chunk)));
        if (len == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts <= OTA_MAX_RECV_TIMEOUTS) {
            continue;
        }
        if (len <= 0) {
            return ESP_ERR_TIMEOUT;
        }
        esp_err_t err = esp_ota_write(handle, s_chunk, (size_t)len);
        if (err != ESP_OK) {
            return err;
        }
        remaining -= (size_t)len;
    }
    return ESP_OK;
}

// Sequential writes erase sector by sector, so no long erase blocks the CPU up front
static esp_err_t write_image(httpd_req_t *req, const esp_partition_t *target)
{
    esp_ota_handle_t handle;
    esp_err_t err = esp_ota_begin(target, OTA_WITH_SEQUENTIAL_WRITES, &handle);
    if (err != ESP_OK) {
        return err;
    }
    err = receive_image(req, handle);
    if (err != ESP_OK) {
        esp_ota_abort(handle);
        return err;
    }
    // esp_ota_end validates the image and frees the handle in every case
    err = esp_ota_end(handle);
    if (err != ESP_OK) {
        return err;
    }
    return esp_ota_set_boot_partition(target);
}

static esp_err_t send_write_error(httpd_req_t *req, esp_err_t err)
{
    ESP_LOGE(TAG, "Firmware update failed: %s", esp_err_to_name(err));
    web_log('E', "Firmware update failed: %s", esp_err_to_name(err));
    if (err == ESP_ERR_OTA_VALIDATE_FAILED) {
        return http_json_send(req, "400 Bad Request", "{\"error\":\"invalid_image\"}");
    }
    if (err == ESP_ERR_TIMEOUT) {
        return http_json_send(req, "400 Bad Request", "{\"error\":\"upload_failed\"}");
    }
    return http_json_send(req, "500 Internal Server Error", "{\"error\":\"flash_failed\"}");
}

static esp_err_t handler_ota(httpd_req_t *req)
{
    const esp_partition_t *target = esp_ota_get_next_update_partition(NULL);
    if (target == NULL) {
        return http_json_send(req, "500 Internal Server Error", "{\"error\":\"no_ota_partition\"}");
    }
    if (req->content_len == 0 || req->content_len > target->size) {
        return http_json_send(req, "400 Bad Request", "{\"error\":\"invalid_size\"}");
    }

    web_log('I', "Firmware update started (%u bytes)", (unsigned)req->content_len);
    esp_err_t err = write_image(req, target);
    if (err != ESP_OK) {
        return send_write_error(req, err);
    }
    web_log('I', "Firmware updated, restarting...");
    return http_json_send_restart(req, "{\"status\":\"updated\",\"restart\":true}");
}

static const httpd_uri_t uri_ota = {
    .uri = "/api/ota", .method = HTTP_POST, .handler = handler_ota
};

esp_err_t ota_api_register(httpd_handle_t server)
{
    return httpd_register_uri_handler(server, &uri_ota);
}
```

W `components/web_server/CMakeLists.txt`:

```cmake
idf_component_register(
    SRCS "web_server.c" "web_log.c" "workout_api.c" "http_json.c" "config_api.c" "ota_api.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_http_server json config_store ble_ftms_client data_bridge speed_limits workout_service
             app_update esp_app_format
)
```

(linie `target_add_binary_data` i komentarz pod nimi zostają bez zmian).

W `components/web_server/web_server.c`:

- dodaj `#include "ota_api.h"` pod `#include "config_api.h"` oraz
  `#include "esp_app_desc.h"` pod `#include "esp_log.h"`;
- po obsłudze błędu `config_api_register` w `web_server_start` dopisz:

```c
    err = ota_api_register(server);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "OTA API registration failed: %s", esp_err_to_name(err));
        return err;
    }
```

- w `render_live_fields` dodaj pole `version` na początku obiektu; zastąp
  `return snprintf(...)` tej funkcji:

```c
    return snprintf(buf, size,
        "{\"version\":\"%s\",\"treadmill_connected\":%s,\"garmin_connected\":%s,"
        "\"speed_kmh\":%.2f,\"cadence_spm\":%u,\"distance_m\":%lu,"
        "\"incline_pct\":%.1f,\"hr_bpm\":%u,\"elapsed_s\":%u,\"speed_is_mph\":%s,"
        "\"treadmill_name\":\"%s\",\"treadmill_addr\":\"%s\","
        "\"has_control\":%s,\"reconnecting\":%s,\"reconnect_attempts\":%u,\"workout\":",
        esp_app_get_description()->version,
        live.treadmill_connected ? "true" : "false",
        live.garmin_connected ? "true" : "false",
        (double)live.speed_kmh,
        (unsigned)live.cadence_spm,
        (unsigned long)live.distance_m,
        (double)live.incline_pct,
        (unsigned)live.hr_bpm,
        (unsigned)live.elapsed_s,
        data_bridge_is_mph_mode() ? "true" : "false",
        live.treadmill_name,
        live.treadmill_addr,
        ftms_client_has_control() ? "true" : "false",
        reconnecting ? "true" : "false",
        (unsigned)recon_attempts);
```

`STATUS_BUF_SIZE` (768) mieści dodatkowe ~45 znaków: dziś status z obiektem
`workout` ma najwyżej ~530 znaków, a wersja najwyżej 31.

- [ ] **Krok 8: README**

W `README.md` w sekcji `## Building` zastąp koniec bloku od `# Flash`
(linie z `pio run -t upload`) tak, by sekcja kończyła się tak:

````markdown
# Flash over USB
pio run -t upload

# Monitor serial output
pio device monitor
```

### Updating over Wi-Fi (OTA)

The device keeps two firmware slots and accepts a new image at
`POST /api/ota`. The first flash of a firmware with this feature must go over
USB (`pio run -t upload`): it installs the two-slot partition table. Saved
settings survive it.

After that, build and upload from the repository root:

```bash
pio run
tools/ota_upload.sh 192.168.4.1
```

The script sends `.pio/build/seeed_xiao_esp32s3/firmware.bin` (or the file
given as the second argument) and waits until `/api/status` reports the
version stored in the image. A plain request works too:

```bash
curl --data-binary @.pio/build/seeed_xiao_esp32s3/firmware.bin http://192.168.4.1/api/ota
```

The web installer writes the firmware to the first slot only. If the device
runs from the second slot after an OTA update, tick "Erase device" in the
installer, or flash over USB.
````

Treść między ` ```bash ` a ` ``` ` przed `# Flash` zostaje bez zmian; zamknięcie
bloku ` ``` ` po `pio device monitor` jest to samo, co dziś.

- [ ] **Krok 9: Uruchom, potwierdź pass**

```bash
pio run && bash tools/ota_upload.test.sh
```

Oczekiwany output: `[SUCCESS]`, `All checks passed`. Jeśli `pio run` zapisał
dodatkowe klucze w `sdkconfig.seeed_xiao_esp32s3`, dołącz je do commita.

- [ ] **Krok 10: Commit**

```bash
git add partitions.csv sdkconfig.defaults sdkconfig.seeed_xiao_esp32s3 components/web_server tools/ota_upload.sh tools/ota_upload.test.sh README.md && git commit -m "feat: tl-6r7 wgrywanie firmware przez Wi-Fi (POST /api/ota, partycje OTA, skrypt)"
```

---

## Task 2: Token OTA

2. Token w NVS ustawiany w panelu, walidacja i porównanie stałoczasowe
   w `config_model`, endpoint odrzuca brak/zły/pusty token, skrypt wysyła
   `X-OTA-Token` — trafienie: `pio test -e native -f test_config_model`
   i `bash tools/ota_upload.test.sh` — reguły: clean-code, tdd,
   documentation, languages

**Pliki:**

- Zmodyfikuj: `components/config_model/include/config_model.h:1-43`
- Zmodyfikuj: `components/config_model/config_model.c:1-74`
- Test: `test/test_config_model/test_main.c`
- Zmodyfikuj: `components/config_store/include/config_store.h:1-9`
- Zmodyfikuj: `components/config_store/config_store.c:1-71`
- Zmodyfikuj: `components/web_server/config_api.c`
- Zmodyfikuj: `components/web_server/ota_api.c`
- Zmodyfikuj: `components/web_server/web/index.html:337-345`
- Zmodyfikuj: `components/web_server/web/index.html:695-740`
- Zmodyfikuj: `tools/ota_upload.sh`
- Test: `tools/ota_upload.test.sh`
- Zmodyfikuj: `README.md`

**Interfejsy:**

- Konsumuje: `handler_config_get`, `handler_config_post`, `save_config`
  w `components/web_server/config_api.c`; `handler_ota` w
  `components/web_server/ota_api.c`; `tools/ota_upload.sh` i
  `tools/ota_upload.test.sh` z Task 1
- Produkuje:
  - `#define OTA_TOKEN_MAX_LEN 64` i
    `#define OTA_TOKEN_MIN_LEN 8` w `config_model.h`
  - `bool config_model_ota_token_valid(const char *token);`
  - `bool config_model_ota_token_matches(const char *stored, const char *given);`
  - `void config_store_load_ota_token(char *token, size_t size);`
  - `esp_err_t config_store_save_ota_token(const char *token);`
  - `static bool reject_unauthorized(httpd_req_t *req)` w `ota_api.c` — Task 3
    wstawia sprawdzenie treningu zaraz po nim
  - skrypt wymaga `TREADLINK_OTA_TOKEN`

**Wzorce:**

- `components/web_server/config_api.c` (`merge_posted_settings`, linia
  z `wifi_pass`) - sekret: pusty POST nie nadpisuje, GET go nie zwraca.
- `components/config_store/config_store.c` (`config_store_save`) - otwarcie
  NVS, zapis, `nvs_commit`, `nvs_close`.
- `test/test_config_model/test_main.c` - funkcje `test_*` i `RUN_TEST`
  w `main`.

**Reguły stosowalne:**

- `tdd` — reguły tokenu (walidacja, porównanie) testowane natywnie przed
  implementacją; skrypt: nowe przypadki w teście atrapy.
- `clean-code` — nazwane stałe długości, porównanie w jednej czystej funkcji.
- `documentation` — README opisuje ustawienie tokenu i zmienną skryptu.
- `languages` — kod po angielsku; komunikaty panelu po polsku, jak nowsze
  toasty panelu.

**Tryb wykonania (rekomendacja):** subagent-per-task — token przechodzi przez
model, NVS, API, panel i skrypt jednym slice'em.

**Wykonawca (rekomendacja):** claude / cheap — plan podaje cały kod i testy.

- [ ] **Krok 1: Napisz failing testy**

W `test/test_config_model/test_main.c` przed `int main(void)` dopisz:

```c
static void test_ota_token_valid_accepts_printable_8_to_64_chars(void)
{
    TEST_ASSERT_TRUE(config_model_ota_token_valid("abcdefgh"));
    TEST_ASSERT_TRUE(config_model_ota_token_valid(
        "0123456789012345678901234567890123456789012345678901234567890123"));
    TEST_ASSERT_TRUE(config_model_ota_token_valid("A!b#9~x_"));
}

static void test_ota_token_valid_rejects_length_and_characters(void)
{
    TEST_ASSERT_FALSE(config_model_ota_token_valid(""));
    TEST_ASSERT_FALSE(config_model_ota_token_valid("abcdefg"));
    TEST_ASSERT_FALSE(config_model_ota_token_valid(
        "01234567890123456789012345678901234567890123456789012345678901234"));
    TEST_ASSERT_FALSE(config_model_ota_token_valid("abcd efgh"));
    TEST_ASSERT_FALSE(config_model_ota_token_valid("abcdefg\x80"));
    TEST_ASSERT_FALSE(config_model_ota_token_valid("abcdefg\t"));
}

static void test_ota_token_matches_only_identical_token(void)
{
    TEST_ASSERT_TRUE(config_model_ota_token_matches("secret-token", "secret-token"));
    TEST_ASSERT_FALSE(config_model_ota_token_matches("secret-token", "secret-tokeN"));
    TEST_ASSERT_FALSE(config_model_ota_token_matches("secret-token", "secret-toke"));
    TEST_ASSERT_FALSE(config_model_ota_token_matches("secret-token", "secret-token1"));
    TEST_ASSERT_FALSE(config_model_ota_token_matches("secret-token", ""));
}

static void test_ota_token_empty_stored_never_matches(void)
{
    TEST_ASSERT_FALSE(config_model_ota_token_matches("", ""));
    TEST_ASSERT_FALSE(config_model_ota_token_matches("", "anything"));
}
```

W `main` po `RUN_TEST(test_limits_equal_detects_hr_change);` dopisz:

```c
    RUN_TEST(test_ota_token_valid_accepts_printable_8_to_64_chars);
    RUN_TEST(test_ota_token_valid_rejects_length_and_characters);
    RUN_TEST(test_ota_token_matches_only_identical_token);
    RUN_TEST(test_ota_token_empty_stored_never_matches);
```

W `tools/ota_upload.test.sh`:

- w `run_upload` przekaż token: linia z `PATH=...` dostaje
  `TREADLINK_OTA_TOKEN="${TOKEN-secret-token}"` przed `bash "$SCRIPT"`:

```bash
run_upload() {
  : > "$WORK/curl.log"
  PATH="$WORK/bin:$PATH" FAKE_CURL_LOG="$WORK/curl.log" OTA_WAIT_ATTEMPTS=2 OTA_WAIT_INTERVAL_S=0 \
    TREADLINK_OTA_TOKEN="${TOKEN-secret-token}" bash "$SCRIPT" "$@" > "$WORK/out" 2>&1
  echo $? > "$WORK/code"
}
```

- w `test_new_version_running_succeeds` dopisz:

```bash
  check "new version: sends the token header" curl_log_has "X-OTA-Token: secret-token"
```

- przed `test_new_version_running_succeeds` (lista wywołań) dodaj funkcję
  i jej wywołanie na końcu listy:

```bash
test_missing_token_fails_without_upload() {
  make_firmware "v1.2.3"
  TOKEN="" FAKE_DEVICE_VERSION="v1.2.3" run_upload treadlink.local "$WORK/fw.bin"
  check "no token: exit 2" exit_code_is 2
  check "no token: message" output_has "TREADLINK_OTA_TOKEN"
  check "no token: nothing sent" bash -c '! [[ -s "$1" ]]' _ "$WORK/curl.log"
}
```

```bash
test_missing_token_fails_without_upload
```

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_config_model
```

Oczekiwany output: błąd kompilacji, `implicit declaration of function
'config_model_ota_token_valid'`.

```bash
bash tools/ota_upload.test.sh
```

Oczekiwany output: `FAIL new version: sends the token header`,
`FAIL no token: exit 2`, exit 1.

- [ ] **Krok 3: Model tokenu**

W `components/config_model/include/config_model.h` na końcu dopisz:

```c
#define OTA_TOKEN_MIN_LEN 8
#define OTA_TOKEN_MAX_LEN 64

// 8-64 printable ASCII characters without spaces (safe in an HTTP header)
bool config_model_ota_token_valid(const char *token);
// Constant time for a given stored token; an empty stored token (OTA disabled) never matches
bool config_model_ota_token_matches(const char *stored, const char *given);
```

W `components/config_model/config_model.c` na końcu dopisz:

```c
bool config_model_ota_token_valid(const char *token)
{
    size_t len = strlen(token);
    if (len < OTA_TOKEN_MIN_LEN || len > OTA_TOKEN_MAX_LEN) {
        return false;
    }
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)token[i];
        if (c < '!' || c > '~') {
            return false;
        }
    }
    return true;
}

bool config_model_ota_token_matches(const char *stored, const char *given)
{
    size_t stored_len = strlen(stored);
    size_t given_len = strlen(given);
    if (stored_len == 0) {
        return false;
    }
    // Every stored byte is compared, so the time does not reveal the matching prefix
    unsigned diff = stored_len != given_len;
    for (size_t i = 0; i < stored_len; i++) {
        unsigned char given_byte = i < given_len ? (unsigned char)given[i] : 0;
        diff |= (unsigned char)stored[i] ^ given_byte;
    }
    return diff == 0;
}
```

- [ ] **Krok 4: Uruchom, potwierdź pass modelu**

```bash
pio test -e native -f test_config_model
```

Oczekiwany output: `12 Tests 0 Failures 0 Ignored`, `PASSED`.

- [ ] **Krok 5: Token w NVS**

W `components/config_store/include/config_store.h` dopisz na końcu:

```c
// Empty string when no token is saved or NVS cannot be read: OTA stays disabled
void config_store_load_ota_token(char *token, size_t size);
esp_err_t config_store_save_ota_token(const char *token);
```

oraz `#include <stddef.h>` pod `#include "esp_err.h"`.

W `components/config_store/config_store.c` pod
`static const char *NVS_KEY = "config";` dopisz:

```c
// Kept apart from the config blob, so its layout and older firmware are unaffected
static const char *NVS_KEY_OTA_TOKEN = "ota_token";
```

i na końcu pliku:

```c
void config_store_load_ota_token(char *token, size_t size)
{
    token[0] = '\0';
    nvs_handle_t handle;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle) != ESP_OK) {
        return;
    }
    size_t len = size;
    if (nvs_get_str(handle, NVS_KEY_OTA_TOKEN, token, &len) != ESP_OK) {
        token[0] = '\0';
    }
    nvs_close(handle);
}

esp_err_t config_store_save_ota_token(const char *token)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "NVS open failed: %s", esp_err_to_name(err));
        return err;
    }
    err = nvs_set_str(handle, NVS_KEY_OTA_TOKEN, token);
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "OTA token save failed: %s", esp_err_to_name(err));
    }
    return err;
}
```

- [ ] **Krok 6: Token w API konfiguracji**

W `components/web_server/config_api.c`:

- pod blokiem `#include` dopisz:

```c
// Settings JSON from the panel incl. WiFi password and OTA token
#define SETTINGS_BODY_SIZE 768

typedef enum {
    OTA_TOKEN_KEEP,     // missing or empty: the stored token stays
    OTA_TOKEN_SET,
    OTA_TOKEN_INVALID,
} posted_ota_token_t;
```

- w `handler_config_get` po `config_store_load(&config);` dopisz:

```c
    char ota_token[OTA_TOKEN_MAX_LEN + 1];
    config_store_load_ota_token(ota_token, sizeof(ota_token));
```

  a w formacie `snprintf` zamień `"\"speed_max_kmh\":%.1f,\"speed_min_kmh\":%.1f,\"hr_max_bpm\":%u}"`
  na `"\"speed_max_kmh\":%.1f,\"speed_min_kmh\":%.1f,\"hr_max_bpm\":%u,\"ota_token_set\":%s}"`
  i po `(unsigned)config.hr_max_bpm` dopisz argument
  `ota_token[0] != '\0' ? "true" : "false"` (przecinek po
  `(unsigned)config.hr_max_bpm`);

- przed `handler_config_post` dopisz:

```c
// Copies a posted non-empty token into token; the token is checked before anything is saved
static posted_ota_token_t read_posted_ota_token(const cJSON *json, char *token, size_t size)
{
    const cJSON *item = cJSON_GetObjectItem(json, "ota_token");
    if (!cJSON_IsString(item) || item->valuestring[0] == '\0') {
        return OTA_TOKEN_KEEP;
    }
    if (!config_model_ota_token_valid(item->valuestring)) {
        return OTA_TOKEN_INVALID;
    }
    snprintf(token, size, "%s", item->valuestring);
    return OTA_TOKEN_SET;
}
```

- zastąp `handler_config_post`:

```c
static esp_err_t handler_config_post(httpd_req_t *req)
{
    char buf[SETTINGS_BODY_SIZE];
    cJSON *json = http_json_receive(req, buf, sizeof(buf));
    if (!json) return ESP_OK;

    // Single NVS load: the stored copy is the base of the merge and the old values for diffs
    treadlink_config_t config;
    config_store_load(&config);
    const treadlink_config_t stored = config;

    // Limits and token are validated before anything is merged, so a rejected request saves nothing
    if (!merge_posted_limits(json, &config)) {
        cJSON_Delete(json);
        return http_json_send(req, "400 Bad Request", "{\"error\":\"invalid_limits\"}");
    }
    char ota_token[OTA_TOKEN_MAX_LEN + 1];
    posted_ota_token_t token_state = read_posted_ota_token(json, ota_token, sizeof(ota_token));
    if (token_state == OTA_TOKEN_INVALID) {
        cJSON_Delete(json);
        return http_json_send(req, "400 Bad Request", "{\"error\":\"invalid_ota_token\"}");
    }
    // A running workout keeps the limits it started with
    if (!config_model_limits_equal(&stored, &config) && !workout_service_is_idle()) {
        cJSON_Delete(json);
        return http_json_send(req, "409 Conflict", "{\"error\":\"workout_active\"}");
    }
    merge_posted_settings(json, &config);
    cJSON_Delete(json);
    config_model_sanitize(&config);

    // Saved before the config: a WiFi change restarts the device inside save_config
    if (token_state == OTA_TOKEN_SET && config_store_save_ota_token(ota_token) != ESP_OK) {
        return http_json_send(req, "500 Internal Server Error", "{\"error\":\"save_failed\"}");
    }
    return save_config(req, &config, is_wifi_changed(&stored, &config));
}
```

- [ ] **Krok 7: Token w endpoincie OTA**

W `components/web_server/ota_api.c`:

- dopisz `#include "config_store.h"` i `#include "config_model.h"` pod
  `#include "http_json.h"`;
- pod `#define OTA_MAX_RECV_TIMEOUTS 3` dopisz:

```c
#define OTA_TOKEN_HEADER "X-OTA-Token"
// One byte over the longest valid token: a longer header is truncated to a non-matching length
#define OTA_TOKEN_HEADER_BUF (OTA_TOKEN_MAX_LEN + 2)
```

- przed `handler_ota` dopisz:

```c
// Sends 403 (no token set) or 401 (wrong or missing token) and returns true when it rejected the request
static bool reject_unauthorized(httpd_req_t *req)
{
    char stored[OTA_TOKEN_MAX_LEN + 1];
    config_store_load_ota_token(stored, sizeof(stored));
    if (stored[0] == '\0') {
        http_json_send(req, "403 Forbidden", "{\"error\":\"ota_disabled\"}");
        return true;
    }

    char given[OTA_TOKEN_HEADER_BUF] = "";
    httpd_req_get_hdr_value_str(req, OTA_TOKEN_HEADER, given, sizeof(given));
    if (!config_model_ota_token_matches(stored, given)) {
        web_log('W', "Firmware update rejected: wrong token");
        http_json_send(req, "401 Unauthorized", "{\"error\":\"invalid_token\"}");
        return true;
    }
    return false;
}
```

- w `handler_ota` jako pierwsze linie ciała (przed
  `esp_ota_get_next_update_partition`) dopisz:

```c
    if (reject_unauthorized(req)) {
        return ESP_OK;
    }
```

- [ ] **Krok 8: Pole tokenu w panelu**

W `components/web_server/web/index.html` po linii checkboxa `cfg-auto`
(`Auto-connect on boot`) dopisz:

```html

      <div class="section-label">Aktualizacja przez Wi-Fi</div>
      <input type="password" id="cfg-ota-token" maxlength="64" autocomplete="off" placeholder="Token OTA nieustawiony — OTA wyłączone">
```

W `loadConfig` po `$('cfg-pass').value = '';` dopisz:

```js
    $('cfg-ota-token').value = '';
    $('cfg-ota-token').placeholder = c.ota_token_set
      ? 'Token OTA ustawiony — puste pole go zachowa'
      : 'Token OTA nieustawiony — OTA wyłączone';
```

W `saveConfig` po `wifi_pass: $('cfg-pass').value,` dopisz
`ota_token: $('cfg-ota-token').value,`, a po gałęzi
`} else if (d.error === 'invalid_limits') { ... }` dopisz:

```js
    } else if (d.error === 'invalid_ota_token') {
      showToast('Token OTA: 8–64 znaki bez spacji', false);
```

W tej samej funkcji linię `showToast(r.ok ? 'Settings saved' : 'Save failed', r.ok);`
zastąp (wyczyszczenie pola i placeholder zgodny z `ota_token_set`):

```js
      showToast(r.ok ? 'Settings saved' : 'Save failed', r.ok);
      if (r.ok) loadConfig();
```

- [ ] **Krok 9: Token w skrypcie**

W `tools/ota_upload.sh`:

- komentarz `# Usage:` i `usage()`:

```bash
# Usage: TREADLINK_OTA_TOKEN=<token> tools/ota_upload.sh <host> [firmware.bin]
```

```bash
usage() {
  echo "Usage: TREADLINK_OTA_TOKEN=<token> $0 <host> [firmware.bin]" >&2
  exit 2
}
```

- w `upload` po linii `-H "Content-Type: application/octet-stream" \`
  dopisz `-H "X-OTA-Token: $TREADLINK_OTA_TOKEN" \`;
- w `main` po `[[ $# -ge 1 && $# -le 2 ]] || usage` dopisz:

```bash
  if [[ -z "${TREADLINK_OTA_TOKEN:-}" ]]; then
    echo "Set TREADLINK_OTA_TOKEN to the OTA token from the device settings" >&2
    exit 2
  fi
```

- [ ] **Krok 10: README**

W `README.md` w sekcji `### Updating over Wi-Fi (OTA)`:

- po akapicie o pierwszym wgraniu USB dopisz akapit:

```markdown
OTA is off until you set an OTA token (8–64 characters, no spaces) in the
settings of the web UI. Requests without the matching `X-OTA-Token` header
are rejected; the token is never shown again, leaving the field empty keeps
it.
```

- komendę skryptu zamień na
  `TREADLINK_OTA_TOKEN=<token> tools/ota_upload.sh 192.168.4.1`;
- komendę curl zamień na:

```bash
curl -H "X-OTA-Token: <token>" --data-binary @.pio/build/seeed_xiao_esp32s3/firmware.bin http://192.168.4.1/api/ota
```

- [ ] **Krok 11: Uruchom, potwierdź pass**

```bash
pio test -e native -f test_config_model && bash tools/ota_upload.test.sh && pio run
```

Oczekiwany output: `PASSED`, `All checks passed`, `[SUCCESS]`.

- [ ] **Krok 12: Commit**

```bash
git add components/config_model components/config_store components/web_server test/test_config_model tools/ota_upload.sh tools/ota_upload.test.sh README.md && git commit -m "feat: tl-6r7 token OTA w ustawieniach panelu, endpoint i skrypt go wymagają"
```

---

## Task 3: Blokada w treningu i rollback

3. 409 `workout_active` w treningu, rollback w bootloaderze, potwierdzenie
   obrazu na końcu `app_main` — trafienie: `pio run` — reguły: clean-code,
   languages

**Pliki:**

- Zmodyfikuj: `components/web_server/ota_api.c`
- Zmodyfikuj: `sdkconfig.defaults`
- Zmodyfikuj: `sdkconfig.seeed_xiao_esp32s3:424`
- Zmodyfikuj: `main/main.c:1-17`
- Zmodyfikuj: `main/main.c:140-182`
- Zmodyfikuj: `main/CMakeLists.txt:1-6`
- Zmodyfikuj: `README.md`

**Interfejsy:**

- Konsumuje: `static bool reject_unauthorized(httpd_req_t *req)` i `handler_ota`
  w `components/web_server/ota_api.c` (Task 2);
  `bool workout_service_is_idle(void);` z `workout_service.h`
- Produkuje: `static void confirm_running_image(void)` w `main/main.c`

**Wzorce:**

- `components/web_server/config_api.c` (`handler_config_post`) - odpowiedź
  `409 Conflict` `{"error":"workout_active"}` przy aktywnym treningu.

**Reguły stosowalne:**

- `clean-code` — potwierdzenie obrazu w nazwanej funkcji z komentarzem, kiedy
  i po co.
- `languages` — kod i README po angielsku.

**Tryb wykonania (rekomendacja):** inline-batch — trzy krótkie zmiany
konfiguracji i dwóch plików C.

**Wykonawca (rekomendacja):** claude / cheap — plan podaje cały kod.

**Bez TDD:** blokada i rollback działają tylko w ESP-IDF na urządzeniu, bez
natywnego odpowiednika; build sprawdza konfigurację, a zachowanie sprawdza
Task 5.

- [ ] **Krok 1: Zaimplementuj blokadę i rollback**

W `components/web_server/ota_api.c` dopisz `#include "workout_service.h"`
pod `#include "config_model.h"`, a w `handler_ota` zaraz po bloku
`if (reject_unauthorized(req)) { return ESP_OK; }` dopisz:

```c
    // A restart mid-workout would drop the treadmill control while the belt keeps running
    if (!workout_service_is_idle()) {
        return http_json_send(req, "409 Conflict", "{\"error\":\"workout_active\"}");
    }
```

Na końcu `sdkconfig.defaults` dopisz:

```text

# A new OTA image that fails before confirming itself boots the previous one
CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y
```

W `sdkconfig.seeed_xiao_esp32s3`:

```bash
sed -i 's/^# CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE is not set$/CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y/' sdkconfig.seeed_xiao_esp32s3 && grep -qx 'CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y' sdkconfig.seeed_xiao_esp32s3
```

W `main/CMakeLists.txt` dopisz `app_update` na końcu listy `REQUIRES`:

```cmake
idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "."
    REQUIRES ble_common ble_ftms_client ble_rsc_server data_bridge
             wifi_manager web_server led_status config_store workout_service app_update
)
```

W `main/main.c` dopisz `#include "esp_ota_ops.h"` pod
`#include "esp_task_wdt.h"`, przed `void app_main(void)` dopisz:

```c
// A new OTA image stays pending until here; a crash or reset before this point rolls it back.
// Wi-Fi, the web server and BLE are up by now, so a confirmed image can take the next update.
static void confirm_running_image(void)
{
    esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Firmware confirmation failed: %s", esp_err_to_name(err));
    }
}
```

a w `app_main` przed `web_log('I', "TreadLink ready");` dopisz:

```c
    confirm_running_image();
```

W `README.md` na końcu sekcji `### Updating over Wi-Fi (OTA)` dopisz:

```markdown
The upload is refused (409) while a heart-rate workout runs. A new image that
crashes or resets before it finishes starting is rolled back to the previous
one at the next boot; the script then reports the old version and fails.
```

- [ ] **Krok 2: Uruchom, potwierdź build**

```bash
pio run && grep -qx 'CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y' sdkconfig.seeed_xiao_esp32s3
```

Oczekiwany output: `[SUCCESS]` (bootloader z rollbackiem mieści się przed
tablicą partycji na 0x8000), exit 0. Jeśli `pio run` dopisał do
`sdkconfig.seeed_xiao_esp32s3` klucze zależne od rollbacku, dołącz je do
commita.

- [ ] **Krok 3: Commit**

```bash
git add components/web_server/ota_api.c sdkconfig.defaults sdkconfig.seeed_xiao_esp32s3 main/main.c main/CMakeLists.txt README.md && git commit -m "feat: tl-6r7 OTA odrzucane w treningu, rollback niepotwierdzonego obrazu"
```

---

## Task 4: Wymiana MTU po połączeniu z bieżnią

4. Klient FTMS wymienia MTU zaraz po połączeniu, a dopiero potem szuka
   usługi FTMS i subskrybuje 2ACD — trafienie: `pio run` — reguły:
   clean-code, languages

**Pliki:**

- Zmodyfikuj: `components/ble_ftms_client/ble_ftms_client.c:76-89`
- Zmodyfikuj: `components/ble_ftms_client/ble_ftms_client.c:255-260`
- Zmodyfikuj: `components/ble_ftms_client/ble_ftms_client.c:347-373`

**Interfejsy:**

- Konsumuje: `ble_gattc_exchange_mtu` i `ble_gattc_disc_svc_by_uuid`
  z NimBLE (`host/ble_gatt.h`), `ftms_on_svc_discovered` w
  `components/ble_ftms_client/ble_ftms_client.c`
- Produkuje: wpis `MTU <n>` w logu WWW (`GET /api/log`) po każdym połączeniu
  z bieżnią — konsumuje Task 5

**Wzorce:**

- `components/ble_ftms_client/ble_ftms_client.c` (`ftms_on_subscribe`,
  `subscribe_treadmill_data`) — callback GATT loguje błąd i idzie dalej
  w łańcuchu odkrywania.

**Reguły stosowalne:**

- `clean-code` — start odkrywania w nazwanej funkcji, komentarz po co MTU.
- `languages` — kod i komentarze po angielsku.

**Tryb wykonania (rekomendacja):** inline-batch — jedna zmiana w jednym
pliku C.

**Wykonawca (rekomendacja):** claude / cheap — plan podaje cały kod.

**Bez TDD:** wymiana MTU działa tylko w NimBLE na urządzeniu, bez natywnego
odpowiednika; build sprawdza kod, a zachowanie sprawdza Task 5.

Tło (notatki tl-6r7, weryfikacja tl-z8m.1): klient nie inicjuje wymiany MTU,
więc przez pierwsze sekundy MTU=23 i Centr Runr-S obcina 2ACD do 16 B (bez
HR i elapsed), co grozi fałszywym `hr_lost`. Tymczasowy zrzut DIAG
z `ftms_on_notify` istniał tylko lokalnie w worktree tl-z8m.1 (usuniętym);
w repo go nie ma (`grep -rn DIAG components` pusty), więc nie ma czego
usuwać.

- [ ] **Krok 1: Zaimplementuj wymianę MTU**

W `components/ble_ftms_client/ble_ftms_client.c` w bloku `// Forward
declarations` po deklaracji `ftms_on_svc_discovered` dopisz:

```c
static int ftms_on_mtu(uint16_t conn_handle, const struct ble_gatt_error *error,
                       uint16_t mtu, void *arg);
```

Przed `// Discovery timeout — disconnect if stuck in discovery/subscribe`
dopisz:

```c
static void start_service_discovery(uint16_t conn_handle)
{
    int rc = ble_gattc_disc_svc_by_uuid(conn_handle, &FTMS_SVC_UUID.u,
                                        ftms_on_svc_discovered, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "Service discovery failed: %d", rc);
    }
}

// At the default MTU of 23 the treadmill cuts Treadmill Data to 16 bytes (no HR, no elapsed
// time), so the MTU is raised before the 2ACD subscription; discovery goes on even if it fails
static int ftms_on_mtu(uint16_t conn_handle, const struct ble_gatt_error *error,
                       uint16_t mtu, void *arg)
{
    if (error->status == 0) {
        ESP_LOGI(TAG, "MTU %d", mtu);
        if (s_web_log_fn) s_web_log_fn('I', "MTU %d", mtu);
    } else {
        ESP_LOGW(TAG, "MTU exchange failed: %d", error->status);
        if (s_web_log_fn) s_web_log_fn('W', "MTU exchange failed: %d", error->status);
    }
    start_service_discovery(conn_handle);
    return 0;
}
```

W `ftms_gap_event`, w gałęzi `case BLE_GAP_EVENT_CONNECT:` zastąp blok:

```c
            int rc = ble_gattc_disc_svc_by_uuid(s_conn_handle, &FTMS_SVC_UUID.u,
                                                  ftms_on_svc_discovered, NULL);
            if (rc != 0) {
                ESP_LOGE(TAG, "Service discovery failed: %d", rc);
            }
```

blokiem:

```c
            int rc = ble_gattc_exchange_mtu(s_conn_handle, ftms_on_mtu, NULL);
            if (rc != 0) {
                ESP_LOGW(TAG, "MTU exchange not started: %d", rc);
                start_service_discovery(s_conn_handle);
            }
```

`DISCOVERY_TIMEOUT_MS` (10 s, timer startuje przed tym blokiem) obejmuje
też wymianę MTU: brak odpowiedzi bieżni kończy się rozłączeniem jak dziś.

- [ ] **Krok 2: Uruchom, potwierdź build**

```bash
pio run && grep -c 'ble_gattc_exchange_mtu' components/ble_ftms_client/ble_ftms_client.c
```

Oczekiwany output: `[SUCCESS]`, potem `1`, exit 0.

- [ ] **Krok 3: Commit**

```bash
git add components/ble_ftms_client/ble_ftms_client.c && git commit -m "fix: tl-6r7 klient FTMS wymienia MTU przed subskrypcją 2ACD"
```

---

## Task 5: Weryfikacja na urządzeniu

5. USB z nową tablicą zachowuje konfigurację; OTA z tokenem podnosi wersję;
   zły token, trening i ucięty obraz odrzucone; MTU > 23 po połączeniu —
   trafienie: wynik `tools/ota_upload.sh` i `curl` na urządzeniu — reguły:
   brak

**Pliki:** brak nowych/zmienionych — wynik: raport tasku

**Interfejsy:**

- Konsumuje: `tools/ota_upload.sh`, `POST /api/ota`, `GET /api/status`
  (`version`), `GET`/`POST /api/config` (`ota_token_set`, `ota_token`)
  z Task 1-3; wpis `MTU` w `GET /api/log` z Task 4
- Produkuje: raport tasku z wynikami kroków

**Wzorce:**

- `README.md` (sekcja `### Updating over Wi-Fi (OTA)`) - komendy wgrywania.

**Reguły stosowalne:**

- Brak — task tylko uruchamia komendy na urządzeniu, bez zmian w repo.

**Tryb wykonania (rekomendacja):** inline-batch — kroki wymagają urządzenia
przy bieżni i działań użytkownika (USB, trening).

**Wykonawca (rekomendacja):** claude / cheap — komendy i oczekiwane wyniki
podane; użytkownik podłącza USB i włącza trening.

Zmienna `HOST` to adres urządzenia (np. `192.168.4.1` w trybie AP albo
adres w sieci domowej); ustal go z użytkownikiem.

- [ ] **Krok 1: Zapisz konfigurację sprzed zmiany i wgraj przez USB**

Przed wgraniem (urządzenie na starym firmware):

```bash
curl -fsS http://$HOST/api/config > /tmp/tl-6r7-config-before.json && cat /tmp/tl-6r7-config-before.json
```

Użytkownik podłącza USB, potem:

```bash
pio run -t upload
```

Oczekiwany output: `[SUCCESS]`, wgrane bootloader, tablica partycji,
`ota_data_initial.bin` i aplikacja.

- [ ] **Krok 2: Sprawdź, że konfiguracja przetrwała**

```bash
curl -fsS http://$HOST/api/config && curl -fsS http://$HOST/api/status
```

Oczekiwany output: `treadmill_addr`, `wifi_mode`, `wifi_ssid` i limity jak
w `/tmp/tl-6r7-config-before.json`; `"ota_token_set":false`; status ma pole
`version` równe wersji z builda.

- [ ] **Krok 3: OTA wyłączone bez tokenu**

```bash
curl -sS -w ' %{http_code}\n' --data-binary @.pio/build/seeed_xiao_esp32s3/firmware.bin http://$HOST/api/ota
```

Oczekiwany output: `{"error":"ota_disabled"} 403`.

- [ ] **Krok 4: Ustaw token i sprawdź zły token**

Użytkownik wpisuje token w ustawieniach panelu i zapisuje (albo
`curl -fsS -H 'Content-Type: application/json' -d '{"ota_token":"<token>"}' http://$HOST/api/config`).
W tej samej powłoce ustaw zmienną, której używają kroki 5-8:

```bash
export TREADLINK_OTA_TOKEN='<token>'
```

```bash
curl -fsS http://$HOST/api/config && curl -sS -w ' %{http_code}\n' -H 'X-OTA-Token: wrong-token' --data-binary @.pio/build/seeed_xiao_esp32s3/firmware.bin http://$HOST/api/ota
```

Oczekiwany output: `"ota_token_set":true`, brak tokenu w JSON;
`{"error":"invalid_token"} 401`.

- [ ] **Krok 5: Ucięty obraz odrzucony**

```bash
head -c 500000 .pio/build/seeed_xiao_esp32s3/firmware.bin > /tmp/tl-6r7-truncated.bin && curl -sS -w ' %{http_code}\n' -H "X-OTA-Token: $TREADLINK_OTA_TOKEN" --data-binary @/tmp/tl-6r7-truncated.bin http://$HOST/api/ota && curl -fsS http://$HOST/api/status
```

Oczekiwany output: `{"error":"invalid_image"} 400`, urządzenie bez restartu,
`version` bez zmian.

- [ ] **Krok 6: OTA nowego builda**

Firmware z kroku 1 ma wersję z `git describe` bieżącego HEAD, więc nowy build
bez commitu dałby tę samą wersję i `tools/ota_upload.sh` zgłosiłby sukces bez
dowodu. Zbuduj obraz z wymuszoną wersją: ESP-IDF bierze `PROJECT_VER`
z `version.txt` w katalogu projektu, a `pio run -t clean` wymusza ponowną
konfigurację CMake, w której wersja jest liczona. Skopiuj obraz, usuń
`version.txt` i sprawdź, że wersje się różnią:

```bash
echo tl-6r7-ota-new > version.txt && pio run -t clean && pio run && cp .pio/build/seeed_xiao_esp32s3/firmware.bin /tmp/tl-6r7-new.bin && rm version.txt && NEW=$(dd if=/tmp/tl-6r7-new.bin bs=1 skip=48 count=32 2>/dev/null | tr -d '\0') && OLD=$(curl -fsS http://$HOST/api/status | grep -o '"version":"[^"]*"' | cut -d'"' -f4) && echo "image=$NEW device=$OLD" && [ "$NEW" = tl-6r7-ota-new ] && [ "$NEW" != "$OLD" ]
```

Oczekiwany output: `image=tl-6r7-ota-new device=<wersja z kroku 2>`, exit 0.
Exit 1 (wersja obrazu nie `tl-6r7-ota-new` albo równa wersji urządzenia):
przerwij i zapisz w raporcie. Potem:

```bash
tools/ota_upload.sh $HOST /tmp/tl-6r7-new.bin
```

Oczekiwany output: `{"status":"updated","restart":true}`, potem
`Running tl-6r7-ota-new`, exit 0. Konfiguracja (`/api/config`) jak
w kroku 2.

- [ ] **Krok 7: Trening blokuje OTA**

Z użytkownikiem przy bieżni: bieżnia połączona, trening tętna uruchomiony
w panelu.

```bash
curl -sS -w ' %{http_code}\n' -H "X-OTA-Token: $TREADLINK_OTA_TOKEN" --data-binary @/tmp/tl-6r7-new.bin http://$HOST/api/ota
```

Oczekiwany output: `{"error":"workout_active"} 409`, trening trwa dalej.
Bez dostępu do bieżni zapisz w raporcie, że krok pominięto.

- [ ] **Krok 8: Rollback obrazu, który pada przy starcie**

Zbuduj obraz z wersją `tl-6r7-crash`, który pada na początku `app_main`
(`ESP_ERROR_CHECK(ESP_FAIL)` przed potwierdzeniem), skopiuj go, przywróć
`main/main.c`, usuń `version.txt` i przebuduj bieżący kod:

```bash
echo tl-6r7-crash > version.txt && sed -i '/^void app_main(void)$/{n;s/^{$/{ ESP_ERROR_CHECK(ESP_FAIL);/}' main/main.c && grep -q 'ESP_ERROR_CHECK(ESP_FAIL);' main/main.c && pio run -t clean && pio run && cp .pio/build/seeed_xiao_esp32s3/firmware.bin /tmp/tl-6r7-crash.bin && git checkout -- main/main.c && rm version.txt && pio run -t clean && pio run && dd if=/tmp/tl-6r7-crash.bin bs=1 skip=48 count=32 2>/dev/null | tr -d '\0'; echo
```

Oczekiwany output: `[SUCCESS]` obu buildów i na końcu `tl-6r7-crash`;
inna wersja: przerwij i zapisz w raporcie. Potem:

```bash
tools/ota_upload.sh $HOST /tmp/tl-6r7-crash.bin
```

Oczekiwany output: `{"status":"updated","restart":true}`, potem
`Device does not run tl-6r7-crash (reported: tl-6r7-ota-new); boot failed
or rolled back`, exit 1. `git status --short main/main.c version.txt` pusty.

- [ ] **Krok 9: MTU po połączeniu z bieżnią**

Z użytkownikiem przy bieżni (może być razem z krokiem 7): bieżnia włączona,
TreadLink łączy się z nią (panel albo auto-connect). Po połączeniu:

```bash
curl -fsS http://$HOST/api/log | grep -o '"text":"MTU[^"]*"'
```

Oczekiwany output: `"text":"MTU 256"` (albo inna wartość > 23). `MTU exchange
failed` albo brak wpisu: zapisz w raporcie z outputem. Bez dostępu do bieżni
zapisz w raporcie, że krok pominięto.

- [ ] **Krok 10: Zapisz wyniki**

Wynik każdego kroku (zgodny / niezgodny z oczekiwanym, z outputem przy
niezgodności) zapisz w raporcie tasku.
