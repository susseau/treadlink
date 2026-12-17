# Safety w kolejce i porządki web_server - plan implementacji (tl-aqt)

**Cel:** zwykła komenda prędkości nie wypiera czekającej safety, bufory JSON nie
przepełniają się, a duplikaty web_server/main/adapterów loga znikają.

**Architektura:** reguła w `cmd_queue` odrzuca zwykłą prędkość przy safety
czekającej albo niepotwierdzonej. Nowy czysty komponent `json_list` buduje listy
JSON z rezerwą na zamknięcie. Parser MAC trafia do `config_model`, a wspólne
`now_ms` i log do nowego komponentu `app_log`.

**Stack:** C11, ESP-IDF 5 (PlatformIO), Unity native (`pio test -e native`).

**Spec:** brak — plan-only z ticketu tl-aqt (z tl-e2x i tl-jwa przez tracks)

**Waga review:** trójka — T1: tak (`cmdq_push` zmienia zachowanie dla
`components/workout/workout.c:407`, którego plan nie zmienia); T1z: nie; T2: nie
(stan tylko w RAM, bez danych NVS)

## Global constraints

- Zwykła komenda prędkości przy safety czekającej w slocie albo śledzonej do
  potwierdzenia telemetrią jest odrzucana z logiem W; nie czeka w kolejce.
- web_log_render_json i handler_scan_results nie piszą poza bufor przy obcięciu
  snprintf (przerwanie pętli, rezerwa 2 B na `]` i NUL).
- Jeden parser MAC dla web_server i main.
- Jedno now_ms/log_to_web dla ftms_cmd i workout_service, w komponencie app_log.
- handler_connect w limicie funkcji; set_connection_status zeruje distance_m.
- Build pio i testy native przechodzą.

## File Structure

- `components/cmd_queue/cmd_queue.c` — kolejkuje komendy Control Point bieżni;
  zależy od: brak
- `test/test_cmd_queue/test_main.c` — testuje kolejkę komend; zależy od:
  `components/cmd_queue/cmd_queue.c`
- `components/json_list/include/json_list.h` (nowy) — deklaruje budowanie listy
  JSON w stałym buforze; zależy od: brak
- `components/json_list/json_list.c` (nowy) — buduje listę JSON w stałym
  buforze bez wyjścia poza niego; zależy od:
  `components/json_list/include/json_list.h`
- `components/json_list/CMakeLists.txt` (nowy) — rejestruje komponent w
  ESP-IDF; zależy od: brak
- `components/json_list/library.json` (nowy) — udostępnia komponent testom
  native; zależy od: brak
- `test/test_json_list/test_main.c` (nowy) — testuje budowanie listy JSON;
  zależy od: `components/json_list/json_list.c`
- `platformio.ini` — konfiguruje środowiska budowania; zależy od:
  `components/json_list/library.json`
- `components/web_server/web_log.c` — przechowuje pierścień logu panelu; →
  bez kodu: pętla renderu przechodzi na json_list; zależy od:
  `components/json_list/include/json_list.h`
- `components/web_server/CMakeLists.txt` — rejestruje komponent web_server;
  zależy od: `components/json_list/CMakeLists.txt`
- `components/web_server/web_server.c` — obsługuje endpointy HTTP panelu;
  handler_connect dzielony na nazwane kroki, reset danych przy rozłączeniu
  obejmuje distance_m; render skanu na json_list, parser MAC z config_model;
  zależy od:
  `components/json_list/include/json_list.h`,
  `components/config_model/include/config_model.h`
- `components/config_model/include/config_model.h` — deklaruje model
  konfiguracji urządzenia; zależy od: brak
- `components/config_model/config_model.c` — waliduje konfigurację
  urządzenia; zależy od: `components/config_model/include/config_model.h`
- `test/test_config_model/test_main.c` — testuje model konfiguracji; zależy
  od: `components/config_model/config_model.c`
- `main/main.c` — uruchamia system; → bez kodu: parser MAC z config_model,
  ujście logu przez app_log; zależy od:
  `components/config_model/include/config_model.h`,
  `components/app_log/include/app_log.h`
- `main/CMakeLists.txt` — rejestruje aplikację; zależy od:
  `components/app_log/CMakeLists.txt`
- `components/app_log/include/app_log.h` (nowy) — deklaruje wspólne ujście
  logu panelu; zależy od: brak
- `components/app_log/app_log.c` (nowy) — przekazuje wpisy logu do ujścia
  panelu; zależy od: `components/app_log/include/app_log.h`
- `components/app_log/CMakeLists.txt` (nowy) — rejestruje komponent w ESP-IDF;
  zależy od: brak
- `components/ble_ftms_client/ftms_cmd.c` — łączy kolejkę komend z klientem
  FTMS; → bez kodu: usunięcie now_ms/log_to_web/set_log_cb; zależy od:
  `components/app_log/include/app_log.h`
- `components/ble_ftms_client/include/ftms_cmd.h` — deklaruje komendy bieżni;
  → bez kodu: usunięcie ftms_cmd_set_log_cb; zależy od: brak
- `components/ble_ftms_client/ble_ftms_client.c` — prowadzi połączenie BLE z
  bieżnią; → bez kodu: log przez app_log zamiast własnego wskaźnika; zależy
  od: `components/app_log/include/app_log.h`
- `components/ble_ftms_client/include/ble_ftms_client.h` — deklaruje klienta
  FTMS; → bez kodu: usunięcie ftms_client_set_log_cb; zależy od: brak
- `components/ble_ftms_client/CMakeLists.txt` — rejestruje klienta FTMS;
  zależy od: `components/app_log/CMakeLists.txt`
- `components/workout_service/workout_service.c` — łączy trening z bieżnią; →
  bez kodu: usunięcie now_ms/log_to_web/set_log_cb; zależy od:
  `components/app_log/include/app_log.h`
- `components/workout_service/include/workout_service.h` — deklaruje usługę
  treningu; → bez kodu: usunięcie workout_service_set_log_cb; zależy od: brak
- `components/workout_service/CMakeLists.txt` — rejestruje usługę treningu;
  zależy od: `components/app_log/CMakeLists.txt`
- `README.md` — opisuje projekt; → bez kodu: drzewo Architecture o json_list,
  app_log i parser MAC w config_model; zależy od: brak

---

## Task 1: Zwykła prędkość odrzucana przy czekającej safety

1. cmd_queue odrzuca zwykłą SET_SPEED z logiem W, gdy safety czeka albo jest
   niepotwierdzona — trafienie: `pio test -e native -f test_cmd_queue` —
   reguły: tdd

**Pliki:**

- Zmodyfikuj: `components/cmd_queue/cmd_queue.c:41-53`
- Test: `test/test_cmd_queue/test_main.c`

**Interfejsy:**

- Konsumuje: `void cmdq_push(cmdq_t *q, cmdq_command_t cmd, uint32_t now_ms)`
  z `components/cmd_queue/include/cmd_queue.h` — sygnatura bez zmian.
- Produkuje: zmienione zachowanie `cmdq_push`: komenda `CMDQ_SET_SPEED`
  z `CMDQ_NORMAL` jest odrzucana (nie trafia do slotu, nie jest wysyłana),
  gdy `safety_slot.waiting` albo `tracking && tracked.priority == CMDQ_SAFETY`;
  odrzucenie loguje `io.log('W', "Pominięto prędkość X.X km/h: czeka komenda
  bezpieczeństwa", ctx)` z prędkością `%.1f`.

**Wzorce:**

- `components/cmd_queue/cmd_queue.c:95` — `retry_or_give_up`: log przez
  `snprintf` do `char text[LOG_TEXT_SIZE]` i `q->io.log`.
- `test/test_cmd_queue/test_main.c:232` — układ testu z `cmdq_push`,
  `cmdq_on_write_done`, `cmdq_tick` i asercjami `write_count`.

**Reguły stosowalne:**

- `tdd` — najpierw failing testy nowego zachowania i przepięta asercja
  `test_normal_after_safety_is_accepted`.

**Tryb wykonania (rekomendacja):** subagent-per-task — izolowany moduł
z własnymi testami.

**Wykonawca (rekomendacja):** claude / standard — kod według przypadków
w module ze wzorcem.

- [ ] **Krok 1: Napisz failing test**

Plik `test/test_cmd_queue/test_main.c`, przypadki (każdy dopisany do `main`
przez `RUN_TEST`):

- `test_normal_rejected_while_safety_unconfirmed` — push safety 1.6 w t=0,
  `write_done` t=50, push normal 2.0 t=100; wynik: `write_count` 1,
  `log_count` 1, `log_levels[0]` `'W'`, `log_texts[0]` zawiera `"2.0"`;
  potem `cmdq_tick` t=6000: `write_count` 2, `writes[1]` prędkość 1.6
  (ponowienie safety żyje).
- `test_normal_rejected_while_safety_write_in_progress` — push normal 5.0 t=0
  (zapis w toku), push safety 1.6 t=100, push normal 3.0 t=200,
  `write_done` t=300, `write_done` t=350; wynik: `write_count` 2, zapisy
  5.0 i 1.6, `log_count` 1 z poziomem `'W'`.
- `test_normal_accepted_after_safety_confirmed` (zastępuje
  `test_normal_after_safety_is_accepted`, usuń stary test i jego `RUN_TEST`) —
  push safety 1.6 t=0, `write_done` t=50, `cmdq_on_telemetry(1.6, 10, 1000)`,
  push normal 2.0 t=1100; wynik: `write_count` 2, zapis[1] 2.0, `log_count` 0.
- `test_incline_accepted_while_safety_unconfirmed` — push safety 1.6 t=0,
  `write_done` t=50, push incline 20 t=100; wynik: `write_count` 2,
  `writes[1].kind` `CMDQ_SET_INCLINE`, `log_count` 0.
- `test_normal_accepted_after_reset` — push safety 1.6 t=0, `write_done`
  t=50, `cmdq_reset`, push normal 2.0 t=100; wynik: `write_count` 2,
  `log_count` 0.
- `test_normal_rejected_while_stop_unconfirmed` — push `stop_command()` t=0,
  `write_done` t=50, push normal 2.0 t=100; wynik: `write_count` 1,
  `log_count` 1, `log_levels[0]` `'W'`.

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_cmd_queue
```

Oczekiwany wynik: kod niezerowy, bo zwykła prędkość jest dziś wysyłana
po niepotwierdzonej safety (asercja `write_count` i `log_count`).

- [ ] **Krok 3: Zaimplementuj minimalnie**

- Sprawdzenie stoi w `cmdq_push` przed wpisaniem do slotu; odrzucona komenda
  nie zmienia żadnego pola kolejki i nie woła `send_next`.
- Warunek blokady wydziel do nazwanej funkcji `is_safety_pending(q)`;
  `cmdq_push` zostaje płaskie (reguła funkcja-krotka).
- Incline, start i stop nie są blokowane; safety nadal kasuje czekające
  zwykłe jak dziś.
- Komentarz nad funkcją po angielsku, log po polsku.

**Ograniczenie (świadome, poza zakresem):** `cmdq_push` zwraca void, więc
odrzucenia nie widzi wywołujący: `POST` prędkości z panelu
(`web_server.c:365`) odpowiada sukcesem, a w `workout.c:183-186`
`command_speed` ustawia `target_kmh` na odrzuconą prędkość do następnej
przyjętej komendy. Jedynym sygnałem jest log W; tl-aqt tego nie zmienia.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio test -e native -f test_cmd_queue &&
  pio test -e native -f test_workout_safety &&
  pio test -e native -f test_workout_core
```

Oczekiwany wynik: kod 0, nowe przypadki przechodzą, testy treningu nie
zależą od wysłania zwykłej po safety.

- [ ] **Krok 5: Commit**

```bash
git add components/cmd_queue/cmd_queue.c test/test_cmd_queue/test_main.c &&
  git commit -m "tl-aqt: zwykła prędkość nie wypiera czekającej safety"
```

---

## Task 2: Listy JSON bez wyjścia poza bufor

1. json_list z testami; web_log i skan Wi-Fi/BLE renderują przez niego —
   trafienie: `pio test -e native -f test_json_list && pio run` — reguły: tdd

**Pliki:**

- Utwórz: `components/json_list/include/json_list.h`
- Utwórz: `components/json_list/json_list.c`
- Utwórz: `components/json_list/CMakeLists.txt`
- Utwórz: `components/json_list/library.json`
- Zmodyfikuj: `platformio.ini:18-28`
- Zmodyfikuj: `components/web_server/web_log.c:53-78`
- Zmodyfikuj: `components/web_server/web_server.c:188-214`
- Zmodyfikuj: `components/web_server/CMakeLists.txt:1-6`
- Zmodyfikuj: `README.md:197-213`
- Test: `test/test_json_list/test_main.c`

**Interfejsy:**

- Produkuje (`components/json_list/include/json_list.h`):

```c
typedef struct {
    char *buf;
    size_t size;
    size_t len;
    size_t count;
} json_list_t;

// size >= 3; writes "[" and a terminating NUL
void json_list_begin(json_list_t *list, char *buf, size_t size);
// Appends "," (after the first item) and the formatted item when it fits
// with room left for "]" and NUL; otherwise leaves the list unchanged.
bool json_list_add(json_list_t *list, const char *fmt, ...)
    __attribute__((format(printf, 2, 3)));
// Appends "]" and returns the string length
size_t json_list_end(json_list_t *list);
```

**Wzorce:**

- `components/cmd_queue/library.json` i `components/cmd_queue/CMakeLists.txt`
  — czysty komponent widoczny dla ESP-IDF i testów native.
- `test/test_config_model/test_main.c` — układ testu Unity.

**Reguły stosowalne:**

- `tdd` — najpierw testy json_list, potem przepięcie dwóch konsumentów.

**Tryb wykonania (rekomendacja):** subagent-per-task — nowy komponent
z konsumentami w jednym miejscu.

**Wykonawca (rekomendacja):** claude / standard — nowy kod na wzór
istniejących czystych komponentów.

- [ ] **Krok 1: Napisz failing test**

Plik `test/test_json_list/test_main.c`, przypadki:

- `test_empty_list` — bufor 16 B, `begin` i `end`; wynik: `"[]"`, długość 2.
- `test_items_separated_by_comma` — bufor 32 B, `add("{\"a\":%d}", 1)`,
  `add("{\"a\":%d}", 2)`; wynik: `"[{\"a\":1},{\"a\":2}]"`, oba `add` true.
- `test_item_that_does_not_fit_is_skipped` — bufor 12 B, `add("%s",
  "12345")` true, `add("%s", "67890")` false; wynik `"[12345]"`, długość 7.
- `test_exact_fit_leaves_room_for_bracket` — bufor 8 B, `add("%s",
  "12345")` true (1+5+`]`+NUL = 8); wynik `"[12345]"`.
- `test_no_write_past_buffer` — tablica 32 B wypełniona `0x5A`, lista na
  pierwszych 10 B, 5 razy `add("%s", "abcd")`, `end`; wynik: bajty 10-31
  nadal `0x5A`, `strlen(buf)` < 10.

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_json_list
```

Oczekiwany wynik: kod niezerowy, bo brak `json_list.h` i wpisu `lib_deps`.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- `json_list_add` formatuje `vsnprintf` do `buf + len` z limitem
  `size - len - 1` (bajt na `]`); obcięcie (wynik ≥ limitu) przywraca
  `buf[len] = '\0'` i zwraca false. Przecinek wliczony w ten sam limit.
- `platformio.ini`: `symlink://components/json_list` w `lib_deps` env native.
- `web_log_render_json`: pętla przez `json_list_add`; pierwszy false
  przerywa pętlę (`break`); zwraca `(int)json_list_end`. Mutex zwalniany
  przed `end` jak dziś.
- `handler_scan_results`: to samo na `buf[1200]`; `httpd_resp_send` dostaje
  długość z `json_list_end`.
- `components/web_server/CMakeLists.txt`: `json_list` w `REQUIRES`.
- `README.md`: w drzewie Architecture linia `json_list/` z opisem
  `# JSON array in a fixed buffer, never past its end`.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio test -e native -f test_json_list &&
  pio run
```

Oczekiwany wynik: kod 0, testy przechodzą, firmware się buduje.

- [ ] **Krok 5: Commit**

```bash
git add components/json_list test/test_json_list platformio.ini &&
  git add components/web_server README.md &&
  git commit -m "tl-e2x: listy JSON logu i skanu bez wyjścia poza bufor"
```

---

## Task 3: Jeden parser MAC w config_model

1. config_model_parse_mac/format_mac z testami; web_server i main używają —
   trafienie: `pio test -e native -f test_config_model && pio run` — reguły:
   tdd

**Pliki:**

- Zmodyfikuj: `components/config_model/include/config_model.h:1-64`
- Zmodyfikuj: `components/config_model/config_model.c`
- Zmodyfikuj: `components/web_server/web_server.c:216-270`
- Zmodyfikuj: `main/main.c:129-141`
- Zmodyfikuj: `README.md:203`
- Test: `test/test_config_model/test_main.c`

**Interfejsy:**

- Produkuje (`components/config_model/include/config_model.h`):

```c
#define CONFIG_MAC_TEXT_SIZE 18
// "AA:BB:CC:DD:EE:FF" -> addr in NimBLE order (addr[0] = last byte).
// Same sscanf("%02X:...") as before: false when fewer than 6 hex fields
// parse; trailing text and 1-digit fields are accepted
bool config_model_parse_mac(const char *text, uint8_t addr[6]);
// addr in NimBLE order -> "AA:BB:CC:DD:EE:FF"
void config_model_format_mac(const uint8_t addr[6],
                             char text[CONFIG_MAC_TEXT_SIZE]);
```

**Wzorce:**

- `components/web_server/web_server.c:216` — `parse_addr`: kolejność bajtów
  i format `%02X`, do przeniesienia.
- `components/config_model/config_model.c` — `config_model_ota_token_valid`:
  czysta walidacja tekstu.

**Reguły stosowalne:**

- `tdd` — testy parsera przed przeniesieniem.

**Tryb wykonania (rekomendacja):** subagent-per-task — mała, izolowana
zmiana z testami.

**Wykonawca (rekomendacja):** claude / cheap — przeniesienie istniejącego
kodu według wzorca.

- [ ] **Krok 1: Napisz failing test**

Plik `test/test_config_model/test_main.c`, przypadki:

- `test_parse_mac_reverses_byte_order` — `"AA:BB:CC:DD:EE:01"`; wynik true,
  `addr` = `{0x01,0xEE,0xDD,0xCC,0xBB,0xAA}`.
- `test_parse_mac_accepts_lowercase` — `"aa:bb:cc:dd:ee:01"`; wynik true.
- `test_parse_mac_rejects_short` — `"AA:BB:CC"`; wynik false.
- `test_parse_mac_rejects_empty` — `""`; wynik false.
- `test_format_mac_round_trip` — `addr` z pierwszego przypadku; wynik
  `"AA:BB:CC:DD:EE:01"`.

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_config_model
```

Oczekiwany wynik: kod niezerowy, bo brak `config_model_parse_mac`.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- Treść `parse_addr` przenieś 1:1 (ten sam `sscanf`, bez zaostrzania
  walidacji) do `config_model_parse_mac`; usuń `parse_addr`
  z `web_server.c`, `handler_connect` woła nową funkcję.
- `snprintf` formatu MAC w `handler_connect` zastąp
  `config_model_format_mac(addr, cfg.treadmill_addr)`.
- `auto_connect_saved_treadmill` w `main.c` woła
  `config_model_parse_mac(s_config.treadmill_addr, addr)` zamiast `sscanf`.
- `README.md`: opis `config_model/` uzupełnij o `MAC text parsing`.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio test -e native -f test_config_model &&
  ! grep -q 'sscanf' main/main.c components/web_server/web_server.c &&
  pio run
```

Oczekiwany wynik: kod 0, testy przechodzą, brak kopii parsera, build ok.

- [ ] **Krok 5: Commit**

```bash
git add components/config_model test/test_config_model/test_main.c &&
  git add components/web_server/web_server.c main/main.c README.md &&
  git commit -m "tl-jwa: jeden parser MAC w config_model"
```

---

## Task 4: Wspólne ujście logu app_log

1. app_log zastępuje now_ms/log_to_web/set_log_cb w ftms_cmd, workout_service
   i ble_ftms_client — trafienie: `pio run` — reguły: brak

**Pliki:**

- Utwórz: `components/app_log/include/app_log.h`
- Utwórz: `components/app_log/app_log.c`
- Utwórz: `components/app_log/CMakeLists.txt`
- Zmodyfikuj: `components/ble_ftms_client/ftms_cmd.c:15-135`
- Zmodyfikuj: `components/ble_ftms_client/include/ftms_cmd.h:1-23`
- Zmodyfikuj: `components/ble_ftms_client/ble_ftms_client.c:36-282`
- Zmodyfikuj: `components/ble_ftms_client/include/ble_ftms_client.h:1-55`
- Zmodyfikuj: `components/ble_ftms_client/CMakeLists.txt:1-5`
- Zmodyfikuj: `components/workout_service/workout_service.c:15-155`
- Zmodyfikuj: `components/workout_service/include/workout_service.h:1-29`
- Zmodyfikuj: `components/workout_service/CMakeLists.txt:1-5`
- Zmodyfikuj: `main/main.c:115-218`
- Zmodyfikuj: `main/CMakeLists.txt:1-5`
- Zmodyfikuj: `README.md:197-213`

**Interfejsy:**

- Produkuje (`components/app_log/include/app_log.h`):

```c
typedef void (*app_log_sink_t)(char level, const char *fmt, ...);
// Set once at boot; until then app_log drops entries
void app_log_set_sink(app_log_sink_t sink);
void app_log(char level, const char *fmt, ...)
    __attribute__((format(printf, 2, 3)));
// Adapter for io.log callbacks of cmd_queue and workout (ctx unused)
void app_log_text(char level, const char *text, void *ctx);
uint32_t app_log_now_ms(void);
```

- Usuwa: `ftms_cmd_set_log_cb`, `ftms_client_set_log_cb`,
  `workout_service_set_log_cb` (jedyny konsument: `main/main.c`).

**Wzorce:**

- `components/workout_service/workout_service.c:20` — obecne `now_ms`
  i `log_to_web`, do przeniesienia.

**Reguły stosowalne:**

- brak — zmiana bez nowego zachowania; jedyna reguła zakresu (tdd) nie
  dotyczy kodu ESP bez testów native.

**Tryb wykonania (rekomendacja):** subagent-per-task — mechaniczne
przepięcie wielu plików jednym wzorcem.

**Wykonawca (rekomendacja):** claude / cheap — przeniesienie kodu według
wzorca.

**Bez TDD:** app_log zależy od `esp_timer`, niedostępnego w native; zachowanie
logu bez zmian, weryfikacja buildem i brakiem starych nazw.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- `app_log` formatuje `vsnprintf` do bufora 128 B (jak `LOG_MAX_LEN`
  w `web_log.c`) i woła `sink(level, "%s", text)`; bez ujścia nic nie robi.
- `CMakeLists.txt` app_log: `REQUIRES esp_timer`; `ble_ftms_client`,
  `workout_service` i `main` dostają `app_log` w `REQUIRES`.
- Wszystkie `s_web_log_fn(...)` w trzech plikach na `app_log(...)`;
  `log_to_web` na `app_log_text`; `now_ms()` na `app_log_now_ms()`;
  usuń statyczne `s_web_log_fn`, `now_ms`, `log_to_web` i settery.
  Usuń też martwe strażniki `if (s_web_log_fn)` w `ble_ftms_client.c:253,277,280`
  i `s_web_log_fn == NULL` w `workout_service.c:35,60`.
- `main.c`: jedno `app_log_set_sink(web_log)` na początku `start_web_server()`,
  przed `web_server_init()` (dziś najwcześniej `ftms_cmd_set_log_cb` w
  `main.c:123`, przed `web_server_start()`; `web_log` sam pomija wpisy przed
  `web_log_init`); usuń trzy wywołania setterów (`main.c:123,125,218`).
- `README.md`: w drzewie Architecture linia `app_log/` z opisem
  `# Shared panel log sink and ms clock`.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
! grep -rq 's_web_log_fn' components/ble_ftms_client &&
  ! grep -rq 's_web_log_fn' components/workout_service &&
  ! grep -rq 'set_log_cb' components/ble_ftms_client &&
  ! grep -rq 'set_log_cb' components/workout_service &&
  ! grep -rq 'static uint32_t now_ms' components/ble_ftms_client &&
  ! grep -rq 'static uint32_t now_ms' components/workout_service &&
  ! grep -q 'set_log_cb' main/main.c &&
  pio run &&
  pio test -e native
```

Oczekiwany wynik: kod 0, brak starych nazw, firmware i testy przechodzą.

- [ ] **Krok 5: Commit**

```bash
git add components/app_log components/ble_ftms_client &&
  git add components/workout_service main README.md &&
  git commit -m "tl-jwa: wspólne ujście logu app_log"
```

---

## Task 5: Krótki handler_connect i zerowanie distance_m

1. handler_connect dzielony na nazwane kroki, set_connection_status zeruje
   distance_m — trafienie: `pio run` — reguły: funkcja-krotka

**Pliki:**

- Zmodyfikuj: `components/web_server/web_server.c:231-290`
- Zmodyfikuj: `components/web_server/web_server.c:536-550`

**Interfejsy:**

- Konsumuje: `config_model_format_mac` z
  `components/config_model/include/config_model.h` (Task 3).
- Produkuje: zachowanie `POST /api/connect` bez zmian (te same kody 400/500
  i treści `missing_addr`, `bad_addr`, `connect_failed`).

**Wzorce:**

- `components/web_server/workout_api.c` — handler HTTP z wydzielonymi
  krokami parsowania i odpowiedzi.

**Reguły stosowalne:**

- `funkcja-krotka` — każda nowa funkcja i handler do 20 linii.

**Tryb wykonania (rekomendacja):** inline-batch — drobny refaktor
spleciony z Task 3 w tym samym pliku.

**Wykonawca (rekomendacja):** claude / standard — podział funkcji bez
testów native wymaga ostrożności.

**Bez TDD:** web_server zależy od esp_http_server, niedostępnego w native;
podział handlera nie zmienia zachowania, a zerowanie to jedna linia obok pięciu
istniejących w tym samym bloku — wydzielenie czystej funkcji i stubów dla
jednego pola nie jest warte kosztu. Wykonawca weryfikuje tylko buildem;
ręczne sprawdzenie niżej robi użytkownik po wgraniu i nie blokuje commitów
5a/5b.

**Ręcznie po wgraniu (nie w tym tasku):**

- `POST /api/connect` bez `addr` → 400 `missing_addr`; z `"XYZ"` → 400
  `bad_addr`; z poprawnym MAC → `{"status":"connecting"}` i połączenie.
- Bieg z `distance_m` > 0, rozłącz bieżnię, połącz ponownie i odczytaj status
  panelu zaraz po połączeniu, przed pierwszą telemetrią: `distance_m` = 0.
  Odczyt w stanie rozłączonym nic nie mówi — `snapshot_visible_live_data`
  (`web_server.c:129`) już wtedy zeruje pole.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- Wydziel z `handler_connect` kroki: odczyt żądania (adres, typ, nazwa) do
  struktury, zapis do konfiguracji wraz z cache wyświetlania, start
  połączenia z odpowiedzią; kolejność i treści odpowiedzi bez zmian.
- Najpierw sam podział, Krok 4 i commit `refactor:` (Krok 5a); potem
  zerowanie `distance_m`, Krok 4 i commit 5b.
- `web_server_set_connection_status`: przy rozłączeniu zeruj też
  `s_live_data.distance_m`.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio run &&
  pio test -e native
```

Oczekiwany wynik: kod 0, firmware się buduje, testy native bez zmian.

- [ ] **Krok 5: Commit**

5a, po podziale handlera i zielonym Kroku 4:

```bash
git add components/web_server/web_server.c &&
  git commit -m "refactor: tl-jwa: handler_connect podzielony na kroki"
```

5b, po zerowaniu `distance_m` i zielonym Kroku 4:

```bash
git add components/web_server/web_server.c &&
  git commit -m "tl-jwa: distance_m zerowane przy rozłączeniu"
```

## Po wydaniu

- Wgraj firmware (skill flash-firmware), połącz bieżnię z panelu i sprawdź
  log panelu oraz listę skanu.
- Ręczne sprawdzenia z Task 5 („Ręcznie po wgraniu”).
