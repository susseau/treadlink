# Wskaźnik Wi-Fi w panelu - plan implementacji (tl-38a)

<!-- markdownlint-configure-file
{ "MD013": { "code_blocks": false, "tables": false }, "MD029": false }
-->

**Cel:** panel WWW pokazuje w karcie połączeń stan Wi-Fi urządzenia, także
powrót do AP „TreadLink” po nieudanym połączeniu z siecią domową.

**Architektura:** `wifi_manager` oddaje stan Wi-Fi jako enum z nazwą tekstową
i SSID sieci STA. `web_server` wkłada je do `api_status_t`, a `api_json`
serializuje jako `wifi_state` i `wifi_ssid` w `/api/status`. Panel rysuje
wiersz WiFi z kropką i tekstem dla czterech stanów. Sterowanie bieżnią wychodzi
z `web_server.c` do `control_api.c` przed zmianą.

**Stack:** C11, ESP-IDF 5 (esp_http_server, cJSON), PlatformIO, Unity
(`pio test -e native`), HTML/JS panelu bez testów.

**Spec:** brak — plan-only z ticketu tl-38a

**Waga review:** solo — T1: nie (`git grep api/status`: poza plikami planu
tylko `tools/flash/ota_upload.sh` i `skills/flash-firmware/SKILL.md`, czytają
`version`, nowe pola ich nie dotyczą; trasy `/api/control*` bez zmian;
`main/main.c:130` `ESP_ERROR_CHECK(web_server_start())` bez zmiany, bo błąd
rejestracji tras sterowania dalej tylko trafia do logu, a start trwa); T1z:
nie (pola `/api/status` tylko dochodzą); T2: nie (NVS i ustawienia bez zmian)

## Global constraints

- `/api/status` zwraca stan Wi-Fi i SSID.
- Panel pokazuje wiersz WiFi w karcie połączeń, 4 stany:
  - tryb AP → szara kropka, „TreadLink AP”;
  - STA z IP → zielona, „Connected to `<SSID>`”;
  - STA bez IP przed upływem 30 s → żółta, „Connecting to `<SSID>`…”;
  - AP z powrotu → żółta, „No connection to `<SSID>` — TreadLink AP on”.
- Test native pokrywa serializację stanu.
- README opisuje wiersz.
- Render sprawdzony na urządzeniu po OTA w 2 stanach: „Connected to `<SSID>`”
  i AP z powrotu (panel pod 192.168.4.1).

## File Structure

- `components/wifi_manager/include/wifi_manager.h` — interfejs sieci Wi-Fi
  urządzenia; zależy od: brak
- `components/wifi_manager/wifi_manager.c` — uruchamia sieć Wi-Fi urządzenia
  według ustawień; ponad progiem: 350 linii → jeden moduł: interfejs to kilka
  funkcji, a implementacja ukrywa esp_wifi, esp_netif, timery powrotu do AP i
  mDNS, więc podział rozlałby wspólny stan (`s_ap_mode`, `s_ap_fallback`) na
  pliki; zależy od: `components/wifi_manager/include/wifi_manager.h`
- `components/api_json/include/api_json.h` — kontrakt JSON API panelu; zależy
  od: brak
- `components/api_json/api_json.c` — tłumaczy dane urządzenia na JSON API
  panelu; ponad progiem: 276 linii → jeden moduł: serializacja i odczyt
  ustawień zmieniają się razem przy każdym nowym polu, interfejs to 8 funkcji
  nad cJSON; zależy od: `components/api_json/include/api_json.h`
- `test/test_api_json/test_main.c` — dowodzi kształtu JSON API panelu; ponad
  progiem: 499 linii → jeden moduł: jeden zestaw Unity dla jednego interfejsu
  `api_json`, przypadki dopisuje się obok wzorca; zależy od:
  `components/api_json/include/api_json.h`, `components/api_json/api_json.c`
- `components/web_server/control_api.h` (nowy) — kontrakt rejestracji tras
  sterowania bieżnią; zależy od: brak
- `components/web_server/control_api.c` (nowy) — obsługuje sterowanie bieżnią
  z panelu; zależy od: `components/web_server/control_api.h`,
  `components/api_json/include/api_json.h`
- `components/web_server/web_server.c` — serwuje panel z bieżącym stanem
  urządzenia; ponad progiem: 365 linii → podział: Task 1; druga
  odpowiedzialność: sterowanie bieżnią → podział: Task 1; zależy od:
  `components/web_server/control_api.h`,
  `components/wifi_manager/include/wifi_manager.h`,
  `components/api_json/include/api_json.h`
- `components/web_server/CMakeLists.txt` — deklaruje źródła i zależności
  komponentu → bez kodu: nowy plik w `SRCS`, `wifi_manager` w `REQUIRES`;
  zależy od: `components/web_server/control_api.c`
- `components/web_server/web/index.html` — panel WWW urządzenia; ponad
  progiem: 1116 linii → jeden moduł: jedna strona wbudowana w firmware jako
  jeden plik gzip, wiersz dochodzi do istniejącej karty; podział strony poza
  zakresem ticketu; zależy od: `components/api_json/api_json.c`
- `README.md` — opisuje panel i Wi-Fi dla użytkownika; zależy od: brak

---

## Task 1: Panel pokazuje wiersz WiFi ze stanem z `/api/status`

**Pliki:**

- Utwórz: `components/web_server/control_api.h`
- Utwórz: `components/web_server/control_api.c`
- Zmodyfikuj: `components/web_server/web_server.c:25-26,64-85,137-212,254-273,305-308`
- Zmodyfikuj: `components/web_server/CMakeLists.txt:2-5`
- Zmodyfikuj: `components/wifi_manager/include/wifi_manager.h:15`
- Zmodyfikuj: `components/wifi_manager/wifi_manager.c:300-350`
- Zmodyfikuj: `components/api_json/include/api_json.h:15-31`
- Zmodyfikuj: `components/api_json/api_json.c:133-140`
- Zmodyfikuj: `components/web_server/web/index.html:16-19,132-143,540-555`
- Zmodyfikuj: `README.md:141-148`
- Test: `test/test_api_json/test_main.c`

**Interfejsy:**

- Produkuje (`components/web_server/control_api.h`):
  `esp_err_t control_api_register(httpd_handle_t server);` — rejestruje
  `POST /api/control` i `GET /api/control/status`; zwraca wynik
  `http_routes_register` (pierwszy błąd). Reakcję na błąd wybiera wywołujący.
- Produkuje (`components/wifi_manager/include/wifi_manager.h`):
  - `typedef enum { … } wifi_state_t;` z wartościami w tej kolejności:
    `WIFI_STATE_AP`, `WIFI_STATE_CONNECTING`, `WIFI_STATE_CONNECTED`,
    `WIFI_STATE_AP_FALLBACK`.
  - `wifi_state_t wifi_manager_state(void);`
  - `const char *wifi_state_name(wifi_state_t state);` — `"ap"`,
    `"connecting"`, `"connected"`, `"ap_fallback"`; łańcuch statyczny.
  - `const char *wifi_manager_sta_ssid(void);` — SSID sieci STA z ustawień
    przy starcie, `""` w trybie AP; nigdy `NULL`.
- Produkuje (`components/api_json/include/api_json.h`): pola
  `const char *wifi_state;` i `const char *wifi_ssid;` na końcu `api_status_t`;
  `api_json_status` dopisuje je po `reconnect_attempts` jako klucze
  `"wifi_state"` i `"wifi_ssid"`, przed `"workout"`.
- Produkuje (`/api/status`): klucze `wifi_state` (`"ap"`, `"connecting"`,
  `"connected"`, `"ap_fallback"`) i `wifi_ssid` (string, `""` w trybie AP);
  Task 2 czyta je na urządzeniu.

**Wzorce:**

- `components/web_server/treadmill_api.c` i `treadmill_api.h` — plik tras
  z tabelą `httpd_uri_t`, rejestracja przez `http_routes_register`, nagłówek
  w katalogu komponentu (nie `include/`).
- `components/workout/include/workout.h:91` — `workout_state_name` jako
  mapowanie enuma na nazwę dla JSON.
- `test/test_api_json/test_main.c:92-106` — porównanie całego JSON literałem;
  `test/test_api_json/test_main.c:108-118` — przypadek z `base_status()`
  i `print_and_parse`.
- `components/web_server/web/index.html:540-555` — `renderConnectionStatus`:
  klasa kropki `conn-dot on|off`, tekst w `conn-status`.
- `components/web_server/web/index.html:85` — `.wk-state.warn` w kolorze
  `var(--yellow)`.

**Reguły stosowalne:**

- `kaizen-refaktor-osobno` — przeniesienie sterowania bieżnią idzie osobnym
  commitem `refactor:` bez zmiany zachowania, przed zmianą funkcjonalną.
- `kaizen-boy-scout` — `web_server.c` traci drugą odpowiedzialność
  (sterowanie bieżnią), zanim dostanie nowe pola.
- `tdd-test-najpierw` — test serializacji pól Wi-Fi pada przed zmianą
  `api_json`.
- `pokayoke-bledy-niemozliwe` — stan Wi-Fi to jeden enum, nie kilka booli,
  więc sprzeczna kombinacja nie istnieje.
- `standard-wzorce-repo` — wiersz WiFi powtarza układ wierszy Treadmill
  i Garmin Watch (`conn-row`, `conn-dot`, `conn-label`, `conn-status`).

**Tryb wykonania (rekomendacja):** subagent-per-task — kod C ze wzorcami
w repo i testem native, panel według wzorca.

**Wykonawca (rekomendacja):** claude / standard — kod według przypadków
i wzorców repo, bez nowego algorytmu.

- [ ] **Krok 1: Wydziel sterowanie bieżnią (commit `refactor:`)**

Przenieś bez zmiany zachowania z `web_server.c` do `control_api.c`:
`MIN_INCLINE_PCT`, `MAX_INCLINE_PCT` (linie 25-26), `handler_control`,
`run_control_action`, `set_limited_speed`, `set_limited_incline`,
`handler_control_status` (linie 137-212), definicje `uri_control`
i `uri_control_status` (linie 265-273). Usuń `&uri_control`
i `&uri_control_status` z tablicy `routes` w `web_server_start`. Zaraz po
`http_routes_register(server, routes, …)` (linia 308), przed
`treadmill_api_register`, wywołaj `control_api_register(server)`; jego błąd
zaloguj `ESP_LOGE(TAG, "Control API registration failed: %s", …)` i kontynuuj
start bez `return`, jak dziś przy zignorowanym wyniku `http_routes_register`.
`web_server_start` nie zwraca nowego błędu, więc `main/main.c:130` zachowuje
się jak przed zmianą. Dopisz `"control_api.c"` do `SRCS` w `CMakeLists.txt`.
Include'y `ftms_cmd.h` i `speed_limits.h` usuń z `web_server.c`, jeśli nic
poza przeniesionym kodem ich nie używa.

`web_server.c` nie ma testów native; dowodem przeniesienia jest build tu
i odpowiedź `GET /api/control/status` na urządzeniu w Task 2.

```bash
pio run -e seeed_xiao_esp32s3 && pio test -e native
```

Oczekiwany wynik: kod 0, firmware buduje się z nowym plikiem, testy native
zielone jak przed przeniesieniem.

```bash
git add components/web_server/control_api.h components/web_server/control_api.c components/web_server/web_server.c components/web_server/CMakeLists.txt
git commit -m "refactor: tl-38a sterowanie bieżnią w control_api"
```

- [ ] **Krok 2: Napisz failing test**

Plik `test/test_api_json/test_main.c`; `base_status()` dostaje
`.wifi_state = "connected"` i `.wifi_ssid = "Home"`. Przypadki:

- `test_status_keeps_panel_keys` — wejście: `base_status()`; wynik: dotychczasowy
  literał z `,"wifi_state":"connected","wifi_ssid":"Home"` po
  `"reconnect_attempts":0`, przed `,"workout":`.
- `test_status_reports_connecting_with_ssid` — wejście: `base_status()`
  z `.wifi_state = "connecting"`; wynik po `print_and_parse`: `wifi_state`
  i `wifi_ssid` to stringi (`cJSON_IsString`) równe `"connecting"` i `"Home"`.
- `test_status_reports_ap_fallback_with_ssid` — wejście: `base_status()`
  z `.wifi_state = "ap_fallback"`, `.wifi_ssid = "Pix"`; wynik po
  `print_and_parse`: stringi `wifi_state` == `"ap_fallback"`,
  `wifi_ssid` == `"Pix"`.
- `test_status_reports_ap_with_empty_ssid` — wejście: `base_status()`
  z `.wifi_state = "ap"`, `.wifi_ssid = ""`; wynik po `print_and_parse`:
  stringi `wifi_state` == `"ap"`, `wifi_ssid` == `""`.

Nowe testy zarejestruj `RUN_TEST` w `main` testu, po
`test_status_keeps_panel_keys`. Gdy literał nie mieści się w `PRINTED_MAX`
(512), podnieś stałą do 1024.

- [ ] **Krok 3: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_api_json
```

Oczekiwany wynik: kod niezerowy, bo kompilacja testu pada na nieznanych polach
`wifi_state` i `wifi_ssid` w `api_status_t`.

- [ ] **Krok 4: Zaimplementuj minimalnie**

- `api_json`: dwa pola na końcu `api_status_t`; `add_connection_fields`
  dopisuje je `cJSON_AddStringToObject` po `reconnect_attempts`.
- `wifi_manager_state()` sprawdza w kolejności: `s_ap_fallback` →
  `WIFI_STATE_AP_FALLBACK` (także po nieudanym starcie STA, gdy `s_ap_mode`
  też jest prawdą), `s_ap_mode` → `WIFI_STATE_AP`, `s_sta_connected` →
  `WIFI_STATE_CONNECTED`, inaczej `WIFI_STATE_CONNECTING`.
- SSID zapisz do `s_sta_ssid` na początku `start_sta_with_task`, przed
  `start_sta`, i usuń zapis z `start_sta_task`; dziś nieudany start STA
  zostawia `s_sta_ssid` pusty, a panel pokazałby „No connection to  — …”.
- `wifi_state_name` z nieznaną wartością zwraca `"ap"`.
- `handler_status` ustawia `.wifi_state = wifi_state_name(wifi_manager_state())`
  i `.wifi_ssid = wifi_manager_sta_ssid()`.
- `wifi_manager` dopisz do `REQUIRES` w `components/web_server/CMakeLists.txt`.

- [ ] **Krok 5: Uruchom, potwierdź pass**

```bash
pio test -e native -f test_api_json && pio run -e seeed_xiao_esp32s3
```

Oczekiwany wynik: kod 0, przechodzą przypadki z Kroku 2, a firmware buduje się
z `wifi_manager` w `web_server`.

- [ ] **Krok 6: Dodaj wiersz WiFi w panelu**

Bez testu JS: panel nie ma testów JS, a użytkownik wybrał sprawdzenie renderu
na urządzeniu (Task 2) zamiast podglądu z atrapą JSON.

- CSS obok `.conn-dot.on`/`.conn-dot.off`: `.conn-dot.warn` z tłem
  `var(--yellow)` i `.conn-dot.idle` z tłem `var(--text-sec)`.
- Trzeci `conn-row` w karcie połączeń, pod Garmin Watch: kropka
  `class="conn-dot idle" id="dot-wifi"`, etykieta `WiFi`, status
  `id="st-wifi"` z tekstem `--`. Ten stan widać przed pierwszym poprawnym
  odczytem `/api/status`; po błędzie pobrania `poll()` wraca przed renderem,
  więc wiersz zostaje z ostatnim stanem, jak Treadmill i Garmin Watch.
- Na końcu `renderConnectionStatus(d)` ustaw kropkę i tekst
  (`<SSID>` to `d.wifi_ssid`, tekst przez `textContent`):

| `d.wifi_state` | Klasa kropki    | Tekst `st-wifi`                                  |
| -------------- | --------------- | ------------------------------------------------ |
| `ap`           | `conn-dot idle` | `TreadLink AP`                                   |
| `connected`    | `conn-dot on`   | `Connected to <SSID>`                            |
| `connecting`   | `conn-dot warn` | `Connecting to <SSID>\u2026`                     |
| `ap_fallback`  | `conn-dot warn` | `No connection to <SSID> \u2014 TreadLink AP on` |

- Wartość spoza tabeli (np. stary firmware bez pola) traktuj jak `ap`.

- [ ] **Krok 7: Opisz wiersz w README**

Po akapicie „If the device gets no IP from your home WiFi for 30 seconds…”
dopisz akapit:

```markdown
The **WiFi** row in the panel's connection card shows the network state:
grey "TreadLink AP" in AP mode, green "Connected to" your network, yellow
"Connecting to" your network while waiting for an IP, and yellow "No
connection to … — TreadLink AP on" once the fallback AP is up.
```

- [ ] **Krok 8: Uruchom weryfikację**

```bash
pio run -e seeed_xiao_esp32s3 && grep -q 'id="st-wifi"' components/web_server/web/index.html && grep -q 'ap_fallback' components/web_server/web/index.html && bunx markdownlint-cli2 README.md
```

Oczekiwany wynik: kod 0 — panel spakowany do firmware, wiersz i obsługa
`ap_fallback` w panelu, README bez błędów lint. Render sprawdza Task 2.

- [ ] **Krok 9: Commit**

```bash
git add components/wifi_manager/include/wifi_manager.h components/wifi_manager/wifi_manager.c components/api_json/include/api_json.h components/api_json/api_json.c components/web_server/web_server.c components/web_server/CMakeLists.txt components/web_server/web/index.html README.md test/test_api_json/test_main.c
git commit -m "tl-38a: panel pokazuje wiersz WiFi ze stanem z /api/status"
```

## Task 2: Weryfikacja na urządzeniu

**Pliki:** brak nowych/zmienionych — wynik: raport tasku

**Interfejsy:**

- Konsumuje: firmware z Task 1; `/api/status` z `wifi_state` i `wifi_ssid`;
  `GET /api/control/status` z Task 1 Krok 1.

**Wzorce:**

- `tools/flash/wifi.sh` — wgranie przez OTA na `tread.local`.

**Reguły stosowalne:**

- `standard-wzorce-repo` — wgranie skryptem repo, nie ręcznym `curl`.

**Tryb wykonania (rekomendacja):** inline-batch — wymaga użytkownika (hotspot, telefon).

**Wykonawca (rekomendacja):** claude / cheap — komendy podane, ocena wyniku
przez użytkownika.

- [ ] **Krok 1: Wgraj firmware**

Warunki startowe: urządzenie w sieci domowej pod `tread.local`, token OTA
w `TREADLINK_OTA_TOKEN` albo `~/.config/treadlink/ota-token`, wersja
z commitu Task 1 inna niż na urządzeniu.

```bash
tools/flash/wifi.sh tread.local
```

Oczekiwany wynik: kod 0 i `Running <wersja>`. Kod 1 z „Device already runs”
znaczy, że ten obraz już działa: przejdź do Kroku 2 bez ponownego OTA.

- [ ] **Krok 2: Sprawdź stan „connected” i sterowanie**

```bash
curl -fsS http://tread.local/api/status && curl -fsS http://tread.local/api/control/status
```

Oczekiwany wynik: kod 0; pierwszy JSON ma `"wifi_state":"connected"`
i `"wifi_ssid"` z nazwą sieci domowej, drugi ma klucze `has_control`
i `connected` (trasy sterowania zarejestrowane po przeniesieniu). Użytkownik
potwierdza w panelu zieloną kropkę i „Connected to `<SSID>`”.

- [ ] **Krok 3: Sprawdź AP z powrotu**

Użytkownik:

1. Włącza hotspot `Pix` w telefonie, zapisuje w ustawieniach panelu sieć `Pix`
   z hasłem hotspotu.
2. Wyłącza hotspot, potem restartuje urządzenie.
3. Czeka, aż pojawi się sieć „TreadLink” (około 30 s od startu), łączy się
   z nią i otwiera `http://192.168.4.1`.
4. Zapisuje JSON z `http://192.168.4.1/api/status` i widok wiersza.

Oczekiwany wynik: JSON ma `"wifi_state":"ap_fallback"` i `"wifi_ssid":"Pix"`,
panel pokazuje żółtą kropkę i „No connection to Pix — TreadLink AP on”.

Potem użytkownik zapisuje w ustawieniach sieć domową i restartuje urządzenie;
po restarcie panel odpowiada pod `http://tread.local`.

- [ ] **Krok 4: Zapisz wynik**

W raporcie tasku dla obu prób: JSON i widok wiersza (potwierdzenie albo opis
rozbieżności). Zły JSON (`wifi_state`, `wifi_ssid`) albo brak
`/api/control/status` to finding do backendu Task 1 (Kroki 1-5); poprawny
JSON ze złym widokiem to finding do panelu Task 1 (Krok 6).
