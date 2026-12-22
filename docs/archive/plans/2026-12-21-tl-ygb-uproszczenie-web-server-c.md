# Uproszczenie web_server.c - plan implementacji (tl-ygb)

<!-- markdownlint-configure-file
{ "MD013": { "code_blocks": false, "tables": false }, "MD029": false }
-->

**Cel:** usunąć z `web_server.c` zdublowany stan i powtórzenia, bez zmiany API
panelu.

**Architektura:** status czyta nazwę i adres bieżni z `settings_get()`, a stan
na żywo to `telemetry_sample_t` z dwiema flagami połączeń; `web_server_start`
rejestruje moduły API z tablicy; odpowiedzi JSON idą przez `http_json_send`;
strona główna przechodzi do `pwa_assets.c`.

**Stack:** C, ESP-IDF `esp_http_server`, cJSON, PlatformIO (`pio run`, `pio test
-e native`).

**Spec:** brak — plan-only z ticketu tl-ygb

**Waga review:** trójka — T1: tak (`/api/simulate` zmienia kod HTTP przy
`no_callback`, trasa używana w `components/web_server/web/index.html:1121`;
`/api/status` po nieudanym zapisie NVS podaje starą bieżnię, czyta ją
`components/web_server/web/index.html:689`); T1z: nie; T2: nie (bez zmian w NVS
i formatach danych)

## Global constraints

- Zachowanie API panelu bez zmian (poza kodem błędu no_callback).
- Build i testy zielone.
- Decyzja użytkownika: /api/status czyta nazwę/adres bieżni z settings_get();
  po nieudanym zapisie NVS panel pokaże starą bieżnię.
- Decyzja użytkownika: weryfikacja `pio run`, `pio test -e native`, potem OTA i
  curl endpointów na urządzeniu.

## Odstępstwa

- **Zerowanie próbki przy rozłączeniu zostaje.** Źródło: ticket tl-ygb, pkt 2
  („usunąć zerowanie w web_server_set_connection_status”). Plan: setter zeruje
  zapisaną próbkę jedną linią przy przejściu z połączonej do rozłączonej
  bieżni; zerowanie przy odczycie też zostaje. Powód: ponowne połączenie
  ustawia flagę przed pierwszą nową próbką (`main/main.c:91`), więc bez
  zerowania `/api/status` pokazałby pomiary sprzed rozłączenia; `/api/simulate`
  publikuje próbkę bez połączonej bieżni (`main/main.c:49`), więc odczyt też
  musi zerować. Constraint: „Zachowanie API panelu bez zmian (poza kodem błędu
  no_callback).” Taski: Task 1.
- **Błąd rejestracji własnych tras przerywa start.** Źródło: ticket tl-ygb,
  pkt 4 (pętla po tabeli `*_register`; ticket wymienia ignorowany wynik
  `control_api_register`). Stan wyjściowy: `web_server.c:226-227` ignoruje
  wynik `http_routes_register` dla własnych tras i `control_api_register`.
  Plan: oba wyniki przerywają start; `main/main.c:125` (`ESP_ERROR_CHECK`)
  zrestartuje wtedy urządzenie zamiast uruchomić serwer bez tras panelu.
  Powód: jednolita pętla z early return; serwer bez `/api/status` i tak nie
  służy panelowi. Constraint: brak. Taski: Task 2.

## File Structure

- `components/web_server/web_server.c` — wystawia publiczne API komponentu dla
  `main`: start serwera, stan na żywo i trasy status/log/simulate; Task 2 dodaje
  tu tablicę modułów, pętlę rejestracji i `register_own_routes`; strona główna
  przechodzi do `pwa_assets.c` (Task 4, pkt 6 ticketu); dalszy podział (start
  serwera vs stan i trasy) poza zakresem ticketu; zależy od: `components/web_server/treadmill_api.h`,
  `components/web_server/pwa_assets.h`
- `components/web_server/treadmill_api.h` — deklaruje rejestrację API
  połączenia z bieżnią; → bez kodu: usunięcie typu callbacku i drugiego
  argumentu; zależy od: brak
- `components/web_server/treadmill_api.c` — obsługuje trasy połączenia z
  bieżnią; → bez kodu: usunięcie wywołania callbacku po zapisie; zależy od:
  `components/web_server/treadmill_api.h`
- `components/web_server/control_api.c` — obsługuje sterowanie bieżnią z
  panelu; → bez kodu: odpowiedzi przez `http_json_send` zamiast ręcznego
  `httpd_resp_sendstr`; zależy od: brak
- `components/web_server/pwa_assets.h` — deklaruje rejestrację osadzonych
  plików panelu; → bez kodu: komentarz dopisuje trasę `/`; zależy od: brak
- `components/web_server/pwa_assets.c` — serwuje osadzone pliki statyczne
  panelu; zależy od: `components/web_server/pwa_assets.h`

---

## Task 1: Status czyta bieżnię z settings, stan na żywo jako próbka telemetrii

**Pliki:**

- Zmodyfikuj: `components/web_server/web_server.c:30-136`
- Zmodyfikuj: `components/web_server/web_server.c:193-207`
- Zmodyfikuj: `components/web_server/web_server.c:226-232`
- Zmodyfikuj: `components/web_server/web_server.c:260-290`
- Zmodyfikuj: `components/web_server/treadmill_api.h:6-11`
- Zmodyfikuj: `components/web_server/treadmill_api.c:11`
- Zmodyfikuj: `components/web_server/treadmill_api.c:73-85`
- Zmodyfikuj: `components/web_server/treadmill_api.c:145-152`

**Interfejsy:**

- Konsumuje: `treadlink_config_t settings_get(void)` z
  `components/settings/include/settings.h` (pola `treadmill_name[32]`,
  `treadmill_addr[18]`); `telemetry_sample_t` z
  `components/treadmill_telemetry/include/treadmill_telemetry.h:24-31`
- Produkuje: `esp_err_t treadmill_api_register(httpd_handle_t server);` w
  `components/web_server/treadmill_api.h` (bez typu `treadmill_saved_cb_t`);
  publiczne API `components/web_server/include/web_server.h` bez zmian

**Wzorce:**

- `components/web_server/config_api.c` — `handler_config_get` bierze
  `settings_get()` do zmiennej lokalnej i z niej buduje JSON w tym samym
  handlerze

**Reguły stosowalne:**

- `zero-martwego-kodu` — znika kopia nazwy/adresu, callback, `memset` i zbędne
  `#include`.
- `jezyki-artefaktow` — zmieniane komentarze po angielsku.

**Tryb wykonania (rekomendacja):** subagent-per-task — samodzielna zmiana stanu
modułu w trzech plikach komponentu.

**Wykonawca (rekomendacja):** claude / standard — wykonawca przepisuje stan
według opisu zachowania, bez gotowego kodu.

Bez TDD: handlery `web_server` zależą od `esp_http_server` i nie mają testów
natywnych (`platformio.ini:22-43` nie linkuje komponentu); weryfikacją jest
build firmware, brak starych nazw i Task 5 na urządzeniu.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- `web_server.c`: zamiast `live_data_t` typ niżej i jedna zmienna statyczna
  `s_live` pod `s_mutex`:

  ```c
  typedef struct {
      telemetry_sample_t sample;
      bool treadmill_connected;
      bool garmin_connected;
  } live_state_t;
  ```

- `snapshot_visible_live_data` zwraca kopię `s_live` pobraną pod mutexem; gdy
  `!treadmill_connected`, zeruje całe `sample` (`= (telemetry_sample_t){0}`),
  także `rsc`. Funkcja stoi przed `handler_status`, a deklaracja zapowiadająca
  znika.
- `handler_status`: `treadlink_config_t config = settings_get();` jako zmienna
  lokalna żyjąca do wywołania `api_json_status` (pola
  `treadmill_name`/`treadmill_addr` wskazują na nią); pomiary z `live.sample`
  (`cadence_spm` z `live.sample.rsc.cadence_spm`), flagi z `live`.
- `web_server_update_data` przepisuje `*sample` i obie flagi pod mutexem.
- `web_server_set_connection_status` pod mutexem: przy przejściu
  `s_live.treadmill_connected` z `true` na `false` zeruje `s_live.sample`
  (`= (telemetry_sample_t){0}`, zamiast sześciu przypisań), potem ustawia obie
  flagi; komentarz nad zerowaniem:

  ```c
  // A reconnect sets the flag before the first new sample, so the old one must not survive
  ```

- `web_server_init` tylko tworzy mutex: bez `memset` (zmienna statyczna jest
  zerowa) i bez odczytu `settings_get()`.
- Usuń `remember_treadmill`; wywołanie rejestracji to
  `treadmill_api_register(server)`.
- `treadmill_api.h`: usuń `treadmill_saved_cb_t` z komentarzem i drugi
  parametr.
- `treadmill_api.c`: usuń `s_on_saved`, jego przypisanie i wywołanie w
  `save_treadmill`; komentarz nad `save_treadmill` brzmi:

  ```c
  // Saved for auto-connect after reboot
  ```

- Usuń `#include`, których plik już nie używa (np. `<string.h>` w
  `web_server.c`, gdy nie ma `strncpy`/`memset`).

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio run &&
  ! grep -q 'remember_treadmill\|treadmill_saved_cb_t\|s_on_saved\|live_data_t' components/web_server/web_server.c components/web_server/treadmill_api.c components/web_server/treadmill_api.h
```

Oczekiwany wynik: kod 0, firmware się buduje, starych nazw nie ma.

- [ ] **Krok 5: Commit**

```bash
git add components/web_server/web_server.c components/web_server/treadmill_api.c components/web_server/treadmill_api.h &&
  git commit -m "tl-ygb: status czyta bieżnię z settings, stan na żywo jako próbka telemetrii"
```

Oczekiwany wynik: kod 0, commit z plikami tasku utworzony.

---

## Task 2: Rejestracja modułów API z tablicy

**Pliki:**

- Zmodyfikuj: `components/web_server/web_server.c:209-258`

**Interfejsy:**

- Konsumuje: `esp_err_t <modul>_register(httpd_handle_t server)` dla
  `control_api`, `treadmill_api`, `workout_api`, `config_api`, `ota_api`,
  `pwa_assets` (nagłówki w `components/web_server/`); `esp_err_t
  http_routes_register(httpd_handle_t server, const httpd_uri_t *const routes[],
  size_t count)` z `components/web_server/http_routes.h`
- Produkuje: `web_server_start` z niezmienioną sygnaturą; pierwszy błąd
  rejestracji przerywa start i wraca do wywołującego

**Wzorce:**

- `components/web_server/pwa_assets.c:69-75` — statyczna tablica `const` i
  liczba pozycji z `sizeof(tablica) / sizeof(tablica[0])`; różnica: pętla
  modułów kończy się na pierwszym błędzie, a `http_routes_register`
  (`components/web_server/http_routes.c:7`) rejestruje dalej po błędzie

**Reguły stosowalne:**

- `funkcja-krotka` — `web_server_start` schodzi poniżej 20 linii po wydzieleniu
  pętli.
- `funkcja-early-return` — pierwszy błąd kończy funkcję od razu.

**Tryb wykonania (rekomendacja):** subagent-per-task — jedna funkcja, izolowana
zmiana.

**Wykonawca (rekomendacja):** claude / cheap — mechaniczna zmiana według wzorca
tablicy tras.

Bez TDD: `web_server_start` wymaga działającego `esp_http_server`, bez testów
natywnych; weryfikacją jest build i log startu w Task 5.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- Własne trasy (`/`, `/api/status`, `/api/log`, `/api/simulate`) rejestruje
  funkcja `static esp_err_t register_own_routes(httpd_handle_t server)` wołająca
  `http_routes_register`; jej wynik, dziś ignorowany, staje się pierwszą pozycją
  tablicy.
- Tablica `static const` par `{ nazwa, funkcja }` w kolejności: własne trasy,
  control, treadmill, workout, config, OTA, PWA. Nazwy w logu: `"Own routes"`,
  `"Control API"`, `"Treadmill API"`, `"Workout API"`, `"Config API"`, `"OTA
  API"`, `"PWA assets"`.
- Pętla woła każdą funkcję; błąd loguje `ESP_LOGE(TAG, "%s registration failed:
  %s", nazwa, esp_err_to_name(err))` i zwraca `err`. Wynik
  `control_api_register`, dziś ignorowany, też przerywa start.
- Po pętli bez zmian: `ESP_LOGI(TAG, "Web server started")`, `event_log('I',
  "TreadLink started")`, `return ESP_OK`. Konfiguracja `httpd_config_t` i
  `httpd_start` bez zmian.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio run &&
  ! grep -q 'registration failed: %s", esp_err_to_name' components/web_server/web_server.c
```

Oczekiwany wynik: kod 0, firmware się buduje, nie ma już osobnych komunikatów z
nazwą modułu wpisaną w format (`grep` szuka starego wzorca `"... registration
failed: %s", esp_err_to_name`).

- [ ] **Krok 5: Commit**

```bash
git add components/web_server/web_server.c &&
  git commit -m "tl-ygb: web_server_start rejestruje moduły API z tablicy"
```

Oczekiwany wynik: kod 0, commit z plikami tasku utworzony.

---

## Task 3: Odpowiedzi JSON przez http_json_send

**Pliki:**

- Zmodyfikuj: `components/web_server/web_server.c:106-175`
- Zmodyfikuj: `components/web_server/control_api.c:21-41`

**Interfejsy:**

- Konsumuje: `esp_err_t http_json_send(httpd_req_t *req, const char *status,
  const char *body)` z `components/web_server/http_json.h`
- Produkuje: odpowiedzi HTTP opisane w Kroku 3; zmiany kontraktu: status
  `500` przy `no_callback` oraz `GET /api/log?after=` z wartością ponad
  `UINT32_MAX` zwraca `[]` (`strtoul` daje `ULONG_MAX`; `atoi` miał tu
  zachowanie niezdefiniowane) — zamiana parsera to pkt 6 ticketu, panel
  wysyła tylko `id` z logu (`components/web_server/web/index.html:706`)

**Wzorce:**

- `components/web_server/treadmill_api.c:13-25` — `handler_scan` zwraca wynik
  `http_json_send` ze statusem i stałym ciałem

**Reguły stosowalne:**

- Brak — po sprawdzeniu reguł bazowych zmiana podmienia wywołania bez nowych
  nazw i funkcji.

**Tryb wykonania (rekomendacja):** subagent-per-task — izolowana zmiana dwóch
handlerów i parsera parametru.

**Wykonawca (rekomendacja):** claude / cheap — mechaniczna podmiana według
wzorca.

Bez TDD: handlery zależą od `esp_http_server`, bez testów natywnych; weryfikacją
jest build, brak `httpd_resp_sendstr` i curl w Task 5.

- [ ] **Krok 3: Zaimplementuj minimalnie**

Odpowiedzi (status i ciało dosłownie):

| Handler            | Warunek                    | Status                        | Ciało                                                                 |
| ------------------ | -------------------------- | ----------------------------- | --------------------------------------------------------------------- |
| `handler_simulate` | brak callbacku             | `"500 Internal Server Error"` | `{"error":"no_callback"}`                                             |
| `handler_simulate` | po wywołaniu callbacku     | `"200 OK"`                    | `{"status":"ok"}`                                                     |
| `handler_control`  | `!ftms_cmd_has_control()`  | `"200 OK"`                    | `{"error":"no_control","msg":"Treadmill control not available"}`      |
| `handler_control`  | akcja `ESP_OK`             | `"200 OK"`                    | `{"status":"ok"}`                                                     |
| `handler_control`  | akcja z błędem             | `"200 OK"`                    | `{"error":"command_failed"}`                                          |

- Handler zwraca wynik `http_json_send`; `cJSON_Delete(json)` zostaje przed
  wysłaniem, jak dziś.
- `handler_log`: `after_id = (uint32_t)strtoul(val, NULL, 10);` zamiast `atoi`;
  dodaj `#include <stdlib.h>`, jeśli plik go nie ma. Reszta handlera bez zmian.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio run &&
  ! grep -q 'httpd_resp_sendstr(\|atoi(' components/web_server/web_server.c components/web_server/control_api.c
```

Oczekiwany wynik: kod 0, firmware się buduje, ręcznych odpowiedzi i `atoi` nie
ma.

- [ ] **Krok 5: Commit**

```bash
git add components/web_server/web_server.c components/web_server/control_api.c &&
  git commit -m "tl-ygb: odpowiedzi simulate i control przez http_json_send"
```

Oczekiwany wynik: kod 0, commit z plikami tasku utworzony.

---

## Task 4: Strona główna w pwa_assets

**Pliki:**

- Zmodyfikuj: `components/web_server/web_server.c:27-59`
- Zmodyfikuj: `components/web_server/web_server.c:182-185`
- Zmodyfikuj: `components/web_server/pwa_assets.c:1-75`
- Zmodyfikuj: `components/web_server/pwa_assets.h:5-8`

**Interfejsy:**

- Konsumuje: symbole `_binary_index_html_gz_start` /
  `_binary_index_html_gz_end` (`components/web_server/CMakeLists.txt:10`);
  `esp_err_t pwa_assets_register(httpd_handle_t server)` z
  `components/web_server/pwa_assets.h`
- Produkuje: trasa `GET /` rejestrowana przez `pwa_assets_register`;
  `web_server.c` nie ma własnej trasy `/`

**Wzorce:**

- `components/web_server/pwa_assets.c` — `pwa_asset_t` w `user_ctx` trasy i
  wspólny `handler_asset` z logowaniem błędu nagłówka

**Reguły stosowalne:**

- `zero-martwego-kodu` — `handler_index` i `uri_index` znikają z
  `web_server.c`.
- `komentarz-dlaczego` — komentarz przy cache mówi, dlaczego strona ma
  `no-cache`, a ikony dzień.

**Tryb wykonania (rekomendacja):** subagent-per-task — izolowane przeniesienie
jednej trasy.

**Wykonawca (rekomendacja):** claude / standard — rozszerzenie struktury i
handlera według opisu, bez gotowego kodu.

Bez TDD: handler zależy od `esp_http_server`, bez testów natywnych; weryfikacją
jest build i nagłówki `curl -D -` w Task 5.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- `pwa_asset_t` dostaje pola:

  ```c
  const char *cache_control;
  const char *content_encoding; // NULL: sent as is
  ```

- Istniejące zasoby: `cache_control = "max-age=86400"`,
  `content_encoding = NULL`; nad ich definicje przenosi się komentarz:

  ```c
  // The files change only with a firmware update, so a day of caching costs nothing
  ```

- Nowy zasób strony: `index_html_gz_start`/`index_html_gz_end`, `"text/html"`,
  `cache_control = "no-cache"`, `content_encoding = "gzip"`, z komentarzem:

  ```c
  // The panel must load the page of newly flashed firmware at once
  ```

- `handler_asset` ustawia kolejno: typ, `Content-Encoding` tylko przy
  `content_encoding != NULL`, `Cache-Control` z pola; błąd każdego nagłówka
  loguje jak dziś (`"%s: setting <nagłówek> failed: %s"`) i zwraca błąd.
- Trasa `uri_index` (`.uri = "/"`, `HTTP_GET`, `handler_asset`, `user_ctx`
  zasobu strony) jest pierwsza w tablicy `pwa_assets_register`.
- `web_server.c`: usuń deklaracje `index_html_gz_*`, `handler_index`,
  `uri_index` i jego pozycję w tablicy własnych tras.
- `pwa_assets.h`: komentarz nad `pwa_assets_register` brzmi:

  ```c
  // Embedded panel files: GET / (panel page), /manifest.webmanifest, /icon-192.png,
  // /icon-512.png (app install), /favicon.svg, /favicon.ico (browser tab)
  ```

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio run &&
  ! grep -q 'index_html_gz\|handler_index' components/web_server/web_server.c
```

Oczekiwany wynik: kod 0, firmware się buduje, strona nie jest już obsługiwana w
`web_server.c`.

- [ ] **Krok 5: Commit**

```bash
git add components/web_server/web_server.c components/web_server/pwa_assets.c components/web_server/pwa_assets.h &&
  git commit -m "tl-ygb: strona główna serwowana przez pwa_assets"
```

Oczekiwany wynik: kod 0, commit z plikami tasku utworzony.

---

## Task 5: Weryfikacja na urządzeniu

**Pliki:**

- Zmodyfikuj: `components/web_server/web_server.c`
- Zmodyfikuj: `components/web_server/treadmill_api.c`
- Zmodyfikuj: `components/web_server/treadmill_api.h`
- Zmodyfikuj: `components/web_server/control_api.c`
- Zmodyfikuj: `components/web_server/pwa_assets.c`
- Zmodyfikuj: `components/web_server/pwa_assets.h`

Pliki zmieniasz tylko przy defekcie z Kroku 0 lub 4; wynik tasku to raport w
notatce ticketu.

**Interfejsy:**

- Konsumuje: firmware z Tasków 1-4; `tools/flash/wifi.sh [host]`; urządzenie
  pod `tread.local`
- Produkuje: raport porównania odpowiedzi przed i po wgraniu, dopisany do
  ticketu (Krok 5)

**Wzorce:**

- `skills/flash-firmware/SKILL.md` — wgranie przez Wi-Fi i odczyt wyniku
  `Running <wersja>`

**Reguły stosowalne:**

- `zero-martwego-kodu` — poprawka defektu nie zostawia nieużywanego kodu.
- `funkcja-early-return` — błąd w poprawianej funkcji kończy ją od razu.
- `jezyki-artefaktow` — komentarze w kodzie po angielsku.

**Tryb wykonania (rekomendacja):** inline-batch — wymaga urządzenia w sieci i
ewentualnie użytkownika (token, wyłączony trening).

**Wykonawca (rekomendacja):** claude / cheap — komendy i oczekiwane wyniki
podane w krokach.

Bezpieczeństwo: `/api/control` dostaje tylko nieznaną akcję `noop`, która nie
wysyła komendy do bieżni; `/api/simulate` tylko prędkość 0.

- [ ] **Krok 0: Zbuduj i przetestuj końcowy firmware**

```bash
pio run && pio test -e native
```

Oczekiwany wynik: kod 0 obu komend — firmware się buduje, testy natywne
przechodzą. Inny kod to defekt (patrz „Defekt” niżej); bez kodu 0 nie wgrywaj.

- [ ] **Krok 1: Zapisz odpowiedzi starego firmware**

Przed pierwszym wgraniem, na działającej wersji z `main`. Pomiń krok, gdy
`/tmp/tl-ygb/before` ma już komplet plików z tej wersji (powrót po defekcie).

```bash
mkdir -p /tmp/tl-ygb/before &&
  curl -fsS -D /tmp/tl-ygb/before/index.h -o /dev/null http://tread.local/ &&
  curl -fsS -D /tmp/tl-ygb/before/icon.h -o /dev/null http://tread.local/icon-192.png &&
  curl -fsS -D /tmp/tl-ygb/before/status.h -o /tmp/tl-ygb/before/status.json http://tread.local/api/status &&
  curl -fsS -D /tmp/tl-ygb/before/log.h -o /tmp/tl-ygb/before/log.json 'http://tread.local/api/log?after=0' &&
  curl -fsS -D /tmp/tl-ygb/before/sim.h -o /tmp/tl-ygb/before/sim.json -X POST -H 'Content-Type: application/json' -d '{"speed_kmh":0,"incline_pct":0}' http://tread.local/api/simulate &&
  curl -fsS -D /tmp/tl-ygb/before/ctrl-pre.h -o /tmp/tl-ygb/before/ctrl-pre.json http://tread.local/api/status &&
  curl -fsS -D /tmp/tl-ygb/before/ctrl.h -o /tmp/tl-ygb/before/ctrl.json -X POST -H 'Content-Type: application/json' -d '{"action":"noop"}' http://tread.local/api/control &&
  curl -fsS -D /tmp/tl-ygb/before/ctrl-post.h -o /tmp/tl-ygb/before/ctrl-post.json http://tread.local/api/status
```

Oczekiwany wynik: kod 0 — `-f` przerywa przy HTTP 4xx/5xx, więc każda trasa
starego firmware istnieje i odpowiedziała; kod 200 sprawdza Krok 4
(`simulate` ma callback z `main/main.c:122`, stąd `{"status":"ok"}`;
`control` zawsze HTTP 200). Kod
6/7 (brak hosta lub połączenia) to środowisko: zapytaj użytkownika o adres
urządzenia.

- [ ] **Krok 2: Wgraj firmware**

```bash
tools/flash/wifi.sh tread.local
```

Oczekiwany wynik: kod 0 i linia `Running <wersja>`, gdzie `<wersja>` to
wersja zbudowanego obrazu (`VERSION` z sufiksem commita według
`cmake/project_version.cmake`, inna niż na `main`) i różni się od `version` w
`/tmp/tl-ygb/before/status.json`; inne wyniki obsłuż według
`skills/flash-firmware/SKILL.md`.

- [ ] **Krok 3: Zapisz odpowiedzi nowego firmware**

Za każdym razem w świeżym katalogu, bez `-f` i bez `&&` między trasami: każda
odpowiedź, także 4xx/5xx, trafia do `<nazwa>.h` (nagłówki z kodem HTTP) i
`<nazwa>.json` (ciało), a ocenia ją Krok 4.

```bash
d=/tmp/tl-ygb/after; rm -rf $d && mkdir -p $d || exit 1; rc=0
get() { n=$1; shift; curl -sS -D $d/$n.h -o $d/$n.json "$@" || rc=1; }
get index http://tread.local/
get icon http://tread.local/icon-192.png
get status http://tread.local/api/status
get log 'http://tread.local/api/log?after=0'
get sim -X POST -H 'Content-Type: application/json' -d '{"speed_kmh":0,"incline_pct":0}' http://tread.local/api/simulate
get ctrl-pre http://tread.local/api/status
get ctrl -X POST -H 'Content-Type: application/json' -d '{"action":"noop"}' http://tread.local/api/control
get ctrl-post http://tread.local/api/status
get log-max 'http://tread.local/api/log?after=4294967296'
if prev=$(jq -e '.[-2].id | numbers' $d/log.json); then get log-after "http://tread.local/api/log?after=$prev"; fi
[ $rc -eq 0 ]
```

Oczekiwany wynik: kod 0 — każde żądanie dostało odpowiedź HTTP. Inny kod to
błąd połączenia (curl bez odpowiedzi): zapytaj użytkownika, nie zmieniaj kodu.

- [ ] **Krok 4: Porównaj**

Każdy plik `before/<nazwa>.h` z Kroku 1 i `after/<nazwa>.h` z Kroku 3 ma
`HTTP/1.1 200`; każdy `after/<nazwa>.json` poza `index` i `icon` to poprawny
JSON. Warunki niżej ocenia `after`; niespełniony warunek tylko w `before` to
cecha starego firmware: zapisz go w raporcie, nie jest defektem ani blokadą.
Dalej porównaj `before` i `after`:

- `index.h`: oba mają `Content-Type: text/html`, `Content-Encoding: gzip`,
  `Cache-Control: no-cache`.
- `icon.h`: oba mają `Content-Type: image/png`, `Cache-Control: max-age=86400`.
- `status.json`: te same klucze; `treadmill_name` i `treadmill_addr` takie
  same (konfiguracji nie zmieniasz między odczytami); `version` w `after`
  równa `<wersja>` z Kroku 2. Pomiary mogą być równe albo różne; przy
  `treadmill_connected: false` wszystkie są `0`.
- `log.json`: tablica wpisów z liczbowym `id`, w `after` jest `TreadLink
  started`. Filtr: `log-after.json` istnieje, jest tablicą, każdy wpis ma
  `id` większe od przedostatniego `id` z `after/log.json` i jest wśród nich
  ostatni wpis (próg odtwarzasz z pliku, więc krok działa w nowej powłoce):

  ```bash
  a=/tmp/tl-ygb/after; prev=$(jq -e '.[-2].id | numbers' $a/log.json) && last=$(jq -e '.[-1].id' $a/log.json) && jq -e --argjson p "$prev" --argjson l "$last" 'type=="array" and all(.[]; (.id|type)=="number" and .id > $p) and any(.[]; .id == $l)' $a/log-after.json
  ```

  Kod 0 zalicza. Log z mniej niż dwoma wpisami: powtórz Krok 3 po minucie;
  nadal mniej — sama próba filtra „niezweryfikowana” w raporcie, nie defekt.
  Niezależnie od długości logu `log-max.json` to dokładnie `[]`: `strtoul`
  przy przepełnieniu daje `ULONG_MAX`, a filtr pomija `id <= after_id`.
- `sim.h`/`sim.json`: w obu `{"status":"ok"}`, bo `main` zawsze ustawia
  callback (`main/main.c:122`); gałąź `no_callback` (HTTP 500) nie jest
  osiągalna na urządzeniu.
- `ctrl.json`: próba to trzy żądania `ctrl-pre`, `ctrl`, `ctrl-post`. W
  każdej próbie wszystkie trzy mają `HTTP/1.1 200`, pole `control` w
  `ctrl-pre.json` i `ctrl-post.json` ma wartość `unsupported`, `requesting`,
  `granted` albo `denied`, a `ctrl.json` to dokładnie `{"status":"ok"}` albo
  `{"error":"no_control","msg":"Treadmill control not available"}`;
  inaczej defekt. Baza `before` kończy się na tych warunkach; zgodność
  stanu i powtórki dotyczą tylko `after`. Próba zgodna: obie wartości
  `control` równe, a ciało im odpowiada
  (`granted` → `{"status":"ok"}`, inna → `no_control`); zgodna próba zalicza
  punkt. Niezgodna (stan zmienił się wokół POST): powtórz do 3 razy w tej samej
  powłoce co Krok 3 (`get` z jego bloku), każdą w świeżym katalogu:

  ```bash
  d=/tmp/tl-ygb/after/retry1; rm -rf $d && mkdir -p $d && rc=0 && get ctrl-pre http://tread.local/api/status && get ctrl -X POST -H 'Content-Type: application/json' -d '{"action":"noop"}' http://tread.local/api/control && get ctrl-post http://tread.local/api/status && [ $rc -eq 0 ]
  ```

  (`retry2`, `retry3` analogicznie). Gdy żadna z 4 prób nie jest zgodna: przy
  równych wartościach i tym samym niezgodnym ciele we wszystkich — defekt;
  inaczej wynik „niestabilny stan sterowania”, nie defekt — przejdź do Kroku 5
  i podaj go w raporcie. Różne stany przed i po wgraniu nie są defektem.

Oczekiwany wynik: każdy punkt spełniony, „niestabilny” albo „niezweryfikowany”.

**Defekt** (niespełniony punkt Kroku 0 lub 4, który nie wynika z sieci ani
stanu bieżni): napraw go w plikach z sekcji „Pliki”, zacommituj jako
`fix: tl-ygb <opis>` (kod 0, commit utworzony; inny kod: popraw przyczynę i
ponów commit) i wróć do Kroku 0 (Krok 1 pomija zapisaną bazę). Błąd
sieci lub niedostępne urządzenie: zapytaj użytkownika, nie zmieniaj kodu.

- [ ] **Krok 5: Zapisz raport**

```bash
bd update tl-ygb --append-notes "<raport>"
```

`<raport>`: wersja przed i po, wynik (OK/FAIL/niestabilny/niezweryfikowany)
każdego punktu Kroku 4 z rozbieżnością, jeśli była, oraz commity `fix:`,
jeśli powstały. Ten sam raport podaj w odpowiedzi tasku.

Oczekiwany wynik: kod 0, notatka dopisana do ticketu.
