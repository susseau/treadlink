# Nasłuch ogłoszeń bieżni - plan implementacji (tl-5u6)

**Cel:** TreadLink łączy się z zapisaną bieżnią ≤10 s od jej włączenia,
nasłuchując jej ogłoszeń zamiast cyklicznych prób łączenia.

**Architektura:** Cykl nasłuchu wydzielony z `ble_ftms_client.c` do
`ftms_listen.c` i wykonywany w całości na zadaniu hosta NimBLE: ponowienie to
`ble_npl_callout` na domyślnej kolejce hosta, a operacje wołane z innych zadań
(start, przejęcie przez skan, rozłączenie) trafiają tam jako zdarzenie
`ble_npl_event`, a wołający czeka na wynik. Handler GAP działa na tym samym
zadaniu, więc decyzje nasłuchu i zdarzenia GAP nie mogą się przeplatać. Testy
native przez zastępcze nagłówki NimBLE/FreeRTOS jak `test/test_ftms_state`;
fake kolejki hosta pozwala wymusić kolejność zdarzeń. Oczekujący
`ble_gap_connect` z `BLE_HS_FOREVER` i skanem 30 ms co 300 ms (kontroler łączy
przy pierwszym ogłoszeniu) to stan `FTMS_STATE_RECONNECTING`; stan
`FTMS_STATE_CONNECTING` i polityka backoffu znikają. Panel pokazuje „Czekam na
bieżnię…” bez licznika prób i bez Connect now.

**Stack:** ESP-IDF 5 (PlatformIO `espressif32@6.13.0`), NimBLE (NPL: kolejka
zdarzeń i callout hosta), FreeRTOS, Unity native (`pio test -e native`), panel
HTML/JS, test panelu `node --test`.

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
- Cały stan nasłuchu (flaga ponowień, adres celu, callout, trwające anulowanie)
  czyta i zmienia wyłącznie zadanie hosta NimBLE. Inne zadania wołają publiczne
  funkcje `ftms_listen.c`, które zlecają operację hostowi i czekają na wynik
  najwyżej `OP_TIMEOUT_MS` (500); bez blokad wspólnych z hostem. Wywołanie
  z samego hosta (auto-connect z callbacku synchronizacji) wykonuje krok od
  razu, bez kolejki i bez czekania.
- Ponowienie planują dwa miejsca, oba na hoście: `listen_step` po
  synchronicznej odmowie `ble_gap_connect` i `ftms_listen_on_connect_failed` po
  asynchronicznym końcu procedury; ręczny i startowy connect po odmowie NimBLE
  kończy w `IDLE` z błędem, bez ponawiania (jak dziś).

## File Structure

- `components/ble_ftms_client/ble_ftms_client.c` — publiczne API klienta,
  handler GAP linku, flaga nowej sesji, timeout discovery, zamknięcie linku;
  zależy od: `components/ble_ftms_client/include/ble_ftms_client.h`,
  `components/ble_ftms_client/ftms_client_internal.h`,
  `components/ble_ftms_client/ftms_listen.h`
- `components/ble_ftms_client/ftms_listen.c` — nowy: cykl nasłuchu zapisanej
  bieżni na zadaniu hosta (operacje zlecane hostowi, callout ponowienia, start,
  anulowanie, ponowienia) i `ftms_client_disconnect` (od Task 2); zależy od:
  `components/ble_ftms_client/ftms_listen.h`,
  `components/ble_ftms_client/ftms_client_internal.h` (stan, zamknięcie linku),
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
- `test/test_treadmill_api` — nowy (Task 2): testy native tras bieżni z
  zastępczym `esp_http_server.h` i fake'ami `ftms_client_*`, `http_json_*`,
  `settings_save_treadmill`; zależy od:
  `components/web_server/treadmill_api.c`,
  `components/ble_ftms_client/include/ble_ftms_client.h` (fałszowane
  `ftms_client_*`)
- `platformio.ini` — konfiguruje środowiska budowania → bez kodu: usunięcie
  symlinku `reconnect_policy`; zależy od: brak
- `test/test_ftms_state/test_main.c` — dowodzi zgłaszania stanu klienta FTMS →
  bez kodu: usunięcie `FTMS_STATE_CONNECTING` z listy stanów; zależy od:
  `components/ble_ftms_client/include/ble_ftms_client.h`
- `main/main.c` — składa aplikację → bez kodu: `is_central_busy` tylko dla
  skanu, LED bez `FTMS_STATE_CONNECTING`, `ftms_client_on_host_sync()` na
  początku `on_ble_ready` (callback synchronizacji hosta); sygnał
  `is_central_busy` idzie przez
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
- `components/web_server/treadmill_api.c` — trasy HTTP bieżni: wynik disconnectu
  w odpowiedzi, usunięcie `POST /api/reconnect`; zależy od:
  `components/ble_ftms_client/include/ble_ftms_client.h`
- `components/web_server/treadmill_api.h` — deklaracja tras bieżni → bez kodu:
  komentarz bez `/api/reconnect`; zależy od: brak
- `components/web_server/web/index.html` — panel WWW → bez kodu: status „Czekam
  na bieżnię…”, usunięcie Connect now; zależy od:
  `components/api_json/api_json.c`
- `tools/panel_render.test.mjs` — nowy (Task 3): test `node --test` renderu
  karty bieżni panelu w stanie czekania; zależy od:
  `components/web_server/web/index.html`
- `.github/workflows/build.yml` — CI → bez kodu: test panelu w kroku „Test
  scripts”; zależy od: brak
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
- Zmodyfikuj: `main/main.c:143-151`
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
  `BLE_GAP_SCAN_WIN_MS`, `BLE_GAP_INITIAL_CONN_*` z `host/ble_gap.h`. NPL:
  `nimble_port_get_dflt_eventq()` (kolejka, którą obsługuje zadanie hosta),
  `ble_npl_event_init`, `ble_npl_eventq_put`, `ble_npl_callout_init`,
  `ble_npl_callout_reset`, `ble_npl_callout_stop`,
  `ble_npl_callout_is_active`, `ble_npl_time_ms_to_ticks32`.
- Produkuje (`ftms_listen.h`, nazwy od kroku 1, zachowanie od kroku 4):
  - `void ftms_listen_init(ble_gap_event_fn *gap_cb)` — callout ponowienia na
    kolejce hosta, zdarzenie operacji, semafor wyniku, blokada wołających
    (tylko zadania spoza hosta); wołane z `ftms_client_init`.
  - `void ftms_client_on_host_sync(void)` (publiczne, `ble_ftms_client.h`) —
    wołane z `on_ble_ready` na hoście: zapamiętuje uchwyt zadania hosta
    (`xTaskGetCurrentTaskHandle()`).
  - Operacja zlecana hostowi (`run_on_host`, `static`). Na hoście (bieżące
    zadanie = zapamiętany uchwyt): krok wykonany od razu, wynik zwrócony bez
    semafora; krok, który musiałby czekać na zdarzenie GAP, zwraca
    `ESP_ERR_INVALID_STATE` (na hoście woła tylko auto-connect przy starcie,
    gdy nic nie nasłuchuje). Spoza hosta: blokada wołających, jeden rekord
    operacji (rodzaj, adres, typ, wynik, stan) i jedno zdarzenie na
    `nimble_port_get_dflt_eventq()`, czekanie na semafor najwyżej
    `OP_TIMEOUT_MS` (500). Stan rekordu atomowy (CAS):
    - `PENDING` — w kolejce; rekord należy do wołającego, host go nie czyta;
    - host po zdjęciu zdarzenia `PENDING → RUNNING` (nie wyszło → porzucone,
      pomija); od tej chwili host czyta rekord;
    - krok czekający na zdarzenie GAP: `RUNNING → WAITING`; dalszy krok po
      zdarzeniu `WAITING → RUNNING` (nie wyszło → porzucone, pomija);
    - koniec: wynik w rekordzie, `RUNNING → DONE`, semafor.
    - Timeout wołającego: CAS `PENDING → ABANDONED` (wtedy
      `ble_npl_eventq_remove` zdejmuje zdarzenie z kolejki) albo `WAITING →
      ABANDONED` → `ESP_ERR_TIMEOUT`; stan `RUNNING` (host w krótkim,
      nieblokującym kroku) albo `DONE` → wołający czeka na semafor bez limitu i
      zwraca wynik hosta. Rekord wraca do wołających po `DONE` albo
      `ABANDONED`; host porzuconego rekordu już nie czyta.
  - `esp_err_t ftms_listen_start(const uint8_t addr[6], uint8_t addr_type)` —
    operacja hosta: `ble_gap_disc_cancel`, zapamiętanie adresu, flaga ponowień
    `true`, stan `FTMS_STATE_RECONNECTING`, `ble_gap_connect`; odmowa → log z
    `rc` i adresem, flaga `false`, stan `IDLE`, `ESP_FAIL`, bez ponowienia.
  - Wołane z handlera GAP (host): `void ftms_listen_on_connected(void)` —
    zeruje licznik, zatrzymuje callout; `void
    ftms_listen_on_connect_failed(int status)` — koniec procedury ze statusem
    ≠ 0: przy fladze ponowienie po `LISTEN_RETRY_MS` (2000), inaczej `IDLE`;
    `void ftms_listen_on_link_lost(void)` — stan `RECONNECTING` przy fladze,
    inaczej `IDLE` (w miejscu dzisiejszej zmiany stanu, przed
    `ftms_gatt_reset` i `s_conn_cb(false)`); `void ftms_listen_resume(void)` —
    po callbacku: przy fladze `ble_npl_callout_reset` z 0 ticków (wznowienie
    po powrocie handlera, nie GAP z wnętrza handlera).
  - `ftms_client_cancel_reconnect` (operacja hosta: stop calloutu, flaga
    `false`), `ftms_client_reconnect_now` (operacja hosta: callout aktywny →
    reset z 0 ticków, `ESP_OK`; inaczej `ESP_ERR_INVALID_STATE`, dziś 409
    `not_reconnecting`), `ftms_client_get_reconnect_attempts` — w
    `ftms_listen.c` bez zmiany sygnatur. `cancel_reconnect` znika w Task 2,
    pozostałe w Task 3.
- Produkuje: `ftms_state_t` bez `FTMS_STATE_CONNECTING`;
  `FTMS_STATE_RECONNECTING` znaczy „oczekujący connect czeka na ogłoszenie
  bieżni (albo przerwa przed jego wznowieniem)”.
- `listen_step` (`static`, callback calloutu na hoście): przy fladze i stanie
  `RECONNECTING` `ble_gap_connect` z zapamiętanym adresem; odmowa →
  `schedule_reconnect_after_failure` (callout `LISTEN_RETRY_MS`, licznik).
  `ftms_listen_on_connect_failed` planuje tą samą funkcją;
  `ftms_listen_start` nie planuje nic.
- Dziennik zdarzeń (`event_log`) jako dowód aktywnej procedury: `'I'`
  „Listening for XX:XX:XX:XX:XX:XX” po `ble_gap_connect` = 0 (bajty adresu od
  najstarszego, jak dzisiejszy log `Connecting to`), `'W'` „Listen refused
  (rc=N)” po odmowie, `'W'` „Listen ended (status=N)” w
  `ftms_listen_on_connect_failed`. Procedura trwa, gdy ostatni wpis nasłuchu to
  „Listening for” z adresem bieżni.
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
  300 ms (≤10 s przy dzielonym radiu Wi-Fi); przy `run_on_host`, czemu stan
  nasłuchu żyje tylko na hoście (handler GAP i operacje nie przeplatają się);
  przy `is_central_busy`, czemu nasłuch nie blokuje reklamowania RSC.
- `bledy-zewnetrzne-api` — log odmowy `ble_gap_connect` podaje kod NimBLE i
  adres bieżni.
- `dok-ten-sam-commit`, `dok-nieaktualne-od-razu` — README o nasłuchu i bez
  `reconnect_policy` w commicie tego tasku.

**Tryb wykonania (rekomendacja):** subagent-per-task — zmiana zamknięta w
kliencie FTMS z jedną próbą na urządzeniu.

**Wykonawca (rekomendacja):** claude / capable — współbieżność zadań
NimBLE/FreeRTOS i fake'i granicy GAP oraz kolejki hosta.

- [ ] **Krok 1: Wydziel cykl nasłuchu do `ftms_listen.c` bez zmiany zachowania**

- Przenieś z `ble_ftms_client.c` do `ftms_listen.c`: `s_reconnect_timer`,
  `s_reconnect_task_handle`, `s_saved_addr`, `s_saved_addr_type`,
  `s_should_reconnect`, `s_reconnect_policy`, `s_reconnect_attempts`,
  `s_had_working_connection`, `schedule_reconnect*`, `reconnect_task` (pętla
  woła `static void listen_step(void)`), `reconnect_timer_cb`, `connect_to`
  (jako `ftms_listen_start`), `ftms_client_cancel_reconnect`,
  `ftms_client_reconnect_now`, `ftms_client_get_reconnect_attempts`.
- Gałęzie handlera GAP: sukces (linie 102-103) → `ftms_listen_on_connected()`;
  błąd (127-133) → `ftms_listen_on_connect_failed(status)`; disconnect: linie
  140-141 → `ftms_listen_on_link_lost()` (zapamiętuje `STREAMING` przed zmianą
  stanu jak dziś), linie 146-151 → `ftms_listen_resume()`; kolejność stan →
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
(`esp_err.h` z `ESP_FAIL`, `ESP_ERR_TIMEOUT`, `ESP_ERR_INVALID_STATE`;
`freertos/timers.h`, `freertos/task.h`, `freertos/semphr.h`; `host/ble_hs.h`,
`host/ble_gap.h` z kodami z sekcji danych, `BLE_HS_FOREVER`, makrami
`BLE_GAP_*` i typami użytymi przez `ftms_listen.c`; `nimble/nimble_npl.h` z
typami zdarzenia, kolejki i calloutu; `nimble/nimble_port.h`). Fake'i w
`test_main.c` (także `xTaskGetCurrentTaskHandle` z ustawianym wynikiem,
`ble_npl_eventq_remove`):

- `ble_gap_connect` zapisuje każde wywołanie (adres, typ, `duration_ms`,
  `scan_itvl`, `scan_window`) w kolejności i zwraca ustawiony `rc`;
- kolejka hosta: `ble_npl_eventq_put` dopisuje zdarzenie, `host_run()` testu
  wykonuje kolejkę; callout zapisuje ostatnie ticki i aktywność,
  `fire_retry()` testu wykonuje jego callback, `ble_npl_time_ms_to_ticks32`
  przelicza 1:1;
- semafor wyniku: `xSemaphoreTake` przy hoście „żywym” woła `host_run()`, potem
  opcjonalny hak testu (zdarzenia GAP w trakcie czekania), i zwraca, czy
  semafor dany; przy hoście „zajętym” dodaje timeout do zegara testu i zwraca
  `pdFALSE`.

Test dołącza `ftms_state.c` i `ftms_listen.c`; wpisy dziennika czyta przez API
`event_log`. Przypadki (dane z sekcji danych testów):

- `test_start_listens_forever_with_duty_cycle` — `ftms_listen_start(A, 0)`:
  `ESP_OK`, jedno `ble_gap_connect` z A, typ 0, `duration_ms ==
  BLE_HS_FOREVER`, `scan_itvl == 480`, `scan_window == 48` (jednostki
  0,625 ms), stan `RECONNECTING`, ostatni wpis „Listening for
  66:55:44:33:22:11”.
- `test_refused_start_goes_idle_without_retry` — `ble_gap_connect` zwraca
  `BLE_HS_EBUSY`: `ftms_listen_start(A, 0)` → `ESP_FAIL`, stan `IDLE`, callout
  nieaktywny, ostatni wpis „Listen refused (rc=15)”.
- `test_start_times_out_when_host_busy` — host zajęty:
  `ftms_listen_start(A, 0)` → `ESP_ERR_TIMEOUT`, zegar 500 ms, zero
  `ble_gap_connect`; potem `host_run()` → nadal zero `ble_gap_connect`
  (porzucona operacja nie startuje).
- `test_start_on_host_runs_inline` — fake `xTaskGetCurrentTaskHandle` zwraca
  uchwyt podany wcześniej w `ftms_client_on_host_sync()`:
  `ftms_listen_start(A, 0)` → `ESP_OK`, jedno `ble_gap_connect` z A, zero
  `xSemaphoreTake` i `ble_npl_eventq_put`.
- `test_abandoned_request_leaves_host_queue` — host zajęty:
  `ftms_listen_start(A, 0)` → `ESP_ERR_TIMEOUT`, kolejka hosta pusta
  (`ble_npl_eventq_remove`); potem host żywy: `ftms_listen_start(B, 1)` →
  `ESP_OK`, jedyne `ble_gap_connect` z B typ 1.
- `test_timeout_racing_finished_host_returns_host_result` — fake semafora przy
  pierwszym czekaniu wykonuje kolejkę hosta (start kończy się `DONE`), ale
  zwraca `pdFALSE`: `ftms_listen_start(A, 0)` → `ESP_OK`, jedno
  `ble_gap_connect`.
- `test_link_lost_relistens_at_once` — po `ftms_listen_start(A, 0)`
  `ftms_listen_on_link_lost()`: stan `RECONNECTING`, callout nieaktywny; po
  `ftms_listen_resume()` callout aktywny z 0 ticków; `fire_retry()` → drugie
  `ble_gap_connect` z A, typ 0, `BLE_HS_FOREVER`.
- `test_refused_relisten_retries_after_2s` — jak wyżej, ale drugie
  `ble_gap_connect` zwraca `BLE_HS_EBUSY`: callout aktywny z 2000 ticków, stan
  `RECONNECTING`.
- `test_connect_failed_retries_after_2s` — po `ftms_listen_start(A, 0)`
  `ftms_listen_on_connect_failed(BLE_HS_ETIMEOUT)`: callout 2000 ticków, stan
  `RECONNECTING`, ostatni wpis „Listen ended (status=13)”.
- `test_cancelled_reconnect_does_not_relisten` — po starcie i
  `ftms_client_cancel_reconnect()` `fire_retry()` nie woła `ble_gap_connect`.
- `test_reconnect_now_rejected_while_listening` — po `ftms_listen_start(A, 0)`
  (callout nieaktywny) `ftms_client_reconnect_now()` →
  `ESP_ERR_INVALID_STATE`, callout nieaktywny.
- `test_reconnect_now_skips_retry_pause` — po odmowie w `fire_retry()` (callout
  2000) `ftms_client_reconnect_now()` → `ESP_OK`, callout z 0 ticków.

- [ ] **Krok 3: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_ftms_listen
```

Oczekiwany wynik: kod niezerowy — asercje failują: `duration_ms` 3000 zamiast
`BLE_HS_FOREVER`, brak parametrów skanu (`NULL`), stan `CONNECTING`, timer
FreeRTOS i `reconnect_task` zamiast calloutu, start wykonany bez kolejki hosta.
Inny powód (brak symbolu, błąd nagłówka) → popraw stand-in, nie produkcję.

- [ ] **Krok 4: Zaimplementuj minimalnie**

- `ble_ftms_client.h`: usuń `FTMS_STATE_CONNECTING` z enuma; komentarz
  `ftms_client_connect`: zaczyna nasłuch zapisanej bieżni, połączenie przychodzi
  przy jej pierwszym ogłoszeniu.
- `ftms_listen.c`: `run_on_host` według kontraktu; start, `listen_step`,
  `cancel_reconnect` i `reconnect_now` jako kroki hosta. Wspólne wywołanie GAP
  dla startu i `listen_step` ze stanem `FTMS_STATE_RECONNECTING`,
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

- Usuń `reconnect_task`, timer FreeRTOS ponowień, `reconnect_policy`
  (include, `s_reconnect_policy`, `reset`/`after_failure`),
  `RECONNECT_FAST_MS` i `s_had_working_connection`; ponowienie przez callout.
- Wpisy dziennika nasłuchu według kontraktu.
- `ftms_client_disconnect`: gałąź `FTMS_STATE_CONNECTING` staje się
  `FTMS_STATE_RECONNECTING` z `ble_gap_conn_cancel()`; `BLE_HS_EALREADY`
  (przerwa przed wznowieniem) nie jest błędem. Pełne anulowanie z czekaniem —
  Task 2.
- `ftms_scan.c`: `treadmill_connected` korzysta z `ftms_client_is_connected()`
  (stany `DISCOVERING..STREAMING`); skan w nasłuchu może zwrócić `ESP_FAIL`
  (`EBUSY` z NimBLE) do Task 2.
- `main.c`: `is_central_busy` tylko `FTMS_STATE_SCANNING`; LED bez
  `FTMS_STATE_CONNECTING`; `on_ble_ready` zaczyna od
  `ftms_client_on_host_sync()`.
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
- Utwórz: `test/test_treadmill_api/test_main.c`
- Test: `test/test_ftms_listen/test_main.c`

**Interfejsy:**

- Konsumuje (Task 1, `ftms_listen.h`): `run_on_host` i operacja startu,
  `ftms_listen_on_connect_failed(int status)`, `ftms_listen_on_connected`,
  callout ponowienia. NimBLE `int ble_gap_conn_cancel(void)`, `int
  ble_gap_conn_active(void)`; anulowanie kończy się zdarzeniem
  `BLE_GAP_EVENT_CONNECT` ze statusem `BLE_HS_EAPP` albo, gdy kontroler zdążył,
  zestawionym linkiem (status 0). Wszystkie te zdarzenia dochodzą na hoście,
  więc kolejność względem operacji wyznacza kolejka hosta.
- Produkuje: krok hosta `stop_listening` (`static`, wspólny dla operacji
  niżej):
  - link zestawiony (`ftms_client_is_connected()`) → wynik „link” bez
    anulowania i bez zmiany flagi ani calloutu (odmowa skanu albo connectu
    nie wyłącza ponownego łączenia A po jego utracie);
  - inaczej flaga `false`, stop calloutu, dalej:
  - trwa anulowanie z porzuconej operacji (`s_stopping`) → czekaj na jego
    koniec bez nowego `ble_gap_conn_cancel`;
  - `ble_gap_conn_active()` → `ble_gap_conn_cancel()`: 0 → `s_stopping =
    true`, operacja czeka na koniec procedury; inny `rc` → log z `rc`,
    `ESP_FAIL`, stan zostaje `RECONNECTING` (koniec procedury później ustawi
    `IDLE`);
  - brak procedury, ale host ma już link z zapamiętanym adresem
    (`ble_gap_conn_find_by_addr` = 0: kontroler zestawił link, callback
    jeszcze nie przyszedł) → uchwyt zapamiętany jako odrzucony,
    `ble_gap_terminate`, `s_stopping = true`, czekanie na jego rozłączenie
    (slot);
  - brak procedury i linku (przerwa przed wznowieniem, `IDLE`) → stan
    `IDLE`, dalej.
- Koniec procedury przy `s_stopping` (host, z handlera):
  `ftms_listen_on_connect_failed(status)` → `s_stopping = false`, stan `IDLE`,
  dalszy krok operacji; zestawiony link → `ftms_listen_accept_link` zwraca
  `false`, handler go zrywa, a operacja czeka na jego rozłączenie
  (`ftms_listen_link_was_rejected`), żeby następny `ble_gap_connect` nie
  trafił na zajęty slot (`CONFIG_BT_NIMBLE_MAX_CONNECTIONS=2`, drugi trzyma
  zegarek).
- Produkuje: `bool ftms_listen_accept_link(uint16_t conn_handle)` — host,
  `BLE_GAP_EVENT_CONNECT` status 0: przy fladze i bez `s_stopping` →
  `ftms_listen_on_connected()`, `true`; inaczej zapamiętuje uchwyt jako
  odrzucony, `false`; bez `s_stopping` (operacja porzucona i zakończona)
  stan `RECONNECTING` → `IDLE`.
- Produkuje: `bool ftms_listen_link_was_rejected(uint16_t conn_handle)` —
  host, `BLE_GAP_EVENT_DISCONNECT`: `true` raz dla zapamiętanego uchwytu (i go
  zapomina); przy `s_stopping` kończy anulowanie: `s_stopping = false`, stan
  `IDLE`, dalszy krok operacji.
- Dalszy krok operacji (pomijany, gdy wołający ją porzucił):
  - `esp_err_t ftms_listen_take_over(void)` (skan): „link” →
    `ESP_ERR_INVALID_STATE`; inaczej `ESP_OK`.
  - `ftms_listen_start(addr, addr_type)` (Task 1) zaczyna od
    `stop_listening`: „link” → `ESP_FAIL` jak dzisiejsza odmowa connectu przy
    zestawionym linku; inaczej start nowego adresu (ręczny connect w nasłuchu
    przełącza cel bez osobnej funkcji).
  - `esp_err_t ftms_client_disconnect(void)` przeniesione do
    `ftms_listen.c`: `ftms_client_discovery_done()`, operacja hosta: flaga
    `false` i stop calloutu zawsze (rozłączenie na żądanie, jak dziś), potem
    `stop_listening`; „link” → `ftms_client_terminate_link()`; jego błąd →
    `ESP_FAIL` bez zmiany stanu,
    sukces → `IDLE`; bez linku → `ESP_OK` (stan `IDLE`).
- Produkuje (`ftms_client_internal.h`): `esp_err_t
  ftms_client_terminate_link(void)` w `ble_ftms_client.c` —
  `ble_gap_terminate(s_conn_handle, BLE_ERR_REM_USER_CONN_TERM)`, log `rc`,
  `ESP_FAIL` przy błędzie (dzisiejsza gałąź `ftms_client_disconnect`).
- Wynik dla wołającego: anulowanie, które nie skończyło się w
  `OP_TIMEOUT_MS`, to `ESP_ERR_TIMEOUT` (rekord `WAITING → ABANDONED`); stan
  zostaje `RECONNECTING`, flaga `false`; późny koniec procedury ustawia `IDLE`
  bez dalszego kroku. Po timeoutcie nic nie nasłuchuje, więc zapamiętany cel
  nie jest kontraktem: nowy cel ustala dopiero następny start z adresem.
- Produkuje: `POST /api/disconnect` — błąd `ftms_client_disconnect` → `500`
  `{"error":"disconnect_failed"}` i `event_log('E', "Disconnect failed")`;
  sukces jak dziś (`200` `{"status":"disconnecting"}`).

**Wzorce:**

- `components/ble_ftms_client/ftms_scan.c:33-52` — `ftms_client_scan_start`
  zwraca stan do `IDLE` i `ESP_FAIL` przy błędzie startu.
- `components/ble_ftms_client/ble_ftms_client.c:198-219` — przywrócenie flagi
  nowej sesji po odmowie connectu.
- `test/test_settings_api/test_main.c:1-6` — test dołącza `.c` komponentu z
  zastępczymi nagłówkami ESP w katalogu testu (wzór `test_treadmill_api`).

**Reguły stosowalne:**

- `tdd-test-najpierw`, `tdd-minimalna-implementacja`, `tdd-jedna-intencja` —
  każdy wynik anulowania, disconnect i odpowiedź HTTP zaczynają osobny test
  native.
- `tdd-zachowanie-nie-implementacja` — efekty sprawdzane na granicy GAP
  (wywołania `ble_gap_connect`, `ble_gap_conn_cancel`), stanem i wynikiem, nie
  polami `static`.
- `funkcja-jedna-rzecz` — anulowanie w jednym kroku hosta, wołanym przez
  scan, connect i disconnect.
- `komentarz-dlaczego` — komentarz mówi, czemu operacja czeka na koniec
  procedury (NimBLE kończy anulowanie zdarzeniem później, a
  `ble_gap_disc`/`ble_gap_connect` do tego czasu odmawiają) i czemu po
  zerwaniu wygranego linku czeka na jego rozłączenie (slot połączenia).

**Tryb wykonania (rekomendacja):** subagent-per-task — osobny przypadek nasłuchu
z własną próbą na urządzeniu.

**Wykonawca (rekomendacja):** claude / capable — przeplot operacji z
zdarzeniami GAP na kolejce hosta.

- [ ] **Krok 1: Napisz failing test**

`test/test_ftms_listen/test_main.c`; fake `ble_gap_conn_cancel` zwraca ustawiony
`rc` i liczy wywołania, fake `ble_gap_conn_active` zwraca ustawioną wartość;
hak semafora (Task 1) dostarcza zdarzenia GAP w trakcie czekania; fake
`ftms_client_terminate_link` liczy wywołania i zwraca ustawiony wynik, fake
`ftms_client_discovery_done` liczy wywołania; fake `ble_gap_conn_find_by_addr`
zwraca ustawiony uchwyt albo `BLE_HS_ENOTCONN`, fake `ble_gap_terminate` liczy
wywołania z uchwytem. Dane: A = `{0x11, 0x22, 0x33, 0x44, 0x55, 0x66}` typ 0,
B = `{0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6}` typ 1. Każdy przypadek zaczyna od
`ftms_listen_start(A, 0)` z `ble_gap_conn_active` = 1, chyba że podano inaczej:

- `test_take_over_waits_for_cancel_and_goes_idle` — cancel 0, hak:
  `ftms_listen_on_connect_failed(BLE_HS_EAPP)`: `ftms_listen_take_over()` →
  `ESP_OK`, stan `IDLE`; `fire_retry()` nie woła `ble_gap_connect`.
- `test_take_over_times_out_when_cancel_never_ends` — cancel 0, brak haka:
  `ESP_ERR_TIMEOUT`, zegar 500 ms, stan `RECONNECTING`.
- `test_late_cancel_end_after_timeout_goes_idle` — jak wyżej, potem
  `ftms_listen_on_connect_failed(BLE_HS_EAPP)`: stan `IDLE`, callout
  nieaktywny, jedno `ble_gap_connect` (tylko start A).
- `test_take_over_refused_by_nimble_fails` — cancel `BLE_HS_EBUSY`: `ESP_FAIL`,
  zegar 0, stan `RECONNECTING`.
- `test_take_over_in_retry_pause_skips_cancel` — `ble_gap_conn_active` = 0 po
  odmowie w `fire_retry()`: `ESP_OK`, zero `ble_gap_conn_cancel`, stan `IDLE`;
  kolejne `fire_retry()` nie woła `ble_gap_connect`.
- `test_take_over_refuses_live_link` — `ftms_listen_accept_link(7)` → `true`,
  test ustawia `DISCOVERING` (jak handler): `ftms_listen_take_over()` →
  `ESP_ERR_INVALID_STATE`, stan `DISCOVERING`, zero `ble_gap_conn_cancel`.
- `test_link_won_during_cancel_is_dropped_before_new_start` — cancel 0, hak:
  `ftms_listen_accept_link(7)` → `false`, potem
  `ftms_listen_link_was_rejected(7)` → `true`: `ftms_listen_start(B, 1)` →
  `ESP_OK`; wywołania `ble_gap_connect`: A typ 0, potem B typ 1; drugie
  wywołanie po rozłączeniu 7 (fake zapisuje kolejność haka i GAP); stan
  `RECONNECTING`.
- `test_unreported_link_is_dropped_before_new_start` —
  `ble_gap_conn_active` = 0, `ble_gap_conn_find_by_addr` zwraca uchwyt 7, hak:
  `ftms_listen_accept_link(7)` → `false`, `ftms_listen_link_was_rejected(7)`
  → `true`: `ftms_listen_start(B, 1)` → `ESP_OK`; jedno `ble_gap_terminate(7)`
  przed drugim `ble_gap_connect` (B typ 1); stan `RECONNECTING`.
- `test_switch_refused_with_live_link_keeps_relisten` —
  `ftms_listen_accept_link(7)` → `true`, test ustawia `STREAMING`:
  `ftms_listen_start(B, 1)` → `ESP_FAIL`; potem `ftms_listen_on_link_lost()` →
  stan `RECONNECTING`, `ftms_listen_resume()`, `fire_retry()` → ostatnie
  `ble_gap_connect` z A typ 0.
- `test_relisten_after_switch_uses_new_address` — cancel 0, hak `EAPP`:
  `ftms_listen_start(B, 1)` → `ESP_OK`; `ftms_listen_on_link_lost()`,
  `ftms_listen_resume()`, `fire_retry()` → ostatnie `ble_gap_connect` z B typ
  1.
- `test_switch_after_timeout_skips_gap` — cancel 0, brak haka:
  `ftms_listen_start(B, 1)` → `ESP_ERR_TIMEOUT`; potem
  `ftms_listen_on_connect_failed(BLE_HS_EAPP)` → nadal jedno `ble_gap_connect`
  (A), stan `IDLE`, `fire_retry()` nie woła GAP (nic nie nasłuchuje).
- `test_late_link_after_abandoned_take_over_goes_idle` — cancel 0, brak haka:
  take over → `ESP_ERR_TIMEOUT`; potem anulowanie kończy zestawiony link:
  `ftms_listen_accept_link(7)` → `false`, `ftms_listen_link_was_rejected(7)`
  → `true`, stan `IDLE`, jedno `ble_gap_connect` (A);
  drugie `ftms_listen_link_was_rejected(7)` → `false`.
- `test_disconnect_keeps_state_when_cancel_times_out` — cancel 0, brak haka:
  `ftms_client_disconnect()` → `ESP_ERR_TIMEOUT`, zero
  `ftms_client_terminate_link`, stan `RECONNECTING`.
- `test_disconnect_closes_live_link` — `accept_link(7)` → `true`, stan
  `STREAMING`, terminate zwraca `ESP_OK`: `ftms_client_disconnect()` →
  `ESP_OK`, jedno terminate, stan `IDLE`, jedno `discovery_done`.
- `test_disconnect_reports_failed_close` — jak wyżej, terminate zwraca
  `ESP_FAIL`: `ftms_client_disconnect()` → `ESP_FAIL`, stan `STREAMING`.
- `test_scan_after_failed_take_over_does_not_scan` — w
  `test/test_ftms_listen/scan_unit.c`: `#pragma GCC diagnostic ignored
  "-Wunused-parameter"` (nieużyty `arg` w `scan_gap_event`, `-Wextra -Werror`
  z `platformio.ini:21`), potem `#include` `ftms_scan.c` (osobna jednostka
  kompilacji, bo `ftms_scan.c` i `ftms_state.c` definiują ten sam `static const
  char *TAG`; PlatformIO kompiluje każdy `.c` katalogu testu, a funkcje
  `ftms_*` łączą się z `test_main.c`); fake `ble_gap_disc` liczy wywołania;
  stand-iny `ble_hs_adv_parse_fields`, `ble_uuid_u16` i typów skanu. Cancel 0,
  brak haka: `ftms_client_scan_start()` → `ESP_ERR_TIMEOUT`, zero
  `ble_gap_disc`, stan `RECONNECTING`.

`test/test_treadmill_api/`: zastępcze `esp_err.h`, `esp_log.h`,
`esp_http_server.h` (`httpd_req_t`, `httpd_uri_t`, `httpd_handle_t`,
`HTTP_POST`); `test_main.c` dołącza `treadmill_api.c`; fake'i
`ftms_client_disconnect` (ustawiony wynik), `ftms_client_*` używanych w pliku,
`http_json_send` i `http_json_send_obj` (zapis statusu i treści),
`http_json_receive`, `http_routes_register`, `settings_save_treadmill`;
`event_log`, `api_json`, `config_model` i cJSON z `lib_deps`:

- `test_disconnect_failure_answers_500` — `ftms_client_disconnect` zwraca
  `ESP_ERR_TIMEOUT`: `handler_disconnect` wysyła `"500 Internal Server Error"`
  i `{"error":"disconnect_failed"}`.
- `test_disconnect_success_answers_200` — `ESP_OK`: `"200 OK"` i
  `{"status":"disconnecting"}`.

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_ftms_listen -f test_treadmill_api
```

Oczekiwany wynik: kod niezerowy — kompilacja failuje na brakujących
`ftms_listen_take_over`, `_accept_link`, `_link_was_rejected` i
`ftms_client_terminate_link`. Dodaj szkielety (`ESP_OK`, `true`, `false`) i
uruchom ponownie: kod niezerowy, failują asercje stanu, czasu, wyniku i
kolejności GAP, nie kompilacja; test skanu failuje, bo dzisiejszy
`ftms_client_scan_start` po `ftms_client_cancel_reconnect` woła `ble_gap_disc`;
`test_disconnect_failure_answers_500` failuje, bo handler odpowiada 200.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- `ftms_listen.c`: `stop_listening`, `s_stopping`, odrzucony uchwyt i dalsze
  kroki operacji według kontraktu; `ftms_client_cancel_reconnect` znika z
  `ftms_listen.c` i `ftms_client_internal.h`; `ftms_client_disconnect`
  przeniesione z `ble_ftms_client.c`.
- Handler GAP w `ble_ftms_client.c`:
  - `BLE_GAP_EVENT_CONNECT` status 0 i `!ftms_listen_accept_link(handle)` →
    log, `ble_gap_terminate(handle, BLE_ERR_REM_USER_CONN_TERM)`, bez zmiany
    stanu, `ftms_gatt_start` i `s_conn_cb`.
  - status ≠ 0 → `ftms_listen_on_connect_failed(status)` (kończy anulowanie
    albo planuje ponowienie jak w Task 1).
  - `BLE_GAP_EVENT_DISCONNECT` i `ftms_listen_link_was_rejected(handle)` →
    tylko log, bez zmiany stanu, `ftms_gatt_reset` i `s_conn_cb`.
- `ftms_client_terminate_link` w `ble_ftms_client.c` według kontraktu.
- `ftms_client_scan_start` w `FTMS_STATE_RECONNECTING`:
  `ftms_listen_take_over()`; błąd → zwróć go bez startu skanu, stan bez zmiany
  (`INVALID_STATE` → 409 jak przy połączonej bieżni, inne → 500).
- `ftms_client_connect(addr, addr_type)`: `ftms_listen_start` w każdym stanie
  (przełącza cel w nasłuchu). Znacznik nowej sesji ustawiany przed
  wywołaniem; błąd → przywrócenie flagi jak przy odmowie dziś, HTTP 500
  `connect_failed` (istniejące `start_connection`).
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

Wgraj firmware skillem `flash-firmware`. Adres A i jego typ: pola
`treadmill_addr` i `treadmill_addr_type` z `curl http://tread.local/api/status`
przed próbą; `CONNECT_A` = `curl -X POST http://tread.local/api/connect -H
'Content-Type: application/json' -d
'{"addr":"<adres A>","addr_type":<typ A>,"name":"A"}'`. Zegarek podłączony do
TreadLink przez całą próbę.

Przygotowanie przed każdym punktem: bieżnia A wyłączona; `curl -X POST
http://tread.local/api/disconnect`; po 12 s (koniec ewentualnego skanu)
`CONNECT_A` → 200; nasłuch aktywny (ostatni wpis nasłuchu w `/api/log` to
„Listening for” z adresem A). Poproś użytkownika o kroki:

1. `curl -X POST http://tread.local/api/scan` → 200, `/api/status` ma
   `"reconnecting":false`; po 12 s `/api/scan/results` odpowiada 200;
   włączenie A → brak połączenia przez 30 s; dopiero potem drugi `POST
   /api/scan` → 200 (skan nie wisi: wiszący zwróciłby 500); wyłączenie A.
2. `curl -X POST http://tread.local/api/connect -H 'Content-Type:
   application/json' -d '{"addr":"A6:A5:A4:A3:A2:A1","addr_type":1,"name":"B"}'`
   (B nieistniejąca) → 200, `"reconnecting":true`, ostatni wpis nasłuchu
   „Listening for A6:A5:A4:A3:A2:A1”; włączenie A → brak połączenia z A przez
   30 s, w dzienniku brak „Treadmill connected”; wyłączenie A.
3. `curl -X POST http://tread.local/api/disconnect` → 200, `/api/status` ma
   `"reconnecting":false`; włączenie A → brak połączenia przez 30 s;
   wyłączenie A.
4. Panel: Stop Reconnecting → „Disconnected”; przygotowanie; Scan for
   different treadmill → lista (pusta przy wyłączonej bieżni), stan nie wisi w
   „Scanning”; włączenie A, Scan, Connect z listy → połączenie.

Na koniec `CONNECT_A` przywraca zapis A.

Odpowiedź inna niż oczekiwana, stan wiszący po 10 s albo połączenie ze starym
adresem → zatrzymaj plan i zgłoś użytkownikowi z wpisami dziennika.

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

- `zero-martwego-kodu` — licznik prób, `s_reconnect_attempts`, handler i funkcja
  JS `doReconnectNow` znikają razem z przyciskiem.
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
kontekście `vm` z atrapami globali, których skrypt dotyka przy ładowaniu
(`document.getElementById` zwraca zapamiętany element-atrapę z `style`,
`textContent`, `className`, `innerHTML`; nieznane metody to no-op; `fetch`
zwraca nierozstrzygniętą obietnicę; timery no-op). Przypadki z `d =
{treadmill_connected: false, reconnecting: true, treadmill_name: 'Bieżnia'}`:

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
pokazuje `Reconnecting…` i ma Connect now, więc failują trzy pierwsze
przypadki panelu (czwarty przechodzi: dowodzi zachowania przycisków).

- [ ] **Krok 3: Zaimplementuj minimalnie**

- `api_json.h`/`api_json.c`: usuń pole i klucz `reconnect_attempts`;
  `web_server.c`: usuń jego wypełnianie; `test/test_api_json/test_main.c`: usuń
  inicjalizator `.reconnect_attempts = 0` z `base_status()`.
- `treadmill_api.c`: usuń `handler_reconnect`, `uri_reconnect` i wpis w
  `routes`; `treadmill_api.h`: komentarz bez `POST /api/reconnect`.
- `ftms_listen.c`/`ble_ftms_client.h`: usuń `ftms_client_reconnect_now` (z
  krokiem hosta), `ftms_client_get_reconnect_attempts` i
  `s_reconnect_attempts`; `ftms_listen_on_connected` bez zerowania licznika —
  gdy zostaje sam stop calloutu, zostaje; gdy pusta, usuń definicję
  (`ftms_listen.c`), deklarację (`ftms_listen.h`) i wywołanie w
  `ftms_listen_accept_link`; usuń testy `test_reconnect_now_*` i asercje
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
  git add test/test_api_json test/test_ftms_listen &&
  git add tools/panel_render.test.mjs .github/workflows/build.yml &&
  git commit -m "tl-5u6: panel „Czekam na bieżnię…” bez Connect now"
```

Oczekiwany wynik: kod 0, `git status` czysty.
