# Ustalenia: tl-aqt

## Obszary

### Jak zwykła komenda wypiera safety w cmd_queue

- `cmdq_push` zwykłej prędkości wpisuje tylko `speed_slot`, `safety_slot`
  nietknięty (`components/cmd_queue/cmd_queue.c:41`)
- `next_waiting_slot` daje pierwszeństwo czekającej safety
  (`components/cmd_queue/cmd_queue.c:111`)
- `send_next` po wysłaniu nadpisuje `q->tracked` wysłaną komendą
  (`components/cmd_queue/cmd_queue.c:139`); wysłanie zwykłej po wysłanej,
  niepotwierdzonej safety kasuje jej śledzenie i ponowienia
- ponowienie safety bez limitu prób, zwykłej do `NORMAL_MAX_ATTEMPTS` 2
  (`components/cmd_queue/cmd_queue.c:90`)
- `CMDQ_STOP` zawsze safety (`components/ble_ftms_client/ftms_cmd.c:115`);
  incline i start potwierdzane samym zapisem, nie ruszają `tracked`
  (`components/cmd_queue/cmd_queue.c:119`)
- źródła zwykłej prędkości: panel (`components/web_server/web_server.c:365`),
  `command_min_speed` i `regulate` (`components/workout/workout.c:170`,
  `components/workout/workout.c:407`)
- przypadek regulate naprawiony strażnikiem `over_max_latched` w 8936dc7
  (`components/workout/workout.c:396`)

### Testy i komendy jakości

- testy native Unity, `pio test -e native`; flagi `-Wall -Wextra -Werror`
  (`platformio.ini:16`)
- komponenty native przez `lib_deps` symlink; web_server poza native
  (`platformio.ini:18`)
- `test_normal_after_safety_is_accepted` oczekuje wysłania zwykłej po wysłanej,
  niepotwierdzonej safety (`test/test_cmd_queue/test_main.c:166`) — sprzeczne z
  decyzją użytkownika, do zmiany
- `test_incline_write_keeps_safety_retry` pilnuje, że incline nie kasuje
  ponowienia safety (`test/test_cmd_queue/test_main.c:216`)
- fake_log zbiera poziom i tekst logu (`test/test_cmd_queue/test_main.c:32`)

### Przepełnienie buforów JSON (tl-e2x)

- `web_log_render_json`: `pos += snprintf` bez sprawdzenia obcięcia, potem
  `buf[pos++]=']'` (`components/web_server/web_log.c:66`,
  `components/web_server/web_log.c:75`)
- render trzyma `xSemaphoreTake` na pierścieniu
  (`components/web_server/web_log.c:58`); bufor `WEB_LOG_JSON_BUF_SIZE`
  (`components/web_server/web_log.h:11`)
- `handler_scan_results`: ten sam wzorzec na `buf[1200]`
  (`components/web_server/web_server.c:194`,
  `components/web_server/web_server.c:201`)
- `web_log.h` prywatny w katalogu komponentu, nie w `include/`
  (`components/web_server/web_log.h:17`)

### Duplikaty i porządki (tl-jwa)

- parser MAC: `parse_addr` (`components/web_server/web_server.c:216`) i kopia w
  `auto_connect_saved_treadmill` (`main/main.c:135`); odwrotny formater MAC w
  `handler_connect` (`components/web_server/web_server.c:266`)
- `now_ms` i `log_to_web` identyczne w
  `components/ble_ftms_client/ftms_cmd.c:19`,
  `components/ble_ftms_client/ftms_cmd.c:39` oraz
  `components/workout_service/workout_service.c:20`,
  `components/workout_service/workout_service.c:25`
- `handler_connect` ~60 linii: parsowanie body, zapis configu, wyświetlanie,
  connect (`components/web_server/web_server.c:231`)
- `web_server_set_connection_status` zeruje pola bez `distance_m`
  (`components/web_server/web_server.c:540`); widok i tak zeruje w
  `snapshot_visible_live_data` (`components/web_server/web_server.c:135`)
- `config_model` czysty, native, znany web_server przez config_store
  (`components/config_model/include/config_model.h:1`, `platformio.ini:20`);
  main nie wymaga config_model wprost (`main/CMakeLists.txt:1`)

## Zmieniane frazy

- `test_normal_after_safety_is_accepted` — `test/test_cmd_queue/test_main.c:166`
  i rejestracja RUN_TEST w tym pliku
- `parse_addr` — `components/web_server/web_server.c:216`,
  `components/web_server/web_server.c:248`
- `now_ms`, `log_to_web` — `components/ble_ftms_client/ftms_cmd.c:19`,
  `components/workout_service/workout_service.c:20`

## Istniejące odpowiedniki

- `web_log_json_escape` — czysta funkcja escapowania, już obcina z zapasem 6 B
  (`components/web_server/web_log.c:80`)
- `config_model_ota_token_valid` — przykład czystej walidacji tekstu w
  config_model (`components/config_model/include/config_model.h:46`)

## Reguły

- `funkcja-krotka` — handler_connect ponad 20 linii (tl-jwa pkt 3)
- `tdd` — zmiana zachowania cmd_queue i bufora wymaga testu najpierw
- `languages` — komentarze kodu po angielsku, logi panelu po polsku jak dotąd

## Luki

- brak testu native dla web_server/web_log; nie sprawdzano, czy FreeRTOS da się
  zaślepić w native

## Otwarte decyzje

- gdzie parser/formater MAC — config_model (czysty, native) albo ble_common
  (`components/ble_common/CMakeLists.txt:1`)
- gdzie wspólne `now_ms`/`log_to_web` — nowy mały komponent, ble_common albo
  eksport z ftms_cmd
- test tl-e2x — wydzielić czystą funkcję renderującą listę wpisów (native) czy
  tylko poprawka bez testu
- czy blokada zwykłej obejmuje też incline (dziś nie rusza tracked) — kod
  dopuszcza ograniczenie do SET_SPEED (`components/cmd_queue/cmd_queue.c:119`)
