# Nasłuch ogłoszeń bieżni - plan implementacji (tl-5u6)

**Cel:** TreadLink łączy się z zapisaną bieżnią ≤10 s od jej włączenia,
nasłuchując jej ogłoszeń zamiast cyklicznych prób łączenia.

**Architektura:** Cykl nasłuchu (timer, zadanie, start, anulowanie, ponowienia)
wydzielony z `ble_ftms_client.c` do `ftms_listen.c` i testowany native przez
zastępcze nagłówki NimBLE/FreeRTOS jak `test/test_ftms_state`. Oczekujący
`ble_gap_connect` z `BLE_HS_FOREVER` i skanem 30 ms co 300 ms (kontroler łączy
przy pierwszym ogłoszeniu) to stan `FTMS_STATE_RECONNECTING`; stan
`FTMS_STATE_CONNECTING` i polityka backoffu znikają. Skan z panelu, connect i
disconnect anulują nasłuch i czekają na koniec anulowania. Panel pokazuje
„Czekam na bieżnię…” bez licznika prób i bez Connect now.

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
- Ponowienie nasłuchu planują tylko dwa miejsca: `listen_step` po synchronicznej
  odmowie `ble_gap_connect` i `ftms_listen_on_connect_failed` (handler GAP) po
  asynchronicznym błędzie bieżącej procedury; ręczny i startowy connect po
  odmowie NimBLE
  kończy w `IDLE` z błędem, bez ponawiania (jak dziś).
- Handler GAP (zadanie hosta NimBLE) nie bierze blokady nasłuchu:
  `ftms_listen_stop` trzyma ją, czekając na zdarzenie z tego zadania.

## File Structure

- `components/ble_ftms_client/ble_ftms_client.c` — publiczne API klienta,
  handler GAP linku, flaga nowej sesji, timeout discovery; zależy od:
  `components/ble_ftms_client/include/ble_ftms_client.h`,
  `components/ble_ftms_client/ftms_client_internal.h`,
  `components/ble_ftms_client/ftms_listen.h`
- `components/ble_ftms_client/ftms_listen.c` — nowy: cykl nasłuchu zapisanej
  bieżni (timer, zadanie, start, anulowanie, ponowienia); zależy od:
  `components/ble_ftms_client/ftms_listen.h`,
  `components/ble_ftms_client/ftms_client_internal.h` (stan),
  `components/ble_ftms_client/include/ble_ftms_client.h`
  (`ftms_client_is_connected`)
- `components/ble_ftms_client/ftms_listen.h` — nowy: deklaracje
  `ftms_listen_*` wewnątrz komponentu (typy z ESP-IDF `esp_err_t` i NimBLE
  `ble_gap_event_fn`); zależy od: brak
- `components/ble_ftms_client/include/ble_ftms_client.h` — publiczne API klienta
  FTMS → bez kodu: usunięcie `FTMS_STATE_CONNECTING`,
  `ftms_client_reconnect_now`, `ftms_client_get_reconnect_attempts` i komentarzy
  o backoffie; zależy od: brak
- `components/ble_ftms_client/ftms_client_internal.h` — deklaruje funkcje
  wspólne plików komponentu; zależy od:
  `components/ble_ftms_client/include/ble_ftms_client.h`
- `components/ble_ftms_client/ftms_scan.c` — prowadzi skan FTMS z panelu; zależy
  od: `components/ble_ftms_client/ftms_client_internal.h`,
  `components/ble_ftms_client/include/ble_ftms_client.h`
  (`ftms_client_is_connected`), `components/ble_ftms_client/ftms_listen.h`
- `components/ble_ftms_client/CMakeLists.txt` — rejestruje komponent klienta
  FTMS → bez kodu: `ftms_listen.c` w `SRCS`, usunięcie `reconnect_policy` z
  `REQUIRES`; zależy od: brak
- `components/reconnect_policy` — polityka opóźnień ponowień → bez kodu:
  usunięcie katalogu (4 pliki); zależy od: brak
- `test/test_reconnect_policy` — testy polityki opóźnień → bez kodu: usunięcie
  katalogu (1 plik); zależy od: brak
- `test/test_ftms_listen` — nowy: testy native cyklu nasłuchu z zastępczymi
  nagłówkami (`esp_err.h`, `esp_log.h`, `freertos/*.h`, `host/*.h`) i fake'ami
  NimBLE/FreeRTOS w `test_main.c`; zależy od:
  `components/ble_ftms_client/ftms_listen.c`,
  `components/ble_ftms_client/ftms_state.c`,
  `components/ble_ftms_client/ftms_scan.c` (od Task 2, przez osobną jednostkę
  kompilacji w katalogu testu)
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
- `components/web_server/treadmill_api.c` — trasy HTTP bieżni: wynik disconnectu
  w odpowiedzi, usunięcie `POST /api/reconnect`; zależy od:
  `components/ble_ftms_client/include/ble_ftms_client.h`
- `components/web_server/treadmill_api.h` — deklaracja tras bieżni → bez kodu:
  komentarz bez `/api/reconnect`; zależy od: brak
- `components/web_server/web/index.html` — panel WWW → bez kodu: status „Czekam
  na bieżnię…”, usunięcie Connect now; zależy od:
  `components/api_json/api_json.c`
- `README.md` — opis projektu → bez kodu: auto-reconnect jako nasłuch (Task 1),
  bez Connect now (Task 3); zależy od: brak

---

## Task 1: Nasłuch zapisanej bieżni zamiast prób co X min

**Pliki:**

- Utwórz: `components/ble_ftms_client/ftms_listen.c`
- Utwórz: `components/ble_ftms_client/ftms_listen.h`
- Utwórz: `test/test_ftms_listen/test_main.c`
- Zmodyfikuj: `components/ble_ftms_client/ble_ftms_client.c:1-284`
- Zmodyfikuj: `components/ble_ftms_client/ftms_client_internal.h:9-10`
- Zmodyfikuj: `components/ble_ftms_client/include/ble_ftms_client.h:10-50`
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
  `BLE_GAP_SCAN_WIN_MS`, `BLE_GAP_INITIAL_CONN_*` z `host/ble_gap.h`.
- Produkuje (`ftms_listen.h`, nazwy od kroku 1, zachowanie nasłuchu od kroku 4):
  - `void ftms_listen_init(ble_gap_event_fn *gap_cb)` — timer ponowienia,
    zadanie nasłuchu; wołane z `ftms_client_init`.
  - `esp_err_t ftms_listen_start(const uint8_t addr[6], uint8_t addr_type)` —
    ręczny i startowy connect: `ble_gap_disc_cancel`, zapamiętanie adresu,
    `s_should_reconnect = true`, stan `FTMS_STATE_RECONNECTING`,
    `ble_gap_connect`; odmowa → log z `rc` i adresem, `s_should_reconnect =
    false`, stan `IDLE`, `ESP_FAIL`, bez ponowienia.
  - `void ftms_listen_on_connected(void)` — link zestawiony: zeruje licznik
    prób, zatrzymuje timer ponowienia.
  - `void ftms_listen_on_connect_failed(void)` — `BLE_GAP_EVENT_CONNECT` ze
    statusem ≠ 0: przy `s_should_reconnect` ponowienie po `LISTEN_RETRY_MS`
    (2000), inaczej stan `IDLE`.
  - `void ftms_listen_on_link_lost(void)` — `BLE_GAP_EVENT_DISCONNECT`, w
    miejscu dzisiejszej zmiany stanu (przed `ftms_gatt_reset` i
    `s_conn_cb(false)`): stan `RECONNECTING` przy `s_should_reconnect`, inaczej
    `IDLE`.
  - `void ftms_listen_resume(void)` — koniec tej samej gałęzi, po callbacku, w
    miejscu dzisiejszego planowania: przy `s_should_reconnect`
    `xTaskNotifyGive` do zadania nasłuchu (od razu, bez timera).
  - `ftms_client_cancel_reconnect`, `ftms_client_reconnect_now`,
    `ftms_client_get_reconnect_attempts` przeniesione do `ftms_listen.c` bez
    zmiany sygnatur; `ftms_client_reconnect_now` od kroku 4 działa tylko w
    przerwie przed ponowieniem (timer aktywny): stop timera, notyfikacja,
    `ESP_OK`; przy oczekującym connect `ESP_ERR_INVALID_STATE` (dziś 409
    `not_reconnecting`). Znika w Task 3.
- Produkuje: `ftms_state_t` bez `FTMS_STATE_CONNECTING`;
  `FTMS_STATE_RECONNECTING` znaczy „oczekujący connect czeka na ogłoszenie
  bieżni (albo przerwa przed jego wznowieniem)”.
- Planowanie ponowień: `listen_step` (ciało pętli zadania, `static`, wołane w
  teście wprost) po synchronicznej odmowie `ble_gap_connect` i
  `ftms_listen_on_connect_failed` po asynchronicznym błędzie GAP — obie przez
  `schedule_reconnect_after_failure` (timer `LISTEN_RETRY_MS`, licznik);
  `ftms_listen_start` nie planuje nic.
- Dziennik zdarzeń (`event_log`) jako dowód aktywnej procedury: `'I'`
  „Listening for XX:XX:XX:XX:XX:XX” po `ble_gap_connect` = 0, `'W'` „Listen
  refused (rc=N)” po odmowie, `'W'` „Listen ended (status=N)” w
  `ftms_listen_on_connect_failed`. Procedura trwa, gdy ostatni wpis nasłuchu to
  „Listening for” z adresem bieżni.

**Wzorce:**

- `test/test_ftms_state/test_main.c:1-4` i katalog `test/test_ftms_state` —
  test dołącza plik `.c` komponentu, a ESP/FreeRTOS zastępują nagłówki z
  katalogu testu.
- `components/ble_ftms_client/ble_ftms_client.c:43-69` — timer budzi
  `reconnect_task`, które woła GAP na własnym stosie; zostaje jako jedyna droga
  wznowienia nasłuchu.
- `components/ble_ftms_client/ble_ftms_client.c:108-117` —
  `struct ble_gap_upd_params` wypełniona polami z komentarzem jednostek; tak
  samo `struct ble_gap_conn_params`.

**Reguły stosowalne:**

- `kaizen-boy-scout`, `jedna-odpowiedzialnosc` — podział pliku osobnym krokiem
  przed zmianą zachowania.
- `tdd-test-najpierw`, `tdd-minimalna-implementacja` — każde zachowanie
  nasłuchu zaczyna test native.
- `zero-martwego-kodu` — `reconnect_policy`, `RECONNECT_FAST_MS`,
  `s_had_working_connection`, `FTMS_STATE_CONNECTING` i ich testy znikają w tym
  tasku, nie później.
- `komentarz-dlaczego` — komentarz przy parametrach skanu mówi, czemu 30 ms co
  300 ms (≤10 s przy dzielonym radiu Wi-Fi), a przy `is_central_busy`, czemu
  nasłuch nie blokuje reklamowania RSC.
- `bledy-zewnetrzne-api` — log odmowy `ble_gap_connect` podaje kod NimBLE i
  adres bieżni.
- `dok-ten-sam-commit`, `dok-nieaktualne-od-razu` — README o nasłuchu i bez
  `reconnect_policy` w commicie tego tasku.

**Tryb wykonania (rekomendacja):** subagent-per-task — zmiana zamknięta w
kliencie FTMS z jedną próbą na urządzeniu.

**Wykonawca (rekomendacja):** claude / capable — współbieżność zadań
NimBLE/FreeRTOS i fake'i granicy GAP.

- [ ] **Krok 1: Wydziel cykl nasłuchu do `ftms_listen.c` bez zmiany zachowania**

- Przenieś z `ble_ftms_client.c` do `ftms_listen.c`: `s_reconnect_timer`,
  `s_reconnect_task_handle`, `s_saved_addr`, `s_saved_addr_type`,
  `s_should_reconnect`, `s_reconnect_policy`, `s_reconnect_attempts`,
  `s_had_working_connection`, `schedule_reconnect*`, `reconnect_task` (pętla
  woła `static void listen_step(void)`), `reconnect_timer_cb`, `connect_to`
  (jako `ftms_listen_start`), `ftms_client_cancel_reconnect`,
  `ftms_client_reconnect_now`, `ftms_client_get_reconnect_attempts`.
- Gałęzie handlera GAP: sukces (linie 102-103) → `ftms_listen_on_connected()`;
  błąd (127-133) → `ftms_listen_on_connect_failed()`; disconnect: linie 140-141
  → `ftms_listen_on_link_lost()` (zapamiętuje `STREAMING` przed zmianą stanu
  jak dziś), linie 146-151 → `ftms_listen_resume()`; kolejność stan →
  `ftms_gatt_reset` → `s_conn_cb(false)` → planowanie bez zmian.
  `ftms_gap_event` przekazany do `ftms_listen_init`.
- `ftms_client_disconnect`: `ftms_client_cancel_reconnect()` zamiast
  bezpośredniego zapisu flagi i timera.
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
(`esp_err.h` z `ESP_FAIL`, `ESP_ERR_TIMEOUT`; `freertos/timers.h`,
`freertos/task.h`, `freertos/semphr.h`; `host/ble_hs.h`, `host/ble_gap.h` z
`BLE_HS_FOREVER`, `BLE_HS_EALREADY`, `BLE_HS_EAPP`, `BLE_HS_EBUSY`, makrami
`BLE_GAP_*` i typami użytymi przez `ftms_listen.c`); fake'i w `test_main.c`
zapisują argumenty `ble_gap_connect`, zwracają ustawiony `rc`, liczą
`xTaskNotifyGive`, zapisują okres i start timera. Test dołącza
`ftms_state.c` i `ftms_listen.c`. Przypadki:

- `test_start_listens_forever_with_duty_cycle` — `ftms_listen_start(A, 0)`:
  `ESP_OK`, `duration_ms == BLE_HS_FOREVER`, `scan_itvl == 480`,
  `scan_window == 48` (jednostki 0,625 ms), adres A, stan `RECONNECTING`, wpis
  dziennika „Listening for …”.
- `test_refused_start_goes_idle_without_retry` — `ble_gap_connect` zwraca
  `BLE_HS_EBUSY`: `ESP_FAIL`, stan `IDLE`, timer nieuruchomiony.
- `test_refused_relisten_retries_once_after_2s` — po `ftms_listen_start(A)`,
  `ftms_listen_on_link_lost()` i `ftms_listen_resume()` `listen_step()` z
  odmową: timer uruchomiony raz,
  okres 2000 ms, stan `RECONNECTING`.
- `test_link_lost_relistens_at_once` — po starcie `ftms_listen_on_link_lost()`:
  stan `RECONNECTING`, zero `xTaskNotifyGive`; po `ftms_listen_resume()` jedno
  `xTaskNotifyGive`, timer nieuruchomiony; potem
  `listen_step()` woła `ble_gap_connect` z adresem A i `BLE_HS_FOREVER`.
- `test_connect_failed_retries_after_2s` — `ftms_listen_on_connect_failed()`
  przy nasłuchu: timer 2000 ms, stan `RECONNECTING`.
- `test_cancelled_reconnect_does_not_relisten` — po
  `ftms_client_cancel_reconnect()` `listen_step()` nie woła `ble_gap_connect`.
- `test_reconnect_now_only_in_retry_pause` — przy oczekującym connect (timer
  nieaktywny) `ftms_client_reconnect_now()` → `ESP_ERR_INVALID_STATE`, brak
  notyfikacji; po odmowie w `listen_step()` (timer aktywny) → `ESP_OK`, timer
  zatrzymany, jedna notyfikacja.

- [ ] **Krok 3: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_ftms_listen
```

Oczekiwany wynik: kod niezerowy — asercje failują: `duration_ms` 3000 zamiast
`BLE_HS_FOREVER`, brak parametrów skanu (`NULL`), stan `CONNECTING`, okresy z
`reconnect_policy` zamiast 2000, timer zamiast notyfikacji po utracie linku.
Inny powód (brak symbolu, błąd nagłówka) → popraw stand-in, nie produkcję.

- [ ] **Krok 4: Zaimplementuj minimalnie**

- `ble_ftms_client.h`: usuń `FTMS_STATE_CONNECTING` z enuma; komentarz
  `ftms_client_connect`: zaczyna nasłuch zapisanej bieżni, połączenie przychodzi
  przy jej pierwszym ogłoszeniu.
- `ftms_listen.c`: wspólne wywołanie GAP dla `ftms_listen_start` i
  `listen_step` ze stanem `FTMS_STATE_RECONNECTING`,
  `duration_ms = BLE_HS_FOREVER` i parametrami:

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

- Odmowa: `ftms_listen_start` → `IDLE`, `ESP_FAIL`; `listen_step` →
  `schedule_reconnect_after_failure` z `LISTEN_RETRY_MS`. Jedno miejsce
  planowania (`schedule_reconnect`), licznik rośnie tylko tam.
- Usuń `reconnect_policy` (include, `s_reconnect_policy`, `reset`/
  `after_failure`), `RECONNECT_FAST_MS` i `s_had_working_connection`;
  `xTimerCreate` z okresem `LISTEN_RETRY_MS` zamiast
  `RECONNECT_POLICY_INITIAL_MS`.
- `ftms_listen_resume`: przy `s_should_reconnect` `xTaskNotifyGive` (nie GAP z
  handlera), bez timera; `ftms_listen_on_link_lost` tylko stan.
- `ftms_client_reconnect_now`: tylko przy `xTimerIsTimerActive` timera
  ponowienia, inaczej `ESP_ERR_INVALID_STATE`.
- Wpisy dziennika nasłuchu według kontraktu.
- `ftms_client_disconnect`: gałąź `FTMS_STATE_CONNECTING` staje się
  `FTMS_STATE_RECONNECTING` z `ble_gap_conn_cancel()`; `BLE_HS_EALREADY`
  (przerwa przed wznowieniem) nie jest błędem. Pełne anulowanie z czekaniem —
  Task 2.
- `ftms_scan.c`: `treadmill_connected` korzysta z `ftms_client_is_connected()`
  (stany `DISCOVERING..STREAMING`); skan w nasłuchu może zwrócić `ESP_FAIL`
  (`EBUSY` z NimBLE) do Task 2.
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
  ! grep -rq 's_had_working_connection' components &&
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
<obraz>`; czas `real` to pomiar. „Nasłuch aktywny” = ostatni wpis nasłuchu w
`http://tread.local/api/log` to „Listening for” z adresem bieżni; sprawdzaj go
przed i po każdym z kroków 3-5. Poproś użytkownika o kroki, mierz od włączenia
bieżni do wpisu „Treadmill connected” w dzienniku zdarzeń panelu:

1. Na firmware sprzed zadania, zanim ruszy OTA: zegarek rozłączony od
   TreadLink szuka czujnika — zanotuj, czy widzi i łączy; potem rozłącz
   zegarek. Pomiar bazowy: wgraj `new.bin`; zanotuj czas.
2. Po restarcie na nowym firmware nasłuch aktywny. Brak wpisu „Listening for”
   albo „Listen refused” bez późniejszego „Listening for” → zatrzymaj plan:
   dalsze kroki nie testują nasłuchu.
3. Nasłuch aktywny: wgraj `old.bin` (transfer obsługuje nowy firmware w
   nasłuchu); zanotuj czas i porównaj z bazowym. Potem wgraj z powrotem
   `new.bin` i potwierdź nasłuch aktywny.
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
- Zmodyfikuj: `components/web_server/treadmill_api.c:113-118`
- Utwórz: `test/test_ftms_listen/scan_unit.c`
- Test: `test/test_ftms_listen/test_main.c`

**Interfejsy:**

- Konsumuje (Task 1, `ftms_listen.h`):
  `esp_err_t ftms_listen_start(const uint8_t addr[6], uint8_t addr_type)` —
  nasłuch podanego adresu, zapamiętuje go jako cel ponowień; odmowa NimBLE →
  `IDLE`, `ESP_FAIL`, bez ponowienia; ponowienia planuje `listen_step` po
  synchronicznej odmowie i `ftms_listen_on_connect_failed` po asynchronicznym
  błędzie bieżącej procedury (bez zmian w Task 2).
  NimBLE `int ble_gap_conn_cancel(void)`, `int
  ble_gap_conn_active(void)`; anulowanie kończy się zdarzeniem
  `BLE_GAP_EVENT_CONNECT` ze statusem `BLE_HS_EAPP`.
- Produkuje: `esp_err_t ftms_listen_stop(void)` (zastępuje
  `ftms_client_cancel_reconnect`), pod blokadą nasłuchu (tą samą co
  `listen_step` i `ftms_listen_start`, więc start nie wpadnie między sprawdzenie
  flagi a GAP): stop timera, `s_should_reconnect = false`,
  `ble_gap_conn_cancel()`. Wyniki:
  - `rc == 0` → czekaj `vTaskDelay(pdMS_TO_TICKS(10))`, aż
    `ble_gap_conn_active()` da 0, najwyżej 500 ms → `ESP_OK`; wciąż aktywny →
    `ESP_ERR_TIMEOUT`;
  - `BLE_HS_EALREADY` (brak oczekującego connectu: przerwa przed wznowieniem
    albo link już zestawiony) → `ESP_OK` bez czekania;
  - inny `rc` → log z `rc`, `ESP_FAIL`.
  - Po `ESP_OK` stan `RECONNECTING` → `IDLE`; inny stan (link zestawiony,
    `DISCOVERING..STREAMING`) bez zmian — wołający sprawdza
    `ftms_client_is_connected()`.
  - Po `ESP_ERR_TIMEOUT`/`ESP_FAIL` stan zostaje `RECONNECTING` (connect wciąż
    oczekuje, panel pokazuje czekanie i Stop Reconnecting do ponowienia), flaga
    `false`: późne zdarzenie domyka stan (niżej).
  Wolno wołać tylko spoza zadania hosta NimBLE.
- Produkuje: `esp_err_t ftms_listen_take_over(void)` — `ftms_listen_stop()`,
  a po `ESP_OK` z zestawionym linkiem (`ftms_client_is_connected()`)
  `ESP_ERR_INVALID_STATE`; dla skanu.
- Produkuje: `esp_err_t ftms_listen_restart(const uint8_t addr[6], uint8_t
  addr_type)` — `ftms_listen_take_over()`, błąd → zwrot bez
  `ble_gap_connect`; sukces → `ftms_listen_start(addr, addr_type)`; dla
  ręcznego connectu w nasłuchu.
- Produkuje: `bool ftms_listen_wants_link(void)` — `s_should_reconnect`; bez
  blokady (czyta handler GAP).
- Produkuje: numer procedury nasłuchu — każde wywołanie `ble_gap_connect`
  (`ftms_listen_start`, `listen_step`) zwiększa `s_listen_gen` i przekazuje go
  jako `cb_arg` (`(void *)(uintptr_t)gen`); NimBLE oddaje ten `arg` w każdym
  zdarzeniu tej procedury i jej linku. `bool ftms_listen_is_current(void *arg)`
  — `arg` to numer ostatniej procedury.
- Produkuje: `bool ftms_listen_accept_link(uint16_t conn_handle, void *arg)` —
  z handlera przy `BLE_GAP_EVENT_CONNECT` status 0: `wants_link` i
  `is_current(arg)` → true; inaczej zapamiętuje uchwyt jako odrzucony i zwraca
  false. Domyka wyścig: Stop A zwraca `BLE_HS_EALREADY` przed obsługą sukcesu
  A, restart startuje B (flaga znów `true`), późny sukces A ma stary numer i
  zostaje odrzucony bez callbacku sesji i bez przerwania nasłuchu B. `bool
  ftms_listen_link_was_rejected(uint16_t conn_handle)` — z handlera przy
  `BLE_GAP_EVENT_DISCONNECT`: true raz dla zapamiętanego uchwytu (i go
  zapomina). Domyka okno, w którym cancel zwrócił `BLE_HS_EALREADY` (NimBLE
  zdjął procedurę), a handler sukcesu jeszcze nie ruszył: Stop oddał już stan
  skanowi lub nowemu connectowi, więc odrzucony link nie zmienia stanu ani
  przy zestawieniu, ani przy rozłączeniu. Wyjątek: `accept_link` → false przy
  `!wants_link` i stanie `RECONNECTING` (Stop z `ESP_ERR_TIMEOUT`/`ESP_FAIL`,
  flaga `false`)
  ustawia `IDLE`, bo nic już nie czeka ani nie zaplanuje ponowienia; nowy
  nasłuch po udanym Stop ma flagę `true`, więc go to nie dotyczy (jego stan
  `RECONNECTING` zostaje).
- Produkuje: `esp_err_t ftms_listen_release(esp_err_t (*close_link)(void))` —
  ciało `ftms_client_disconnect`: `ftms_listen_stop()`; błąd → zwrot bez
  `close_link` i bez zmiany stanu; link zestawiony
  (`ftms_client_is_connected()`) → wynik `close_link()` (`ble_gap_terminate`
  podany przez `ble_ftms_client.c`), sukces → `IDLE` jak dziś; inaczej
  `IDLE`, `ESP_OK`. `ftms_client_disconnect` = stop timera discovery +
  `ftms_listen_release(terminate_link)`.
- Produkuje: `POST /api/disconnect` — błąd `ftms_client_disconnect` → `500`
  `{"error":"disconnect_failed"}` i `event_log('E', …)`; sukces jak dziś.
  Ścieżkę błędu disconnectu dowodzi test `ftms_listen_release`. Wyjątek od
  `tdd-test-najpierw` tylko dla mapowania na 500 w `handler_disconnect`
  (`treadmill_api.c` ciągnie serwer HTTP, repo nie ma testów tras);
  weryfikacja: przegląd diffu i build.

**Wzorce:**

- `components/ble_ftms_client/ftms_scan.c:33-52` — `ftms_client_scan_start`
  zwraca stan do `IDLE` i `ESP_FAIL` przy błędzie startu.
- `components/ble_ftms_client/ble_ftms_client.c:198-219` — przywrócenie flagi
  nowej sesji po odmowie connectu.

**Reguły stosowalne:**

- `tdd-test-najpierw`, `tdd-minimalna-implementacja` — każdy wynik anulowania
  zaczyna test native.
- `funkcja-jedna-rzecz` — anulowanie z czekaniem w jednej funkcji, wołanej przez
  scan, connect i disconnect.
- `komentarz-dlaczego` — komentarz mówi, czemu czekamy (NimBLE kończy anulowanie
  zdarzeniem później, a `ble_gap_disc`/`ble_gap_connect` do tego czasu zwracają
  `EBUSY`/`EALREADY`), czemu handler GAP nie bierze blokady i czemu
  `BLE_HS_EAPP` nie zmienia stanu po udanym anulowaniu.

**Tryb wykonania (rekomendacja):** subagent-per-task — osobny przypadek nasłuchu
z własną próbą na urządzeniu.

**Wykonawca (rekomendacja):** claude / capable — współbieżność zadania HTTP z
zadaniem hosta NimBLE.

- [ ] **Krok 1: Napisz failing test**

`test/test_ftms_listen/test_main.c`; fake `ble_gap_connect` zapisuje też
`cb_arg`; fake `ble_gap_conn_cancel` zwraca ustawiony
`rc`, fake `ble_gap_conn_active` zwraca 1 przez ustawioną liczbę wywołań, fake
`vTaskDelay` dodaje do zegara testu:

- `test_stop_waits_for_cancel_and_goes_idle` — nasłuch, cancel 0, aktywny przez
  3 wywołania: `ESP_OK`, stan `IDLE`, `ftms_listen_wants_link()` false, timer
  zatrzymany.
- `test_stop_times_out_after_500ms` — cancel 0, aktywny zawsze:
  `ESP_ERR_TIMEOUT`, zegar testu ≥500 i <600 ms, stan `RECONNECTING`, flaga
  false.
- `test_stop_refused_by_nimble_fails` — cancel `BLE_HS_EBUSY`: `ESP_FAIL`,
  brak czekania, stan `RECONNECTING`, flaga false.
- `test_stop_in_retry_pause_succeeds` — po odmowie w `listen_step` (przerwa
  przed wznowieniem) cancel `BLE_HS_EALREADY`: `ESP_OK` bez czekania, stan
  `IDLE`, timer zatrzymany; kolejne `listen_step()` nie woła `ble_gap_connect`.
- `test_stop_before_pending_step_blocks_relisten` — wymuszona kolejność:
  `ftms_listen_on_link_lost()` i `ftms_listen_resume()` (notyfikacja w
  kolejce), `ftms_listen_stop()`,
  potem `listen_step()` → brak `ble_gap_connect`, stan `IDLE`.
- `test_take_over_refuses_link_that_won` — wymuszona kolejność: nasłuch, stan
  `DISCOVERING` (handler sukcesu przed anulowaniem), cancel `BLE_HS_EALREADY`:
  `ftms_listen_take_over()` → `ESP_ERR_INVALID_STATE`, stan `DISCOVERING` bez
  zmiany, `wants_link` false.
- `test_late_link_after_stop_is_rejected` — wymuszona kolejność: nasłuch,
  cancel `BLE_HS_EALREADY` przy stanie `RECONNECTING` (procedura zdjęta,
  handler sukcesu jeszcze nie ruszył): `ftms_listen_take_over()` → `ESP_OK`,
  stan `IDLE`; test ustawia `SCANNING` (skan); potem
  `ftms_listen_accept_link(7, arg)` (`arg` zapisany przy starcie) → false,
  `ftms_listen_link_was_rejected(7)` →
  true, drugi raz false; `ftms_listen_link_was_rejected(8)` → false; stan
  `SCANNING`.
- `test_restart_after_timeout_skips_gap` — cancel 0, aktywny zawsze:
  `ftms_listen_restart(B, 0)` → `ESP_ERR_TIMEOUT`, `ble_gap_connect` niewołany
  po stopie, zapamiętany adres nadal A.
- `test_restart_listens_for_new_address` — cancel 0, aktywny przez 2 wywołania:
  `ftms_listen_restart(B, 1)` → `ESP_OK`, ostatnie `ble_gap_connect` z adresem B
  i typem 1, stan `RECONNECTING`; po `ftms_listen_on_link_lost()` i
  `ftms_listen_resume()` `listen_step()` łączy z B, nie z A.
- `test_late_link_after_failed_stop_goes_idle` — cancel 0, aktywny zawsze:
  `ftms_listen_stop()` → `ESP_ERR_TIMEOUT`, stan `RECONNECTING`; potem
  `ftms_listen_accept_link(7, arg)` → false i stan `IDLE`;
  `ftms_listen_link_was_rejected(7)` → true, stan `IDLE`.
- `test_stale_link_after_restart_is_rejected` — wymuszona kolejność: nasłuch A
  (zapisany `argA`), cancel `BLE_HS_EALREADY` przy stanie `RECONNECTING`:
  `ftms_listen_restart(B, 1)` → `ESP_OK`, ostatnie `ble_gap_connect` z B; potem
  `ftms_listen_is_current(argA)` → false, `ftms_listen_accept_link(7, argA)` →
  false, stan `RECONNECTING`, `wants_link` true, timer nieuruchomiony;
  `ftms_listen_link_was_rejected(7)` → true, stan `RECONNECTING`;
  `ftms_listen_accept_link(8, argB)` → true.
- `test_release_after_failed_stop_keeps_link` — cancel 0, aktywny zawsze, stan
  `RECONNECTING`: `ftms_listen_release(fake_close)` → `ESP_ERR_TIMEOUT`,
  `fake_close` niewołany, stan `RECONNECTING`; drugi przypadek: stan
  `STREAMING`, cancel `BLE_HS_EALREADY` → `fake_close` wołany raz, jego błąd
  `ESP_FAIL` zwrócony.
- `test_scan_after_failed_take_over_does_not_scan` — `ftms_scan.c` dołącza
  osobny plik `test/test_ftms_listen/scan_unit.c` (osobna jednostka
  kompilacji, bo `ftms_scan.c` i `ftms_state.c` definiują ten sam
  `static const char *TAG`; PlatformIO kompiluje każdy `.c` katalogu testu,
  funkcje `ftms_*` łączą się z `test_main.c`); fake `ble_gap_disc` liczy
  wywołania; stand-iny `ble_hs_adv_parse_fields`, `ble_uuid_u16` i typów
  skanu; nasłuch, cancel 0, aktywny zawsze: `ftms_client_scan_start()` →
  `ESP_ERR_TIMEOUT`, `ble_gap_disc` niewołany, stan `RECONNECTING`.

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_ftms_listen
```

Oczekiwany wynik: kod niezerowy — kompilacja failuje na brakujących nowych
funkcjach (`ftms_listen_stop`, `_take_over`, `_restart`, `_wants_link`,
`_is_current`, `_accept_link`, `_link_was_rejected`, `_release`). Dodaj
szkielety (`ESP_OK`, `true`,
`false`) i uruchom ponownie: kod niezerowy, failują asercje stanu, czasu,
wyniku i adresu, nie kompilacja; test skanu failuje, bo dzisiejszy
`ftms_client_scan_start` po `ftms_client_cancel_reconnect` woła `ble_gap_disc`.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- `ftms_listen_stop` według kontraktu; blokada (`xSemaphoreCreateMutexStatic`)
  wokół całego `listen_step`, `ftms_listen_start` i `ftms_listen_stop`;
  `ftms_client_cancel_reconnect` znika z `ftms_listen.c` i
  `ftms_client_internal.h`.
- Handler GAP w `ble_ftms_client.c` (`arg` z `ftms_gap_event` przekazany dalej):
  - `BLE_GAP_EVENT_CONNECT` status 0 i `!ftms_listen_accept_link(handle, arg)` →
    log, `ble_gap_terminate(handle, BLE_ERR_REM_USER_CONN_TERM)`, bez zmiany
    stanu, `ftms_gatt_start` i `s_conn_cb`.
  - `BLE_GAP_EVENT_DISCONNECT` i `ftms_listen_link_was_rejected(handle)` →
    tylko log, bez zmiany stanu, `ftms_gatt_reset` i `s_conn_cb`.
  - status `BLE_HS_EAPP` → stan `RECONNECTING` przy `!wants_link` → `IDLE`
    (późny koniec po timeoutcie); inaczej tylko log, bez zmiany stanu i bez
    ponowienia — po udanym anulowaniu stan ustawił wołający, więc zdarzenie nie
    nadpisze `SCANNING` ani nowego nasłuchu.
  - inny status ≠ 0 i `ftms_listen_is_current(arg)` →
    `ftms_listen_on_connect_failed()` (planuje ponowienie jak w Task 1); stary
    numer → tylko log.
- `ftms_client_scan_start` w `FTMS_STATE_RECONNECTING`:
  `ftms_listen_take_over()`; błąd → zwróć go bez startu skanu, stan bez zmiany
  (`INVALID_STATE` → 409 jak przy połączonej bieżni, inne → 500).
- `ftms_client_connect(addr, addr_type)`: w `FTMS_STATE_RECONNECTING`
  `ftms_listen_restart(addr, addr_type)` z adresem i typem z ręcznego żądania,
  w innych stanach `ftms_listen_start` jak dziś. Znacznik nowej sesji ustawiany
  przed wywołaniem; błąd → przywrócenie flagi jak przy odmowie dziś, HTTP 500
  `connect_failed` (istniejące `start_connection`).
- `ftms_client_disconnect`: stop timera discovery i
  `ftms_listen_release(terminate_link)` według kontraktu (`terminate_link` —
  `static`, `ble_gap_terminate(s_conn_handle, …)` z logiem `rc` jak dziś).
- `treadmill_api.c` `handler_disconnect`: wynik według kontraktu.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio test -e native &&
  pio run -e seeed_xiao_esp32s3 &&
  ! grep -rq 'ftms_client_cancel_reconnect' components
```

Oczekiwany wynik: kod 0 — testy native przechodzą, firmware się kompiluje,
stara nazwa zniknęła.

- [ ] **Krok 5: Próba na urządzeniu**

Wgraj firmware skillem `flash-firmware`. Warunki początkowe: zapisana bieżnia A,
bieżnia wyłączona, nasłuch aktywny (ostatni wpis nasłuchu w `/api/log` to
„Listening for” z adresem A, jak w Task 1). Każdy punkt zaczyna się w
nasłuchu (przywróć `POST /api/connect` z adresem A). Poproś użytkownika o kroki:

1. `curl -X POST http://tread.local/api/scan` → 200, `/api/status` ma
   `"reconnecting":false`; po 12 s `/api/scan/results` odpowiada 200, a drugi
   `POST /api/scan` → 200 (skan nie wisi: wiszący zwróciłby 500); włączenie A →
   brak połączenia przez 30 s.
2. `POST /api/connect` z innym adresem B (nieistniejący) → 200,
   `"reconnecting":true`; włączenie A → brak połączenia z A przez 30 s, w
   dzienniku brak „Treadmill connected”, ostatni wpis nasłuchu „Listening for”
   z adresem B. Potem
   `POST /api/connect` z A przywraca zapis.
3. `curl -X POST http://tread.local/api/disconnect` → 200, `/api/status` ma
   `"reconnecting":false`; włączenie A → brak połączenia przez 30 s.
4. Panel: Stop Reconnecting → „Disconnected”; Scan for different treadmill →
   lista (pusta przy wyłączonej bieżni), stan nie wisi w „Scanning”; włączenie
   A, Scan, Connect z listy → połączenie.

Odpowiedź inna niż oczekiwana, stan wiszący po 10 s albo połączenie ze starym
adresem → zatrzymaj plan i zgłoś użytkownikowi z wpisami dziennika.

```bash
bd update tl-5u6 --append-notes "Próba Task 2 (<data>): <wynik punktów 1-4>"
```

Oczekiwany wynik: kod 0, notatka w tickecie z wynikiem każdego punktu.

- [ ] **Krok 6: Commit**

```bash
git add components/ble_ftms_client test/test_ftms_listen &&
  git add components/web_server/treadmill_api.c &&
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
- Zmodyfikuj: `components/ble_ftms_client/include/ble_ftms_client.h:44-57`
- Zmodyfikuj: `components/web_server/web/index.html:204-211`
- Zmodyfikuj: `components/web_server/web/index.html:548-597`
- Zmodyfikuj: `components/web_server/web/index.html:729-740`
- Zmodyfikuj: `README.md:33-35`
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

- `test_status_keeps_panel_keys` — oczekiwany literał JSON jak dziś bez
  fragmentu `"reconnect_attempts":0,`, czyli
  `..."reconnecting":false,"wifi_state":"connected",...`. Inicjalizator
  `.reconnect_attempts = 0` w `base_status()` (linia 64) zostaje w tym kroku,
  żeby RED się kompilował.

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_api_json
```

Oczekiwany wynik: kod niezerowy — kompilacja przechodzi, `api_json_status`
wciąż dopisuje `reconnect_attempts`, więc asercja literału nie przechodzi.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- `api_json.h`/`api_json.c`: usuń pole i klucz `reconnect_attempts`;
  `web_server.c`: usuń jego wypełnianie; `test/test_api_json/test_main.c`: usuń
  inicjalizator `.reconnect_attempts = 0` z `base_status()`.
- `treadmill_api.c`: usuń `handler_reconnect`, `uri_reconnect` i wpis w
  `routes`; `treadmill_api.h`: komentarz bez `POST /api/reconnect`.
- `ftms_listen.c`/`ble_ftms_client.h`: usuń `ftms_client_reconnect_now`,
  `ftms_client_get_reconnect_attempts` i `s_reconnect_attempts`;
  `ftms_listen_on_connected` bez zerowania licznika — gdy zostaje sam stop
  timera, zostaje; gdy pusta, usuń definicję (`ftms_listen.c`), deklarację
  (`ftms_listen.h`) i wywołanie w handlerze (`ble_ftms_client.c`); usuń test
  `test_reconnect_now_only_in_retry_pause` i asercje licznika z
  `test/test_ftms_listen/test_main.c`; logi i `event_log` nasłuchu bez numeru
  próby, np.
  `event_log('I', "Waiting for treadmill...")`.
- `index.html`: w `renderConnectionStatus` tekst `'Czekam na bieżnię\u2026'`
  zamiast `'Reconnecting' + …`; w `renderTreadmillCard` `recon-status` stale
  `'Czekam na bieżnię\u2026'`; usuń przycisk `Connect now` (linia 209) i
  `doReconnectNow`.
- `README.md` linie 33-35: usuń zdanie `; "Connect now" in the web UI skips
  the pause after a refused listen` dodane w Task 1.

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
git add components/api_json components/web_server &&
  git add components/ble_ftms_client README.md &&
  git add test/test_api_json test/test_ftms_listen &&
  git commit -m "tl-5u6: panel „Czekam na bieżnię…” bez Connect now"
```

Oczekiwany wynik: kod 0, `git status` czysty.
