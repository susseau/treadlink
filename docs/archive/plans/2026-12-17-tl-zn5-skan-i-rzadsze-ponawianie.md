# Skan bez psucia połączenia i rzadsze ponawianie - plan implementacji (tl-zn5)

<!-- markdownlint-configure-file
{ "MD013": { "code_blocks": false }, "MD029": false }
-->

**Cel:** skan nie psuje połączenia z bieżnią, a przy długo wyłączonej bieżni
TreadLink ponawia połączenie rzadko i daje w panelu „Connect now”.

**Architektura:** skan FTMS wychodzi z `ble_ftms_client.c` do `ftms_scan.c` i
odmawia przy połączonej albo łączącej się bieżni. Opóźnienia ponawiania liczy
czysty moduł `reconnect_policy` testowany native. Trasy połączenia z bieżnią
wychodzą z `web_server.c` do `treadmill_api.c`, który mapuje odmowę skanu na 409
i dodaje `POST /api/reconnect`.

**Stack:** C11, ESP-IDF 5 (NimBLE, FreeRTOS, esp_http_server), PlatformIO,
Unity (env native), panel HTML/JS.

**Spec:** brak — plan-only z ticketu tl-zn5

**Waga review:** solo — T1: nie (`git grep ftms_client_scan_start` trafia tylko
w plikach planu, nowa trasa i kod 409 to nowy kontrakt); T1z: nie (API używa
tylko panel z repo); T2: nie (bez stanu trwałego)

## Global constraints

- POST /api/scan przy połączonej albo łączącej się bieżni (CONNECTING..STREAMING)
  odpowiada 409 {"error":"treadmill_connected"}, stan połączenia bez zmian.
- Seria skanów nie zostawia stanu, z którego wychodzi się tylko restartem.
- Skan w RECONNECTING nadal kasuje ponawianie.
- Bez bieżni: próby wg backoffu 5->60 s, po 10 min od początku nieudanych prób
  co 5 min, bez końca; po udanym połączeniu backoff od nowa.
- Synchroniczny błąd ble_gap_connect w ponawianiu planuje kolejną próbę zamiast
  IDLE.
- Panel: w widoku ponownego łączenia przycisk „Connect now”; POST /api/reconnect
  próbuje od razu z adresem zapisanym w kliencie BLE, zachowuje dystans jak
  auto-reconnect; po nieudanym Connect now znów rzadkie próby; bez zapisanej
  bieżni 409.
- Build PlatformIO i testy native zielone.

## Odstępstwa

- **Connect now tylko w ponownym łączeniu** — ticket: bez zapisanej bieżni
  409 → plan: 409 `{"error":"not_reconnecting"}` w każdym stanie poza
  RECONNECTING. Powód: przycisk stoi tylko w widoku ponownego łączenia, a w nim
  bieżnia jest zawsze zapisana; IDLE po „Stop Reconnecting” to świadoma decyzja
  użytkownika. Constraint: brak. Taski: 4.

## File Structure

- `components/ble_ftms_client/ftms_scan.c` (nowy) — skanuje ogłoszenia bieżni
  FTMS; zależy od: `components/ble_ftms_client/ftms_client_internal.h`,
  `components/ble_ftms_client/include/ble_ftms_client.h`
- `components/ble_ftms_client/ftms_client_internal.h` (nowy) — kontrakt stanu
  klienta dla plików komponentu; zależy od:
  `components/ble_ftms_client/include/ble_ftms_client.h`
- `components/ble_ftms_client/ble_ftms_client.c` — prowadzi połączenie GATT z
  bieżnią FTMS; druga odpowiedzialność: skan FTMS → podział: Task 1; zależy od:
  `components/ble_ftms_client/ftms_client_internal.h`,
  `components/reconnect_policy/include/reconnect_policy.h`
- `components/ble_ftms_client/include/ble_ftms_client.h` — publiczny kontrakt
  klienta FTMS; zależy od: brak
- `components/ble_ftms_client/CMakeLists.txt` — rejestruje komponent klienta;
  zależy od: `components/reconnect_policy/CMakeLists.txt`
- `components/reconnect_policy/include/reconnect_policy.h` (nowy) — kontrakt
  polityki opóźnień ponawiania; zależy od: brak
- `components/reconnect_policy/reconnect_policy.c` (nowy) — liczy opóźnienie
  następnej próby połączenia; zależy od:
  `components/reconnect_policy/include/reconnect_policy.h`
- `components/reconnect_policy/CMakeLists.txt` (nowy) — rejestruje komponent w
  ESP-IDF; zależy od: brak
- `components/reconnect_policy/library.json` (nowy) — opisuje komponent dla
  PlatformIO native; zależy od: brak
- `test/test_reconnect_policy/test_main.c` (nowy) — testy native polityki;
  zależy od: `components/reconnect_policy/include/reconnect_policy.h`
- `platformio.ini` — konfiguruje środowiska budowania → bez kodu: lib_deps
  native dostaje reconnect_policy; zależy od:
  `components/reconnect_policy/library.json`
- `components/web_server/treadmill_api.c` (nowy) — obsługuje trasy HTTP
  połączenia z bieżnią; zależy od:
  `components/ble_ftms_client/include/ble_ftms_client.h`,
  `components/web_server/treadmill_api.h`
- `components/web_server/treadmill_api.h` (nowy) — kontrakt rejestracji tras
  połączenia; zależy od: brak
- `components/web_server/web_server.c` — uruchamia serwer HTTP panelu; druga
  odpowiedzialność: trasy połączenia z bieżnią → podział: Task 2; zależy od:
  `components/web_server/treadmill_api.h`
- `components/web_server/CMakeLists.txt` — rejestruje komponent serwera; zależy
  od: brak
- `components/web_server/web/index.html` — panel WWW; zależy od:
  `components/web_server/treadmill_api.c`
- `README.md` — opis projektu → bez kodu: opis auto-reconnect i komponent
  reconnect_policy; zależy od: brak

---

## Task 1: Skan odmawia przy połączonej bieżni

1. `ftms_client_scan_start` zwraca `ESP_ERR_INVALID_STATE` w CONNECTING..STREAMING
   bez zmiany stanu, skan żyje w `ftms_scan.c` — trafienie: `pio run` —
   reguły: kaizen-refaktor-osobno, clean-code

**Pliki:**

- Utwórz: `components/ble_ftms_client/ftms_scan.c`
- Utwórz: `components/ble_ftms_client/ftms_client_internal.h`
- Zmodyfikuj: `components/ble_ftms_client/ble_ftms_client.c:30-90`
- Zmodyfikuj: `components/ble_ftms_client/ble_ftms_client.c:297-367`
- Zmodyfikuj: `components/ble_ftms_client/ble_ftms_client.c:480-555`
- Zmodyfikuj: `components/ble_ftms_client/ble_ftms_client.c:637-646`
- Zmodyfikuj: `components/ble_ftms_client/CMakeLists.txt`

**Interfejsy:**

- Konsumuje: publiczne API skanu z
  `components/ble_ftms_client/include/ble_ftms_client.h:29-43`
  (`ftms_client_set_scan_cb`, `ftms_client_scan_start`, `ftms_client_scan_stop`,
  `ftms_client_get_scan_results`, `ftms_client_clear_scan_results`) — sygnatury
  bez zmian.
- Produkuje (`ftms_client_internal.h`, tylko dla plików komponentu):

```c
// State of the FTMS client shared by the files of the ble_ftms_client component
void ftms_client_set_state(ftms_state_t new_state);
// Stops the reconnect timer and forgets the reconnect target
void ftms_client_cancel_reconnect(void);
```

- Produkuje: `ftms_client_scan_start()` zwraca `ESP_ERR_INVALID_STATE`, gdy
  stan to `FTMS_STATE_CONNECTING`, `FTMS_STATE_DISCOVERING`,
  `FTMS_STATE_SUBSCRIBING` albo `FTMS_STATE_STREAMING`; stan, wyniki skanu i
  ponawianie zostają wtedy bez zmian. Pozostałe kody jak dziś (`ESP_OK`,
  `ESP_FAIL` przy błędzie `ble_gap_disc`).

**Wzorce:**

- `components/ble_ftms_client/ftms_cmd.c` — drugi plik `.c` tego komponentu
  obok `ble_ftms_client.c`, wpisany w `SRCS`.

**Reguły stosowalne:**

- `kaizen-refaktor-osobno` — pierwszy commit `refactor:` tylko przenosi skan,
  drugi zmienia zachowanie.
- `clean-code` — skan ma własny handler zdarzeń GAP, bez gałęzi skanu w
  `ftms_gap_event`.

**Tryb wykonania (rekomendacja):** subagent-per-task — osobny podział pliku i
zmiana zachowania.

**Wykonawca (rekomendacja):** claude / standard — przeniesienie według opisu i
jedna nowa gałąź w obszarze ze wzorcem.

- [ ] **Krok 1: Wydziel skan (commit `refactor:`)**

Bez TDD: kod NimBLE nie buduje się w env native, a odmowy nie da się
sprawdzić skryptem bez radia; weryfikacją jest build. Predykatu odmowy nie
wydzielamy do modułu native: to jedno porównanie zakresu `ftms_state_t`
(CONNECTING..STREAMING), a ryzyko błędu leży w przejściach stanu NimBLE,
które sprawdza ręcznie Task 5 Krok 2.

Do `ftms_scan.c` przenieś bez zmiany zachowania:

- `s_scan_results`, `s_scan_count`, `s_scan_cb` (`ble_ftms_client.c:35`,
  `:67-69`);
- gałęzie `BLE_GAP_EVENT_DISC` i `BLE_GAP_EVENT_DISC_COMPLETE`
  (`ble_ftms_client.c:301-367`) jako statyczny handler skanu
  `scan_gap_event`, który `ble_gap_disc` dostaje zamiast `ftms_gap_event`;
- `ftms_client_set_scan_cb`, `ftms_client_scan_start`, `ftms_client_scan_stop`,
  `ftms_client_get_scan_results`, `ftms_client_clear_scan_results`
  (`ble_ftms_client.c:505-508`, `:515-554`, `:637-646`).

W `ble_ftms_client.c`: `set_state` staje się `ftms_client_set_state`
(nie-statyczna, deklaracja w `ftms_client_internal.h`), a blok
`if (s_state == FTMS_STATE_RECONNECTING) { xTimerStop(...);
s_should_reconnect = false; }` ze `scan_start` staje się
`ftms_client_cancel_reconnect()` wołanym przez skan tylko w RECONNECTING.
`s_scan_count = 0` z `ftms_client_init` usuń (statyczna zmienna startuje od
zera). Dodaj `"ftms_scan.c"` do `SRCS` w `CMakeLists.txt`.

```bash
pio run
```

Oczekiwany wynik: kod 0, firmware się buduje.

```bash
git add components/ble_ftms_client
git commit -m "refactor: tl-zn5 skan FTMS w ftms_scan.c"
```

- [ ] **Krok 2: Odmowa skanu przy połączonej bieżni**

- Sprawdzenie stanu stoi na początku `ftms_client_scan_start`, przed
  `ftms_client_cancel_reconnect`, zerowaniem wyników i `ftms_client_set_state`.
- Odmowa loguje `ESP_LOGW(TAG, "Scan refused: treadmill connected")`; bez
  `ble_gap_disc` i bez `ble_gap_disc_cancel`.
- RECONNECTING nadal kasuje ponawianie i skanuje (bez zmian).

- [ ] **Krok 3: Zbuduj**

```bash
pio run && pio test -e native
```

Oczekiwany wynik: kod 0; firmware się buduje, testy native bez zmian zielone.

- [ ] **Krok 4: Commit**

```bash
git add components/ble_ftms_client
git commit -m "tl-zn5: skan odmawia przy połączonej bieżni"
```

## Task 2: POST /api/scan odpowiada 409 przy połączonej bieżni

2. trasy połączenia w `treadmill_api.c`, odmowa skanu daje 409
   `{"error":"treadmill_connected"}` — trafienie: `pio run` — reguły:
   kaizen-refaktor-osobno, clean-code

**Pliki:**

- Utwórz: `components/web_server/treadmill_api.c`
- Utwórz: `components/web_server/treadmill_api.h`
- Zmodyfikuj: `components/web_server/web_server.c:1-30`
- Zmodyfikuj: `components/web_server/web_server.c:126-225`
- Zmodyfikuj: `components/web_server/web_server.c:360-440`
- Zmodyfikuj: `components/web_server/CMakeLists.txt`

**Interfejsy:**

- Konsumuje: `ftms_client_scan_start()` z `ESP_ERR_INVALID_STATE` przy
  połączonej bieżni (`components/ble_ftms_client/include/ble_ftms_client.h`, zachowanie
  z Tasku 1); `http_json_send`, `http_json_send_obj`, `http_json_receive` z
  `components/web_server/http_json.h`; `http_routes_register` z
  `components/web_server/http_routes.h`.
- Produkuje (`treadmill_api.h`):

```c
// Called after POST /api/connect saved the treadmill; addr is "AA:BB:CC:DD:EE:FF"
typedef void (*treadmill_saved_cb_t)(const char *name, const char *addr);

// HTTP API of the treadmill connection: POST /api/scan, GET /api/scan/results,
// POST /api/connect, POST /api/disconnect
esp_err_t treadmill_api_register(httpd_handle_t server, treadmill_saved_cb_t on_saved);
```

- Produkuje: `POST /api/scan` przy połączonej albo łączącej się bieżni →
  `409 Conflict`, body `{"error":"treadmill_connected"}`; pozostałe odpowiedzi
  tras bez zmian.

**Wzorce:**

- `components/web_server/workout_api.c:136-153` — tablica `httpd_uri_t` i
  `*_register` przez `http_routes_register`.
- `components/web_server/workout_api.h` — nagłówek API z komentarzem tras.

**Reguły stosowalne:**

- `kaizen-refaktor-osobno` — pierwszy commit `refactor:` tylko przenosi trasy.
- `clean-code` — `treadmill_api.c` nie sięga do `s_live_data`; nazwę i adres
  oddaje przez `on_saved`.

**Tryb wykonania (rekomendacja):** subagent-per-task — podział pliku i zmiana
kontraktu trasy.

**Wykonawca (rekomendacja):** claude / cheap — przeniesienie według wzorca
`workout_api` i jedna gałąź odpowiedzi.

- [ ] **Krok 1: Wydziel trasy połączenia (commit `refactor:`)**

Bez TDD: handlery HTTP nie budują się w env native; weryfikacją jest build.

Do `treadmill_api.c` przenieś bez zmiany zachowania `handler_scan`,
`handler_scan_results`, `connect_request_t`, `read_connect_request`,
`save_treadmill`, `start_connection`, `handler_connect`, `handler_disconnect`
(`web_server.c:126-225`) i ich `uri_scan`, `uri_scan_results`, `uri_connect`,
`uri_disconnect` (`web_server.c:368-379`). `save_treadmill` zapisuje config jak
dziś, a blok z `s_mutex`/`s_live_data` (`web_server.c:198-201`) zastępuje
wywołaniem `on_saved(request->name, cfg.treadmill_addr)`.

W `web_server.c`: statyczna `remember_treadmill(const char *name,
const char *addr)` robi pod `s_mutex` to, co dziś `web_server.c:198-201`;
`web_server_start` usuwa cztery trasy z tablicy `routes` i woła
`treadmill_api_register(server, remember_treadmill)` z tą samą obsługą błędu co
`workout_api_register` (`ESP_LOGE(TAG, "Treadmill API registration failed:
%s", ...)`). Usuń include'y, których `web_server.c` już nie używa. Dodaj
`"treadmill_api.c"` do `SRCS` w `CMakeLists.txt`.

```bash
pio run
```

Oczekiwany wynik: kod 0.

```bash
git add components/web_server
git commit -m "refactor: tl-zn5 trasy połączenia w treadmill_api.c"
```

- [ ] **Krok 2: 409 dla odmowy skanu**

`handler_scan`:

- `ESP_OK` → jak dziś `200 OK` `{"status":"scanning"}`;
- `ESP_ERR_INVALID_STATE` → `web_log('W', "Scan refused: treadmill
  connected")` i
  `http_json_send(req, "409 Conflict", "{\"error\":\"treadmill_connected\"}")`;
- inny błąd → jak dziś `500` `{"error":"scan_failed"}`.

`handler_scan` nie woła `ftms_client_clear_scan_results()`: udany
`ftms_client_scan_start` sam zeruje wyniki, a odmowa zostawia je bez zmian.
Odpowiedzi wysyłaj przez
`http_json_send` zamiast `httpd_resp_set_type` + `httpd_resp_sendstr`.

- [ ] **Krok 3: Zbuduj**

```bash
pio run && pio test -e native
```

Oczekiwany wynik: kod 0.

- [ ] **Krok 4: Commit**

```bash
git add components/web_server
git commit -m "tl-zn5: POST /api/scan odpowiada 409 przy połączonej bieżni"
```

## Task 3: Rzadsze ponawianie po 10 minutach

3. `reconnect_policy` liczy 5->60 s, po 10 min co 5 min; klient używa go także
   po synchronicznym błędzie connect — trafienie:
   `pio test -e native -f test_reconnect_policy && pio run` — reguły: tdd,
   clean-code

**Pliki:**

- Utwórz: `components/reconnect_policy/include/reconnect_policy.h`
- Utwórz: `components/reconnect_policy/reconnect_policy.c`
- Utwórz: `components/reconnect_policy/CMakeLists.txt`
- Utwórz: `components/reconnect_policy/library.json`
- Test: `test/test_reconnect_policy/test_main.c`
- Zmodyfikuj: `platformio.ini:17-30`
- Zmodyfikuj: `components/ble_ftms_client/ble_ftms_client.c:45-65`
- Zmodyfikuj: `components/ble_ftms_client/ble_ftms_client.c:240-253`
- Zmodyfikuj: `components/ble_ftms_client/ble_ftms_client.c:369-441`
- Zmodyfikuj: `components/ble_ftms_client/ble_ftms_client.c:480-500`
- Zmodyfikuj: `components/ble_ftms_client/ble_ftms_client.c:580-605`
- Zmodyfikuj: `components/ble_ftms_client/CMakeLists.txt`

Numery linii `ble_ftms_client.c` sprzed Tasku 1; po wydzieleniu skanu szukaj
funkcji po nazwie.

**Interfejsy:**

- Produkuje (`reconnect_policy.h`, bez ESP-IDF):

```c
#define RECONNECT_POLICY_INITIAL_MS   5000u
#define RECONNECT_POLICY_MAX_MS       60000u
#define RECONNECT_POLICY_SLOW_AFTER_MS 600000u  // 10 min of failed attempts
#define RECONNECT_POLICY_SLOW_MS      300000u   // 5 min

typedef struct {
    bool failing;
    uint32_t failing_since_ms;
    uint32_t next_delay_ms;
} reconnect_policy_t;

// Forget earlier failures: the next failure starts the backoff and the 10-min clock
void reconnect_policy_reset(reconnect_policy_t *policy);
// Delay before the next attempt after an attempt that failed at now_ms
uint32_t reconnect_policy_after_failure(reconnect_policy_t *policy, uint32_t now_ms);
```

- Produkuje: `ftms_client_get_reconnect_attempts()` bez zmian znaczenia
  (liczba nieudanych prób od ostatniego połączenia albo rozłączenia).

**Wzorce:**

- `components/hr_regulator/` — czysty komponent: `library.json`,
  `CMakeLists.txt`, `include/`, wpis `symlink://` w `platformio.ini:26`.
- `test/test_hr_regulator/test_main.c` — runner Unity z `setUp` i `main`.

**Reguły stosowalne:**

- `tdd` — test polityki przed kodem, red potwierdzony.
- `clean-code` — klient nie liczy opóźnień sam; jeden punkt planowania próby.

**Tryb wykonania (rekomendacja):** subagent-per-task — własny cykl testu.

**Wykonawca (rekomendacja):** claude / standard — kod według przypadków w
obszarze ze wzorcem.

- [ ] **Krok 1: Napisz failing test**

Plik `test/test_reconnect_policy/test_main.c`, `setUp` woła
`reconnect_policy_reset`:

- `test_first_failure_waits_initial` — `after_failure(p, 1000)`; wynik `5000`.
- `test_backoff_doubles_to_max` — porażki w ms `0, 5000, 15000, 35000, 75000,
  135000`; wyniki `5000, 10000, 20000, 40000, 60000, 60000`.
- `test_before_ten_minutes_stays_fast` — pięć porażek w `0`, szósta w
  `599999`; szósty wynik `60000`.
- `test_after_ten_minutes_waits_five` — pierwsza porażka w `0`, kolejna w
  `600000`; wynik `300000`; jeszcze jedna w `900000`; wynik `300000`.
- `test_reset_restarts_backoff` — porażki w `0` i `600000`, potem
  `reconnect_policy_reset`, porażka w `2000000`; wynik `5000`.
- `test_clock_wraps` — pierwsza porażka w `0xFFFFF000u`, kolejna w
  `0xFFFFF000u + 600000u` (przepełnienie `uint32_t`); wynik `300000`.

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_reconnect_policy
```

Oczekiwany wynik: kod niezerowy, bo test nie kompiluje się bez
`reconnect_policy.h`. Bez pliku testu filtr nic nie wybiera i komenda daje kod
0, więc Krok 1 musi go utworzyć przed uruchomieniem.

- [ ] **Krok 3: Zaimplementuj**

Dodaj `symlink://components/reconnect_policy` do `lib_deps` env native razem
z `library.json`.

Polityka:

- pierwsza porażka po `reset` zapisuje `failing_since_ms = now_ms`;
- czas od pierwszej porażki liczony różnicą `uint32_t` (`now_ms -
  failing_since_ms`), więc przepełnienie zegara nie psuje progu;
- od `RECONNECT_POLICY_SLOW_AFTER_MS` wynik zawsze `RECONNECT_POLICY_SLOW_MS`;
  wcześniej wynik to bieżące opóźnienie, a następne podwaja się do
  `RECONNECT_POLICY_MAX_MS`.

Klient w `ble_ftms_client.c`:

- `s_reconnect_delay_ms`, `RECONNECT_INITIAL_MS`, `RECONNECT_MAX_MS` znikają;
  zostaje `RECONNECT_FAST_MS` i statyczny `reconnect_policy_t s_reconnect_policy`.
- Jedna statyczna `schedule_reconnect(uint32_t delay_ms)`: stan
  `FTMS_STATE_RECONNECTING`, `xTimerChangePeriod` + `xTimerStart`, log
  `"Reconnect in %lums (attempt %d)"`.
- `BLE_GAP_EVENT_CONNECT` sukces: `reconnect_policy_reset` zamiast zerowania
  opóźnienia; porażka z `s_should_reconnect`: `s_reconnect_attempts++` i
  `schedule_reconnect(reconnect_policy_after_failure(&s_reconnect_policy,
  now_ms))`, gdzie `now_ms = app_log_now_ms()` (`app_log.h`, już dołączony).
- `BLE_GAP_EVENT_DISCONNECT`: `reconnect_policy_reset`, opóźnienie
  `RECONNECT_FAST_MS` po działającym połączeniu, inaczej
  `RECONNECT_POLICY_INITIAL_MS`.
- `reconnect_task`: gdy `connect_to` zwróci błąd, liczy porażkę jak zdarzenie
  CONNECT z błędem (`s_reconnect_attempts++`, `schedule_reconnect` z polityki),
  zamiast zostawiać IDLE. `connect_to` wywołane z `ftms_client_connect` przy
  błędzie zostaje w IDLE jak dziś.
- `ftms_client_init` woła `reconnect_policy_reset`.

`CMakeLists.txt` klienta: `reconnect_policy` w `REQUIRES`; nowy
`components/reconnect_policy/CMakeLists.txt` jak `hr_regulator`.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio test -e native && pio run && ! grep -q 'RECONNECT_MAX_MS\|s_reconnect_delay_ms' components/ble_ftms_client/ble_ftms_client.c
```

Oczekiwany wynik: kod 0; testy zielone, firmware się buduje, klient bez
własnego backoffu.

- [ ] **Krok 5: Commit**

```bash
git add components/reconnect_policy test/test_reconnect_policy platformio.ini components/ble_ftms_client
git commit -m "tl-zn5: rzadsze ponawianie po 10 minutach"
```

## Task 4: Connect now w panelu

4. `ftms_client_reconnect_now`, `POST /api/reconnect` i przycisk w widoku
   ponownego łączenia; README — trafienie: `pio run` — reguły: clean-code,
   documentation

**Pliki:**

- Zmodyfikuj: `components/ble_ftms_client/include/ble_ftms_client.h:36-45`
- Zmodyfikuj: `components/ble_ftms_client/ble_ftms_client.c:600-630`
- Zmodyfikuj: `components/web_server/treadmill_api.c`
- Zmodyfikuj: `components/web_server/treadmill_api.h`
- Zmodyfikuj: `components/web_server/web/index.html:197-205`
- Zmodyfikuj: `components/web_server/web/index.html:641-673`
- Zmodyfikuj: `components/web_server/web/index.html:684-696`
- Zmodyfikuj: `README.md:33`
- Zmodyfikuj: `README.md:225-240`

**Interfejsy:**

- Konsumuje: `treadmill_api_register` i `handler_*` z
  `components/web_server/treadmill_api.c` (Task 2); `s_reconnect_timer`
  i `reconnect_task` w `ble_ftms_client.c`.
- Produkuje (`ble_ftms_client.h`):

```c
// Immediate attempt to the saved treadmill while reconnecting; keeps the workout distance.
// ESP_ERR_INVALID_STATE outside FTMS_STATE_RECONNECTING.
esp_err_t ftms_client_reconnect_now(void);
```

- Produkuje: `POST /api/reconnect` → `200 OK` `{"status":"connecting"}`; poza
  ponownym łączeniem (brak zapisanej bieżni w kliencie albo inny stan) →
  `409 Conflict` `{"error":"not_reconnecting"}`.

**Wzorce:**

- `components/web_server/treadmill_api.c` `handler_scan` (po Tasku 2) — handler
  bez body z `web_log` i `http_json_send`.
- `components/web_server/web/index.html:688-690` `doStopReconnect` — `fetch`
  POST z cichym `catch`.

**Reguły stosowalne:**

- `clean-code` — próba idzie przez `reconnect_task`, nie przez drugi punkt
  wołania `connect_to`.
- `documentation` — README opisuje nowe zachowanie ponawiania i komponent.

**Tryb wykonania (rekomendacja):** subagent-per-task — osobny przepływ od
panelu do BLE.

**Wykonawca (rekomendacja):** claude / standard — kod według opisu w obszarze
ze wzorcem.

- [ ] **Krok 1: Klient**

Bez TDD: przepływ NimBLE/FreeRTOS i panel nie mają testów native;
weryfikacją jest build i Task 5.

`ftms_client_reconnect_now`:

- poza `FTMS_STATE_RECONNECTING` zwraca `ESP_ERR_INVALID_STATE` bez skutków;
- w RECONNECTING: `xTimerStop(s_reconnect_timer, 0)`, `xTaskNotifyGive`
  dla `s_reconnect_task_handle`, `ESP_OK`;
- nie woła `reconnect_policy_reset`: porażka ręcznej próby liczy się jak każda
  inna, więc po 10 min nieudanych prób wraca rytm co 5 min (decyzja: „potem
  znów rzadkie próby”);
- nie woła `ftms_client_connect`, więc `s_new_session` się nie zmienia i
  trening zachowuje dystans.

- [ ] **Krok 2: Trasa**

`treadmill_api.c`: `handler_reconnect` i `uri_reconnect`
(`"/api/reconnect"`, `HTTP_POST`) w tablicy tras; `ESP_OK` →
`web_log('I', "Reconnecting now")` i 200, inaczej 409 jak w Interfejsach.
Komentarz listy tras w `treadmill_api.h` dostaje `POST /api/reconnect`.
`max_uri_handlers = 20` w `web_server.c` mieści 17 tras, bez zmiany.

- [ ] **Krok 3: Panel**

`doScan`: gdy odpowiedź `POST /api/scan` nie jest `ok`, pomija odpytywanie
`/api/scan/results` i od razu przywraca przycisk; przy 409 lista skanu
pokazuje „Treadmill is connecting”. Inaczej panel pokazałby wyniki
poprzedniego skanu jako świeże (odmowa ich nie kasuje, Task 2).

W `#tm-reconnecting` przed „Stop Reconnecting”:

```html
<button class="btn btn-accent" onclick="doReconnectNow()" style="margin-top:12px">Connect now</button>
```

„Stop Reconnecting” traci `style="margin-top:12px"` na rzecz
`style="margin-top:8px"`. Obok `doStopReconnect`:

```js
async function doReconnectNow() {
  try { await fetch('/api/reconnect', {method:'POST'}); } catch(e) {}
}
```

- [ ] **Krok 4: README**

`README.md:33` przed i po:

```markdown
- **Auto-reconnect** — reconnects to saved treadmill with exponential backoff
```

```markdown
- **Auto-reconnect** — reconnects to the saved treadmill with exponential
  backoff (5 s up to 60 s), every 5 minutes after 10 minutes of failed
  attempts; "Connect now" in the web UI tries at once
```

W drzewie komponentów (`README.md:230-240`) po linii `hr_regulator/` dopisz
linię `reconnect_policy/` z opisem
`# Delays between treadmill reconnect attempts (pure, tested native)`,
wyrównaną jak sąsiednie.

- [ ] **Krok 5: Zbuduj**

```bash
pio run && pio test -e native && bunx markdownlint-cli2 README.md
```

Oczekiwany wynik: kod 0.

- [ ] **Krok 6: Commit**

```bash
git add components/ble_ftms_client components/web_server README.md
git commit -m "tl-zn5: Connect now w panelu"
```

## Task 5: Test na urządzeniu

5. seria skanów przy połączonej bieżni daje 409 bez utraty połączenia; wyłączona
   bieżnia przechodzi na próby co 5 min; Connect now łączy — trafienie: log
   urządzenia i `/api/status` — reguły: brak

**Pliki:** brak nowych/zmienionych — test ręczny na urządzeniu

**Interfejsy:**

- Konsumuje: firmware z Tasków 1-4; skill `flash-firmware` (OTA na
  `tread.local`).

**Wzorce:**

- brak — test ręczny na urządzeniu.

**Reguły stosowalne:**

- brak — task bez kodu.

**Tryb wykonania (rekomendacja):** inline-batch — wymaga użytkownika przy
bieżni.

**Wykonawca (rekomendacja):** claude / trivial — komendy podane dosłownie.

- [ ] **Krok 1: Wgraj firmware**

Bez TDD: zachowanie BLE na sprzęcie nie da się sprawdzić skryptem w CI. Wgraj
firmware skillem `flash-firmware` (OTA).

- [ ] **Krok 2: Skany przy połączonej bieżni**

Użytkownik włącza bieżnię; po `"treadmill_connected":true` w `/api/status`:

```bash
for i in 1 2 3; do curl -s -o /dev/null -w '%{http_code}\n' -X POST http://tread.local/api/scan; sleep 3; done && curl -fsS http://tread.local/api/status | python3 -c 'import json,sys; assert json.load(sys.stdin)["treadmill_connected"]'
```

Oczekiwany wynik: trzy linie `409`, potem kod 0 (bieżnia nadal połączona).

- [ ] **Krok 3: Connect now**

Użytkownik wyłącza bieżnię; panel pokazuje „Reconnecting”. Użytkownik włącza
bieżnię i od razu klika „Connect now”. Oczekiwany wynik: połączenie w ciągu
kilku sekund, w `/api/log` wpis `Reconnecting now`.

- [ ] **Krok 4: Rzadkie ponawianie**

Wpisy `/api/log` nie mają czasu, więc odstęp mierzy licznik prób. Użytkownik
wyłącza bieżnię i zostawia ją na ≥ 12 min. Potem:

```bash
a=$(curl -fsS http://tread.local/api/status | python3 -c 'import json,sys; print(json.load(sys.stdin)["reconnect_attempts"])'); sleep 330; b=$(curl -fsS http://tread.local/api/status | python3 -c 'import json,sys; print(json.load(sys.stdin)["reconnect_attempts"])'); echo $((b - a))
```

Oczekiwany wynik: `1` albo `2` (próba co ~5 min); szybki backoff dałby ≥ 5.
Wynik zapisz w notatce ticketu (`bd update tl-zn5 --append-notes`).

## Nierozwiązane pytania

- brak
