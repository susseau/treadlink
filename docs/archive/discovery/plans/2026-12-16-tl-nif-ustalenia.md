# Ustalenia: tl-nif

Ustalenia specu (`docs/archive/discovery/specs/2026-12-16-tl-nif-ustalenia.md`)
sprawdzone w kodzie; aktualne. Ustalenia planu tl-z8m.1
(`docs/archive/discovery/plans/2026-12-15-tl-z8m.1-ustalenia.md`) — wskazówka;
niżej tylko sprawdzone.

## Obszary

### Przepływ regulacji

- `workout_tick` co 1 s (zadanie `workout`, mutex) woła `regulate` tylko
  w `running` przy pasie w ruchu
  (`components/workout_service/workout_service.c:49-57`,
  `components/workout/workout.c:287-302`).
- `regulate` podaje `current_kmh` = prędkość z telemetrii; regulator nie
  pamięta prędkości zadanej między wywołaniami
  (`components/workout/workout.c:346-358`).
- `hr_reg_step` sam bramkuje cykl `cycle_ms` od ostatniej zmiany; zaokrągla do
  0,1, obcina do `[floor, max]`, pomija zmianę < 0,05
  (`components/hr_regulator/hr_regulator.c:57-82`).
- Próbki HR: każdy pakiet z HR > 0 i świeżym elapsed (≤ 5 s od wzrostu)
  (`components/workout/workout.c:228-241`).
- Ręczna zmiana: `adopt_manual_change` po potwierdzeniu celu i odejściu
  > 0,3 km/h (`components/workout/workout.c:206-225`).
- Powrót z `hr_lost`/`hr_high` do `running` w `on_hr_within_max`
  (`components/workout/workout.c:257-267`).
- Start: `enter_running` wysyła `command_min_speed`, gdy telemetria > min
  (`components/workout/workout.c:117-130`); test tego zachowania
  `test_belt_start_runs_and_sends_min`
  (`test/test_workout_core/test_main.c:228-245`).
- Komenda regulatora przez `command_speed(…, false)` → `io.set_speed`
  (`components/workout/workout.c:142-146`); limit 0,5 km/h na komendę
  i dolna granica `floor_kmh` (`components/workout/workout.c:170-179`).

### Kontrakt regulatora

- `hr_reg_params_t`: `cycle_ms`, `hr_window_ms`, `trend_window_ms`,
  `horizon_ms`, `gain_kmh_per_bpm`, `max_step_kmh`, `max_rise_kmh_per_min`
  (`components/hr_regulator/include/hr_regulator.h:13-21`).
- `hr_reg_input_t {now_ms, current_kmh, floor_kmh, max_kmh}`
  (`components/hr_regulator/include/hr_regulator.h:25-30`).
- `hr_reg_t` publiczny tylko do alokacji statycznej
  (`components/hr_regulator/include/hr_regulator.h:37-47`).
- Funkcje: `hr_reg_init`, `hr_reg_set_range`, `hr_reg_add_sample`,
  `hr_reg_step` (`components/hr_regulator/include/hr_regulator.h:49-53`).
- Brak funkcji resetu prędkości zadanej ani odczytu składowych cyklu.

### Stany treningu i wyjścia

- Stany i nazwy (`components/workout/include/workout.h:12-15`,
  `components/workout/workout.c:388-400`).
- `armed` → `running` w `workout_on_telemetry`
  (`components/workout/workout.c:92-95`).
- Wyjścia z aktywnych stanów: `finish` → `finished`
  (`components/workout/workout.c:328-337`), `stop_belt` → `stopped`
  (`:339-344`), pas stoi 10 s → `idle` (`:157-168`), rozłączenie → `idle`
  (`:275-285`), `workout_stop` → `idle` (`:81-84`).
- `finished` trwa do zatrzymania pasa (→ `idle`)
  (`components/workout/workout.c:88-101`, `:157-168`).
- `workout_io_t {set_speed, stop, log, ctx}` — brak zdarzenia zmiany stanu
  (`components/workout/include/workout.h:31-36`).
- `workout_status_t` bez danych regulatora
  (`components/workout/include/workout.h:38-45`).

### Adapter firmware i współbieżność

- `workout_service` trzyma `s_workout` pod `s_mutex`; tick, telemetria,
  start, stop, status biorą mutex
  (`components/workout_service/workout_service.c:14-15`, `:49-137`).
- Zależności `workout_service`: `workout hr_regulator ble_ftms_client
  config_store esp_timer` (`components/workout_service/CMakeLists.txt:1-5`).
- Log do panelu `s_web_log_fn(level, fmt, …)`
  (`components/workout_service/workout_service.c:16`, `:23-28`).
- Brak pomiaru sterty w repo (`git grep` `esp_get_free_heap|heap_caps`: brak).

### HTTP i `/api/status`

- `max_uri_handlers = 16`, stos httpd 6144
  (`components/web_server/web_server.c:668-670`).
- Rejestrowanych 12 w `web_server_start` bez sprawdzania wyniku + 2
  z `workout_api_register` = 14
  (`components/web_server/web_server.c:679-695`,
  `components/web_server/workout_api.c:78-85`).
- `/api/status`: bufor 768 B, `workout_api_status_json` dopisuje obiekt
  `workout`; za długi → `status_overflow`
  (`components/web_server/web_server.c:22`, `:68-102`).
- `workout_api_status_json` — trzy warianty `snprintf` (idle, bez celu,
  z celem) (`components/web_server/workout_api.c:87-109`).
- Handler start → `workout_service_start`, 200 `{"status":"armed"}`
  (`components/web_server/workout_api.c:38-63`).
- Brak wysyłki porcjami (`httpd_resp_send_chunk`) w repo.

### Panel

- Karta „Trening” z polami zakresu i przyciskiem „Rozpocznij”
  (`components/web_server/web/index.html:101-115`); widok na żywo
  `workout-live` zasłania resztę, gdy stan ≠ `idle`
  (`components/web_server/web/index.html:118-129`, `:478-490`).
- `updateStatus(d)` → `renderWorkout(d.workout, …)`
  (`components/web_server/web/index.html:519-528`).
- Gzip panelu generuje `tools/panel_gzip.py` (pre-skrypt PlatformIO)
  (`platformio.ini:13`, `components/web_server/CMakeLists.txt:7-8`).

### Symulator i testy

- `runner_sim_params_t {hr_rest_bpm, hr_per_kmh, tau_s, noise_bpm,
  treadmill_delay_ms, seed}`; jedna stała czasowa, pomiar przy każdym
  `advance` (`test/support/sim/runner_sim.h:10-17`,
  `test/support/sim/runner_sim.c:26-59`).
- Test symulacyjny: pętla 1 s, start 1,6 km/h i 83 bpm, zakres 117–137,
  tracker wejścia i pobytu poza zakresem, porównanie z `step_reg`
  (`test/test_regulator_sim/test_main.c:6-12`, `:110-205`).
- Brak miar: liczba komend, zmiany kierunku, średnia HR, odstęp komend
  (`test/test_regulator_sim/test_main.c:20-31`).
- Testy jednostkowe regulatora oparte na trendzie, narastaniu i `gain`
  (`test/test_hr_regulator/test_main.c:66-205`); trzeba je przepisać.
- `test_workout_core` nadpisuje `gain_kmh_per_bpm`, `max_step_kmh`,
  `max_rise_kmh_per_min` (`test/test_workout_core/test_main.c:258-284`).
- `test_workout_safety` i `test_workout_core` używają
  `HR_REG_DEFAULT_PARAMS` (`test/test_workout_safety/test_main.c:68`,
  `test/test_workout_core/test_main.c:68`).
- Env `native`: Unity, `-Wall -Wextra -Werror`, komponenty przez
  `symlink://` z `library.json` (`platformio.ini:16-27`).
- Bramka aby: `pio run` (`.aby/settings.json:40`).

### README

- Sekcje `Web UI`, `Workout safety`, `Architecture`
  (`README.md:89`, `:105-121`, `:122`); brak opisu regulatora.

## Zmieniane frazy

- `hr_reg_params_t` — `components/hr_regulator/include/hr_regulator.h:21`,
  `components/workout/include/workout.h:50`, `:74`,
  `components/workout/workout.c:47`, `:65`,
  `test/test_workout_core/test_main.c:261`
- `HR_REG_DEFAULT_PARAMS` — `components/hr_regulator/hr_regulator.c:9`,
  `components/workout_service/workout_service.c:68`,
  `test/test_hr_regulator/test_main.c:17`, `:59`, `:81`, `:135`, `:166`,
  `test/test_regulator_sim/test_main.c:137`, `:184`,
  `test/test_workout_core/test_main.c:68`,
  `test/test_workout_safety/test_main.c:68`
- `gain_kmh_per_bpm`, `max_rise_kmh_per_min`, `max_step_kmh` —
  `test/test_workout_core/test_main.c:262-264`,
  `test/test_hr_regulator/test_main.c:81`, `:166`
- `command_min_speed` — `components/workout/workout.c:23`, `:123`, `:127`,
  `:335`
- `max_uri_handlers` — `components/web_server/web_server.c:668`
- `workout_api_status_json` — `components/web_server/workout_api.c:87`,
  `components/web_server/workout_api.h:10`,
  `components/web_server/web_server.c:90`

## Istniejące odpowiedniki

- Bufor pierścieniowy logu 50 wpisów — tekst, nie wiersze przebiegu
  (`components/web_server/web_log.c`, `components/web_server/web_log.h:7-17`).
- `step_regulator` — punkt odniesienia w testach
  (`test/support/sim/step_regulator.h:6-8`).
- Zapis przebiegu, wysyłka porcjami, pomiar sterty — brak.

## Reguły

- `clean-code` — nowy kod C i JS: funkcje ≤ 20 linii, nazwy.
- `tdd` — regulator, bufor przebiegu, symulator testowane przed kodem.
- `languages` — kod po angielsku, log i panel po polsku.
- `documentation` — README: regulator i pobieranie przebiegu.
- `kaizen` — małe kroki przy zmianie wielu warstw.

## Luki

- Rzeczywista odpowiedź HR i tempo pakietów bieżni — tylko z biegu
  2026-12-16 (spec); strojenie na symulatorze.
- Zużycie sterty przy 1440 wierszach — nieznane; pomiar dopiero na sprzęcie.

## Otwarte decyzje

- Powiadomienie regulatora o ręcznej zmianie i powrocie z `hr_lost`/
  `hr_high` — nowa funkcja w kontrakcie vs pole w `hr_reg_input_t`
  (`components/hr_regulator/include/hr_regulator.h:25-30`, `:49-53`).
- Miejsce bufora przebiegu: nowy czysty komponent vs w `workout_service`
  (`components/workout_service/workout_service.c:14-15`).
- Wykrycie wejścia i wyjścia treningu dla logu pamięci: zdarzenie w
  `workout_io_t` vs porównanie stanu w adapterze
  (`components/workout/include/workout.h:31-36`).
- Wpis wiersza: tick 1 s vs cykl regulatora
  (`components/workout_service/workout_service.c:49-57`).
