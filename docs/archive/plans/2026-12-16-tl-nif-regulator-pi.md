# Regulator tętna PI i zapis przebiegu - plan implementacji (tl-nif)

<!-- markdownlint-configure-file
{ "MD013": { "code_blocks": false }, "MD029": false }
-->

**Cel:** regulator PI dociąga tętno do środka zakresu drobnymi, rzadkimi
korektami, a przebieg treningu da się pobrać z panelu jako CSV.

**Architektura:** `hr_regulator` dostaje PI w postaci przyrostowej
z prędkością zadaną, bramką 15 s i limitem kroku; `workout` startuje od
prędkości z konsoli, resynchronizuje regulator i co 5 s oddaje wiersz
przebiegu przez `workout_io_t`. Nowy czysty komponent `workout_trace` trzyma
wiersze i formatuje CSV; `workout_service` posiada bufor, a `workout_api`
wysyła go porcjami.

**Stack:** C11, ESP-IDF 5 (PlatformIO `espressif32@6.13.0`), `esp_http_server`,
Unity na `pio test -e native`, panel HTML/JS.

**Spec:** `docs/archive/specs/2026-12-16-tl-nif-regulator-pi.md`

**Waga review:** solo — T1: nie (`git grep` `hr_reg_params_t`,
`HR_REG_DEFAULT_PARAMS`, `workout_io_t`, `command_min_speed`: trafienia tylko
w plikach z mapy niżej; `/api/status` dostaje nowy klucz); T1z: nie; T2: nie
(bufor przebiegu to nowy stan w RAM, bez istniejących danych)

## Global constraints

- Prędkości i obliczenia regulatora w km/h; przeliczenie na mph tylko tuż przed
  zapisem do Control Point (jak w tl-z8m.1).
- Żadna komenda TreadLink nie ustawia prędkości ponad `speed_max_kmh` ani
  poniżej dolnej granicy (poza Stop), jak w tl-z8m.1.
- Regulator, trening i symulator nie zależą od ESP-IDF ani FreeRTOS; czas
  dostają jako parametr; testy na PC przez `pio test -e native`.
- Pobieranie przebiegu nie wstrzymuje regulacji ani obsługi telemetrii dłużej
  niż na skopiowanie porcji danych.
- Kod i komentarze po angielsku, teksty panelu i logu po polsku.

## Odstępstwa

- Spec („Zapis przebiegu”): „`target_kmh` — ostatnio zadana prędkość, puste
  bez komendy”. Plan: kolumna pokazuje cel treningu (`has_target`,
  `target_kmh`), więc po starcie i po ręcznej zmianie zawiera prędkość
  z konsoli, choć komenda nie poszła. Powód: od startu z KA-9 cel z konsoli
  jest punktem, od którego liczy regulator; CSV pokazuje ten punkt (decyzja
  użytkownika w review planu). Constraint: brak. Taski: 3, 5.

## File Structure

- `components/hr_regulator/include/hr_regulator.h` — kontrakt regulatora PI;
  zależy od: brak
- `components/hr_regulator/hr_regulator.c` — oblicza przyrost PI prędkości
  zadanej; zależy od: `components/hr_regulator/include/hr_regulator.h`
- `test/test_hr_regulator/test_main.c` — testy jednostkowe regulatora; zależy
  od: `components/hr_regulator/include/hr_regulator.h`
- `test/support/sim/runner_sim.h` — kontrakt modelu biegacza; zależy od: brak
- `test/support/sim/runner_sim.c` — symuluje tętno biegacza na bieżni; zależy
  od: `test/support/sim/runner_sim.h`
- `test/support/sim/run_metrics.h` (nowy) — kontrakt miar przebiegu pętli;
  zależy od: brak
- `test/support/sim/run_metrics.c` (nowy) — liczy miary przebiegu pętli
  regulacji; zależy od: `test/support/sim/run_metrics.h`
- `test/test_regulator_sim/test_main.c` — testy pętli regulacji na symulatorze;
  zależy od: `components/hr_regulator/include/hr_regulator.h`,
  `test/support/sim/runner_sim.h`, `test/support/sim/run_metrics.h`
- `components/workout/include/workout.h` — kontrakt treningu; zależy od:
  `components/hr_regulator/include/hr_regulator.h`,
  `components/workout_trace/include/workout_trace.h`
- `components/workout/workout.c` — maszyna stanów treningu; zależy od:
  `components/workout/include/workout.h`,
  `components/hr_regulator/include/hr_regulator.h`
- `components/workout/CMakeLists.txt` — manifest IDF komponentu treningu;
  zależy od: `components/workout_trace/CMakeLists.txt`
- `test/test_workout_core/test_main.c` — testy przebiegu treningu; zależy od:
  `components/workout/include/workout.h`,
  `components/hr_regulator/include/hr_regulator.h`
- `test/test_workout_safety/test_main.c` — testy reakcji bezpieczeństwa;
  zależy od: `components/workout/include/workout.h`
- `components/workout_trace/include/workout_trace.h` (nowy) — kontrakt bufora
  wierszy przebiegu; zależy od: brak
- `components/workout_trace/workout_trace.c` (nowy) — przechowuje wiersze
  przebiegu; zależy od: `components/workout_trace/include/workout_trace.h`
- `components/workout_trace/workout_trace_csv.c` (nowy) — formatuje wiersz
  przebiegu jako CSV; zależy od:
  `components/workout_trace/include/workout_trace.h`
- `components/workout_trace/CMakeLists.txt` (nowy) — manifest IDF bufora
  przebiegu; zależy od: brak
- `components/workout_trace/library.json` (nowy) — manifest native bufora
  przebiegu; zależy od: brak
- `test/test_workout_trace/test_main.c` (nowy) — testy bufora i CSV przebiegu;
  zależy od: `components/workout_trace/include/workout_trace.h`
- `platformio.ini` — konfiguracja buildu i testów native; zależy od:
  `components/workout_trace/library.json`
- `components/workout_service/include/workout_service.h` — kontrakt adaptera
  treningu; zależy od: `components/workout_trace/include/workout_trace.h`
- `components/workout_service/workout_service.c` — adapter treningu do
  firmware; zależy od: `components/workout_service/include/workout_service.h`,
  `components/workout/include/workout.h`,
  `components/workout_trace/include/workout_trace.h`
- `components/workout_service/CMakeLists.txt` — manifest IDF adaptera; zależy
  od: `components/workout_trace/CMakeLists.txt`
- `components/web_server/workout_api.h` — kontrakt HTTP API treningu; zależy
  od: brak
- `components/web_server/workout_api.c` — HTTP API treningu; zależy od:
  `components/workout_service/include/workout_service.h`,
  `components/workout_trace/include/workout_trace.h`,
  `components/web_server/http_routes.h`
- `components/web_server/web_server.c` — serwer WWW panelu; limit
  `max_uri_handlers` 16 → 20, dwanaście wywołań rejestracji zamienione na
  tablicę endpointów i jedno wywołanie `http_routes_register`; zależy od:
  `components/web_server/http_routes.h`
- `components/web_server/http_routes.h` (nowy) — kontrakt rejestracji
  endpointów z logiem błędu; zależy od: brak
- `components/web_server/http_routes.c` (nowy) — rejestruje endpoint z logiem
  błędu; zależy od: `components/web_server/http_routes.h`
- `components/web_server/CMakeLists.txt` — manifest IDF serwera WWW; zależy
  od: `components/web_server/http_routes.c`
- `components/web_server/web/index.html` — panel WWW; zależy od: brak
- `README.md` — dokumentacja użytkownika; zależy od: brak

---

## Task 1: Regulator PI z bramką 15 s i limitem kroku

1. `hr_regulator` liczy przyrost PI do środka zakresu ze strefą ±2 bpm,
   wysyła komendę co najmniej co 15 s o 0,1/0,5 km/h, bez nabijania całki
   (KA-5, KA-8) — trafienie: `pio test -e native -f test_hr_regulator -f
   test_workout_core -f test_workout_safety` — reguły: `tdd`, `clean-code`

**Pliki:**

- Zmodyfikuj: `components/hr_regulator/include/hr_regulator.h:1-53`
- Zmodyfikuj: `components/hr_regulator/hr_regulator.c:1-162`
- Test: `test/test_hr_regulator/test_main.c:1-224`
- Zmodyfikuj: `test/test_workout_core/test_main.c:258-298`, `:392-440`
- Zmodyfikuj: `test/test_workout_safety/test_main.c:1-723`

**Interfejsy:**

- Konsumuje: obecny kontrakt `hr_reg_init`, `hr_reg_set_range`,
  `hr_reg_add_sample`, `hr_reg_step`, `hr_reg_input_t`
  (`components/hr_regulator/include/hr_regulator.h:25-53`) — sygnatury bez
  zmian.
- Produkuje (w `hr_regulator.h`):

  ```c
  typedef struct {
      uint32_t cycle_ms;              // 5000: computation cycle
      uint32_t hr_window_ms;          // moving average window, 5000-10000
      float center_zone_bpm;          // 2: error within +-zone counts as 0
      float kp_kmh_per_bpm;           // proportional gain on the error change
      float ki_kmh_per_bpm_s;         // integral gain on error x time
      uint32_t command_gap_ms;        // 15000: min time between commands
      float step_in_range_kmh;        // 0.1: max |command| with average HR in range
      float step_out_of_range_kmh;    // 0.5: max |command| outside the range
  } hr_reg_params_t;

  typedef struct { float dv_p_kmh; float dv_i_kmh; } hr_reg_cycle_t;

  // The next cycle takes the setpoint from in->current_kmh again
  void hr_reg_resync(hr_reg_t *reg);
  // false when no fresh sample lies in the window
  bool hr_reg_average_bpm(const hr_reg_t *reg, uint32_t now_ms, float *average_bpm);
  // P and I increments of the last computed cycle; zeros before the first one
  hr_reg_cycle_t hr_reg_last_cycle(const hr_reg_t *reg);
  ```

  `HR_REG_DEFAULT_PARAMS` na start: `cycle_ms` 5000, `hr_window_ms` 8000,
  `center_zone_bpm` 2, `kp_kmh_per_bpm` 0.03, `ki_kmh_per_bpm_s` 0.0007,
  `command_gap_ms` 15000, `step_in_range_kmh` 0.1, `step_out_of_range_kmh`
  0.5; Task 2 stroi `kp`, `ki` i okno.

**Wzorce:**

- `components/hr_regulator/hr_regulator.c` — bufor próbek, `average_hr`,
  `clampf`, styl funkcji `static` z prototypami na górze.
- `test/test_hr_regulator/test_main.c` — pomocniki `feed_constant`,
  `step_at`, `step_with_max`.

**Reguły stosowalne:**

- `tdd` — testy KA-5 i KA-8 przed kodem regulatora.
- `clean-code` — `hr_reg_step` dzielony na nazwane kroki ≤ 20 linii.

**Tryb wykonania (rekomendacja):** subagent-per-task — izolowany moduł
z własnymi testami.

**Wykonawca (rekomendacja):** claude / standard — algorytm opisany krokami,
wzorzec w tym samym pliku.

- [ ] **Krok 1: Napisz failing test**

Plik `test/test_hr_regulator/test_main.c` przepisany na nowy kontrakt (testy
trendu, prognozy i narastania usunięte). Zakres 117–137 (środek 127), floor
1,6, max 11,0, próbki co 1 s, `hr_reg_step` wołany co 1 s:

- `test_center_zone_sends_nothing_for_5_min` (KA-5) — tętno 128 przez 300 s,
  prędkość 7,0; wynik: żadne `hr_reg_step` nie zwraca `true`.
- `test_below_range_first_command_at_most_0_5` — tętno 100, prędkość 6,0,
  20 s; wynik: pierwsza komenda w (6,0; 6,5], wielokrotność 0,1.
- `test_in_range_command_is_0_1` — tętno 120 (w zakresie, poza strefą),
  prędkość 7,0, 120 s z prędkością = ostatnia komenda; wynik: każda komenda
  różni się od poprzedniej prędkości o 0,1.
- `test_commands_at_least_15_s_apart` — tętno 90, prędkość 4,0, 120 s
  z prędkością = ostatnia komenda; wynik: odstęp kolejnych komend ≥ 15000 ms.
- `test_above_range_slows_down` — tętno 150, prędkość 8,0; wynik: komenda
  < 8,0 i ≥ 7,5.
- `test_no_samples_no_change` — bez próbek 60 s; wynik: brak komendy,
  `hr_reg_average_bpm` zwraca `false`.
- `test_output_never_above_max` / `test_output_never_below_floor` — tętno
  90 przy 10,9 i max 11,0 / tętno 170 przy 1,7 i floor 1,6; wynik: komenda
  = 11,0 / = 1,6.
- `test_max_held_3_min_does_not_wind_up` (KA-8) — tętno 100 przy 11,0 i max
  11,0 przez 180 s, potem tętno 133; wynik: komenda < 11,0 najpóźniej 30 s
  po zmianie tętna.
- `test_resync_takes_telemetry_speed` — tętno 120 przy 6,0, 30 s; potem
  `hr_reg_resync`, a `current_kmh` 8,0, tętno 120; wynik: następna komenda
  = 8,1 (bez resynchronizacji stara prędkość zadana dałaby 7,9).
- `test_last_cycle_reports_increments` — tętno 100 przez 10 s; wynik:
  `hr_reg_last_cycle().dv_i_kmh` > 0.

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_hr_regulator
```

Oczekiwany wynik: kod niezerowy, bo brak `hr_reg_resync`,
`hr_reg_average_bpm`, `hr_reg_last_cycle` i nowych pól `hr_reg_params_t`
(błąd kompilacji).

- [ ] **Krok 3: Zaimplementuj minimalnie**

- `hr_reg_t` (pola prywatne): próbki jak dziś, `setpoint_kmh`,
  `has_setpoint`, `previous_error_bpm`, `has_previous_error`,
  `last_cycle_ms`, `has_cycle`, `last_command_ms`, `has_command`,
  `last_cycle` (`hr_reg_cycle_t`).
- `hr_reg_step`, w tej kolejności:
  1. Cykl: gdy `has_cycle` i od `last_cycle_ms` minęło < `cycle_ms` →
     `false`; inaczej `last_cycle_ms = now_ms`, `has_cycle = true`.
  2. Bez średniej (`hr_reg_average_bpm` = `false`) → `last_cycle` zerowy,
     `false`; prędkość zadana bez zmian.
  3. Bez `has_setpoint` → `setpoint_kmh = in->current_kmh`,
     `has_previous_error = false`.
  4. Uchyb = `(hr_low + hr_high) / 2 − średnia`; |uchyb| ≤ `center_zone_bpm`
     → 0. `dv_p = kp · (uchyb − poprzedni)` (0 bez poprzedniego),
     `dv_i = ki · uchyb · cycle_ms / 1000`; zapisz uchyb jako poprzedni,
     składowe w `last_cycle`.
  5. `setpoint_kmh = clamp(setpoint_kmh + dv_p + dv_i, floor, max)` — co
     cykl, także gdy komenda nie pójdzie.
  6. Bramka: gdy `has_command` i od `last_command_ms` < `command_gap_ms` →
     `false`.
  7. `rounded = round(setpoint · 10) / 10`; gdy |`rounded` − `current`|
     < 0,1 − 0,001 → `false`.
  8. Limit = `step_in_range_kmh`, gdy średnia w `[hr_low, hr_high]`, inaczej
     `step_out_of_range_kmh`; `command = round((current + clamp(rounded −
     current, −limit, limit)) · 10) / 10`, potem `clamp(command, floor,
     max)` (obcięcie na końcu jak dziś, `hr_regulator.c:64-65`).
  9. `setpoint_kmh = command` (nadmiar przepada), `last_command_ms = now_ms`,
     `has_command = true`, `*target_kmh = command`, `true`.
- `hr_reg_resync`: `has_setpoint = false`; bramka komendy zostaje.
- Komentarz nagłówka `hr_regulator.h:5-8` (dziś: krok proporcjonalny
  i człon trendu) przepisz na PI przyrostowy do środka zakresu ze strefą
  ±2 bpm, bramką 15 s i limitem kroku 0,1/0,5 km/h.
- `hr_reg_set_range` zmienia tylko zakres; skok uchybu daje człon P.
- Testy treningu: w `test_workout_core` i `test_workout_safety` zmień tylko
  nadpisania usuniętych pól (`test_workout_core/test_main.c:261-264`: duży
  krok przez `step_in_range_kmh` i `step_out_of_range_kmh` = 1,0 oraz
  `command_gap_ms` = 5000) i czasy oczekiwania na komendę regulatora
  (`feed_moving` w pętlach); asercje o kierunku i progach zostają.
  Wyjątki nazwane:
  - `test_lagging_telemetry_after_regulator_command_is_not_manual`
    (`test_workout_core/test_main.c:258-284`): dodatkowo
    `ki_kmh_per_bpm_s` = 0,005 (jeden cykl przy uchybie 37 daje 0,93,
    limit tnie do 1,0 > 0,45), a pojedyncze `feed_moving(6.0f, 90)`
    zastąp pętlą do pierwszej komendy, najwyżej 2 × `cycle_ms`; asercje
    `commands_before + 1` i `> 0.45` zostają.
  - `test_console_below_min_is_not_raised` (`:412-437`): przy nowym limicie
    0,5 poza zakresem pierwsza komenda z 1,2 może dać 1,7 i złamać
    `< 1.6`; nadpisz `step_out_of_range_kmh` = 0,3, by asercje nie
    zależały od fazy cyklu, a pętlę z tętnem 90 wydłuż do pierwszej
    komendy (najwyżej 30 s).

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio test -e native -f test_hr_regulator -f test_workout_core -f test_workout_safety
```

Oczekiwany wynik: kod 0, przechodzą przypadki z Kroku 1 i istniejące testy
treningu. `test_regulator_sim` przepisuje Task 2.

- [ ] **Krok 5: Commit**

```bash
git add components/hr_regulator test/test_hr_regulator test/test_workout_core test/test_workout_safety && git commit -m "tl-nif: regulator PI z bramką 15 s i limitem kroku"
```

## Task 2: Symulator bliższy rzeczywistości i testy odporności

2. `runner_sim` z wolniejszym spadkiem i tętnem odświeżanym co 5 s, miary
   `run_metrics`, testy KA-1..KA-4 na siatce; strojenie `Kp`, `Ki`, okna —
   trafienie: `pio test -e native -f test_regulator_sim` — reguły: `tdd`,
   `clean-code`

**Pliki:**

- Zmodyfikuj: `test/support/sim/runner_sim.h:10-36`
- Zmodyfikuj: `test/support/sim/runner_sim.c:1-67`
- Utwórz: `test/support/sim/run_metrics.h`
- Utwórz: `test/support/sim/run_metrics.c`
- Test: `test/test_regulator_sim/test_main.c:1-215`
- Zmodyfikuj: `components/hr_regulator/hr_regulator.c:1-30` (tylko wartości
  `HR_REG_DEFAULT_PARAMS`)

**Interfejsy:**

- Konsumuje: `hr_reg_init`, `hr_reg_set_range`, `hr_reg_add_sample`,
  `hr_reg_step`, `hr_reg_average_bpm`, `HR_REG_DEFAULT_PARAMS`
  (`components/hr_regulator/include/hr_regulator.h`); `step_reg_*`
  (`test/support/sim/step_regulator.h:27-30`).
- Produkuje:

  ```c
  // runner_sim.h: params gain fields
  typedef struct {
      float hr_rest_bpm;
      float hr_per_kmh;
      float tau_rise_s;
      float tau_fall_s;
      float noise_bpm;
      uint32_t hr_refresh_ms;      // the treadmill repeats one reading this long
      uint32_t treadmill_delay_ms;
      uint32_t seed;
  } runner_sim_params_t;

  // run_metrics.h
  typedef struct {
      uint8_t hr_low, hr_high;
      uint32_t mean_from_s;             // mean heart rate counts after this second
      bool entered_range;
      uint32_t first_entry_s;
      uint32_t longest_outside_after_entry_s;
      bool settled;                     // 30 s in a row inside the range
      uint32_t settled_since_s;
      float hr_sum_bpm; uint32_t hr_count;
      float highest_speed_kmh;
      uint32_t command_count;
      uint32_t direction_changes_after_entry;
      uint32_t shortest_command_gap_s;  // UINT32_MAX before a second command
      float largest_step_in_range_kmh;
      float largest_step_outside_kmh;
      /* private streak and last-command fields */
  } run_metrics_t;

  typedef struct { uint8_t hr_low, hr_high; uint32_t mean_from_s; } run_metrics_range_t;
  typedef struct { uint32_t now_s; uint8_t hr_bpm; float speed_kmh; } run_metrics_second_t;
  typedef struct {
      uint32_t now_s;
      float from_kmh, to_kmh;
      bool avg_in_range;              // regulator's average HR inside the range, as for its step limit
  } run_metrics_command_t;

  void run_metrics_init(run_metrics_t *m, run_metrics_range_t range);
  void run_metrics_note_second(run_metrics_t *m, run_metrics_second_t second);
  void run_metrics_note_command(run_metrics_t *m, run_metrics_command_t command);
  float run_metrics_mean_hr_bpm(const run_metrics_t *m);
  ```

**Wzorce:**

- `test/test_regulator_sim/test_main.c:71-129` — `range_tracker_t`
  i `run_loop` przenoszone do `run_metrics` i rozszerzane.
- `test/support/sim/runner_sim.c:47-59` — model pierwszego rzędu.

**Reguły stosowalne:**

- `tdd` — kryteria KA-1..KA-4 jako testy przed strojeniem parametrów.
- `clean-code` — `run_loop` i miary w funkcjach ≤ 20 linii.

**Tryb wykonania (rekomendacja):** subagent-per-task — symulator i testy to
osobny deliverable.

**Wykonawca (rekomendacja):** claude / capable — strojenie `Kp`, `Ki` i okna
na siatce to projektowanie bez gotowej odpowiedzi.

- [ ] **Krok 1: Napisz failing test**

Plik `test/test_regulator_sim/test_main.c`. Model domyślny: `hr_per_kmh` 7,
`hr_rest_bpm` 78 (127 bpm przy 7 km/h), `tau_rise_s` 60, `tau_fall_s` 80,
`noise_bpm` 2, `hr_refresh_ms` 5000, `treadmill_delay_ms` 3000, floor 1,6,
max 11,0, krok pętli 1 s. Siatka: `hr_per_kmh` 5 i 10 z `hr_rest_bpm` tak,
by 127 bpm wypadało przy 7 km/h (92 i 57), `tau_rise_s` 40 i 90 z
`tau_fall_s` = 1,3 × `tau_rise_s`, ziarna 1, 2, 3, opóźnienie 5000.

- `test_ka1_default_model_reaches_and_holds_center` — start 6,0 km/h,
  tętno 90, zakres 115–138, 2160 s; wynik: `first_entry_s` ≤ 240,
  `longest_outside_after_entry_s` ≤ 30, |średnia od 960 s − 126,5| ≤ 4.
- `test_ka2_few_small_spaced_commands_in_range` — scenariusz KA-1; wynik:
  `direction_changes_after_entry` ≤ 8, `largest_step_in_range_kmh` ≤ 0,1 +
  0,001, `shortest_command_gap_s` ≥ 15.
- `test_ka3_robustness_grid` — scenariusz KA-1 na 2 × 2 × 3 kombinacjach;
  wynik dla każdej: `first_entry_s` ≤ 360, `longest_outside_after_entry_s`
  ≤ 60, `highest_speed_kmh` ≤ 11,0 + 0,001.
- `test_ka4_range_change_beats_step_regulator` — 600 s w 115–138, potem
  `set_range` 138–148 na 600 s; wynik: czas do `settled` krótszy niż dla
  `step_reg`, `largest_step_outside_kmh` ≤ 0,5 + 0,001.
- `test_sim_repeats_reading_for_refresh_period` — `runner_sim` z
  `hr_refresh_ms` 5000, szum 0, tętno ustalone przy 6,0, potem prędkość
  10,0 (tętno rośnie co sekundę), wołany co 1 s; wynik: ta sama wartość
  `runner_sim_hr_bpm` przez 5 kolejnych sekund, w 6. wyższa.
- `test_sim_falls_slower_than_rises` — szum 0, skok 6→8 km/h i 8→6 km/h po
  ustaleniu; wynik: po 60 s spadek tętna < wzrost tętna.

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_regulator_sim
```

Oczekiwany wynik: kod niezerowy, bo brak `run_metrics.h` i pól
`tau_rise_s`, `tau_fall_s`, `hr_refresh_ms` (błąd kompilacji).

- [ ] **Krok 3: Zaimplementuj minimalnie**

- `runner_sim`: stała czasowa `tau_rise_s`, gdy tętno ustalone > bieżące,
  inaczej `tau_fall_s`; nowy pomiar z szumem tylko, gdy od poprzedniego
  minęło ≥ `hr_refresh_ms`, między nimi ta sama wartość.
- `run_metrics_note_command` liczy zmianę kierunku, gdy znak `to − from`
  różni się od znaku poprzedniej komendy; zmiany i kroki „w zakresie” liczy
  po pierwszym wejściu, a krok w zakresie, gdy `avg_in_range` — pętla
  testu bierze je z `hr_reg_average_bpm` w chwili komendy, tak jak
  regulator wybiera limit 0,1/0,5 (krok KA-2 „w zakresie” = średnia
  w zakresie).
- Strojenie: dobierz `kp_kmh_per_bpm`, `ki_kmh_per_bpm_s` i `hr_window_ms`
  (5000–10000) w `HR_REG_DEFAULT_PARAMS`, aż wszystkie przypadki przejdą;
  `cycle_ms`, `center_zone_bpm`, `command_gap_ms` i limity kroku bez zmian.
  Wybrane wartości opisz komentarzem przy `HR_REG_DEFAULT_PARAMS` (siatka,
  z której pochodzą).
- Stare testy KA-7/KA-8 z tl-z8m.1 (start 1,6 km/h, zakres 117–137) znikają:
  zastępują je przypadki z Kroku 1.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio test -e native
```

Oczekiwany wynik: kod 0, przechodzą przypadki z Kroku 1 i wszystkie pozostałe
testy native po strojeniu.

- [ ] **Krok 5: Commit**

```bash
git add test/support/sim test/test_regulator_sim components/hr_regulator/hr_regulator.c && git commit -m "tl-nif: symulator z siatką odporności i strojenie regulatora"
```

## Task 3: Start od prędkości z konsoli i resynchronizacja regulatora

3. `workout` nie wysyła minimum po ruszeniu pasa, resynchronizuje regulator
   na starcie, przy ręcznej zmianie i po powrocie z `hr_lost`/`hr_high`
   (KA-6, KA-7, KA-9); README opisuje regulator i start — trafienie:
   `pio test -e native -f test_workout_core -f test_workout_safety` —
   reguły: `tdd`, `documentation`, `languages`

**Pliki:**

- Zmodyfikuj: `components/workout/workout.c:117-130`, `:218-225`, `:257-267`
- Test: `test/test_workout_core/test_main.c:100-260`, `:286-313`, `:392-440`
- Test: `test/test_workout_safety/test_main.c:137-330`, `:493-520`
- Zmodyfikuj: `README.md:89-121`

**Interfejsy:**

- Konsumuje: `hr_reg_resync(hr_reg_t *reg)` z Task 1
  (`components/hr_regulator/include/hr_regulator.h`).
- Produkuje: zachowanie `workout` — po `armed` → `running` cel =
  prędkość z telemetrii, potwierdzony, bez komendy i bez logu.

**Wzorce:**

- `components/workout/workout.c:218-225` — `adopt_manual_change` jako wzór
  przyjęcia prędkości jako celu.
- `test/test_workout_core/test_main.c:228-256` — testy startu pasa.

**Reguły stosowalne:**

- `tdd` — KA-6, KA-7, KA-9 jako testy przed zmianą `workout.c`.
- `documentation` — README opisuje zachowanie dla użytkownika.
- `languages` — README po angielsku jak reszta pliku.

**Tryb wykonania (rekomendacja):** subagent-per-task — zmiana jednego modułu
z testami.

**Wykonawca (rekomendacja):** claude / standard — kod według przypadków we
wzorcu repo.

- [ ] **Krok 1: Napisz failing test**

- `test_belt_start_keeps_console_speed` (KA-9, zastępuje
  `test_belt_start_runs_and_sends_min`) w `test_workout_core` — plan
  10 min, limity z `LIMITS`, pas rusza przy 6,5; wynik: stan `running`,
  0 komend, `status().target_kmh` = 6,5, `has_target` = `true`,
  `remaining_s` 600.
- `test_belt_start_at_min_sends_nothing` — zostaje, z `has_target` = `true`
  i `target_kmh` = 1,6.
- `test_manual_change_resyncs_regulator` (KA-6) w `test_workout_core` — cel
  potwierdzony 6,0, 10 s przy 6,0 z tętnem 126 (w strefie ±2 bpm; regulator
  ma prędkość zadaną dokładnie 6,0 i nie wysyła komendy niezależnie od
  `Kp`, `Ki` po strojeniu), konsola 7,0, potem 60 s z tętnem 120 przy
  prędkości ostatniej komendy; wynik:
  pierwsza komenda po zmianie = 7,1 (bez resynchronizacji byłoby 6,9 —
  powrót w stronę prędkości sprzed zmiany).
- `test_return_from_hr_lost_starts_from_telemetry` (KA-7) w
  `test_workout_safety` — przed wejściem w `hr_lost` 10 s przy 6,0
  z tętnem 125 (prędkość zadana regulatora = 6,0; nowy pomocnik zamiast
  zmiany `run_at_6_kmh`), potem utrata tętna jak w `enter_hr_lost`
  (komenda bezpieczeństwa 1,6), potem telemetria 4,0 z tętnem 133
  (w zakresie, nad środkiem) przez 60 s; wynik: pierwsza komenda
  regulatora po powrocie do `running` w [3,5; 4,0) (bez resynchronizacji
  stara prędkość zadana 6,0 dałaby > 4,0).
- `test_return_from_hr_high_starts_from_telemetry` (KA-7) — jak wyżej, ale
  wejście przez tętno 180 jak w `enter_hr_high`, powrót z tętnem 133;
  wynik: pierwsza komenda w [3,5; 4,0).
- `test_belt_start_above_max_is_clamped` w `test_workout_safety` — plan
  10 min, `LIMITS` z max 11,0, pas rusza przy 13,0, potem jeszcze jeden
  pakiet 13,0; wynik: stan `running`, dokładnie jedna komenda 11,0
  z `safety` = `true` i log „Prędkość z konsoli 13.0 km/h ponad limitem —
  ustawiam 11.0 km/h” (spec „Start treningu”).
- `test_regulator_speeds_up_when_hr_below_range` (`test_workout_core`
  `:286-297`) dopasowany: start przy 3,0, w pętli prędkość ostatniej
  komendy albo 3,0, dopóki żadna nie poszła; asercja: pierwsza komenda
  regulatora (indeks 0) > 3,0, bez `safety`.
- `test_time_up_finishes_with_min` (`:300-313`) dopasowany: bez komendy
  startowej koniec daje 1 komendę 1,6 (indeks 0), nie 2.

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_workout_core -f test_workout_safety
```

Oczekiwany wynik: kod niezerowy; padają:
`test_belt_start_keeps_console_speed` (start wysyła 1,6),
`test_belt_start_at_min_sends_nothing` (`has_target` = `false`),
`test_manual_change_resyncs_regulator` (6,9 zamiast 7,1) i oba testy KA-7
(komenda > 4,0 ze starej prędkości zadanej). Padają też testy liczące
komendę startową 1,6 (liczba i indeksy `speed_commands`, np.
`test_time_up_finishes_with_min`,
`test_regulator_speeds_up_when_hr_below_range`);
pełną listę daje wynik komendy.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- `enter_running`: zamiast `command_min_speed` — cel = `telemetry_kmh`,
  `target_confirmed = true`, `hr_reg_resync`. `command_min_speed` zostaje
  dla `finish`.
- `adopt_manual_change` i powrót do `running` w `on_hr_within_max` wołają
  `hr_reg_resync`.
- Pomocniki testów (`run_with_confirmed_target`, `run_at_6_kmh`) i indeksy
  `speed_commands` dopasuj do braku komendy startowej; asercje zachowań
  bezpieczeństwa zostają.
- README: nowa sekcja `## Heart-rate regulation` przed `## Workout safety`:

  ```markdown
  ## Heart-rate regulation

  - **Starts from your speed** — when the belt starts, TreadLink keeps the
    speed set on the console and regulates from there; it sends no speed
    command at the start.
  - **Pulls towards the middle of the range** — every 5 s TreadLink compares
    the average heart rate with the middle of the range (±2 bpm counts as on
    target) and corrects the speed at most every 15 s: by 0.1 km/h while the
    heart rate is inside the range, by up to 0.5 km/h outside it.
  - **Follows you** — a speed change on the console, or the return after a
    lost or too high heart rate, becomes the new starting point.
  - **Minimum speed as the floor** — the minimum speed from the settings is
    the lowest speed the regulator chooses, e.g. your slowest jog.
  ```

  W liście `Web UI` (`README.md:99-103`) zdanie „TreadLink adjusts the speed
  to keep your heart rate in range” zostaje.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio test -e native
```

Oczekiwany wynik: kod 0, przechodzą przypadki z Kroku 1 i pozostałe testy.

- [ ] **Krok 5: Commit**

```bash
git add components/workout/workout.c test/test_workout_core test/test_workout_safety README.md && git commit -m "tl-nif: start od prędkości z konsoli i resynchronizacja regulatora"
```

## Task 4: Bufor przebiegu i format CSV

4. Czysty komponent `workout_trace`: bufor 1440 wierszy, zapis staje po
   zapełnieniu, nagłówek i wiersz CSV (KA-12 na poziomie bufora) —
   trafienie: `pio test -e native -f test_workout_trace` — reguły: `tdd`,
   `clean-code`

**Pliki:**

- Utwórz: `components/workout_trace/include/workout_trace.h`
- Utwórz: `components/workout_trace/workout_trace.c`
- Utwórz: `components/workout_trace/workout_trace_csv.c`
- Utwórz: `components/workout_trace/CMakeLists.txt`
- Utwórz: `components/workout_trace/library.json`
- Test: `test/test_workout_trace/test_main.c`
- Zmodyfikuj: `platformio.ini:20-27`
- Zmodyfikuj: `README.md:124-144` (drzewo `## Architecture`)

**Interfejsy:**

- Konsumuje: brak.
- Produkuje (`workout_trace.h`):

  ```c
  #define WORKOUT_TRACE_CAPACITY 1440   // 2 h every 5 s

  typedef struct {
      uint16_t t_s;              // seconds since running started
      const char *state;         // workout_state_name(), static string
      uint8_t hr_bpm;            // 0 = none
      uint8_t hr_low, hr_high;
      bool has_hr_avg, has_target, has_increments;
      uint16_t hr_avg_01bpm;
      uint16_t speed_001kmh;
      uint16_t target_001kmh;
      int16_t dv_p_0001kmh, dv_i_0001kmh;
  } workout_trace_row_t;

  // Fields are private to workout_trace.c; the type is public only for static allocation.
  typedef struct { workout_trace_row_t rows[WORKOUT_TRACE_CAPACITY]; uint16_t count; } workout_trace_t;

  void workout_trace_clear(workout_trace_t *trace);
  bool workout_trace_append(workout_trace_t *trace, const workout_trace_row_t *row);  // false when full
  uint16_t workout_trace_count(const workout_trace_t *trace);
  typedef struct { uint16_t first; uint16_t max_rows; } workout_trace_slice_t;
  // Copies up to slice.max_rows rows from index slice.first; returns how many
  uint16_t workout_trace_copy(const workout_trace_t *trace, workout_trace_slice_t slice,
                              workout_trace_row_t *out);

  extern const char WORKOUT_TRACE_CSV_HEADER[];  // header line with "\n"
  // One CSV line with "\n"; returns the snprintf length
  int workout_trace_format_csv(const workout_trace_row_t *row, char *buf, size_t size);
  ```

**Wzorce:**

- `components/hr_regulator/library.json`,
  `components/hr_regulator/CMakeLists.txt` — manifesty czystego komponentu.
- `test/test_hr_regulator/test_main.c` — układ testu Unity.

**Reguły stosowalne:**

- `tdd` — przypadki bufora i CSV przed kodem.
- `clean-code` — bufor i format w osobnych plikach, nazwy jednostek
  w polach.

**Tryb wykonania (rekomendacja):** subagent-per-task — nowy, samodzielny
komponent.

**Wykonawca (rekomendacja):** claude / standard — kod według przypadków,
wzorzec manifestów w repo.

- [ ] **Krok 1: Napisz failing test**

Plik `test/test_workout_trace/test_main.c`:

- `test_header_matches_spec` — wynik: `WORKOUT_TRACE_CSV_HEADER` =
  `"t_s,state,hr_bpm,hr_avg_bpm,speed_kmh,target_kmh,hr_low,hr_high,dv_p_kmh,dv_i_kmh\n"`.
- `test_full_row_format` — wiersz `t_s` 5, `"running"`, tętno 124, średnia
  1238 (123,8), prędkość 652 (6,52), cel 650, 115, 138, dv P −12, dv I 7,
  wszystkie flagi `true`; wynik:
  `"5,running,124,123.8,6.52,6.50,115,138,-0.012,0.007\n"`.
- `test_missing_fields_are_empty` — `"hr_lost"`, tętno 0, flagi `false`,
  prędkość 160; wynik: `"10,hr_lost,0,,1.60,,115,138,,\n"`.
- `test_append_counts_rows` — 3 × `append`; wynik: `count` 3, `copy` ze
  `slice` {1, 10} zwraca 2 wiersze z `t_s` 2. i 3. wiersza.
- `test_full_buffer_stops_recording` (KA-12) — 1441 × `append`; wynik:
  ostatnie `append` = `false`, `count` 1440.
- `test_clear_empties` — `append`, `clear`; wynik: `count` 0, `copy` 0.

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_workout_trace
```

Oczekiwany wynik: kod niezerowy, bo brak komponentu `workout_trace`
(błąd kompilacji).

- [ ] **Krok 3: Zaimplementuj minimalnie**

- `platformio.ini`: `symlink://components/workout_trace` w `lib_deps` env
  `native`.
- `CMakeLists.txt`: `idf_component_register(SRCS "workout_trace.c"
  "workout_trace_csv.c" INCLUDE_DIRS "include")`.
- CSV: kropka dziesiętna (`snprintf` `%.1f`, `%.2f`, `%.3f` z wartości
  całkowitych podzielonych przez 10, 100, 1000), puste pole przy fladze
  `false`.
- README, drzewo `## Architecture`, po linii `workout_service/`:
  `├── workout_trace/       # Workout trace rows in RAM and their CSV format`.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio test -e native -f test_workout_trace
```

Oczekiwany wynik: kod 0, przechodzą przypadki z Kroku 1.

- [ ] **Krok 5: Commit**

```bash
git add components/workout_trace test/test_workout_trace platformio.ini README.md && git commit -m "tl-nif: bufor przebiegu treningu i format CSV"
```

## Task 5: Trening oddaje wiersze przebiegu i zdarzenia startu i końca

5. `workout` co 5 s w `running`/`hr_lost`/`hr_high`/`finished` woła
   `io.trace`, a `io.lifecycle` raz na starcie i raz na końcu (KA-13 na
   poziomie treningu) — trafienie: `pio test -e native -f test_workout_core`
   — reguły: `tdd`, `clean-code`

**Pliki:**

- Zmodyfikuj: `components/workout/include/workout.h:1-83`
- Zmodyfikuj: `components/workout/workout.c:1-400`
- Zmodyfikuj: `components/workout/CMakeLists.txt:1-5`
- Test: `test/test_workout_core/test_main.c:1-469`

**Interfejsy:**

- Konsumuje: `workout_trace_row_t` (`components/workout_trace/include/workout_trace.h`,
  Task 4); `hr_reg_average_bpm`, `hr_reg_last_cycle`, `hr_reg_cycle_t`
  (`components/hr_regulator/include/hr_regulator.h`, Task 1).
- Produkuje (`workout.h`, `workout_io_t` rozszerzony; oba pola mogą być
  `NULL`):

  ```c
  typedef enum { WORKOUT_LIFECYCLE_STARTED, WORKOUT_LIFECYCLE_ENDED } workout_lifecycle_t;

  typedef struct {
      void (*set_speed)(float speed_kmh, bool safety, void *ctx);
      void (*stop)(void *ctx);
      void (*log)(char level, const char *text, void *ctx);
      void (*trace)(const workout_trace_row_t *row, void *ctx);      // every 5 s of the workout
      void (*lifecycle)(workout_lifecycle_t event, void *ctx);       // once at start, once at end
      void *ctx;
  } workout_io_t;
  ```

**Wzorce:**

- `components/workout/workout.c:142-146` — wywołanie `io` z `ctx`.
- `test/test_workout_core/test_main.c:30-57` — fałszywe `io` zapisujące
  wywołania.

**Reguły stosowalne:**

- `tdd` — czasy wierszy i zdarzeń jako testy przed kodem.
- `clean-code` — wiersz budowany w osobnej funkcji ≤ 20 linii.

**Tryb wykonania (rekomendacja):** subagent-per-task — zmiana jednego modułu
z testami.

**Wykonawca (rekomendacja):** claude / standard — kod według przypadków we
wzorcu repo.

- [ ] **Krok 1: Napisz failing test**

W `test/test_workout_core/test_main.c` fałszywe `trace` zapisuje kopie
całych wierszy (`workout_trace_row_t`), a `lifecycle` zdarzenia:

- `test_trace_row_every_5_s` (KA-10) — plan 10 min, bieg 6,0 z tętnem 125
  przez 600 s; wynik: ≥ 120 wierszy, `t_s` 5, 10, 15, …, każdy kolejny
  +5, `state` `"running"`, `speed_001kmh` 600, `hr_low` 117.
- `test_trace_continues_in_hr_lost_and_finished` — po `running` 20 s tętno
  0 przez 20 s, potem plan się kończy; wynik: są wiersze `"hr_lost"`
  i `"finished"`, `has_increments` `false` poza `"running"`.
- `test_no_trace_in_armed_or_idle` — `armed` 30 s; wynik: 0 wierszy.
- `test_lifecycle_started_once_ended_once` (KA-13) — plan 1 min, koniec
  czasu, pas stoi 10 s (→ `idle`); wynik: zdarzenia dokładnie
  `STARTED`, `ENDED`.
- `test_lifecycle_ended_on_stop_from_running` — `running`, potem
  `workout_stop`; wynik: `STARTED`, `ENDED`.
- `test_no_lifecycle_when_stopped_in_armed` — `armed`, `workout_stop`;
  wynik: brak zdarzeń.
- `test_null_trace_and_lifecycle_are_skipped` — `io` bez `trace`
  i `lifecycle`, plan 1 min do końca; wynik: brak awarii, stan `finished`.

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_workout_core
```

Oczekiwany wynik: kod niezerowy, bo `workout_io_t` nie ma pól `trace`
i `lifecycle` (błąd kompilacji).

- [ ] **Krok 3: Zaimplementuj minimalnie**

- `workout_t` dostaje `last_hr_bpm` (z telemetrii, 0 = brak) i
  `next_trace_ms`; `enter_running` ustawia `next_trace_ms` =
  `running_since_ms` + 5000 i woła `lifecycle(STARTED)`.
- `workout_tick` na początku, w `running`, `hr_lost`, `hr_high`,
  `finished`: gdy `now_ms` ≥ `next_trace_ms`, buduje wiersz i woła
  `trace`, `next_trace_ms` += 5000.
- Wiersz: `t_s` = czas od `running_since_ms` w s; `state` =
  `workout_state_name`; `hr_bpm` = `last_hr_bpm`; `hr_low`, `hr_high`
  z planu; `speed` z `telemetry_kmh`; `hr_avg` z `hr_reg_average_bpm`;
  cel z `target_kmh`, gdy `has_target` (także prędkość z konsoli przyjęta
  na starcie albo przy ręcznej zmianie, bez komendy); `dv_p`, `dv_i`
  z `hr_reg_last_cycle` tylko w `running`. Pola skalowane przez
  `lroundf` (0,1 bpm, 0,01 km/h, 0,001 km/h), nie obcięcie.
- `lifecycle(ENDED)` raz, gdy stan zmienia się z `running`, `hr_lost` albo
  `hr_high` na `finished`, `stopped` albo `idle` (`finish`, `stop_belt`,
  `end_when_belt_stands_long`, `workout_on_disconnect`, `workout_stop`);
  wyjście z `finished` do `idle` zdarzenia nie daje.
- `CMakeLists.txt`: `REQUIRES hr_regulator workout_trace`.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio test -e native
```

Oczekiwany wynik: kod 0, przechodzą przypadki z Kroku 1 i pozostałe testy.

- [ ] **Krok 5: Commit**

```bash
git add components/workout test/test_workout_core && git commit -m "tl-nif: trening oddaje wiersze przebiegu i zdarzenia startu i końca"
```

## Task 6: Endpoint przebiegu, `trace_rows` i log pamięci w firmware

6. `workout_service` posiada bufor, czyści go przy starcie, loguje wolną
   pamięć; `GET /api/workout/trace` wysyła CSV porcjami; `trace_rows`
   w `/api/status`; limit 20 endpointów z logiem błędu (KA-10, KA-13, KA-14)
   — trafienie: `pio run` — reguły: `clean-code`, `languages`

**Pliki:**

- Zmodyfikuj: `components/workout_service/include/workout_service.h:1-22`
- Zmodyfikuj: `components/workout_service/workout_service.c:1-138`
- Zmodyfikuj: `components/workout_service/CMakeLists.txt:1-5`
- Zmodyfikuj: `components/web_server/workout_api.h:7-10`
- Zmodyfikuj: `components/web_server/workout_api.c:1-109`
- Utwórz: `components/web_server/http_routes.h`
- Utwórz: `components/web_server/http_routes.c`
- Zmodyfikuj: `components/web_server/web_server.c:665-695`
- Zmodyfikuj: `components/web_server/CMakeLists.txt:1-5`

**Interfejsy:**

- Konsumuje: `workout_trace_*`, `WORKOUT_TRACE_CSV_HEADER`,
  `workout_trace_format_csv` (Task 4); `workout_io_t.trace`,
  `workout_io_t.lifecycle`, `WORKOUT_LIFECYCLE_*` (Task 5);
  `web_log(char level, const char *fmt, ...)`
  (`components/web_server/include/web_server.h:15`).
- Produkuje:

  ```c
  // workout_service.h
  uint16_t workout_service_trace_rows(void);
  // Copies up to max_rows trace rows from index first under the workout lock; returns how many
  uint16_t workout_service_copy_trace(uint16_t first, workout_trace_row_t *out, uint16_t max_rows);

  // http_routes.h
  // Registers every route; logs each failure as an 'E' entry; returns the first error or ESP_OK
  esp_err_t http_routes_register(httpd_handle_t server, const httpd_uri_t *const routes[], size_t count);
  ```

  `GET /api/workout/trace`: `200`, `Content-Type: text/csv`,
  `Content-Disposition: attachment; filename="przebieg-treningu.csv"`,
  nagłówek CSV i wiersze. `/api/status` → `workout.trace_rows` we
  wszystkich trzech wariantach JSON.

**Wzorce:**

- `components/workout_service/workout_service.c:98-105` — operacja pod
  `s_mutex`.
- `components/web_server/workout_api.c:65-85` — handler i rejestracja
  endpointu.

**Reguły stosowalne:**

- `clean-code` — handler przebiegu dzielony na kopiowanie porcji
  i wysyłkę.
- `languages` — teksty logu po polsku, kod po angielsku.

**Tryb wykonania (rekomendacja):** subagent-per-task — warstwa firmware
odrębna od logiki treningu.

**Wykonawca (rekomendacja):** claude / capable — współbieżność (mutex,
wysyłka poza blokadą) i wysyłka porcjami bez wzorca w repo.

- [ ] **Krok 1: Bez TDD: kod ESP-IDF (mutex, `esp_http_server`, sterta) nie
  buduje się w env `native`; weryfikacja to `pio run` i sprawdzenia w Kroku 4.**

- [ ] **Krok 2: Uruchom stan przed**

```bash
pio run
```

Oczekiwany wynik: kod 0 (build przed zmianą przechodzi); zanotuj linię
`RAM:` raportu.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- `workout_service`: `static workout_trace_t s_trace`; `io.trace` →
  `workout_trace_append` (wołane już pod `s_mutex`); `io.lifecycle` → log
  `I` dosłownie `"Wolna pamięć: %lu KB (min %lu KB)"` z
  `esp_get_free_heap_size() / 1024` i
  `esp_get_minimum_free_heap_size() / 1024`.
  `workout_service_start` czyści bufor pod `s_mutex` tylko przy
  `WORKOUT_START_OK`. `CMakeLists.txt`: `workout_trace` w `REQUIRES`.
- Handler przebiegu: `httpd_resp_set_type` `text/csv`,
  `httpd_resp_set_hdr` `Content-Disposition`, chunk z nagłówkiem CSV, potem
  pętla: `workout_service_copy_trace(first, rows, 32)` do tablicy 32
  wierszy, formatowanie do statycznego bufora tekstu 32 × 96 B i jeden
  `httpd_resp_send_chunk` na porcję — mutex trzymany tylko w
  `copy_trace`; koniec `httpd_resp_send_chunk(req, NULL, 0)`. Błąd
  wysyłki kończy handler `ESP_FAIL`.
- `workout_api_status_json`: wszystkie trzy warianty (`idle`, bez celu,
  z celem) dostają na końcu obiektu `,"trace_rows":%u` z
  `workout_service_trace_rows()`, wołanego raz przed `snprintf`; liczba
  i status z dwóch osobnych blokad wystarczą (liczba tylko rośnie albo
  zeruje się przy starcie).
- `workout_service_copy_trace` woła `workout_trace_copy` ze `slice`
  {`first`, `max_rows`}.
- `http_routes_register`: każdy `httpd_register_uri_handler` z błędem →
  `web_log('E', "Nie zarejestrowano endpointu %s: %s", uri,
  esp_err_to_name(err))`.
- `web_server.c`: `max_uri_handlers = 20`; dwanaście wywołań
  `httpd_register_uri_handler` (`:679-690`) zamienione na tablicę i jedno
  wywołanie `http_routes_register` (wynik pominięty jak dziś).
  `workout_api_register` rejestruje start, stop i trace przez
  `http_routes_register` i zwraca jego wynik. Zarejestrowanych 15, wolnych 5.
- `CMakeLists.txt` serwera: `"http_routes.c"` w `SRCS`.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio run && pio test -e native && grep -q 'max_uri_handlers = 20' components/web_server/web_server.c && grep -q 'przebieg-treningu.csv' components/web_server/workout_api.c && grep -q 'trace_rows' components/web_server/workout_api.c
```

Oczekiwany wynik: kod 0 — firmware się buduje, testy native przechodzą,
limit, nazwa pliku i pole `trace_rows` są w kodzie. `grep -c
'trace_rows' components/web_server/workout_api.c` ≥ 3 (trzy warianty JSON).
Linia `RAM:` rośnie o ok. 1440 × `sizeof(workout_trace_row_t)` (≈ 35 KB);
wzrost przed/po dopisz do notatek tl-nif (`bd update tl-nif
--append-notes`).

- [ ] **Krok 5: Commit**

```bash
git add components/workout_service components/web_server/workout_api.h components/web_server/workout_api.c components/web_server/http_routes.h components/web_server/http_routes.c components/web_server/web_server.c components/web_server/CMakeLists.txt && git commit -m "tl-nif: endpoint przebiegu, trace_rows i log wolnej pamięci"
```

## Task 7: Przycisk „Pobierz przebieg” i README

7. Panel pokazuje „Pobierz przebieg” przy `trace_rows` > 0, README opisuje
   pobieranie (KA-11, KA-15) — trafienie: `pio run` — reguły:
   `documentation`, `languages`

**Pliki:**

- Zmodyfikuj: `components/web_server/web/index.html:101-116`, `:519-528`
- Zmodyfikuj: `README.md:89-104`

**Interfejsy:**

- Konsumuje: `GET /api/workout/trace` i `workout.trace_rows` w
  `/api/status` (Task 6).
- Produkuje: element `#wk-trace` w karcie „Trening”.

**Wzorce:**

- `components/web_server/web/index.html:115` — przycisk karty „Trening”.
- `components/web_server/web/index.html:519-528` — `updateStatus`.

**Reguły stosowalne:**

- `documentation` — README opisuje pobieranie dla użytkownika.
- `languages` — tekst panelu po polsku, README po angielsku.

**Tryb wykonania (rekomendacja):** inline-batch — dwie drobne zmiany treści.

**Wykonawca (rekomendacja):** claude / cheap — plan podaje treść, zmiana
mechaniczna.

- [ ] **Krok 1: Bez TDD: panel nie ma testów; weryfikacja `grep` treści
  i `pio run` (gzip panelu).**

- [ ] **Krok 2: Uruchom stan przed**

```bash
! grep -q 'wk-trace' components/web_server/web/index.html
```

Oczekiwany wynik: kod 0, bo przycisku jeszcze nie ma.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- Po przycisku „Rozpocznij” (`index.html:115`):

  ```html
  <a class="btn" id="wk-trace" href="/api/workout/trace" download="przebieg-treningu.csv" style="display:none;margin-top:8px">Pobierz przebieg</a>
  ```

- W `updateStatus` po `workoutState = d.workout.state;`:

  ```js
  $('wk-trace').style.display = d.workout.trace_rows > 0 ? 'block' : 'none';
  ```

- README, w liście `## Web UI` po punkcie „Heart-rate workout”:

  ```markdown
  - **Workout trace** — after a workout, "Pobierz przebieg" in the workout
    card downloads `przebieg-treningu.csv`: every 5 s the heart rate, its
    average, the speed, the target speed and the regulator's corrections. The
    trace stays in memory until the next workout starts or TreadLink
    restarts; it holds up to 2 hours.
  ```

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
grep -q 'Pobierz przebieg' components/web_server/web/index.html && grep -q 'trace_rows' components/web_server/web/index.html && grep -q 'Workout trace' README.md && pio run
```

Oczekiwany wynik: kod 0 — przycisk, warunek i opis są, firmware z panelem
się buduje.

- [ ] **Krok 5: Commit**

```bash
git add components/web_server/web/index.html README.md && git commit -m "tl-nif: przycisk Pobierz przebieg w panelu i opis w README"
```

## Po wydaniu

KA-16 sprawdza bieg na bieżni z wydanym firmware; nie da się go wykonać przed
mergem.

- Wgraj wydany firmware, przebiegnij trening Baza 36 min 115–138 bez ręcznej
  zmiany prędkości, pobierz `przebieg-treningu.csv` i sprawdź: tętno w
  zakresie w ciągu 4 min, potem poza nim najwyżej 60 s naraz, komendy
  w zakresie o 0,1 km/h nie częściej niż co 15 s; w logu dwa wpisy
  „Wolna pamięć”. Wynik dopisz do notatek tl-nif.
