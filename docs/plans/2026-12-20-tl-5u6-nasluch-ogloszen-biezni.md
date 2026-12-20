# Nasłuch ogłoszeń bieżni - plan implementacji (tl-5u6)

**Cel:** TreadLink łączy się z zapisaną bieżnią ≤10 s od jej włączenia,
nasłuchując jej ogłoszeń zamiast cyklicznych prób łączenia.

**Architektura:** Oczekujący `ble_gap_connect` z `BLE_HS_FOREVER` i skanem 30 ms
co 300 ms (kontroler łączy przy pierwszym ogłoszeniu) to stan
`FTMS_STATE_RECONNECTING`; stan `FTMS_STATE_CONNECTING` i polityka backoffu
znikają. Skan z panelu, connect i disconnect anulują nasłuch i czekają na koniec
anulowania. Panel pokazuje „Czekam na bieżnię…” bez licznika prób i bez Connect
now.

**Stack:** ESP-IDF 5 (PlatformIO `espressif32@6.13.0`), NimBLE, FreeRTOS, Unity
native (`pio test -e native`), panel HTML/JS.

**Spec:** brak — plan-only z ticketu tl-5u6

**Waga review:** solo — T1: nie (`git grep` `reconnect_attempts`,
`reconnect_now`, `/api/reconnect` trafia tylko w pliki zmieniane planem); T1z:
nie; T2: nie (brak zapisanego stanu)

## Global constraints

- Połączenie z bieżnią ≤10 s od jej włączenia, niezależnie od tego, jak długo
  była wyłączona.
- Panel w stanie czekania: status „Czekam na bieżnię…” zamiast licznika „Attempt
  N”; przycisk Connect now usunięty; Stop Reconnecting i Scan for different
  treadmill zostają.
- Podczas czekania panel WWW, OTA i połączenie zegarka (RSC) działają bez
  zauważalnej różnicy; weryfikacja na urządzeniu.
- Ręczny scan z panelu, connect i disconnect anulują nasłuch bez zawieszenia
  stanu; test na urządzeniu.
- Mechanizm: `ble_gap_connect` z `BLE_HS_FOREVER`; duty cycle nasłuchu 30 ms co
  300 ms.
- Pierwszy task: próba na urządzeniu — zegarek widzi i łączy TreadLink podczas
  nasłuchu, panel i OTA działają.

## File Structure

- `components/ble_ftms_client/ble_ftms_client.c` — prowadzi połączenie GAP z
  bieżnią; zależy od: `components/ble_ftms_client/include/ble_ftms_client.h`,
  `components/ble_ftms_client/ftms_client_internal.h`
- `components/ble_ftms_client/include/ble_ftms_client.h` — publiczne API klienta
  FTMS → bez kodu: usunięcie `FTMS_STATE_CONNECTING`,
  `ftms_client_reconnect_now`, `ftms_client_get_reconnect_attempts` i komentarzy
  o backoffie; zależy od: brak
- `components/ble_ftms_client/ftms_client_internal.h` — deklaruje funkcje
  wspólne plików komponentu; zależy od:
  `components/ble_ftms_client/include/ble_ftms_client.h`
- `components/ble_ftms_client/ftms_scan.c` — prowadzi skan FTMS z panelu; zależy
  od: `components/ble_ftms_client/ftms_client_internal.h`
- `components/ble_ftms_client/CMakeLists.txt` — rejestruje komponent klienta
  FTMS → bez kodu: usunięcie `reconnect_policy` z `REQUIRES`; zależy od: brak
- `components/reconnect_policy` — polityka opóźnień ponowień → bez kodu:
  usunięcie katalogu (4 pliki); zależy od: brak
- `test/test_reconnect_policy` — testy polityki opóźnień → bez kodu: usunięcie
  katalogu (1 plik); zależy od: brak
- `platformio.ini` — konfiguruje środowiska budowania → bez kodu: usunięcie
  symlinku `reconnect_policy`; zależy od: brak
- `test/test_ftms_state/test_main.c` — dowodzi zgłaszania stanu klienta FTMS →
  bez kodu: usunięcie `FTMS_STATE_CONNECTING` z listy stanów; zależy od:
  `components/ble_ftms_client/include/ble_ftms_client.h`
- `main/main.c` — składa aplikację → bez kodu: `is_central_busy` tylko dla
  skanu, LED bez `FTMS_STATE_CONNECTING`; zależy od:
  `components/ble_ftms_client/include/ble_ftms_client.h`
- `components/rsc_adv_policy/include/rsc_adv_policy.h` — reguła reklamowania RSC
  → bez kodu: komentarz o zajętej centrali tylko przy skanie; zależy od: brak
- `components/api_json/include/api_json.h` — typy obiektów JSON API → bez kodu:
  usunięcie pola `reconnect_attempts`; zależy od: brak
- `components/api_json/api_json.c` — buduje obiekty JSON API → bez kodu:
  usunięcie klucza `reconnect_attempts`; zależy od:
  `components/api_json/include/api_json.h`
- `test/test_api_json/test_main.c` — dowodzi kształtu JSON statusu; zależy od:
  `components/api_json/api_json.c`
- `components/web_server/web_server.c` — serwer HTTP panelu → bez kodu:
  usunięcie wypełniania `reconnect_attempts`; zależy od:
  `components/api_json/include/api_json.h`
- `components/web_server/treadmill_api.c` — trasy HTTP bieżni → bez kodu:
  usunięcie `POST /api/reconnect`; zależy od:
  `components/ble_ftms_client/include/ble_ftms_client.h`
- `components/web_server/treadmill_api.h` — deklaracja tras bieżni → bez kodu:
  komentarz bez `/api/reconnect`; zależy od: brak
- `components/web_server/web/index.html` — panel WWW → bez kodu: status „Czekam
  na bieżnię…”, usunięcie Connect now; zależy od:
  `components/api_json/api_json.c`
- `README.md` — opis projektu → bez kodu: auto-reconnect jako nasłuch, bez
  `reconnect_policy`; zależy od: brak

---

## Task 1: Nasłuch zapisanej bieżni zamiast prób co X min

**Pliki:**

- Zmodyfikuj: `components/ble_ftms_client/ble_ftms_client.c:1-284`
- Zmodyfikuj: `components/ble_ftms_client/include/ble_ftms_client.h:10-50`
- Zmodyfikuj: `components/ble_ftms_client/ftms_scan.c:25-45`
- Zmodyfikuj: `components/ble_ftms_client/CMakeLists.txt:4`
- Zmodyfikuj: `main/main.c:34-37`
- Zmodyfikuj: `main/main.c:68-71`
- Zmodyfikuj: `components/rsc_adv_policy/include/rsc_adv_policy.h:5-7`
- Zmodyfikuj: `platformio.ini:31`
- Usuń: `components/reconnect_policy/CMakeLists.txt`
- Usuń: `components/reconnect_policy/library.json`
- Usuń: `components/reconnect_policy/reconnect_policy.c`
- Usuń: `components/reconnect_policy/include/reconnect_policy.h`
- Usuń: `test/test_reconnect_policy/test_main.c`
- Test: `test/test_ftms_state/test_main.c:50-110`

**Interfejsy:**

- Konsumuje: NimBLE
  `ble_gap_connect(own_addr_type, peer_addr, duration_ms, params, cb, cb_arg)`
  (`int`, parametry `params` typu `const struct ble_gap_conn_params *`) z
  `duration_ms = BLE_HS_FOREVER`; makra `BLE_GAP_SCAN_ITVL_MS`,
  `BLE_GAP_SCAN_WIN_MS`, `BLE_GAP_INITIAL_CONN_*` z `host/ble_gap.h`.
- Produkuje: `ftms_state_t` bez `FTMS_STATE_CONNECTING`;
  `FTMS_STATE_RECONNECTING` znaczy „oczekujący connect czeka na ogłoszenie
  bieżni (albo krótka przerwa przed jego wznowieniem)”.
- Produkuje:
  `static esp_err_t start_listening(const uint8_t addr[6], uint8_t addr_type)` w
  `ble_ftms_client.c` (zastępuje `connect_to`); `ESP_FAIL`, gdy
  `ble_gap_connect` odmówi.
- Produkuje: `ftms_client_connect`, `ftms_client_disconnect`,
  `ftms_client_reconnect_now`, `ftms_client_get_reconnect_attempts` bez zmiany
  sygnatur; `ftms_client_disconnect` w stanie `FTMS_STATE_RECONNECTING` anuluje
  oczekujący connect (`ble_gap_conn_cancel`).

**Wzorce:**

- `components/ble_ftms_client/ble_ftms_client.c:43-69` — timer budzi
  `reconnect_task`, które woła GAP na własnym stosie; zostaje jako jedyna droga
  wznowienia nasłuchu.
- `components/ble_ftms_client/ble_ftms_client.c:108-117` —
  `struct ble_gap_upd_params` wypełniona polami z komentarzem jednostek; tak
  samo `struct ble_gap_conn_params`.

**Reguły stosowalne:**

- `zero-martwego-kodu` — `reconnect_policy`, `RECONNECT_FAST_MS`,
  `FTMS_STATE_CONNECTING` i ich testy znikają w tym tasku, nie później.
- `komentarz-dlaczego` — komentarz przy parametrach skanu mówi, czemu 30 ms co
  300 ms (≤10 s przy dzielonym radiu Wi-Fi), a przy `is_central_busy`, czemu
  nasłuch nie blokuje reklamowania RSC.
- `bledy-zewnetrzne-api` — log odmowy `ble_gap_connect` podaje kod NimBLE i
  adres bieżni.

**Tryb wykonania (rekomendacja):** subagent-per-task — zmiana zamknięta w
kliencie FTMS z jedną próbą na urządzeniu.

**Wykonawca (rekomendacja):** claude / capable — współbieżność zadań
NimBLE/FreeRTOS w kodzie bez testów native i bez wzorca nasłuchu w repo.

**Bez TDD:** kod nasłuchu zależy od NimBLE i FreeRTOS, poza `env:native`;
weryfikacją jest build, testy native stanu i próba na urządzeniu.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- `ble_ftms_client.h`: usuń `FTMS_STATE_CONNECTING` z enuma; komentarz
  `ftms_client_connect`: zaczyna nasłuch zapisanej bieżni, połączenie przychodzi
  przy jej pierwszym ogłoszeniu.
- `ble_ftms_client.c`: `start_listening` zamiast `connect_to` — kolejność bez
  zmian (`ble_gap_disc_cancel`, stan, zapamiętanie adresu,
  `s_should_reconnect = true`), ale stan `FTMS_STATE_RECONNECTING`,
  `duration_ms = BLE_HS_FOREVER` i parametry:

  ```c
  // 30 ms of every 300 ms: catches an advertisement within a few
  // seconds, leaves the shared radio to Wi-Fi the rest of the time
  static const struct ble_gap_conn_params LISTEN_PARAMS = {
      .scan_itvl = BLE_GAP_SCAN_ITVL_MS(300),
      .scan_window = BLE_GAP_SCAN_WIN_MS(30),
      .itvl_min = BLE_GAP_INITIAL_CONN_ITVL_MIN,
      .itvl_max = BLE_GAP_INITIAL_CONN_ITVL_MAX,
      .latency = BLE_GAP_INITIAL_CONN_LATENCY,
      .supervision_timeout = BLE_GAP_INITIAL_SUPERVISION_TIMEOUT,
      .min_ce_len = BLE_GAP_INITIAL_CONN_MIN_CE_LEN,
      .max_ce_len = BLE_GAP_INITIAL_CONN_MAX_CE_LEN,
  };
  ```

  Odmowa `ble_gap_connect` (`rc != 0`): log z `rc`, stan zostaje
  `FTMS_STATE_RECONNECTING` i ponowienie po `LISTEN_RETRY_MS` (2000) przez
  `schedule_reconnect`, zamiast `IDLE`.

- Usuń `reconnect_policy` (include, `s_reconnect_policy`, wywołania
  `reset`/`after_failure`) i `RECONNECT_FAST_MS`;
  `schedule_reconnect_after_failure` planuje stałe `LISTEN_RETRY_MS` i nadal
  zwiększa `s_reconnect_attempts`.
- `BLE_GAP_EVENT_CONNECT` ze statusem ≠ 0 przy `s_should_reconnect`: ponowienie
  po `LISTEN_RETRY_MS`; bez `s_should_reconnect` stan `IDLE` jak dziś.
- `BLE_GAP_EVENT_DISCONNECT` przy `s_should_reconnect`: nasłuch od razu —
  `xTaskNotifyGive` do `reconnect_task` (nie z handlera GAP), bez timera.
- `ftms_client_disconnect`: gałąź `FTMS_STATE_CONNECTING` staje się
  `FTMS_STATE_RECONNECTING` z `ble_gap_conn_cancel()`; zwrot `BLE_HS_EALREADY`
  (brak oczekującego connect, np. przerwa przed wznowieniem) nie jest błędem.
- `ftms_scan.c`: `treadmill_connected` korzysta z `ftms_client_is_connected()`
  (stany `DISCOVERING..STREAMING`); skan w nasłuchu może zwrócić `ESP_FAIL`
  (`EBUSY` z NimBLE) — anulowanie nasłuchu przy skanie to osobny task, nie ten.
- `main.c`: `is_central_busy` tylko `FTMS_STATE_SCANNING`; LED bez
  `FTMS_STATE_CONNECTING`.
- `rsc_adv_policy.h`: komentarz — centrala zajęta tylko przy skanie; nasłuch
  FTMS nie wstrzymuje reklamowania.
- `CMakeLists.txt` klienta: usuń `reconnect_policy` z `REQUIRES`.
- `test/test_ftms_state/test_main.c`: każde `FTMS_STATE_CONNECTING` w
  `test_state_visible_inside_callback` i `test_no_callback_is_safe` zamień na
  `FTMS_STATE_RECONNECTING`, a z `not_connected` w `test_connected_states` je
  usuń.
- Usuń `components/reconnect_policy`, `test/test_reconnect_policy` i linię
  `symlink://components/reconnect_policy` w `platformio.ini`.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio test -e native &&
  pio run -e seeed_xiao_esp32s3 &&
  ! grep -rq 'reconnect_policy\|FTMS_STATE_CONNECTING' components main test &&
  ! grep -q 'reconnect_policy' platformio.ini
```

Oczekiwany wynik: kod 0 — testy native przechodzą bez `test_reconnect_policy`,
firmware się kompiluje, brak trafień usuniętych nazw.

- [ ] **Krok 5: Próba na urządzeniu**

Wgraj firmware skillem `flash-firmware` (OTA przy wyłączonej bieżni, czyli w
nasłuchu — to też sprawdza OTA). Poproś użytkownika o kolejne kroki i zapisz
wynik `bd update tl-5u6 --append-notes "Próba Task 1 (<data>): …"`:

- bieżnia wyłączona ≥1 min, panel pokazuje stan oczekiwania, odświeżanie panelu
  bez opóźnień;
- zegarek szuka czujnika i znajduje oraz łączy TreadLink w trakcie nasłuchu;
- włączenie bieżni → wpis „Treadmill connected” w dzienniku zdarzeń panelu ≤10 s
  od włączenia;
- zerwanie (wyłączenie bieżni w trakcie) → ponowne włączenie łączy ≤10 s.

Zegarek nie widzi TreadLink podczas nasłuchu → zatrzymaj plan i zgłoś
użytkownikowi: decyzja o oknach nasłuchu z pauzą reklamowania wraca do
rozstrzygnięcia.

- [ ] **Krok 6: Commit**

```bash
git add -A components/ble_ftms_client components/reconnect_policy &&
  git add -A test/test_reconnect_policy test/test_ftms_state main/main.c &&
  git add components/rsc_adv_policy/include/rsc_adv_policy.h platformio.ini &&
  git commit -m "tl-5u6: nasłuch ogłoszeń bieżni zamiast prób co X min"
```

## Task 2: Skan, connect i disconnect z panelu anulują nasłuch

**Pliki:**

- Zmodyfikuj: `components/ble_ftms_client/ble_ftms_client.c:1-284`
- Zmodyfikuj: `components/ble_ftms_client/ftms_client_internal.h:9-10`
- Zmodyfikuj: `components/ble_ftms_client/ftms_scan.c:31-52`

**Interfejsy:**

- Konsumuje: `FTMS_STATE_RECONNECTING` jako nasłuch i `start_listening` z Task
  1; NimBLE `int ble_gap_conn_cancel(void)`, `int ble_gap_conn_active(void)`;
  anulowanie kończy się zdarzeniem `BLE_GAP_EVENT_CONNECT` ze statusem
  `BLE_HS_EAPP`.
- Produkuje: `esp_err_t ftms_client_stop_listening(void)` w
  `ftms_client_internal.h` (zastępuje `ftms_client_cancel_reconnect`):
  zatrzymuje timer, `s_should_reconnect = false`, anuluje oczekujący connect i
  czeka na jego koniec; `ESP_ERR_TIMEOUT`, gdy connect wciąż aktywny po 500 ms.
  Wolno wołać tylko spoza zadania hosta NimBLE.

**Wzorce:**

- `components/ble_ftms_client/ftms_scan.c:33-52` — `ftms_client_scan_start`
  zwraca stan do `IDLE` i `ESP_FAIL` przy błędzie startu.

**Reguły stosowalne:**

- `funkcja-jedna-rzecz` — anulowanie z czekaniem w jednej funkcji, wołanej przez
  scan, connect i disconnect.
- `komentarz-dlaczego` — komentarz mówi, czemu czekamy (NimBLE kończy anulowanie
  zdarzeniem później, a `ble_gap_disc`/`ble_gap_connect` do tego czasu zwracają
  `EBUSY`/`EALREADY`) i czemu `BLE_HS_EAPP` nie zmienia stanu.

**Tryb wykonania (rekomendacja):** subagent-per-task — osobny przypadek nasłuchu
z własną próbą na urządzeniu.

**Wykonawca (rekomendacja):** claude / capable — współbieżność zadania HTTP z
zadaniem hosta NimBLE bez testów native.

**Bez TDD:** kod zależy od NimBLE i FreeRTOS, poza `env:native`; weryfikacją
jest build i próba na urządzeniu.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- `ftms_client_stop_listening`: kolejność — stop timera,
  `s_should_reconnect = false`, potem `ble_gap_conn_cancel()`; gdy zwróci 0,
  czekaj w pętli `vTaskDelay(pdMS_TO_TICKS(10))`, aż `ble_gap_conn_active()` da
  0, najwyżej 500 ms. `BLE_HS_EALREADY` z `ble_gap_conn_cancel` (przerwa przed
  wznowieniem) to sukces bez czekania.
- `BLE_GAP_EVENT_CONNECT` ze statusem `BLE_HS_EAPP`: tylko log, bez zmiany stanu
  i bez ponowienia — stan ustawia ten, kto anulował, więc spóźnione zdarzenie
  nie nadpisze `SCANNING` ani nowego nasłuchu.
- `ftms_client_scan_start` w `FTMS_STATE_RECONNECTING`:
  `ftms_client_stop_listening()`; błąd → stan `IDLE`, `ESP_FAIL`.
- `ftms_client_connect` w `FTMS_STATE_RECONNECTING`: najpierw
  `ftms_client_stop_listening()`, błąd → zwróć go bez startu nowego nasłuchu;
  potem dzisiejsza ścieżka z `start_listening`.
- `ftms_client_disconnect` w `FTMS_STATE_RECONNECTING`:
  `ftms_client_stop_listening()` zamiast gołego `ble_gap_conn_cancel()`, potem
  `IDLE`.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio test -e native &&
  pio run -e seeed_xiao_esp32s3 &&
  ! grep -rq 'ftms_client_cancel_reconnect' components
```

Oczekiwany wynik: kod 0 — firmware się kompiluje, stara nazwa zniknęła.

- [ ] **Krok 5: Próba na urządzeniu**

Wgraj firmware skillem `flash-firmware`. Przy wyłączonej bieżni (nasłuch) poproś
użytkownika o kolejne kroki i zapisz wynik
`bd update tl-5u6 --append-notes "Próba Task 2 (<data>): …"`:

- Scan for different treadmill → skan się kończy, lista wyników pokazuje się
  (pusta przy wyłączonej bieżni), stan nie wisi w „Scanning”;
- włączenie bieżni, Scan, Connect z listy → połączenie;
- wyłączenie bieżni, w nasłuchu Stop Reconnecting → panel „Disconnected”, brak
  połączenia po włączeniu bieżni.

- [ ] **Krok 6: Commit**

```bash
git add components/ble_ftms_client &&
  git commit -m "tl-5u6: skan, connect i disconnect z panelu anulują nasłuch"
```

## Task 3: Panel „Czekam na bieżnię…” bez licznika prób i Connect now

**Pliki:**

- Zmodyfikuj: `components/api_json/include/api_json.h:30-31`
- Zmodyfikuj: `components/api_json/api_json.c:157-158`
- Zmodyfikuj: `components/web_server/web_server.c:79-80`
- Zmodyfikuj: `components/web_server/treadmill_api.c:120-150`
- Zmodyfikuj: `components/web_server/treadmill_api.h:9-10`
- Zmodyfikuj: `components/ble_ftms_client/ble_ftms_client.c:1-284`
- Zmodyfikuj: `components/ble_ftms_client/include/ble_ftms_client.h:44-57`
- Zmodyfikuj: `components/web_server/web/index.html:204-211`
- Zmodyfikuj: `components/web_server/web/index.html:548-597`
- Zmodyfikuj: `components/web_server/web/index.html:729-740`
- Zmodyfikuj: `README.md:33-35`
- Zmodyfikuj: `README.md:255`
- Test: `test/test_api_json/test_main.c:60-110`

**Interfejsy:**

- Konsumuje: `FTMS_STATE_RECONNECTING` jako nasłuch (Task 1); pole
  `reconnecting` statusu JSON zostaje.
- Produkuje: status JSON bez klucza `reconnect_attempts`; brak trasy
  `POST /api/reconnect`; brak `ftms_client_reconnect_now` i
  `ftms_client_get_reconnect_attempts`.

**Wzorce:**

- `test/test_api_json/test_main.c:95-110` — asercja pełnego JSON statusu
  literałem.

**Reguły stosowalne:**

- `zero-martwego-kodu` — licznik prób, `s_reconnect_attempts`, handler i funkcja
  JS `doReconnectNow` znikają razem z przyciskiem.
- `tdd-test-najpierw` — najpierw asercja JSON bez `reconnect_attempts`.
- `dok-ten-sam-commit` — README w tym samym commicie.
- `jezyki-artefaktow` — tekst panelu „Czekam na bieżnię…” po polsku z decyzji
  użytkownika, identyfikatory i komentarze po angielsku.

**Tryb wykonania (rekomendacja):** subagent-per-task — mechaniczne usunięcie
kontraktu z testem.

**Wykonawca (rekomendacja):** claude / cheap — usunięcia i podmiana tekstów
według podanych fraz.

- [ ] **Krok 1: Napisz failing test**

Plik `test/test_api_json/test_main.c`:

- `test_status_keeps_panel_keys` — wejście: `base_status()` bez pola
  `.reconnect_attempts`; wynik: JSON jak dziś bez fragmentu
  `"reconnect_attempts":0,`, czyli
  `..."reconnecting":false,"wifi_state":"connected",...`.

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_api_json
```

Oczekiwany wynik: kod niezerowy — `api_json_status` wciąż dopisuje
`reconnect_attempts`, więc asercja literału nie przechodzi.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- `api_json.h`/`api_json.c`: usuń pole i klucz `reconnect_attempts`;
  `web_server.c`: usuń jego wypełnianie.
- `treadmill_api.c`: usuń `handler_reconnect`, `uri_reconnect` i wpis w
  `routes`; `treadmill_api.h`: komentarz bez `POST /api/reconnect`.
- `ble_ftms_client.c`/`.h`: usuń `ftms_client_reconnect_now`,
  `ftms_client_get_reconnect_attempts` i `s_reconnect_attempts`; logi i
  `event_log` nasłuchu bez numeru próby, np.
  `event_log('I', "Waiting for treadmill...")`.
- `index.html`: w `renderConnectionStatus` tekst `'Czekam na bieżnię\u2026'`
  zamiast `'Reconnecting' + …`; w `renderTreadmillCard` `recon-status` stale
  `'Czekam na bieżnię\u2026'`; usuń przycisk `Connect now` (linia 209) i
  `doReconnectNow`.
- `README.md` linie 33-35 — przed:

  ```markdown
  - **Auto-reconnect** — reconnects to the saved treadmill with exponential
    backoff (5 s up to 60 s), every 5 minutes after 10 minutes of failed
    attempts; "Connect now" in the web UI tries at once
  ```

  po:

  ```markdown
  - **Auto-reconnect** — listens for the saved treadmill's advertisements and
    connects within seconds of it powering on
  ```

  Usuń linię 255 `├── reconnect_policy/ …`.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio test -e native &&
  pio run -e seeed_xiao_esp32s3 &&
  ! grep -rq 'reconnect_attempts\|reconnect_now' components README.md test &&
  ! grep -rq 'api/reconnect' components README.md test &&
  ! grep -rq 'doReconnectNow\|Connect now' components README.md
```

Oczekiwany wynik: kod 0 — testy native przechodzą, firmware się kompiluje, brak
trafień usuniętych nazw.

- [ ] **Krok 5: Commit**

```bash
git add components/api_json components/web_server components/ble_ftms_client &&
  git add README.md test/test_api_json &&
  git commit -m "tl-5u6: panel „Czekam na bieżnię…” bez Connect now"
```
