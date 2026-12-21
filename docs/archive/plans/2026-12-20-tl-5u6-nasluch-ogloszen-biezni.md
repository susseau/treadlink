# Nasłuch ogłoszeń bieżni - plan implementacji (tl-5u6)

**Cel:** TreadLink łączy się z zapisaną bieżnią ≤10 s od jej włączenia,
nasłuchując jej ogłoszeń zamiast cyklicznych prób łączenia.

**Architektura:** Cykl nasłuchu wydzielony z `ble_ftms_client.c` do
`ftms_listen.c` i wykonywany w całości na zadaniu hosta NimBLE. Ponowienie to
`ble_npl_callout` na domyślnej kolejce hosta. Inne zadania (HTTP, auto-connect
z callbacku synchronizacji) nie czekają na hosta: zapisują żądanie w
jednoelementowej skrzynce (ostatnie wygrywa) i budzą hosta zdarzeniem
`ble_npl_event`; HTTP odpowiada od razu, a wynik widać w statusie i dzienniku
zdarzeń. Handler GAP działa na tym samym zadaniu, więc decyzje nasłuchu i
zdarzenia GAP nie przeplatają się. Testy native przez zastępcze nagłówki
NimBLE/FreeRTOS jak `test/test_ftms_state`; fake kolejki hosta wymusza
kolejność zdarzeń. Oczekujący `ble_gap_connect` z `BLE_HS_FOREVER` i skanem
30 ms co 300 ms (kontroler łączy przy pierwszym ogłoszeniu) to stan
`FTMS_STATE_RECONNECTING`; stan `FTMS_STATE_CONNECTING` i polityka backoffu
znikają. Panel pokazuje „Czekam na bieżnię…” bez licznika prób i bez Connect
now.

**Stack:** ESP-IDF 5 (PlatformIO `espressif32@6.13.0`), NimBLE (NPL: kolejka
zdarzeń i callout hosta), FreeRTOS, Unity native (`pio test -e native`), panel
HTML/JS, test panelu `node --test`.

**Spec:** brak — plan-only z ticketu tl-5u6

**Waga review:** solo — T1: nie (`git grep` `reconnect_attempts`,
`reconnect_now`, `/api/reconnect`, `ftms_client_scan_start`,
`ftms_client_connect`, `ftms_client_disconnect` trafia tylko w pliki zmieniane
planem: konsument wyniku skanu i connectu `treadmill_api.c` zmienia Task 2, a
`doScan` w `index.html:675-692` przy pustych wynikach pokazuje pustą listę;
`ftms_client_connection_is_new` czyta `main/main.c:83` bez zmiany kontraktu:
znacznik nadal znaczy „połączenie z celem z ostatniego przyjętego connectu”,
ustawia go tylko host zamiast wołającego);
T1z: nie; T2: nie (brak zapisanego stanu)

## Global constraints

- Odstępstwo od dzisiejszego API (Task 2): `POST /api/scan` przy odmowie
  `ble_gap_disc` odpowiadał `500 {"error":"scan_failed"}`, a panel pokazywał
  „Scan failed, try again” (`index.html:683-685`). Teraz odpowiada `200
  scanning` po przyjęciu żądania, przed wynikiem GAP (model skrzynki: HTTP
  nie czeka na hosta, decyzja z review R7). Odmowę hosta widać jako wpis
  `'E'` „Scan start failed” w `/api/log` i stan bez „Scanning” w
  `/api/status`; panel pokaże pustą listę. Ograniczenie: panel nie mówi
  wprost o błędzie skanu; odmowa `ble_gap_disc` przy wolnej centrali jest
  rzadka.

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
- Cały stan nasłuchu (flaga ponowień, adres celu, callout, trwające anulowanie)
  czyta i zmienia wyłącznie zadanie hosta NimBLE. Inne zadania tylko zapisują
  żądanie w skrzynce (sekcja krytyczna `portMUX` na kopię kilku pól, bez
  czekania na hosta) i budzą hosta; nie dostają wyniku operacji GAP.
  Budzenie nie czeka także na hoście. ESP32-S3 bez
  `CONFIG_BT_LE_CONTROLLER_NPL_OS_PORTING_SUPPORT` buduje port
  `host/nimble/nimble/porting/npl/freertos/src/npl_os_freertos.c`
  (`components/bt/CMakeLists.txt:905-913`). Tam każde zdarzenie pochodzi z
  puli `BLE_TOTAL_EV_COUNT` bloków (`os_memblock_get`, linia 254), kolejka ma
  tyle samo miejsc (`xQueueCreate(BLE_TOTAL_EV_COUNT, …)`, linia 303), a
  `npl_freertos_eventq_put` pomija zdarzenie już w kolejce (`queued`, linie
  389-401). Każde zdarzenie zajmuje więc najwyżej jedno miejsce i
  `portMAX_DELAY` nie czeka.
- Callback calloutu ponowienia działa tylko, gdy ponowienie jest uzbrojone, a
  timer już nie jest aktywny: `npl_freertos_callout_stop` i `_reset`
  (`npl_os_freertos.c` tego portu) nie zdejmują zdarzenia, które timer już
  wstawił do kolejki, więc zaległe zdarzenie przychodzi przy zatrzymanym albo
  ponownie uzbrojonym timerze.
- Nieudany start nasłuchu (odmowa `ble_gap_connect`) i koniec procedury bez
  połączenia wznawiają nasłuch po stałym `LISTEN_RETRY_MS` (2000); ponowienie
  planuje jedna funkcja `schedule_retry` na hoście.

## File Structure

- `components/ble_ftms_client/ble_ftms_client.c` — publiczne API klienta,
  handler GAP linku, flaga nowej sesji, timeout discovery, zamknięcie linku
  → podział: Task 1 (cykl nasłuchu i `ftms_client_disconnect` do
  `ftms_listen.c`); zależy od: `components/ble_ftms_client/include/ble_ftms_client.h`,
  `components/ble_ftms_client/ftms_client_internal.h`,
  `components/ble_ftms_client/ftms_listen.h`
- `components/ble_ftms_client/ftms_listen.c` — nowy: cykl nasłuchu zapisanej
  bieżni na zadaniu hosta (skrzynka żądań, callout ponowienia, start,
  anulowanie, przejęcie przez skan) i `ftms_client_disconnect`; zależy od:
  `components/ble_ftms_client/ftms_listen.h`,
  `components/ble_ftms_client/ftms_client_internal.h` (stan, zamknięcie linku,
  start skanu), `components/ble_ftms_client/include/ble_ftms_client.h`
  (`ftms_client_is_connected`), `components/ble_ftms_client/ftms_scan.c` (od
  Task 2: `ftms_scan_clear_results()` i `ftms_scan_begin()`). Zależność
  jednokierunkowa: od Task 2 publiczne `ftms_client_scan_start` mieszka tu,
  przy właścicielu skrzynki; moduł skanu trzyma wyniki i samo `ble_gap_disc`
  i nie woła nasłuchu
- `components/ble_ftms_client/ftms_listen.h` — nowy: deklaracje
  `ftms_listen_*` wewnątrz komponentu (typy z ESP-IDF `esp_err_t` i NimBLE
  `ble_gap_event_fn`); zależy od: brak
- `components/ble_ftms_client/include/ble_ftms_client.h` — publiczne API klienta
  FTMS → bez kodu: usunięcie `FTMS_STATE_CONNECTING`,
  `ftms_client_reconnect_now`, `ftms_client_get_reconnect_attempts` i komentarzy
  o backoffie, opis wyników connect/scan/disconnect jako przyjęcia żądania;
  zależy od: brak
- `components/ble_ftms_client/ftms_state.c` — stan klienta FTMS i jego
  zgłaszanie → bez kodu: komentarz o źródłach zmian stanu bez zadania
  `ftms_recon` (Task 1); zależy od: brak
- `components/ble_ftms_client/ftms_client_internal.h` — deklaruje funkcje
  wspólne plików komponentu; zależy od:
  `components/ble_ftms_client/include/ble_ftms_client.h`
- `components/ble_ftms_client/ftms_scan.c` — prowadzi skan FTMS z panelu:
  wyniki, ich zerowanie (`ftms_scan_clear_results`) i start skanu na hoście
  (`ftms_scan_begin`); `ftms_client_scan_start` przenosi się do
  `ftms_listen.c` (Task 2); zależy od:
  `components/ble_ftms_client/ftms_client_internal.h`,
  `components/ble_ftms_client/include/ble_ftms_client.h`
  (`ftms_client_is_connected`)
- `components/ble_ftms_client/CMakeLists.txt` — rejestruje komponent klienta
  FTMS → bez kodu: `ftms_listen.c` w `SRCS`, usunięcie `reconnect_policy` z
  `REQUIRES`; zależy od: brak
- `components/reconnect_policy` — polityka opóźnień ponowień → bez kodu:
  usunięcie katalogu (4 pliki); zależy od: brak
- `test/test_reconnect_policy` — testy polityki opóźnień → bez kodu: usunięcie
  katalogu (1 plik); zależy od: brak
- `test/test_ftms_listen` — nowy: testy native cyklu nasłuchu z zastępczymi
  nagłówkami (`esp_err.h`, `esp_log.h`, `freertos/*.h`, `host/*.h`,
  `nimble/nimble_npl.h`, `nimble/nimble_port.h`) i fake'ami NimBLE/FreeRTOS w
  `test_main.c`; zależy od: `components/ble_ftms_client/ftms_listen.c`,
  `components/ble_ftms_client/ftms_listen.h`,
  `components/ble_ftms_client/ftms_client_internal.h` (fałszowane
  `ftms_client_terminate_link`, `ftms_client_discovery_done`),
  `components/ble_ftms_client/include/ble_ftms_client.h`,
  `components/ble_ftms_client/ftms_state.c`,
  `components/ble_ftms_client/ftms_scan.c` (od Task 2, przez osobną jednostkę
  kompilacji w katalogu testu)
- `platformio.ini` — konfiguruje środowiska budowania → bez kodu: usunięcie
  symlinku `reconnect_policy`; zależy od: brak
- `test/test_ftms_state/test_main.c` — dowodzi zgłaszania stanu klienta FTMS →
  bez kodu: usunięcie `FTMS_STATE_CONNECTING` z listy stanów; zależy od:
  `components/ble_ftms_client/include/ble_ftms_client.h`
- `main/main.c` — składa aplikację → bez kodu: `is_central_busy` tylko dla
  skanu, LED bez `FTMS_STATE_CONNECTING`; sygnał `is_central_busy` idzie przez
  `rsc_server_on_central_state` (`ble_rsc_server.c`) do polityki reklamowania
  RSC; zależy od: `components/ble_ftms_client/include/ble_ftms_client.h`,
  `components/rsc_adv_policy/include/rsc_adv_policy.h` (pośrednio)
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
- `components/web_server/treadmill_api.c` — trasy HTTP bieżni: zapis celu
  dopiero po przyjęciu connectu, skan bez martwej gałęzi 500 (Task 2),
  usunięcie `POST /api/reconnect` (Task 3); zależy od:
  `components/ble_ftms_client/include/ble_ftms_client.h`,
  `components/settings/include/settings.h`
- `test/test_treadmill_api` — nowy (Task 2): testy native tras bieżni z
  zastępczym `esp_http_server.h` i fake'ami `ftms_client_*`, `http_json_*`,
  `http_routes_register`, `settings_save_treadmill`; zależy od:
  `components/web_server/treadmill_api.c`,
  `components/ble_ftms_client/include/ble_ftms_client.h`
- `components/web_server/treadmill_api.h` — deklaracja tras bieżni → bez kodu:
  komentarz bez `/api/reconnect`; zależy od: brak
- `components/web_server/web/index.html` — panel WWW: status „Czekam na
  bieżnię…” jednym przypisaniem, usunięcie Connect now i `doReconnectNow`;
  zależy od: `components/api_json/api_json.c`
- `tools/panel_render.test.mjs` — nowy (Task 3): test `node --test` renderu
  karty bieżni panelu w stanie czekania; zależy od:
  `components/web_server/web/index.html`
- `.github/workflows/build.yml` — CI: krok „Test scripts” uruchamia też
  `node --test tools/panel_render.test.mjs` i failuje razem z nim (Task 3);
  zależy od: `tools/panel_render.test.mjs`
- `README.md` — opis projektu → bez kodu: auto-reconnect jako nasłuch (Task 1),
  bez Connect now (Task 3); zależy od: brak

---

## Task 1: Nasłuch zapisanej bieżni zamiast prób co X min

**Pliki:**

- Utwórz: `components/ble_ftms_client/ftms_listen.c`
- Utwórz: `components/ble_ftms_client/ftms_listen.h`
- Utwórz: `test/test_ftms_listen/test_main.c`
- Utwórz: `test/test_ftms_listen/esp_err.h`
- Utwórz: `test/test_ftms_listen/esp_log.h`
- Utwórz: `test/test_ftms_listen/freertos/FreeRTOS.h`
- Utwórz: `test/test_ftms_listen/freertos/timers.h`
- Utwórz: `test/test_ftms_listen/freertos/task.h`
- Utwórz: `test/test_ftms_listen/freertos/semphr.h`
- Utwórz: `test/test_ftms_listen/host/ble_hs.h`
- Utwórz: `test/test_ftms_listen/host/ble_gap.h`
- Utwórz: `test/test_ftms_listen/nimble/nimble_npl.h`
- Utwórz: `test/test_ftms_listen/nimble/nimble_port.h`
- Zmodyfikuj: `components/ble_ftms_client/ble_ftms_client.c:1-284`
- Zmodyfikuj: `components/ble_ftms_client/ftms_client_internal.h:9-10`
- Zmodyfikuj: `components/ble_ftms_client/include/ble_ftms_client.h:10-50`
- Zmodyfikuj: `components/ble_ftms_client/ftms_state.c:11-13`
- Zmodyfikuj: `components/ble_ftms_client/ftms_scan.c:25-45`
- Zmodyfikuj: `components/ble_ftms_client/CMakeLists.txt:2-4`
- Zmodyfikuj: `main/main.c:34-37`
- Zmodyfikuj: `main/main.c:68-71`
- Zmodyfikuj: `components/rsc_adv_policy/include/rsc_adv_policy.h:5-7`
- Zmodyfikuj: `platformio.ini:31`
- Zmodyfikuj: `README.md:33-35`
- Zmodyfikuj: `README.md:255`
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
  `BLE_GAP_SCAN_WIN_MS`, `BLE_GAP_INITIAL_CONN_*` z `host/ble_gap.h`;
  `int ble_gap_conn_active(void)`, `int ble_gap_conn_cancel(void)`. NPL:
  `nimble_port_get_dflt_eventq()` (kolejka, którą obsługuje zadanie hosta),
  `ble_npl_event_init`, `ble_npl_eventq_put`, `ble_npl_callout_init`,
  `ble_npl_callout_reset`, `ble_npl_callout_stop`,
  `ble_npl_callout_is_active`, `ble_npl_time_ms_to_ticks32`.
- Produkuje (`ftms_listen.h`, nazwy od kroku 1, zachowanie od kroku 4):
  - `void ftms_listen_init(ble_gap_event_fn *gap_cb)` — callout ponowienia i
    zdarzenie żądania na `nimble_port_get_dflt_eventq()`; wołane z
    `ftms_client_init`.
  - Skrzynka żądań (`static`): rodzaj, adres, typ adresu pod `portMUX`; zapis
    nadpisuje poprzednie żądanie, którego host jeszcze nie wziął. Budzenie:
    atomowy znacznik `s_wake_queued` (CAS `false → true` → jedno
    `ble_npl_eventq_put`), host zeruje go przed odczytem skrzynki; zdarzenie
    nigdy nie trafia do kolejki dwa razy i nikt poza hostem jej nie zmienia.
    Wolno wołać także z hosta (auto-connect w callbacku synchronizacji): host
    weźmie żądanie po powrocie z callbacku.
  - `esp_err_t ftms_listen_start(const uint8_t addr[6], uint8_t addr_type)` —
    żądanie „nasłuchuj adresu”, zawsze `ESP_OK`. Krok hosta: link zestawiony
    (`ftms_client_is_connected()`, link wygrał przed podjęciem żądania) →
    `'W'` „Connect refused: treadmill connected”, nic więcej; trwająca
    procedura (`ble_gap_conn_active()`, nasłuch poprzedniego celu, którego
    Task 1 jeszcze nie anuluje) → `'W'` „Connect refused: listen pending”,
    adres, znacznik sesji i flaga bez zmian (Task 2 zastępuje tę odmowę
    anulowaniem); stan `SCANNING` → `ble_gap_disc_cancel()`: 0 albo
    `BLE_HS_EALREADY` (skan już się skończył) → dalej; inny `rc`
    (`ble_gap.c:6726-6731` zwraca go przed resetem procedury, skan trwa) →
    `'E'` „Scan stop failed (rc=N)”, stan zostaje `SCANNING`, bez
    `ble_gap_connect` i ponowienia, adres, znacznik i flaga bez zmian;
    dalej `ftms_client_begin_session()`, zapamiętanie adresu, flaga ponowień
    `true`, stan `FTMS_STATE_RECONNECTING`, `listen_now`. Znacznik i adres
    zmienia więc tylko start, po którym żadna procedura poprzedniego celu ani
    skan już nie trwa.
  - `void ftms_client_begin_session(void)` (`ftms_client_internal.h`,
    `ble_ftms_client.c`) — ustawia znacznik nowej sesji (`s_new_session` pod
    `s_session_mux`), który czyta `ftms_client_connection_is_new`
    (`main/main.c:83`). Ustawia go host przy przyjęciu żądania, nie wołający:
    link A, który wygrał przed podjęciem żądania B, zostaje kontynuacją sesji
    A.
  - `listen_now` (`static`, host): przy trwającej procedurze
    (`ble_gap_conn_active()`) nic; inaczej `ble_gap_connect` z zapamiętanym
    adresem; odmowa → `schedule_retry` (stan zostaje `RECONNECTING`).
  - `schedule_retry` (`static`, host): `s_retry_armed = true`,
    `ble_npl_callout_reset` z `LISTEN_RETRY_MS` ticków, licznik prób.
  - `listen_step` (`static`, callback calloutu): zaległe zdarzenie — gdy
    `!s_retry_armed` (callout zatrzymany) albo
    `ble_npl_callout_is_active()` (callout ponownie uzbrojony po wstawieniu
    zdarzenia, np. po odmowie startu nowego celu) — nic; inaczej
    `s_retry_armed = false` i przy fladze i stanie `RECONNECTING`
    `listen_now`. Uzbrajanie i zatrzymywanie dzieje się tylko na hoście, więc
    między wygaśnięciem timera a obsługą jego zdarzenia stan calloutu zmienia
    tylko krok hosta, który i tak unieważnia to ponowienie.
  - Wołane z handlera GAP (host): `void ftms_listen_on_connected(void)` —
    zeruje licznik, rozbraja ponowienie; `void
    ftms_listen_on_connect_failed(int status)` — przy fladze
    `schedule_retry`, inaczej `IDLE`; `void ftms_listen_on_link_lost(void)` —
    stan `RECONNECTING` przy fladze, inaczej `IDLE` (w miejscu dzisiejszej
    zmiany stanu, przed `ftms_gatt_reset` i `s_conn_cb(false)`); `void
    ftms_listen_resume(void)` — po callbacku: przy fladze `s_retry_armed =
    true` i `ble_npl_callout_reset` z 0 ticków (wznowienie po powrocie
    handlera, nie GAP z jego wnętrza).
  - `ftms_client_cancel_reconnect` — żądanie „przestań ponawiać” (host: flaga
    `false`, rozbrojenie i stop calloutu); znika w Task 2.
  - `ftms_client_disconnect` — od kroku 1 w `ftms_listen.c` (dzisiejsze ciało
    z `ble_ftms_client.c:265-284`); zamknięcie linku przez nowe `esp_err_t
    ftms_client_terminate_link(void)` (`ftms_client_internal.h`, definicja w
    `ble_ftms_client.c`: `ble_gap_terminate(s_conn_handle,
    BLE_ERR_REM_USER_CONN_TERM)`, log `rc`, `ESP_FAIL` przy błędzie). Od
    kroku 4 gałąź nasłuchu: `ftms_client_cancel_reconnect()` i
    `ble_gap_conn_cancel()`; `BLE_HS_EALREADY` (przerwa przed wznowieniem)
    nie jest błędem.
  - `ftms_client_reconnect_now` — stan inny niż `RECONNECTING` →
    `ESP_ERR_INVALID_STATE` (dziś 409 `not_reconnecting`); inaczej żądanie
    „ponów teraz” (host: przy uzbrojonym ponowieniu callout z 0 ticków),
    `ESP_OK`; znika w Task 3.
  - `ftms_client_get_reconnect_attempts` bez zmiany; znika w Task 3.
- Produkuje: `ftms_state_t` bez `FTMS_STATE_CONNECTING`;
  `FTMS_STATE_RECONNECTING` znaczy „nasłuch: oczekujący connect albo przerwa
  przed jego wznowieniem”.
- Dziennik zdarzeń (`event_log`): `'I'` „Listening for XX:XX:XX:XX:XX:XX” po
  `ble_gap_connect` = 0 (bajty adresu od najstarszego, jak dzisiejszy log
  `Connecting to`), `'W'` „Listen refused for XX:XX:XX:XX:XX:XX (rc=N)” po
  odmowie, `'W'` „Listen
  ended (status=N)” w `ftms_listen_on_connect_failed`. Nasłuch aktywny, gdy
  ostatni wpis nasłuchu to „Listening for” z adresem bieżni.
- Dane testów: A = `{0x11, 0x22, 0x33, 0x44, 0x55, 0x66}` typ 0 (log
  `66:55:44:33:22:11`), B = `{0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6}` typ 1 (log
  `A6:A5:A4:A3:A2:A1`); stand-in kodów NimBLE z wartościami z `ble_hs.h`:
  `BLE_HS_EALREADY` 2, `BLE_HS_EAPP` 9, `BLE_HS_ETIMEOUT` 13, `BLE_HS_EBUSY`
  15.

**Wzorce:**

- `test/test_ftms_state/test_main.c:1-4` i katalog `test/test_ftms_state` —
  test dołącza plik `.c` komponentu, a ESP/FreeRTOS zastępują nagłówki z
  katalogu testu.
- `components/ble_ftms_client/ble_ftms_client.c:43-69` — dziś timer budzi
  `reconnect_task`, żeby GAP nie szedł z zadania timerów; callout na kolejce
  hosta daje to samo bez osobnego zadania.
- `components/ble_ftms_client/ble_ftms_client.c:108-117` —
  `struct ble_gap_upd_params` wypełniona polami z komentarzem jednostek; tak
  samo `struct ble_gap_conn_params`.

**Reguły stosowalne:**

- `kaizen-boy-scout`, `jedna-odpowiedzialnosc` — podział pliku osobnym krokiem
  przed zmianą zachowania.
- `tdd-test-najpierw`, `tdd-minimalna-implementacja`, `tdd-jedna-intencja` —
  każde zachowanie nasłuchu zaczyna osobny test native.
- `tdd-oczekiwane-literalem` — adresy, kody i wpisy dziennika z sekcji danych
  testów.
- `zero-martwego-kodu` — `reconnect_policy`, `RECONNECT_FAST_MS`,
  `s_had_working_connection`, `reconnect_task`, timer FreeRTOS ponowień,
  `FTMS_STATE_CONNECTING` i ich testy znikają w tym tasku.
- `komentarz-dlaczego` — komentarz przy parametrach skanu mówi, czemu 30 ms co
  300 ms (≤10 s przy dzielonym radiu Wi-Fi); przy skrzynce, czemu wołający nie
  czekają (stan nasłuchu żyje tylko na hoście, a auto-connect woła z hosta);
  przy `s_retry_armed`, czemu callback sprawdza uzbrojenie (zatrzymany callout
  może mieć zdarzenie w kolejce); przy `is_central_busy`, czemu nasłuch nie
  blokuje reklamowania RSC.
- `bledy-zewnetrzne-api` — log odmowy `ble_gap_connect` podaje kod NimBLE i
  adres bieżni.
- `dok-ten-sam-commit`, `dok-nieaktualne-od-razu` — README o nasłuchu i bez
  `reconnect_policy` w commicie tego tasku.

**Tryb wykonania (rekomendacja):** subagent-per-task — zmiana zamknięta w
kliencie FTMS z jedną próbą na urządzeniu.

**Wykonawca (rekomendacja):** claude / capable — zadanie hosta NimBLE, NPL i
fake'i granicy GAP oraz kolejki hosta.

- [ ] **Krok 1: Wydziel cykl nasłuchu do `ftms_listen.c` bez zmiany zachowania**

- Przenieś z `ble_ftms_client.c` do `ftms_listen.c`: `s_reconnect_timer`,
  `s_reconnect_task_handle`, `s_saved_addr`, `s_saved_addr_type`,
  `s_should_reconnect`, `s_reconnect_policy`, `s_reconnect_attempts`,
  `s_had_working_connection`, `schedule_reconnect*`, `reconnect_task` (pętla
  woła `static void listen_step(void)`), `reconnect_timer_cb`, `connect_to`
  (jako `ftms_listen_start`), `ftms_client_cancel_reconnect`,
  `ftms_client_reconnect_now`, `ftms_client_get_reconnect_attempts`,
  `ftms_client_disconnect` (zamknięcie linku przez nowe
  `ftms_client_terminate_link()` w `ble_ftms_client.c`, bo uchwyt linku
  zostaje tam; deklaracja w `ftms_client_internal.h`).
- Gałęzie handlera GAP: sukces (linie 102-103) → `ftms_listen_on_connected()`;
  błąd (127-133) → `ftms_listen_on_connect_failed(status)`; disconnect: linie
  140-141 → `ftms_listen_on_link_lost()` (zapamiętuje `STREAMING` przed zmianą
  stanu jak dziś), linie 146-151 → `ftms_listen_resume()`; kolejność stan →
  `ftms_gatt_reset` → `s_conn_cb(false)` → planowanie bez zmian.
  `ftms_gap_event` przekazany do `ftms_listen_init`.
- `ftms_client_disconnect`: `ftms_client_cancel_reconnect()` zamiast
  bezpośredniego zapisu flagi i timera.
- W przeniesionym `ftms_client_disconnect` `xTimerStop(s_discovery_timer, 0)`
  zastępuje `ftms_client_discovery_done()` (już w `ftms_client_internal.h`,
  `ble_ftms_client.c:71-74`), bo timer discovery zostaje w `ble_ftms_client.c`.
- `CMakeLists.txt`: `ftms_listen.c` w `SRCS`.
- Weryfikacja i commit:

```bash
pio test -e native &&
  pio run -e seeed_xiao_esp32s3 &&
  git add components/ble_ftms_client &&
  git commit -m "tl-5u6: cykl nasłuchu wydzielony do ftms_listen.c"
```

Oczekiwany wynik: kod 0 — testy native i build przechodzą bez zmian w testach,
commit zawiera tylko `components/ble_ftms_client`.

- [ ] **Krok 2: Napisz failing test**

`test/test_ftms_listen/`: zastępcze nagłówki wzorem `test/test_ftms_state`
(`esp_err.h` z `ESP_FAIL`, `ESP_ERR_INVALID_STATE`; `freertos/FreeRTOS.h` z
`portMUX_TYPE` i sekcją krytyczną no-op, `freertos/timers.h`,
`freertos/task.h`, `freertos/semphr.h` (kopia wzorca
`test/test_ftms_state/freertos/semphr.h`, której wymaga `ftms_state.c:5`);
`host/ble_hs.h`, `host/ble_gap.h` z kodami z sekcji danych,
`BLE_HS_FOREVER`, makrami `BLE_GAP_*` i typami użytymi przez `ftms_listen.c`;
`nimble/nimble_npl.h` z typami zdarzenia, kolejki i calloutu;
`nimble/nimble_port.h`). Stand-iny deklarują też symbole kodu z kroku 1
(timer FreeRTOS, `xTaskCreate`, `xTaskNotifyGive`), żeby RED kompilował się
przed krokiem 4. Fake'i w `test_main.c` (także `ftms_client_terminate_link`,
`ftms_client_discovery_done`, `ftms_client_begin_session` z licznikami
wywołań i ustawianym wynikiem; deklaracja `ftms_client_begin_session` w
`ftms_client_internal.h` już w tym kroku, żeby RED się kompilował):

- `ble_gap_connect` zapisuje każde wywołanie (adres, typ, `duration_ms`,
  `scan_itvl`, `scan_window`) w kolejności i zwraca ustawiony `rc`;
  `ble_gap_conn_active` zwraca ustawioną wartość; `ble_gap_conn_cancel` i
  `ble_gap_disc_cancel` liczą wywołania i zwracają ustawiony `rc`; fake'i GAP
  zapisują wspólny dziennik kolejności wywołań;
- kolejka hosta: `ble_npl_eventq_put` dopisuje zdarzenie, `host_run()` testu
  wykonuje kolejkę do pustej; callout zapisuje ostatnie ticki i aktywność
  (`reset` → aktywny, `stop` → nieaktywny, `ble_npl_callout_is_active` ją
  zwraca); `expire_retry()` testu oznacza callout nieaktywnym i wykonuje
  callback (wygaśnięcie timera), `deliver_stale_retry()` wykonuje callback bez
  zmiany aktywności (zdarzenie, które czekało w kolejce);
  `ble_npl_time_ms_to_ticks32` przelicza 1:1.

Test dołącza `ftms_state.c` i `ftms_listen.c`; wpisy dziennika czyta przez API
`event_log`. Przypadki (dane z sekcji danych testów):

- `test_start_listens_forever_with_duty_cycle` — `ftms_listen_start(A, 0)` →
  `ESP_OK`, zero `ble_gap_connect` przed `host_run()`; po nim jedno z A, typ
  0, `duration_ms == BLE_HS_FOREVER`, `scan_itvl == 480`, `scan_window == 48`
  (jednostki 0,625 ms), stan `RECONNECTING`, ostatni wpis „Listening for
  66:55:44:33:22:11”.
- `test_latest_request_wins` — `ftms_listen_start(A, 0)`,
  `ftms_listen_start(B, 1)`, `host_run()`: jedno zdarzenie w kolejce, jedno
  `ble_gap_connect` z B typ 1.
- `test_refused_start_retries_after_2s` — `ble_gap_connect` zwraca
  `BLE_HS_EBUSY`: po `host_run()` callout z 2000 ticków, stan
  `RECONNECTING`, ostatni wpis „Listen refused for 66:55:44:33:22:11
  (rc=15)”.
- `test_start_begins_session_on_host` — `ftms_listen_start(A, 0)`: zero
  `ftms_client_begin_session` przed `host_run()`, jedno po nim.
- `test_switch_while_listening_keeps_session` — po starcie A
  (`ble_gap_conn_active` = 1) `ftms_listen_start(B, 1)`, `host_run()` →
  nadal jedno `ftms_client_begin_session` i jedno `ble_gap_connect`, ostatni
  wpis „Connect refused: listen pending”; `ftms_listen_on_connected()` →
  stan sesji bez nowego `begin_session` (link A kontynuuje sesję A). Task 2
  zastępuje ten przypadek przez `test_switch_waits_for_cancel`.
- `test_link_won_before_switch_keeps_session` — po starcie A test ustawia
  `STREAMING` (link A wygrał), `ftms_listen_start(B, 1)`, `host_run()` →
  nadal jedno `ftms_client_begin_session` i jedno `ble_gap_connect`, stan
  `STREAMING`, ostatni wpis „Connect refused: treadmill connected”.
- `test_connect_while_scanning_stops_scan_first` — test ustawia
  `SCANNING`, `ble_gap_disc_cancel` → 0: `ftms_listen_start(A, 0)`,
  `host_run()` → kolejność GAP `ble_gap_disc_cancel`, `ble_gap_connect` z A,
  stan `RECONNECTING`.
- `test_connect_refused_when_scan_stop_fails` — test ustawia `SCANNING`,
  `ble_gap_disc_cancel` → `BLE_HS_EBUSY`: `ftms_listen_start(A, 0)`,
  `host_run()` → zero `ble_gap_connect` i `ftms_client_begin_session`,
  callout nieuzbrojony, stan `SCANNING`, ostatni wpis „Scan stop failed
  (rc=15)”.
- `test_link_lost_relistens_at_once` — po starcie A
  `ftms_listen_on_link_lost()`: stan `RECONNECTING`; po
  `ftms_listen_resume()` callout z 0 ticków; `expire_retry()` → drugie
  `ble_gap_connect` z A, typ 0, `BLE_HS_FOREVER`.
- `test_connect_failed_retries_after_2s` — po starcie A
  `ftms_listen_on_connect_failed(BLE_HS_ETIMEOUT)`: callout 2000 ticków, stan
  `RECONNECTING`, ostatni wpis „Listen ended (status=13)”.
- `test_retry_skips_while_procedure_pending` — po odmowie (callout 2000)
  `ble_gap_conn_active` = 1, `expire_retry()` → brak nowego `ble_gap_connect`.
- `test_stale_retry_while_rearmed_is_ignored` — po odmowie (callout 2000,
  aktywny) `deliver_stale_retry()` → brak nowego `ble_gap_connect`;
  `expire_retry()` → drugie `ble_gap_connect` z A.
- `test_disconnect_ignores_queued_retry` — po odmowie (callout uzbrojony),
  `ble_gap_conn_active` = 0, `ble_gap_conn_cancel` → `BLE_HS_EALREADY`:
  `ftms_client_disconnect()` → `ESP_OK`, `host_run()`, potem
  `deliver_stale_retry()` (zdarzenie, które już czekało) → brak nowego
  `ble_gap_connect`; przypadek zostaje bez zmian w Task 2, gdzie rozłączenie
  przechodzi przez skrzynkę.
- `test_reconnect_now_rejected_outside_listening` — stan `IDLE`:
  `ftms_client_reconnect_now()` → `ESP_ERR_INVALID_STATE`, kolejka pusta.
- `test_reconnect_now_skips_retry_pause` — po odmowie (callout 2000)
  `ftms_client_reconnect_now()` → `ESP_OK`; po `host_run()` callout z 0
  ticków.

- [ ] **Krok 3: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_ftms_listen
```

Oczekiwany wynik: kod niezerowy — asercje failują: `ble_gap_connect` od razu
w wołającym zamiast po `host_run()`, `duration_ms` 3000 zamiast
`BLE_HS_FOREVER`, brak parametrów skanu (`NULL`), stan `CONNECTING`, odmowa
startu kończy w `IDLE`, timer FreeRTOS zamiast calloutu (zaległe zdarzenie
i rozłączenie nie mają czego zatrzymać). Inny powód (brak
symbolu, błąd nagłówka) → popraw stand-in, nie produkcję.

- [ ] **Krok 4: Zaimplementuj minimalnie**

- `ble_ftms_client.h`: usuń `FTMS_STATE_CONNECTING` z enuma; komentarz
  `ftms_client_connect`: zleca nasłuch zapisanej bieżni, połączenie przychodzi
  przy jej pierwszym ogłoszeniu.
- `ftms_listen.c`: skrzynka, budzenie, kroki hosta i callout według
  kontraktu; wspólne wywołanie GAP (`listen_now`) z parametrami:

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

- Usuń `reconnect_task`, timer FreeRTOS ponowień, `reconnect_policy`
  (include, `s_reconnect_policy`, `reset`/`after_failure`),
  `RECONNECT_FAST_MS` i `s_had_working_connection`.
- `ble_ftms_client.c` `ftms_client_connect`: przy zestawionym linku
  (`ftms_client_is_connected()`) `ESP_FAIL` (dziś tę odmowę zgłaszał
  `ble_gap_connect`; HTTP 500 `connect_failed`); inaczej
  `ftms_listen_start`. Ustawianie znacznika nowej sesji przechodzi do
  `ftms_client_begin_session` (krok hosta); przywracanie znacznika po
  odmowie i `s_connect_count` znikają.
- `ftms_client_disconnect`: gałąź `FTMS_STATE_CONNECTING` staje się
  `FTMS_STATE_RECONNECTING` z `ble_gap_conn_cancel()`; `BLE_HS_EALREADY`
  (przerwa przed wznowieniem) nie jest błędem. Rozłączenie przez skrzynkę —
  Task 2.
- `ftms_scan.c`: `treadmill_connected` korzysta z `ftms_client_is_connected()`
  (stany `DISCOVERING..STREAMING`); skan w nasłuchu może zwrócić `ESP_FAIL`
  (`EBUSY` z NimBLE) do Task 2.
- `main.c`: `is_central_busy` tylko `FTMS_STATE_SCANNING`; LED bez
  `FTMS_STATE_CONNECTING`.
- `rsc_adv_policy.h`: komentarz — centrala zajęta tylko przy skanie; nasłuch
  FTMS nie wstrzymuje reklamowania.
- Komentarze o źródłach zmian stanu bez usuniętego zadania `ftms_recon`:
  `ftms_state.c:11-13` i `ble_ftms_client.h:30-33` wymieniają host NimBLE i
  zadania HTTP.
- `CMakeLists.txt` klienta: usuń `reconnect_policy` z `REQUIRES`.
- `test/test_ftms_state/test_main.c`: każde `FTMS_STATE_CONNECTING` w
  `test_state_visible_inside_callback` i `test_no_callback_is_safe` zamień na
  `FTMS_STATE_RECONNECTING`, a z `not_connected` w `test_connected_states` je
  usuń.
- Usuń `components/reconnect_policy`, `test/test_reconnect_policy` i linię
  `symlink://components/reconnect_policy` w `platformio.ini`.
- `README.md` linie 33-35 — przed:

  ```markdown
  - **Auto-reconnect** — reconnects to the saved treadmill with exponential
    backoff (5 s up to 60 s), every 5 minutes after 10 minutes of failed
    attempts; "Connect now" in the web UI tries at once
  ```

  po (zdanie o Connect now znika w Task 3 razem z przyciskiem):

  ```markdown
  - **Auto-reconnect** — listens for the saved treadmill's advertisements and
    connects within seconds of it powering on; "Connect now" in the web UI
    skips the pause after a refused listen
  ```

  Usuń linię 255 `├── reconnect_policy/ …`.

- [ ] **Krok 5: Uruchom, potwierdź pass**

```bash
pio test -e native &&
  pio run -e seeed_xiao_esp32s3 &&
  ! grep -rq 'reconnect_policy\|FTMS_STATE_CONNECTING' components main test &&
  ! grep -q 'reconnect_policy' README.md &&
  ! grep -rq 's_had_working_connection\|reconnect_task' components &&
  ! grep -q 'reconnect_policy' platformio.ini
```

Oczekiwany wynik: kod 0 — `test_ftms_listen` i pozostałe testy native
przechodzą bez `test_reconnect_policy`, firmware się kompiluje, brak trafień
usuniętych nazw.

- [ ] **Krok 6: Próba na urządzeniu**

Warunki początkowe: zapisany adres bieżni, auto-connect włączony, bieżnia
wyłączona, na urządzeniu firmware sprzed zadania (backoff). Dwa obrazy o różnych
wersjach (`ota_upload.sh` odmawia wgrania wersji, którą urządzenie już ma):
`old.bin` — build gałęzi `main` w głównym checkoucie
(`pio run -e seeed_xiao_esp32s3` w `/home/michal/projects/treadlink`, kopia
`.pio/build/seeed_xiao_esp32s3/firmware.bin` do `/tmp/tl-5u6-old.bin`), `new.bin`
— build worktree. OTA wgrywa `TREADLINK_OTA_TOKEN="$(cat
~/.config/treadlink/ota-token)" time tools/flash/ota_upload.sh tread.local
<obraz>`; czas `real` to pomiar. „Nasłuch aktywny” = `/api/status` ma
`"reconnecting":true` i `"treadmill_connected":false`, a w
`http://tread.local/api/log` ostatni wpis „Listening for” z adresem bieżni
nie ma po sobie „Listen ended”, „Listen refused” ani „Treadmill connected”;
sprawdzaj go przed i po krokach 4-5 oraz przed transferem i po ponownym
`new.bin` w kroku 3. Okno pomiaru: przed włączeniem bieżni (albo przed
oczekiwaniem na brak połączenia) zanotuj `id` ostatniego wpisu `/api/log`;
nowe zdarzenia czytaj przez `/api/log?after=<id>` (pierścień 50 wpisów
nadpisuje stare, więc liczba wpisów nie mówi o nowych). Czas połączenia mierz
od włączenia bieżni do wpisu „Treadmill connected” w tym oknie. Poproś
użytkownika o kroki:

1. Na firmware sprzed zadania, zanim ruszy OTA: zegarek rozłączony od
   TreadLink szuka czujnika — zanotuj, czy widzi i łączy; potem rozłącz
   zegarek. Pomiar bazowy: wgraj `new.bin`; zanotuj czas.

   Każdy transfer w próbie (także bazowy) zaczynaj dopiero po wpisie
   „Firmware confirmed” z bieżącego uruchomienia w `/api/log` (obraz
   zatwierdza się po ~30 s pracy z siecią; wcześniejsze OTA może zwrócić
   `flash_failed`, `skills/flash-firmware/SKILL.md`). Czas mierzy zawsze to
   samo: `ota_upload.sh` od transferu przez restart do potwierdzenia
   wersji.
2. Po restarcie na nowym firmware nasłuch aktywny (auto-connect z callbacku
   synchronizacji hosta). Brak wpisu „Listening for” w ciągu 10 s → zatrzymaj
   plan: dalsze kroki nie testują nasłuchu.
3. Nasłuch aktywny przed transferem: wgraj `old.bin` (transfer obsługuje
   nowy firmware w nasłuchu); zanotuj czas i porównaj z bazowym; po
   transferze potwierdź wersję `old.bin` (`ota_upload.sh` kończy się po jej
   uruchomieniu; nasłuchu na starym obrazie nie sprawdzaj). Potem wgraj z
   powrotem `new.bin` i potwierdź nasłuch aktywny.
4. Nasłuch aktywny: panel — odświeżanie statusu i przełączanie zakładek bez
   opóźnień.
5. Nasłuch aktywny, zegarek wcześniej rozłączony od TreadLink: szuka czujnika,
   znajduje i łączy TreadLink.
6. Bieżnia wyłączona ~1 min → włączenie → połączenie ≤10 s.
7. Bieżnia wyłączona ≥15 min (powyżej dawnego progu 10 min) → włączenie →
   połączenie ≤10 s.
8. Wyłączenie bieżni w trakcie połączenia, ponowne włączenie → połączenie
   ≤10 s.

Warunki zatrzymania (zatrzymaj plan, zgłoś użytkownikowi, zapisz wynik):

- zegarek nie widzi TreadLink albo widzi, ale nie łączy → decyzja o oknach
  nasłuchu z pauzą reklamowania wraca do rozstrzygnięcia;
- OTA nie kończy się albo trwa >1,5× bazowego, panel zauważalnie wolniejszy →
  duty cycle wraca do rozstrzygnięcia;
- połączenie >10 s w kroku 6, 7 albo 8 → duty cycle wraca do rozstrzygnięcia.

Zapis wyniku:

```bash
bd update tl-5u6 --append-notes "Próba Task 1 (<data>): <wynik kroków 1-8>"
```

Oczekiwany wynik: kod 0, notatka w tickecie z wynikiem każdego kroku.

- [ ] **Krok 7: Commit**

```bash
git add -A components/ble_ftms_client components/reconnect_policy &&
  git add -A test/test_reconnect_policy test/test_ftms_listen &&
  git add test/test_ftms_state main/main.c platformio.ini README.md &&
  git add components/rsc_adv_policy/include/rsc_adv_policy.h &&
  git commit -m "tl-5u6: nasłuch ogłoszeń bieżni zamiast prób co X min"
```

Oczekiwany wynik: kod 0, commit z usuniętym `reconnect_policy`, nowym
`test_ftms_listen` i README; `git status` czysty.

## Task 2: Skan, connect i disconnect z panelu anulują nasłuch

**Pliki:**

- Zmodyfikuj: `components/ble_ftms_client/ftms_listen.c`
- Zmodyfikuj: `components/ble_ftms_client/ftms_listen.h`
- Zmodyfikuj: `components/ble_ftms_client/ble_ftms_client.c`
- Zmodyfikuj: `components/ble_ftms_client/ftms_client_internal.h:9-10`
- Zmodyfikuj: `components/ble_ftms_client/ftms_scan.c:31-52`
- Zmodyfikuj: `components/ble_ftms_client/include/ble_ftms_client.h`
- Zmodyfikuj: `components/web_server/treadmill_api.c:13-26`
- Zmodyfikuj: `components/web_server/treadmill_api.c:97-111`
- Utwórz: `test/test_ftms_listen/scan_unit.c`
- Zmodyfikuj: `test/test_ftms_listen/host/ble_hs.h`
- Zmodyfikuj: `test/test_ftms_listen/host/ble_gap.h`
- Utwórz: `test/test_treadmill_api/test_main.c`
- Utwórz: `test/test_treadmill_api/esp_http_server.h`
- Utwórz: `test/test_treadmill_api/esp_err.h`
- Test: `test/test_ftms_listen/test_main.c`

**Interfejsy:**

- Konsumuje (Task 1): skrzynka żądań, `listen_now`, `schedule_retry`,
  `s_retry_armed`, `ftms_listen_on_connect_failed(int status)`,
  `ftms_listen_on_connected`, `ftms_client_disconnect` w `ftms_listen.c`,
  `ftms_client_terminate_link`. NimBLE `int ble_gap_conn_cancel(void)`,
  `int ble_gap_conn_find_by_addr(const ble_addr_t *, struct
  ble_gap_conn_desc *)`, `int ble_gap_terminate(uint16_t, uint8_t)`;
  anulowanie kończy się zdarzeniem `BLE_GAP_EVENT_CONNECT` ze statusem
  `BLE_HS_EAPP` albo, gdy kontroler zdążył, zestawionym linkiem (status 0).
  Kontroler może też zestawić link, zanim host zgłosi go callbackiem
  (`ble_gap_conn_active()` = 0, link już w tablicy połączeń).
- Produkuje: rodzaje żądań skrzynki „nasłuchuj adresu” (Task 1), „skanuj”,
  „rozłącz”. Krok hosta wykonuje najnowsze żądanie (najnowsza intencja
  użytkownika: Scan po Stop skanuje, Stop po Scan zatrzymuje); gdy trwa
  anulowanie (`s_stopping`), host odkłada skrzynkę do jego końca i wtedy
  bierze najnowsze żądanie. Zastąpiony skan jest obserwowalny jako puste
  wyniki: `ftms_client_scan_start` zeruje wyniki przed zapisem żądania (jak
  dziś `s_scan_count = 0` w wołającym), więc `doScan` panelu
  (`index.html:675-692`) po 200 pokazuje pustą listę, nie wyniki poprzedniego
  skanu.
- Produkuje: krok hosta `stop_listening` (`static`) przed „nasłuchuj” i
  „skanuj”:
  - link zestawiony (`ftms_client_is_connected()`) → odmowa: log i `'W'`
    „Connect refused: treadmill connected” albo „Scan refused: treadmill
    connected”, bez zmiany flagi i calloutu (utrata A nadal wznawia nasłuch A);
  - stan `SCANNING` (skan trwa; sprawdzany pierwszy, przed zmianą stanu,
    flagi, celu i sesji) → `ble_gap_disc_cancel()`: 0 albo `BLE_HS_EALREADY`
    → stan `IDLE`, dalej od razu; inny `rc` → `'E'` „Scan stop failed
    (rc=N)”, stan zostaje `SCANNING`, żądanie porzucone bez
    `ble_gap_connect`, `ble_gap_disc` i uzbrajania calloutu, cel i sesja bez
    zmian. Ta gałąź zastępuje kontrolę `SCANNING` ze startu Task 1 (start
    przychodzi już po `stop_listening`; testy Task 1
    `test_connect_while_scanning_*` dalej przechodzą);
  - inaczej flaga `false`, `s_retry_armed = false`, stop calloutu, dalej:
  - `ble_gap_conn_active()` → `ble_gap_conn_cancel()`: 0 → `s_stopping =
    true`, koniec przy zdarzeniu niżej; inny `rc` → log i `'E'` „Listen stop
    failed (rc=N)”, żądanie porzucone, stan zostaje `RECONNECTING` (koniec
    procedury przy fladze `false` da `IDLE` przez
    `ftms_listen_on_connect_failed`);
  - brak procedury, ale `ble_gap_conn_find_by_addr` z zapamiętanym adresem =
    0 (link przed callbackiem albo link, którego zerwanie wcześniej
    odmówiono) → `drop_link(handle)` (niżej): zerwanie w toku →
    `s_stopping = true`, koniec przy jego rozłączeniu; odmowa → żądanie
    porzucone;
  - brak procedury i linku → stan `IDLE`, dalej od razu.
- `drop_link(handle)` (`static`, host): zapamiętuje uchwyt jako odrzucony,
  `ble_gap_terminate(handle, BLE_ERR_REM_USER_CONN_TERM)`: 0 albo
  `BLE_HS_EALREADY` (zrywanie już trwa) → zerwanie w toku; inny `rc`
  (`ble_gap.c:8218-8225` zwraca go przed oznaczeniem linku jako zrywanego,
  więc rozłączenie nie nadejdzie) → zapomina uchwyt, `s_stopping = false`,
  `'E'` „Listen stop failed (rc=N)”, stan `IDLE`, oczekujące żądanie
  porzucone, skrzynka wolna. Link zostaje w tablicy połączeń; następne
  „rozłącz” albo zmiana celu znajdzie go `ble_gap_conn_find_by_addr` i zerwie
  ponownie.
- Koniec anulowania (host, z handlera): `ftms_listen_on_connect_failed` przy
  `s_stopping`; `ftms_listen_on_link_down` dla odrzuconego uchwytu. Oba:
  `s_stopping = false`, stan `IDLE`, krok najnowszego żądania. Link wygrany w
  trakcie anulowania jest zrywany, a żądanie czeka na jego rozłączenie, żeby
  następny `ble_gap_connect` nie trafił na zajęty slot
  (`CONFIG_BT_NIMBLE_MAX_CONNECTIONS=2`, drugi trzyma zegarek).
- Produkuje: `bool ftms_listen_on_link_up(uint16_t conn_handle)` — obsługa
  `BLE_GAP_EVENT_CONNECT` status 0 na hoście: przy fladze i bez `s_stopping`
  → `ftms_listen_on_connected()`, `true` (handler prowadzi link dalej);
  inaczej `drop_link(conn_handle)`, `false` (handler pomija stan, GATT i
  callback); bez `s_stopping` stan `RECONNECTING` → `IDLE`.
- Produkuje: `bool ftms_listen_on_link_down(uint16_t conn_handle)` — obsługa
  `BLE_GAP_EVENT_DISCONNECT` na hoście: dla odrzuconego uchwytu zapomina go,
  przy `s_stopping` kończy anulowanie i zwraca `true` (handler pomija resztę);
  dla innego uchwytu nic i `false`.
- Dalszy krok po `stop_listening`: „nasłuchuj” → start z Task 1 (z
  `ftms_client_begin_session()`; odmowa „listen pending” z Task 1 znika, bo
  `stop_listening` kończy procedurę przed startem; w
  `test/test_ftms_listen/test_main.c` `test_switch_while_listening_keeps_session`
  ustępuje `test_switch_waits_for_cancel` z asercją jednego
  `begin_session` przed końcem anulowania); „skanuj” →
  `ftms_scan_begin()` (`ftms_client_internal.h`, `ftms_scan.c`: zerowanie
  wyników, stan `SCANNING`, `ble_gap_disc`; błąd → `IDLE` i `'E'` „Scan start
  failed”).
- Krok „rozłącz”: `ftms_client_discovery_done()` na hoście, flaga `false`,
  `s_retry_armed = false`, stop calloutu (rozłączenie na żądanie wyłącza
  ponawianie, jak dziś); link zestawiony → `ftms_client_terminate_link()`:
  sukces → `IDLE`, błąd → `'E'` „Disconnect failed”, stan bez zmiany; bez
  zestawionego linku → `stop_listening` i jego wynik, bez nadpisywania stanu:
  skan → wynik gałęzi `SCANNING` (odmowa zostawia `SCANNING`, żeby ponowny
  Stop znów anulował); anulowanie procedury 0 → `s_stopping`, `IDLE` przy
  `ftms_listen_on_connect_failed`; odmowa anulowania → `RECONNECTING` do
  zdarzenia kończącego procedurę, potem `IDLE` bez ponowienia (flaga
  `false`); link bez callbacku → `drop_link`; brak procedury i linku →
  `IDLE` od razu.
- Publiczne wejścia (wołający nie czekają): `ftms_client_disconnect` →
  żądanie „rozłącz”, `ESP_OK`; `ftms_client_scan_start` → przy zestawionym
  linku `ESP_ERR_INVALID_STATE` (409 jak dziś), inaczej zerowanie wyników i
  żądanie „skanuj”, `ESP_OK`; `ftms_client_connect` jak w Task 1 (`ESP_FAIL`
  przy zestawionym linku). Wynik operacji GAP widać w `/api/status` i
  `/api/log`.
- Produkuje (`treadmill_api.c`): `POST /api/scan` → 200 `scanning` albo 409
  `treadmill_connected`; gałąź 500 `scan_failed` znika (wynik nie przychodzi
  już synchronicznie; „Scan start failed” loguje host). `POST /api/connect`
  zapisuje cel (`settings_save_treadmill`, `s_on_saved`) dopiero po `ESP_OK`
  z `ftms_client_connect`; przy 500 `connect_failed` zapis i nazwa w statusie
  zostają przy A. Odmowa po stronie hosta (anulowanie odrzucone przez NimBLE)
  zostawia zapisany B: to ostatni wybór użytkownika, a po restarcie
  auto-connect nasłuchuje go od nowa.

**Wzorce:**

- `components/ble_ftms_client/ftms_scan.c:33-52` — `ftms_client_scan_start`
  zwraca stan do `IDLE` i `ESP_FAIL` przy błędzie startu; to samo robi
  `ftms_scan_begin` na hoście.
- `components/ble_ftms_client/ble_ftms_client.c:71-74` —
  `ftms_client_discovery_done` zatrzymuje nadzór discovery.

**Reguły stosowalne:**

- `tdd-test-najpierw`, `tdd-minimalna-implementacja`, `tdd-jedna-intencja` —
  każdy wynik anulowania, skanu i rozłączenia zaczyna osobny test native.
- `tdd-zachowanie-nie-implementacja` — efekty sprawdzane na granicy GAP
  (kolejność `ble_gap_connect`, `ble_gap_conn_cancel`, `ble_gap_terminate`,
  `ble_gap_disc`), stanem, dziennikiem i wynikami skanu; zapis celu przez
  odpowiedź HTTP i wywołania `settings_save_treadmill`, nie polami `static`.
- `funkcja-jawne-efekty` — obsługa zdarzeń linku nazwana `on_link_up` i
  `on_link_down`, bo zmienia stan nasłuchu, a wynik mówi handlerowi, czy
  pominąć resztę.
- `zero-martwego-kodu` — gałąź 500 `scan_failed` w `handler_scan` znika razem
  z synchronicznym błędem startu skanu.
- `funkcja-jedna-rzecz` — anulowanie w jednym kroku hosta, wołanym przez
  scan, connect i disconnect.
- `komentarz-dlaczego` — komentarz mówi, czemu żądanie czeka na koniec
  procedury (NimBLE kończy anulowanie zdarzeniem później, a
  `ble_gap_disc`/`ble_gap_connect` do tego czasu odmawiają) i czemu po
  zerwaniu wygranego linku czeka na jego rozłączenie (slot połączenia).

**Tryb wykonania (rekomendacja):** subagent-per-task — osobny przypadek nasłuchu
z własną próbą na urządzeniu.

**Wykonawca (rekomendacja):** claude / capable — kolejność żądań i zdarzeń GAP
na kolejce hosta.

- [ ] **Krok 1: Napisz failing test**

`test/test_ftms_listen/test_main.c`; fake `ble_gap_conn_cancel` zwraca ustawiony
`rc` i liczy wywołania; fake `ble_gap_conn_find_by_addr` zwraca 0 z ustawionym
uchwytem albo `BLE_HS_ENOTCONN` (7); fake `ble_gap_terminate` zapisuje uchwyt i
zwraca ustawiony `rc` (fake'i `ftms_client_terminate_link` i
`ftms_client_discovery_done` z Task 1); wszystkie fake'i GAP zapisują
wspólny dziennik kolejności wywołań. Dane: A =
`{0x11, 0x22, 0x33, 0x44, 0x55, 0x66}` typ 0, B = `{0xA1, 0xA2, 0xA3, 0xA4,
0xA5, 0xA6}` typ 1. Każdy przypadek zaczyna od `ftms_listen_start(A, 0)`,
`host_run()` i `ble_gap_conn_active` = 1, chyba że podano inaczej. Atrapy
idą za NimBLE: przed zdarzeniem kończącym procedurę
(`ftms_listen_on_connect_failed`, `ftms_listen_on_link_up`) test ustawia
`ble_gap_conn_active` = 0, a przed `ftms_listen_on_link_down(h)` usuwa
uchwyt z atrapy tablicy połączeń (`ble_gap_conn_find_by_addr` zwraca
`BLE_HS_ENOTCONN`), bo NimBLE zgłasza rozłączenie po usunięciu linku, a
callback od razu wykonuje oczekujące żądanie:

- `test_switch_waits_for_cancel` — cancel 0: `ftms_listen_start(B, 1)`,
  `host_run()` → jedno `ble_gap_conn_cancel`, nadal jedno `ble_gap_connect`;
  `ble_gap_conn_active` = 0, `ftms_listen_on_connect_failed(BLE_HS_EAPP)` →
  drugie `ble_gap_connect` z B typ 1, stan `RECONNECTING`; jedno
  `ftms_client_begin_session` przed końcem anulowania, drugie po nim.
- `test_link_won_during_cancel_is_dropped_before_switch` — cancel 0, żądanie
  B, `host_run()`; `ftms_listen_on_link_up(7)` → `false`, nadal jedno
  `ble_gap_connect`; `ftms_listen_on_link_down(7)` → `true` → drugie
  `ble_gap_connect` z B typ 1.
- `test_refused_drop_of_won_link_drops_request` — cancel 0, żądanie B,
  `host_run()`; terminate `BLE_HS_EBUSY`: `ftms_listen_on_link_up(7)` →
  `false`, stan `IDLE`, ostatni wpis „Listen stop failed (rc=15)”, jedno
  `ble_gap_connect` (B porzucone).
- `test_disconnect_retries_drop_after_refusal` — jak wyżej do odmowy; potem
  `ble_gap_conn_find_by_addr` → uchwyt 7, terminate 0:
  `ftms_client_disconnect()`, `host_run()` → drugie `ble_gap_terminate(7)`;
  `ftms_listen_on_link_down(7)` → `true`, stan `IDLE`.
- `test_unreported_link_is_dropped_before_switch` — `ble_gap_conn_active` = 0,
  `ble_gap_conn_find_by_addr` → uchwyt 7, terminate 0: żądanie B, `host_run()`
  → `ble_gap_terminate(7)`, nadal jedno `ble_gap_connect`;
  `ftms_listen_on_link_down(7)` → `true` → drugie `ble_gap_connect` z B.
- `test_unreported_link_already_terminating_waits` — jak wyżej, terminate
  `BLE_HS_EALREADY`: po `ftms_listen_on_link_down(7)` drugie
  `ble_gap_connect` z B.
- `test_refused_terminate_drops_request` — jak wyżej, terminate `BLE_HS_EBUSY`:
  jedno `ble_gap_connect` (A), stan `IDLE`, ostatni wpis „Listen stop failed
  (rc=15)”; późne `ftms_listen_on_link_up(7)` → `false`.
- `test_refused_cancel_drops_request` — cancel `BLE_HS_EBUSY`: żądanie B,
  `host_run()` → jedno `ble_gap_connect`, stan `RECONNECTING`, ostatni wpis
  „Listen stop failed (rc=15)”; potem
  `ftms_listen_on_connect_failed(BLE_HS_EAPP)` → stan `IDLE`, callout
  nieuzbrojony, jedno `ble_gap_connect`.
- `test_switch_refused_with_live_link_keeps_relisten` —
  `ftms_listen_on_link_up(7)` → `true`, test ustawia `STREAMING`: żądanie B,
  `host_run()` → zero `ble_gap_conn_cancel`, ostatni wpis „Connect refused:
  treadmill connected”; `ftms_listen_on_link_lost()`, `ftms_listen_resume()`,
  `expire_retry()` → drugie `ble_gap_connect` z A typ 0.
- `test_latest_request_after_cancel_wins` — cancel 0: żądanie B, `host_run()`,
  potem `ftms_client_disconnect()`, `host_run()`; potem
  `ftms_listen_on_connect_failed(BLE_HS_EAPP)` → jedno `ble_gap_connect` (A),
  stan `IDLE`.
- `test_stale_retry_after_switch_is_ignored` — `ble_gap_connect` dla A
  odmawia (`BLE_HS_EBUSY`, callout 2000), `ble_gap_conn_active` = 0: żądanie
  B, `host_run()` → drugie `ble_gap_connect` z B; `deliver_stale_retry()`
  (zdarzenie starego calloutu) → brak trzeciego.
- `test_stale_retry_after_refused_switch_waits_2s` — jak wyżej, ale
  `ble_gap_connect` odmawia także B: po `host_run()` callout 2000 (aktywny);
  `deliver_stale_retry()` → nadal dwa `ble_gap_connect`; `expire_retry()` →
  trzecie z B typ 1.
- `test_disconnect_stops_discovery_on_host` — test ustawia `DISCOVERING` po
  `ftms_listen_on_link_up(7)`: `ftms_client_disconnect()` → `ESP_OK`, zero
  `discovery_done` i terminate przed `host_run()`; po nim jedno
  `discovery_done`, jedno terminate, stan `IDLE`.
- `test_disconnect_reports_failed_close` — jak wyżej, terminate `ESP_FAIL`:
  stan `DISCOVERING`, ostatni wpis „Disconnect failed”.
- `test_disconnect_refused_cancel_waits_for_event` — start A
  (`RECONNECTING`), `ble_gap_conn_cancel` → `BLE_HS_EBUSY`:
  `ftms_client_disconnect()`, `host_run()` → stan `RECONNECTING`, ostatni wpis
  „Listen stop failed (rc=15)”, callout nieaktywny; `ble_gap_conn_active` = 0,
  `ftms_listen_on_connect_failed(BLE_HS_EAPP)` → stan `IDLE`, callout
  nieaktywny, nadal jedno `ble_gap_connect`.
- `test_disconnect_in_retry_pause_goes_idle` — odmowa startu (callout 2000),
  `ble_gap_conn_active` = 0, `ble_gap_conn_find_by_addr` → `BLE_HS_ENOTCONN`:
  `ftms_client_disconnect()`, `host_run()` → stan `IDLE`, zero
  `ble_gap_conn_cancel` i `ble_gap_terminate`
  (`test_disconnect_ignores_queued_retry` z Task 1 dalej sprawdza zaległe
  ponowienie).
- `test_scan_waits_for_cancel` — w `test/test_ftms_listen/scan_unit.c`:
  `#pragma GCC diagnostic ignored "-Wunused-parameter"` (nieużyty `arg` w
  `scan_gap_event`, `-Wextra -Werror` z `platformio.ini:21`), potem `#include`
  `ftms_scan.c` (osobna jednostka kompilacji, bo `ftms_scan.c` i
  `ftms_state.c` definiują ten sam `static const char *TAG`; PlatformIO
  kompiluje każdy `.c` katalogu testu, a funkcje `ftms_*` łączą się z
  `test_main.c`); fake `ble_gap_disc` liczy wywołania; stand-iny
  `ble_hs_adv_parse_fields`, `ble_uuid_u16` i typów skanu. Cancel 0:
  `ftms_client_scan_start()` → `ESP_OK`; `host_run()` → zero `ble_gap_disc`;
  `ble_gap_conn_active` = 0, `ftms_listen_on_connect_failed(BLE_HS_EAPP)` →
  jedno `ble_gap_disc`, stan `SCANNING`.
- `test_replaced_scan_leaves_no_stale_results` — w `scan_unit.c`; helper
  `scan_unit_seed_result()` ustawia jeden wynik poprzedniego skanu (w tej
  jednostce widać `s_scan_count`): `ftms_client_scan_start()` → `ESP_OK`,
  `ftms_client_get_scan_results` daje 0 wyników; `ftms_client_disconnect()`,
  cancel 0, `host_run()`, `ftms_listen_on_connect_failed(BLE_HS_EAPP)` →
  zero `ble_gap_disc`, stan `IDLE`, nadal 0 wyników.
- `test_stop_cancels_running_scan` — `ble_gap_conn_active` = 0:
  `ftms_client_scan_start()`, `host_run()` → jedno `ble_gap_disc`, stan
  `SCANNING`; `ftms_client_disconnect()`, `host_run()` → jedno
  `ble_gap_disc_cancel` po `ble_gap_disc` (fake liczy), stan `IDLE`.
- `test_refused_scan_stop_keeps_scanning` — jak wyżej do `SCANNING`, fake
  `ble_gap_disc_cancel` → `BLE_HS_EBUSY`: `ftms_client_disconnect()`,
  `host_run()` → stan `SCANNING`, ostatni wpis „Scan stop failed (rc=15)”.
- `test_scan_stop_retry_after_refusal` — jak wyżej do odmowy; fake → 0:
  `ftms_client_disconnect()`, `host_run()` → drugie `ble_gap_disc_cancel`,
  stan `IDLE`.
- `test_switch_after_scan_stops_scan_first` — przygotowanie jak w
  `test_stop_cancels_running_scan` (wspólny start A zostaje: jedno
  `ble_gap_connect` z A, potem `ble_gap_conn_active` = 0 i skan do
  `SCANNING`), cancel → 0: `ftms_listen_start(B, 1)`, `host_run()` →
  dziennik GAP od początku testu: `ble_gap_connect` z A, `ble_gap_disc`,
  `ble_gap_disc_cancel`, `ble_gap_connect` z B; stan `RECONNECTING`.
- `test_switch_refused_when_scan_stop_fails` — to samo przygotowanie,
  `ble_gap_disc_cancel` → `BLE_HS_EBUSY`; test zapamiętuje liczniki przed B
  (`ble_gap_connect` = 1, `ftms_client_begin_session` = 1):
  `ftms_listen_start(B, 1)`, `host_run()` → oba liczniki nadal 1 (przyrost
  0), callout nieaktywny, stan `SCANNING`, ostatni wpis „Scan stop failed
  (rc=15)”.
- `test_scan_start_refused_by_host_logs` — `ble_gap_conn_active` = 0, fake
  `ble_gap_disc` zwraca `BLE_HS_EBUSY`: `ftms_client_scan_start()` →
  `ESP_OK`, `host_run()` → stan `IDLE`, ostatni wpis „Scan start failed”.
- `test_scan_refused_with_live_link` — `ftms_listen_on_link_up(7)` → `true`,
  test ustawia `STREAMING`: `ftms_client_scan_start()` →
  `ESP_ERR_INVALID_STATE`, kolejka hosta pusta.

`test/test_treadmill_api/`: `esp_http_server.h` (stand-in: `httpd_req_t`,
`httpd_handle_t`, `httpd_uri_t` z polami `uri`, `method`, `handler`,
`HTTP_GET`, `HTTP_POST`; `esp_err.h` z katalogu testu jak w
`test/test_settings_api`); `test_main.c` dołącza
`../../components/web_server/treadmill_api.c` (nagłówki `http_json.h`,
`http_routes.h` z katalogu źródła; `cJSON`, `config_model`, `event_log`,
`settings_core` z `lib_deps` środowiska native). Fake'i: `http_json_receive`
parsuje ustawiony tekst żądania przez `cJSON_Parse`; `http_json_send` i
`http_json_send_obj` zapisują status i treść; `http_routes_register` zapisuje
tablicę tras (test woła handler po `uri`); `settings_save_treadmill` liczy
wywołania i zapisuje adres, typ, nazwę; `ftms_client_connect`,
`ftms_client_scan_start`, `ftms_client_disconnect`,
`ftms_client_reconnect_now`, `ftms_client_get_scan_results` zwracają
ustawione wyniki. `treadmill_api_register` z callbackiem zapisu, który liczy
wywołania. Żądanie connect: `{"addr":"66:55:44:33:22:11","addr_type":0,
"name":"A"}`.

- `test_refused_connect_keeps_saved_target` — `ftms_client_connect` →
  `ESP_FAIL`: odpowiedź `500 Internal Server Error`
  `{"error":"connect_failed"}`, zero `settings_save_treadmill` i callbacku
  zapisu.
- `test_accepted_connect_saves_target` — `ESP_OK`: `200 OK`
  `{"status":"connecting"}`, jedno `settings_save_treadmill` z
  `66:55:44:33:22:11`, typ 0, nazwą `A`; jeden callback zapisu.

Odmowę hosta po 200 (zapis zostaje przy nowym celu) gwarantuje granica
modułów, nie test jednostkowy: zapis robi wyłącznie `treadmill_api.c`, a
komponent `ble_ftms_client` nie zależy od `settings` (`CMakeLists.txt`
`REQUIRES` bez `settings`, krok 4 sprawdza brak `settings_` w jego źródłach),
więc żaden krok hosta nie może zapisu cofnąć. Ścieżkę odmowy hosta testuje
`test_refused_cancel_drops_request` w `test_ftms_listen`.

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_ftms_listen; pio test -e native -f test_treadmill_api
```

Oczekiwany wynik: obie komendy z kodem niezerowym. `test_ftms_listen`:
kompilacja failuje na brakujących `ftms_listen_on_link_up`,
`ftms_listen_on_link_down` i `ftms_scan_begin`; dodaj deklaracje i szkielety
(`true`, `false`, `0`) i uruchom ponownie: failują asercje stanu, dziennika,
wyników skanu i kolejności GAP, nie kompilacja (dzisiejsze
`ftms_client_scan_start` i `ftms_client_disconnect` wołają GAP od razu w
wołającym). `test_treadmill_api`: `test_refused_connect_keeps_saved_target`
failuje, bo `handler_connect` zapisuje cel przed connectem; drugi przypadek
przechodzi. Inny powód (brak symbolu w stand-inie) → popraw stand-in.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- `ftms_listen.c`: rodzaje żądań, `stop_listening`, `s_stopping`, odrzucony
  uchwyt i kroki „skanuj”/„rozłącz” według kontraktu;
  `drop_link`, `ftms_listen_on_link_up`, `ftms_listen_on_link_down`;
  `ftms_client_cancel_reconnect` znika z `ftms_listen.c` i
  `ftms_client_internal.h`; `ftms_client_disconnect` zleca „rozłącz”.
- Handler GAP w `ble_ftms_client.c`:
  - `BLE_GAP_EVENT_CONNECT` status 0 i `!ftms_listen_on_link_up(handle)` →
    log, bez zmiany stanu, `ftms_gatt_start` i `s_conn_cb` (link zrywa
    nasłuch).
  - status ≠ 0 → `ftms_listen_on_connect_failed(status)`.
  - `BLE_GAP_EVENT_DISCONNECT` i `ftms_listen_on_link_down(handle)` → tylko
    log, bez zmiany stanu, `ftms_gatt_reset` i `s_conn_cb`.
- `ftms_scan.c`: dzisiejsze ciało startu jako `ftms_scan_begin` z
  `event_log('E', "Scan start failed")`; `ftms_scan_clear_results` (zerowanie
  `s_scan_count`); obie deklaracje w `ftms_client_internal.h`.
  `ftms_client_scan_start` przenosi się do `ftms_listen.c` według kontraktu
  (zerowanie przez `ftms_scan_clear_results`, potem żądanie „skanuj”), więc
  moduł skanu nie woła nasłuchu.
- `treadmill_api.c` `handler_connect`: warunkiem zapisu jest wynik
  `ftms_client_connect`, nie wynik wysłania odpowiedzi. Kolejność:
  `ftms_client_connect` ≠ `ESP_OK` → `event_log('E', …)`, 500
  `connect_failed`, bez `save_treadmill` i callbacku; `ESP_OK` →
  `save_treadmill` (zapis i `s_on_saved`) → 200 `connecting`.
  `start_connection` znika (jego log „Connecting to …” i obie odpowiedzi
  przechodzą do `handler_connect`). Komentarz:
  odrzucony connect nie zmienia celu auto-connectu. `handler_scan` bez
  gałęzi 500.
- `ble_ftms_client.h`: komentarze `ftms_client_scan_start` i
  `ftms_client_disconnect` — zlecają operację, wynik w stanie.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio test -e native &&
  pio run -e seeed_xiao_esp32s3 &&
  ! grep -rq 'ftms_client_cancel_reconnect\|scan_failed' components &&
  ! grep -q 'settings' components/ble_ftms_client/CMakeLists.txt &&
  ! grep -rq 'settings_' components/ble_ftms_client
```

Oczekiwany wynik: kod 0 — testy native przechodzą, firmware się kompiluje,
stara nazwa zniknęła.

- [ ] **Krok 5: Próba na urządzeniu**

Wgraj firmware skillem `flash-firmware`. Zegarek podłączony do TreadLink przez
całą próbę. Dane A przed próbą: włącz A, `curl -X POST
http://tread.local/api/scan`, po 12 s `curl http://tread.local/api/scan/results`
— zanotuj `addr`, `addr_type` i `name` wpisu A; wyłącz A. `CONNECT_A` = `curl
-X POST http://tread.local/api/connect -H 'Content-Type: application/json' -d
'{"addr":"<addr A>","addr_type":<addr_type A>,"name":"<name A>"}'` (te same
pola, więc zapis A się nie zmienia).

Przygotowanie przed każdym punktem: bieżnia A wyłączona; `curl -X POST
http://tread.local/api/disconnect` → 200; po 12 s (koniec ewentualnego skanu)
`CONNECT_A` → 200; nasłuch aktywny: `/api/status` ma `"reconnecting":true` i
`"treadmill_connected":false`, a w `/api/log` ostatni wpis „Listening for
`<addr A>`” nie ma po sobie „Listen ended”, „Listen refused”, „Listen stop
failed” ani „Treadmill connected” (taki wpis = przerwa przed ponowieniem;
czekaj na kolejne „Listening for”, najwyżej 10 s, potem zatrzymaj próbę);
zanotuj `id` ostatniego wpisu — „brak połączenia” i „brak wpisu” w punkcie
dotyczą tylko `/api/log?after=<id>`.
Poproś użytkownika o kroki:

1. `curl -X POST http://tread.local/api/scan` → 200; po 1 s `/api/status` ma
   `"reconnecting":false`; po 12 s `/api/scan/results` odpowiada 200;
   włączenie A → brak połączenia przez 30 s; dopiero potem drugi `POST
   /api/scan` → 200, a po 12 s `/api/status` nie ma stanu skanowania;
   wyłączenie A.
2. `curl -X POST http://tread.local/api/connect -H 'Content-Type:
   application/json' -d '{"addr":"A6:A5:A4:A3:A2:A1","addr_type":1,"name":"B"}'`
   (B nieistniejąca) → 200; po 1 s `"reconnecting":true` i ostatni wpis
   nasłuchu „Listening for A6:A5:A4:A3:A2:A1”; włączenie A → brak połączenia z
   A przez 30 s, w dzienniku brak „Treadmill connected”; wyłączenie A.
3. `curl -X POST http://tread.local/api/disconnect` → 200; po 1 s
   `/api/status` ma `"reconnecting":false`; włączenie A → brak połączenia przez
   30 s; wyłączenie A.
4. Panel: Stop Reconnecting → „Disconnected”; przygotowanie; Scan for
   different treadmill → lista (pusta przy wyłączonej bieżni), stan nie wisi w
   „Scanning”; włączenie A, Scan, Connect z listy → połączenie (zapis A z
   wyniku skanu, ta sama nazwa i typ).

Stan końcowy: A połączona i zapisana jak przed próbą. Odpowiedź inna niż
oczekiwana, stan wiszący po 10 s albo połączenie ze starym adresem →
zatrzymaj plan i zgłoś użytkownikowi z wpisami dziennika.

```bash
bd update tl-5u6 --append-notes "Próba Task 2 (<data>): <wynik punktów 1-4>"
```

Oczekiwany wynik: kod 0, notatka w tickecie z wynikiem każdego punktu.

- [ ] **Krok 6: Commit**

```bash
git add components/ble_ftms_client test/test_ftms_listen &&
  git add components/web_server/treadmill_api.c test/test_treadmill_api &&
  git commit -m "tl-5u6: skan, connect i disconnect z panelu anulują nasłuch"
```

Oczekiwany wynik: kod 0, `git status` czysty.

## Task 3: Panel „Czekam na bieżnię…” bez licznika prób i Connect now

**Pliki:**

- Zmodyfikuj: `components/api_json/include/api_json.h:30-31`
- Zmodyfikuj: `components/api_json/api_json.c:157-158`
- Zmodyfikuj: `components/web_server/web_server.c:79-80`
- Zmodyfikuj: `components/web_server/treadmill_api.c:120-150`
- Zmodyfikuj: `components/web_server/treadmill_api.h:9-10`
- Zmodyfikuj: `components/ble_ftms_client/ftms_listen.c`
- Zmodyfikuj: `components/ble_ftms_client/ftms_listen.h`
- Zmodyfikuj: `components/ble_ftms_client/ble_ftms_client.c`
- Zmodyfikuj: `test/test_ftms_listen/test_main.c`
- Zmodyfikuj: `test/test_treadmill_api/test_main.c`
- Zmodyfikuj: `components/ble_ftms_client/include/ble_ftms_client.h:44-57`
- Zmodyfikuj: `components/web_server/web/index.html:204-211`
- Zmodyfikuj: `components/web_server/web/index.html:548-597`
- Zmodyfikuj: `components/web_server/web/index.html:729-740`
- Zmodyfikuj: `README.md:33-35`
- Zmodyfikuj: `.github/workflows/build.yml:26-27`
- Utwórz: `tools/panel_render.test.mjs`
- Test: `test/test_api_json/test_main.c:60-110`

**Interfejsy:**

- Konsumuje: `FTMS_STATE_RECONNECTING` jako nasłuch (Task 1); pole
  `reconnecting` statusu JSON zostaje.
- Produkuje: status JSON bez klucza `reconnect_attempts`; brak trasy
  `POST /api/reconnect`; brak `ftms_client_reconnect_now` i
  `ftms_client_get_reconnect_attempts`.
- Produkuje: panel przy `treadmill_connected:false`, `reconnecting:true` —
  `#st-tm` i `#recon-status` z tekstem `Czekam na bieżnię…`, blok
  `#tm-reconnecting` widoczny, w nim przyciski Stop Reconnecting i Scan for
  different treadmill, bez Connect now.

**Wzorce:**

- `test/test_api_json/test_main.c:95-110` — asercja pełnego JSON statusu
  literałem.
- `tools/cmake_cache_guard_test.py` i krok „Test scripts” w
  `.github/workflows/build.yml:26-27` — testy narzędzi poza `pio test`.

**Reguły stosowalne:**

- `zero-martwego-kodu` — licznik prób, `s_reconnect_attempts`, handler,
  żądanie „ponów teraz” i funkcja JS `doReconnectNow` znikają razem z
  przyciskiem.
- `tdd-test-najpierw`, `tdd-jedna-intencja` — najpierw asercja JSON bez
  `reconnect_attempts` i osobne testy panelu (tekst czekania, przyciski).
- `dok-ten-sam-commit` — README w tym samym commicie.
- `jezyki-artefaktow` — tekst panelu „Czekam na bieżnię…” po polsku z decyzji
  użytkownika, identyfikatory i komentarze po angielsku.

**Tryb wykonania (rekomendacja):** subagent-per-task — mechaniczne usunięcie
kontraktu z testem.

**Wykonawca (rekomendacja):** claude / cheap — usunięcia i podmiana tekstów
według podanych fraz.

- [ ] **Krok 1: Napisz failing test**

Plik `test/test_api_json/test_main.c`:

- `test_status_keeps_panel_keys` — oczekiwany literał JSON jak dziś bez
  fragmentu `"reconnect_attempts":0,`, czyli
  `..."reconnecting":false,"wifi_state":"connected",...`. Inicjalizator
  `.reconnect_attempts = 0` w `base_status()` (linia 64) zostaje w tym kroku,
  żeby RED się kompilował.

Plik `tools/panel_render.test.mjs` (`node:test`, `node:vm`): czyta
`components/web_server/web/index.html`, wycina treść `<script>` i wykonuje ją w
kontekście `vm` z atrapami globali, których skrypt dotyka przy ładowaniu:
`document.getElementById` (zapamiętany element-atrapa na id),
`document.createElement`, `document.addEventListener`,
`window.addEventListener`, `localStorage`, `fetch` (nierozstrzygnięta
obietnica), `setInterval`/`setTimeout` (no-op). Element-atrapa ma `style`,
`textContent`, `className`, `innerHTML`, `classList` (`add`, `remove`,
`toggle`), `dataset`, `appendChild`, `addEventListener`; brakująca właściwość
w trakcie RED → dopisz ją do atrapy, nie do panelu. Przypadki z `d =
{treadmill_connected: false, reconnecting: true, treadmill_name: 'Bieżnia'}`:

- `panel script loads` — wykonanie skryptu kończy się bez wyjątku, a
  `renderConnectionStatus` i `renderTreadmillCard` to funkcje.
- `waiting status shows Czekam na bieżnię` — po `renderConnectionStatus(d)`
  `st-tm.textContent === 'Czekam na bieżnię\u2026'`.
- `waiting card shows Czekam na bieżnię` — po `renderTreadmillCard(d)`
  `recon-status.textContent === 'Czekam na bieżnię\u2026'` i
  `tm-reconnecting.style.display === ''`.
- `waiting card has no Connect now` — fragment HTML `#tm-reconnecting` bez
  `Connect now`.
- `waiting card keeps stop and scan` — ten fragment zawiera `Stop
  Reconnecting` i `Scan for different treadmill`.

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_api_json; node --test tools/panel_render.test.mjs
```

Oczekiwany wynik: obie komendy z kodem niezerowym — `api_json_status` wciąż
dopisuje `reconnect_attempts`, więc asercja literału nie przechodzi; panel
ładuje się (`panel script loads` przechodzi), ale pokazuje `Reconnecting…` i
ma Connect now, więc failują trzy przypadki tekstu i przycisku (ostatni
przechodzi: dowodzi zachowania przycisków).

- [ ] **Krok 3: Zaimplementuj minimalnie**

- `api_json.h`/`api_json.c`: usuń pole i klucz `reconnect_attempts`;
  `web_server.c`: usuń jego wypełnianie; `test/test_api_json/test_main.c`: usuń
  inicjalizator `.reconnect_attempts = 0` z `base_status()`.
- `treadmill_api.c`: usuń `handler_reconnect`, `uri_reconnect` i wpis w
  `routes`; `treadmill_api.h`: komentarz bez `POST /api/reconnect`;
  `test/test_treadmill_api/test_main.c`: usuń fake
  `ftms_client_reconnect_now`.
- `ftms_listen.c`/`ble_ftms_client.h`: usuń `ftms_client_reconnect_now` (z
  żądaniem „ponów teraz”), `ftms_client_get_reconnect_attempts` i
  `s_reconnect_attempts`; `ftms_listen_on_connected` bez zerowania licznika —
  gdy zostaje samo rozbrojenie ponowienia, zostaje; gdy pusta, usuń definicję
  (`ftms_listen.c`), deklarację (`ftms_listen.h`) i wywołanie w
  `ftms_listen_on_link_up`; usuń testy `test_reconnect_now_*` i asercje
  licznika z `test/test_ftms_listen/test_main.c`; logi i `event_log` nasłuchu
  bez numeru próby.
- `index.html`: w `renderConnectionStatus` tekst `'Czekam na bieżnię\u2026'`
  zamiast `'Reconnecting' + …`; w `renderTreadmillCard` `recon-status` stale
  `'Czekam na bieżnię\u2026'`; usuń przycisk `Connect now` (linia 209) i
  `doReconnectNow`.
- `.github/workflows/build.yml`: w kroku „Test scripts” dopisz
  `&& node --test tools/panel_render.test.mjs`.
- `README.md` linie 33-35: usuń zdanie `; "Connect now" in the web UI skips
  the pause after a refused listen` dodane w Task 1.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio test -e native &&
  node --test tools/panel_render.test.mjs &&
  pio run -e seeed_xiao_esp32s3 &&
  ! grep -rq 'reconnect_attempts\|reconnect_now' components README.md test &&
  ! grep -rq 'api/reconnect' components README.md test &&
  ! grep -rq 'doReconnectNow\|Connect now' components README.md
```

Oczekiwany wynik: kod 0 — testy native i panelu przechodzą, firmware się
kompiluje, brak trafień usuniętych nazw.

- [ ] **Krok 5: Commit**

```bash
git add components/api_json components/web_server &&
  git add components/ble_ftms_client README.md &&
  git add test/test_api_json test/test_ftms_listen test/test_treadmill_api &&
  git add tools/panel_render.test.mjs .github/workflows/build.yml &&
  git commit -m "tl-5u6: panel „Czekam na bieżnię…” bez Connect now"
```

Oczekiwany wynik: kod 0, `git status` czysty.
