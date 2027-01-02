# Stała skala tempa na wykresie fazy - plan implementacji (tl-g64)

**Cel:** linia tempa na wykresie fazy ma stałą skalę, w której pasmo celu to
zwykłe tempo użytkownika dla tego zakresu tętna.

**Architektura:** Przy starcie treningu urządzenie liczy zwykłą prędkość każdego
kroku z pamięci i trzyma ją obok planu i granic. `GET /api/workout/plan` podaje
te wartości, a tablet liczy z nich skalę bez patrzenia na pomiary.

**Stack:** C11 (ESP-IDF, Unity w PlatformIO native), Preact bez bundlera,
`node --test` z headless Chrome

**Spec:** docs/archive/specs/2027-01-01-tl-g64-stala-skala-tempa.md

**Waga review:** solo — T1: nie (wszystkie użycia `workout_service_copy_plan`,
`workout_plan_json_write` i `phaseChart` są w plikach planu); T1z: nie
(odpowiedź dostaje tylko nowe pola); T2: nie (zapis pamięci prędkości bez zmian)

## Global constraints

- Prędkości w API i obliczeniach są w km/h.
- Sterowanie bieżnią działa tak samo jak przed zmianą.
- Kod i komentarze po angielsku, dokumenty po polsku, `README.md` po angielsku.

## File Structure

- `components/workout/include/speed_jump.h` — deklaruje przeliczenie prędkości
  na inne tętno; zależy od: brak
- `components/workout/speed_jump.c` — liczy prędkości skoku; zależy od:
  `components/workout/include/speed_jump.h`
- `components/workout/include/workout.h` — deklaruje trening razem z jego planem
  ze startu; zależy od: `components/workout/include/speed_jump.h`
- `components/workout/workout_jump.h` — deklaruje wybór prędkości dla kroku;
  zależy od: `components/workout/include/workout.h`
- `components/workout/workout_jump.c` — wybiera prędkość dla kroku z
  zapamiętanych punktów; zależy od: `components/workout/workout_jump.h`,
  `components/workout/include/speed_jump.h`
- `components/workout/workout.c` — prowadzi trening od startu do końca; zależy
  od: `components/workout/include/workout.h`,
  `components/workout/workout_jump.h`
- `components/workout_service/include/workout_service.h` — deklaruje trening za
  blokadą; zależy od: `components/workout/include/workout.h`
- `components/workout_service/workout_service.c` — udostępnia trening wątkom
  urządzenia; zależy od: `components/workout_service/include/workout_service.h`,
  `components/workout/workout.c`
- `components/api_json/include/workout_plan_json.h` — deklaruje format JSON
  planu; zależy od: `components/workout/include/workout.h`
- `components/api_json/workout_plan_json.c` — zamienia plan na JSON w obie
  strony; zależy od: `components/api_json/include/workout_plan_json.h`
- `components/web_server/workout_api.h` — opisuje trasy HTTP treningu; zależy
  od: brak
- `components/web_server/workout_api.c` — obsługuje trasy HTTP treningu; zależy
  od: `components/workout_service/include/workout_service.h`,
  `components/api_json/include/workout_plan_json.h`
- `components/web_server/web/tablet/js/workout-record.js` — pobiera zapis
  treningu z urządzenia; zależy od: brak
- `components/web_server/web/tablet/js/phase-chart-values.js` — liczy położenie
  części wykresu; zależy od: brak
- `components/web_server/web/tablet/js/phase-chart.js` — rysuje wykres fazy;
  zależy od: `components/web_server/web/tablet/js/phase-chart-values.js`
- `components/web_server/web/tablet/js/workout-screen.js` — składa ekran
  treningu; zależy od: `components/web_server/web/tablet/js/phase-chart.js`,
  `components/web_server/web/tablet/js/workout-record.js`
- `test/test_workout_usual_speed/test_main.c` (nowy) — sprawdza zwykłą prędkość
  kroków; zależy od: `components/workout/include/workout.h`,
  `components/workout/workout.c`
- `test/test_workout_service/test_main.c` — sprawdza usługę treningu; zależy od:
  `components/workout_service/include/workout_service.h`,
  `components/workout_service/workout_service.c`
- `test/test_workout_plan_json/test_main.c` — sprawdza format JSON planu; zależy
  od: `components/api_json/include/workout_plan_json.h`,
  `components/api_json/workout_plan_json.c`
- `test/support/http_fakes/http_fakes.c` — zastępuje serwer HTTP w testach;
  zależy od: brak
- `test/test_workout_api/test_main.c` — sprawdza trasy HTTP treningu; zależy od:
  `components/web_server/workout_api.c`, `components/workout/include/workout.h`,
  `components/workout/workout.c`, `test/support/http_fakes/http_fakes.c`
- `tools/tablet_chart_harness.mjs` (nowy) — otwiera stronę z wykresem dla
  testów; zależy od: brak
- `tools/tablet_phase_chart.test.mjs` — sprawdza wykres fazy; ponad progiem: 799
  linii → podział: Task 1; zależy od: `tools/tablet_chart_harness.mjs`
- `tools/tablet_measure_swap.test.mjs` (nowy) — sprawdza zamianę tętna z tempem;
  zależy od: `tools/tablet_chart_harness.mjs`
- `tools/tablet_pace_line.test.mjs` (nowy) — sprawdza skalę linii tempa; zależy
  od: `tools/tablet_chart_harness.mjs`
- `tools/tablet_plan_strip.test.mjs` — sprawdza pasek planu; zależy od: brak
- `tools/quick_test.sh` — wybiera testy dla zmienionych plików; zależy od:
  `tools/tablet_chart_harness.mjs`, `tools/tablet_measure_swap.test.mjs`,
  `tools/tablet_pace_line.test.mjs`
- `.aby/settings.json` — ustawia bramki jakości; zależy od:
  `tools/tablet_measure_swap.test.mjs`, `tools/tablet_pace_line.test.mjs`
- `.github/workflows/build.yml` — uruchamia testy w CI; zależy od:
  `tools/tablet_measure_swap.test.mjs`, `tools/tablet_pace_line.test.mjs`
- `README.md` — opisuje projekt użytkownikowi; zależy od:
  `tools/tablet_chart_harness.mjs`, `tools/tablet_measure_swap.test.mjs`,
  `tools/tablet_pace_line.test.mjs`

---

## Task 1: Pasmo celu pokazuje zwykłe tempo z pamięci

Krok z zapamiętaną prędkością ma `usual_speed_kmh` w odpowiedzi i stałą skalę
tempa na wykresie. Krok bez niej ma `null` i dotychczasową skalę z pomiarów.

**Pliki:**

- Utwórz: `tools/tablet_chart_harness.mjs`
- Utwórz: `tools/tablet_measure_swap.test.mjs`
- Utwórz: `tools/tablet_pace_line.test.mjs`
- Utwórz: `test/test_workout_usual_speed/test_main.c`
- Zmodyfikuj: `tools/tablet_phase_chart.test.mjs:1-799`
- Zmodyfikuj: `tools/tablet_plan_strip.test.mjs:12-23`
- Zmodyfikuj: `tools/tablet_plan_strip.test.mjs:205-220`
- Zmodyfikuj: `tools/quick_test.sh:29-36`
- Zmodyfikuj: `.aby/settings.json:41`
- Zmodyfikuj: `.github/workflows/build.yml:36`
- Zmodyfikuj: `components/workout/include/speed_jump.h:53-63`
- Zmodyfikuj: `components/workout/speed_jump.c:37-44`
- Zmodyfikuj: `components/workout/include/workout.h:79-135`
- Zmodyfikuj: `components/workout/workout_jump.h:7-13`
- Zmodyfikuj: `components/workout/workout_jump.c:45-62`
- Zmodyfikuj: `components/workout/workout.c:66-89`
- Zmodyfikuj: `components/workout_service/include/workout_service.h:33-34`
- Zmodyfikuj: `components/workout_service/workout_service.c:202-210`
- Zmodyfikuj: `components/api_json/include/workout_plan_json.h:6-19`
- Zmodyfikuj: `components/api_json/workout_plan_json.c:177-199`
- Zmodyfikuj: `components/web_server/workout_api.h:7-12`
- Zmodyfikuj: `components/web_server/workout_api.c:19-65`
- Zmodyfikuj: `components/web_server/web/tablet/js/workout-record.js:82-88`
- Zmodyfikuj: `components/web_server/web/tablet/js/phase-chart-values.js:41-188`
- Zmodyfikuj: `README.md:42-49`
- Zmodyfikuj: `README.md:387-398`
- Zmodyfikuj: `README.md:565-575`
- Test: `test/test_workout_service/test_main.c:370-402`
- Test: `test/test_workout_plan_json/test_main.c:235-301`
- Test: `test/test_workout_api/test_main.c:105-109`
- Test: `test/test_workout_api/test_main.c:332-367`

**Interfejsy:**

- Konsumuje (istniejące): `hr_speed_memory_find` z
  `components/workout/include/hr_speed_memory.h` (punkt do 10 uderzeń od środka)
  i `hr_reg_round_speed` z `hr_regulator.h` (zaokrągla do 0,1, potem ogranicza)
- Produkuje:

  ```c
  // speed_jump.h: km/h from the point moved to another heart rate, not rounded
  float speed_jump_speed_at(speed_point_t reference, float hr_bpm);

  // workout_jump.h: 0 when the memory has no point for the range
  float workout_jump_usual_speed_kmh(const workout_t *w,
                                     const workout_step_t *step);

  // workout.h
  typedef struct {
      workout_plan_t plan;
      float usual_speeds_kmh[WORKOUT_MAX_STEPS]; // 0 = no usual speed
  } workout_started_plan_t;
  void workout_copy_started_plan(const workout_t *w,
                                 workout_started_plan_t *started);

  // workout_service.h: 0 before the first start, with *started unchanged
  uint64_t workout_service_copy_plan(workout_started_plan_t *started);

  // workout_plan_json.h: 0 when the text with its NUL does not fit
  size_t workout_plan_json_write(const workout_started_plan_t *started,
                                 uint64_t id, char *buf, size_t size);
  ```

  - pole kroku w odpowiedzi, po `kind`: `"usual_speed_kmh":9.6` albo
    `"usual_speed_kmh":null`
  - `phase-chart-values.js`: `paceScale(phase, yOf, speeds)` zwraca funkcję z
    km/h na y; `phase` to bieżący krok planu, `yOf` przelicza tętno na y, a
    `speeds` to prędkości pomiarów dla kroku bez zwykłej prędkości
  - `tablet_chart_harness.mjs` eksportuje `WORKOUT_ID`, `STEPS`, `PLAN`,
    `RUNNING_IN_STEP_4`, `TWO_ROWS`, `LINE_OF_TWO_ROWS`, `traceOf(...rows)`,
    `withWorkout(changes)`, `withTraceRows(trace_rows)`,
    `openPage(replies, runScenario, options)`,
    `descriptionFor(status, { steps, traceReplies })`, `textsOf(parts)`,
    `assertPoints(points, expected, label)`

**Wzorce:**

- `tools/tablet_harness.mjs` - moduł pomocniczy testów: eksporty, komentarz w
  nagłówku, funkcje strony przekazywane przez `pageSetup`
- `components/workout/workout_report.c` - odczyt stanu `const workout_t *`
- `components/web_server/web/tablet/js/today-workout.js:3-4` - komentarz stałej
  skopiowanej z firmware
- `test/test_workout_speed_points/test_main.c:319-331` - wczytanie punktu do
  pamięci i przebieg treningu do końca

**Reguły stosowalne:**

- `dry-drugie-wystapienie` — skok i zwykła prędkość liczą przez
  `speed_jump_speed_at`; `BPM_PER_KMH` zostaje tylko w `speed_jump.c`.
- `dry-jawne-zrodlo-kopii` — stała w JS ma komentarz
  `// The same as BPM_PER_KMH in speed_jump.c of the firmware`.
- `funkcja-malo-argumentow` — zwykłe prędkości idą do zapisu w
  `workout_started_plan_t`, bez piątego argumentu.
- `kaizen-boy-scout`, `modul-podzial-wzdluz-szwow` — plik testu wykresu dzieli
  pierwszy commit, wzdłuż funkcji ekranu.
- `test-straznik-obie-strony` — test walidacji ma plany odrzucane i przyjęty.
- `tdd-oczekiwane-literalem` — y i prędkości w testach są liczbami ze specu.
- `dok-ten-sam-commit` — README zmienia się razem z odpowiedzią i wykresem.
- `jezyki-artefaktow` — kod, komentarze i README po angielsku, nazwy testów
  strony po polsku jak dotychczas.

**Tryb wykonania (rekomendacja):** subagent-per-task — zmiana ma własny wynik i
testy.

**Wykonawca (rekomendacja):** claude / standard — kod według przypadków i opisu,
ze wzorcami w repo.

- [ ] **Krok 1: Podziel plik testu wykresu bez zmiany zachowania**

Najpierw sprawdź stan wyjściowy:

```bash
node --test tools/tablet_phase_chart.test.mjs &&
  bash tools/quick_test.test.sh
```

Oczekiwany wynik: kod 0, 37 testów wykresu, bo kod jest jeszcze niezmieniony.

Przenieś z `tools/tablet_phase_chart.test.mjs`, bez zmiany oczekiwanych
wartości:

- do `tools/tablet_chart_harness.mjs`: fixtury i funkcje z listy eksportów wyżej
  oraz wszystkie funkcje działające w stronie (od `installChartReader` do końca
  pliku)
- do `tools/tablet_measure_swap.test.mjs`: testy od „dotknięcie zamienia liczby”
  do „stojący pas daje kreskę” razem z `BIG_NUMBER_BOX`, `TOP_STRIP_MIDDLE_Y`,
  `ROWS_WITH_CHANGING_PACE`, `swapFor`, `assertPaceIsBig`, `middleY` i
  `areOverlapping`
- do `tools/tablet_pace_line.test.mjs`: test „cienka linia tempa” i kolor `PACE`

Reszta zostaje na miejscu. `descriptionFor` buduje plan jako
`{ ...PLAN, steps }`, żeby pola całego planu stały tylko w `PLAN`; tak samo
`NEXT_PLAN` w `tools/tablet_phase_chart.test.mjs`. Nagłówek każdego pliku
opisuje tylko jego testy, zostawia zdanie o usuwaniu katalogu tymczasowego przez
harness i podaje jego komendę `Run:`.

Dopisz oba nowe testy po `tablet_phase_chart`: w `gates.check`
(`.aby/settings.json`), w kroku „Test scripts” (`.github/workflows/build.yml`) i
na liście `tablet_tests` (`tools/quick_test.sh`). Zmiana
`tools/tablet_chart_harness.mjs` uruchamia `tablet_tests`, tak jak zmiana
`tools/tablet_harness.mjs`. Drzewo w README dostaje:

```text
├── tablet_chart_harness.mjs # Opens the workout screen with its chart for the tests
├── tablet_measure_swap.test.mjs # Tests of swapping the heart rate and the pace
├── tablet_pace_line.test.mjs # Tests of the scale of the pace line
```

- [ ] **Krok 2: Sprawdź podział i zacommituj go osobno**

```bash
node --test tools/tablet_{pace_line,measure_swap,phase_chart}.test.mjs &&
  bash tools/quick_test.test.sh &&
  git add tools .aby/settings.json .github/workflows/build.yml README.md &&
  git commit -m "refactor: tl-g64 podział testów wykresu fazy"
```

Oczekiwany wynik: kod 0; testy są te same co przed podziałem, tylko w trzech
plikach.

- [ ] **Krok 3: Napisz failing testy**

Plik `test/test_workout_usual_speed/test_main.c`, granice 1,6–11 km/h z
`HARNESS_LIMITS`, odczyt przez `workout_copy_started_plan`. Nagłówek jak w
`test/test_workout_service/test_main.c`: zakres, `setUp` zaczyna każdy test od
nowego treningu i nic więcej nie trzeba sprzątać, komenda `Run:`.

- `test_usual_speed_comes_from_memory` — pamięć: 140 uderzeń i 9,0 km/h; plan:
  138–148 i 115–138; wynik: 9,6 i 0 (środek drugiego kroku jest 13,5 uderzenia
  od punktu)
- `test_point_further_than_10_bpm_is_not_used` — krok 138–148; punkt 153 i 9,0
  daje 7,0; punkt 154 i 9,0 daje 0; pusta pamięć daje 0
- `test_usual_speed_stays_within_limits` — krok 138–148; punkt 143 i 12,0 daje
  11,0; punkt 143 i 1,0 daje 1,6
- `test_center_of_range_keeps_its_half` — krok 138–147 (środek 142,5); punkt 140
  i 9,06 daje 9,6 (9,56 przed zaokrągleniem); środek obcięty do 142 dałby 9,5
- `test_nearest_point_is_used` — krok 138–148; punkty 135 i 7,0 oraz 145 i 10,0
  w jednej pamięci; wynik: 9,6 z bliższego punktu (dalszy dałby 8,6)
- `test_next_start_uses_new_memory` — pamięć 140 i 9,0, krok 138–148 przez 180 s
  przebiegnięty do końca przy 9,5 km/h i 142 uderzeniach: po końcu nadal 9,6, a
  po `workout_stop` i nowym starcie 9,7

Plik `test/test_workout_service/test_main.c`:

- istniejące testy kopii planu czytają `started.plan`; przed pierwszym startem
  cały `*started` zostaje bez zmian

Plik `test/test_workout_plan_json/test_main.c`:

- `test_plan_is_written_with_its_id` — zwykłe prędkości 0 i 9,6; kroki kończą
  się `,"kind":null,"usual_speed_kmh":null}` i
  `,"kind":null,"usual_speed_kmh":9.6}`, a reszta tekstu zostaje bez zmian
- `test_plan_without_room_for_nul_is_not_written` — bufor o 1 B krótszy; wynik:
  0
- `test_step_kinds_are_written` — wszystkie trzy kroki kończą się
  `,"usual_speed_kmh":null}`
- `test_64_steps_with_kinds_fit_in_response` — każdy krok ma 11,0; wynik: 5667 B
  w buforze 6145 B

Plik `test/test_workout_api/test_main.c` (atrapa usługi kopiuje przez
`workout_copy_started_plan`):

- dwa istniejące testy odpowiedzi z planem — każdy krok kończy się
  `,"usual_speed_kmh":null}`
- `test_plan_response_is_the_same_after_workout_end` — `s_workout_id` 0xaa przed
  pierwszym GET, bez zmian do końca testu; pamięć 140 i 9,0; start planu z
  krokiem 138–148, 180 s; odpowiedź w trakcie i po stanie `WORKOUT_FINISHED`
  (bieg 9,5 km/h, 142 uderzenia) to ten sam literał z `"usual_speed_kmh":9.6`.
  Test sprawdza też, że `workout_take_unsaved_memory` zwraca `true`: bez nowego
  punktu niczego by nie dowodził

Plik `tools/tablet_chart_harness.mjs`: w `STEPS` kroki 138–148 mają
`usual_speed_kmh: 9.4`, a kroki 115–138 `usual_speed_kmh: 6.5`. Te same wartości
dla tych samych zakresów dostają `steps` i `descriptionOfOnlyStep` w
`tools/tablet_phase_chart.test.mjs`. W `STEPS` z
`tools/tablet_plan_strip.test.mjs` każdy krok ma `usual_speed_kmh: null`, bo
pasek nie pokazuje prędkości.

Plik `tools/tablet_pace_line.test.mjs`, krok 4 (138–148), y ±1 px, x jak w
istniejących testach:

- `zwykłe tempo leży w środku pasma` — wiersze `1070,120,8.4`, `1100,130,8.4`,
  `1180,143,9.4`, prędkość w statusie 10,4; wynik: (93, 210), (137, 210), (255,
  191), (398, 172) w kolorze `PACE`; pierwszy punkt należy do poprzedniej fazy
- `nowy pomiar nie przesuwa linii` — najpierw wiersze `1100,130,8.4` i
  `1180,143,9.4`, status 9,4, potem dochodzą `1200,143,4` i `1210,143,13`;
  odpowiedzi: statusy z `trace_rows` 2 i 4, a drugi `traceOf` ma tylko nowe
  wiersze; wynik: dwa pierwsze punkty identyczne w obu odczytach, a cała druga
  linia to (137, 210), (255, 191), (284, 292), (299, 146), (398, 191)
- `odświeżenie nie przesuwa linii` — wiersze `1100,130,8.4` i `1180,143,9.4`,
  status 9,4; odczyt przed `page.reload()` i po nim; wynik: oba odczyty
  identyczne: (137, 210), (255, 191), (398, 191)
- `tempo poza skalą zostaje na krawędzi` — wiersze `1100,130,1.7` i
  `1180,143,13`, status 9,4; wynik: y 312, 146, 191
- `cienka linia tempa` — zostaje z dotychczasowymi wartościami, ale wszystkie
  kroki mają `usual_speed_kmh: null`

Plik `tools/tablet_measure_swap.test.mjs`:

- `dotknięcie zamienia linie` — wiersze `1100,130,6` i `1180,143,9.4`, status
  9,4; wynik: gruba linia (137, 255), (255, 191), (398, 191), kropka (398, 191),
  a punkty grubej linii po zamianie są identyczne z punktami cienkiej przed nią
- `stojący pas daje kreskę` — te same wiersze; wynik: (137, 255), (255, 191),
  (398, 312), kropka (398, 312)

Plik `tools/tablet_phase_chart.test.mjs`:

- `plan ze złą prędkością nie daje wykresu` — dla planu z
  `usual_speed_kmh: '9.4'` i dla planu bez tego pola, tylko w kroku 4: po
  pierwszym statusie 0 pasm i dokładnie 1 ostrzeżenie `console.warn`; po drugim
  statusie, z poprawnym `PLAN`, 1 pasmo i nadal 1 ostrzeżenie. Ostrzeżenia liczy
  funkcja instalowana przed skryptami strony przez `pageSetup`

Plik `tools/tablet_plan_strip.test.mjs`:

- `błędny plan nie trafia na pasek` — oba błędne kroki dostają
  `usual_speed_kmh: null`, więc są błędne tylko w czasie i w zakresie tętna

- [ ] **Krok 4: Uruchom, potwierdź fail**

```bash
pio test -e native -ftest_workout_{usual_speed,service,plan_json,api}
```

Oczekiwany wynik: kod niezerowy, wszystkie cztery katalogi testów się nie
kompilują, bo nie ma `workout_started_plan_t` i `workout_copy_started_plan`.

```bash
node --test tools/tablet_{pace_line,measure_swap,phase_chart}.test.mjs
```

Oczekiwany wynik: kod niezerowy, bo linia tempa stoi na y ze skali z pomiarów, a
plan ze złą prędkością daje wykres.

- [ ] **Krok 5: Zaimplementuj minimalnie**

- `wanted_speed_kmh` w `speed_jump.c` liczy przez `speed_jump_speed_at`;
  ograniczenie szacunku do +1 km/h zostaje w niej.
- `workout_jump_usual_speed_kmh` liczy po kolei: środek zakresu z istniejącego
  `step_center_bpm`, z ułamkiem; najbliższy punkt z `hr_speed_memory_find` tylko
  w `w->memory`, nigdy w `w->step_points`; przeliczenie na środek przez
  `speed_jump_speed_at`; na końcu `hr_reg_round_speed` z `hr_reg_speed_limits_t`
  złożonym z `w->limits.speed_min_kmh` i `w->limits.speed_max_kmh`, jak w
  `components/workout/speed_jump.c:23`. Bez punktu zwraca 0.
- `workout_t` trzyma `usual_speeds_kmh` obok `plan`. `workout_start` liczy je po
  przypisaniu pamięci, planu i granic, tylko dla `plan->step_count` kroków;
  pozostałe zostają 0 po `workout_init`. Nic innego ich nie zmienia.
- `workout_copy_started_plan` w `workout.c` kopiuje `plan` i `usual_speeds_kmh`
  z `workout_t` do `*started`; niczego nie liczy.
- `workout_service_copy_plan` pod jednym zajęciem `s_mutex` czyta id i, gdy nie
  jest 0, woła `workout_copy_started_plan`.
- W `workout_api.c` statyczny `s_plan` zmienia się w
  `static workout_started_plan_t s_started_plan`; start parsuje do jego pola
  `plan`. Drugiej statycznej kopii planu nie ma.
- Komentarz `workout_api.h` zamiast „steps and id of the last workout” mówi „the
  last workout as it was started”.
- Zapis prędkości nie używa `%f`, bo `workout_plan_json_write` obiecuje pracę
  bez sterty: liczba dziesiątych części km/h z `lroundf` idzie jako dwie liczby
  całkowite. Prędkość 0 to `null`. Komentarz nagłówka opisuje nowe pole.
- Tablet przyjmuje `usual_speed_kmh` tylko jako `null` albo liczbę skończoną;
  brak pola odrzuca plan.
- `paceScale` przelicza prędkość na tętno `środek + (prędkość − zwykła) × 5` i
  oddaje je `yOf` ze skali tętna, która już obcina do y 146 i 312. Dla kroku z
  `usual_speed_kmh: null` zwraca dotychczasowe `speedScale(speeds)`. `paceGraph`
  rysuje linię funkcją z `paceScale`.

README, opis wykresu: zdanie „a thin line shows the pace” zastąp tekstem

```text
a thin line shows the pace, which inside the band is your usual pace for that
heart rate range.
```

README, `GET /api/workout/plan`: przykładowy krok dostaje
`"usual_speed_kmh": 6.5`, a pod przykładem stoi akapit

```text
`usual_speed_kmh` is the speed in km/h remembered from earlier workouts for the
middle of the heart rate range, or `null` when there is none. It stays as it was
at the start of the workout.
```

- [ ] **Krok 6: Uruchom, potwierdź pass**

```bash
pio test -e native -f "test_workout_*" -f test_regulator_sim
```

Oczekiwany wynik: kod 0; testy skoku (`test_workout_jump`,
`test_workout_speed_points`) przechodzą bez zmian w ich plikach, więc sterowanie
bieżnią się nie zmieniło.

```bash
node --test tools/tablet_{pace_line,measure_swap}.test.mjs &&
  node --test tools/tablet_{phase_chart,plan_strip}.test.mjs &&
  pio run
```

Oczekiwany wynik: kod 0; firmware się buduje.

- [ ] **Krok 7: Commit**

```bash
git add components test tools README.md &&
  git commit -m "tl-g64: pasmo celu pokazuje zwykłe tempo z pamięci"
```

Oczekiwany wynik: kod 0; powstaje jeden commit ze wszystkimi zmianami od
poprzedniego commitu tego planu.

## Task 2: Bez zapamiętanej prędkości skalę dają granice ze startu

Odpowiedź ma granice prędkości ze startu treningu, a krok bez zwykłej prędkości
ma stałą skalę z tych granic. Skala z pomiarów znika.

**Pliki:**

- Zmodyfikuj: `components/workout/include/workout.h:79-135`
- Zmodyfikuj: `components/workout/workout.c:66-89`
- Zmodyfikuj: `components/api_json/include/workout_plan_json.h:16-19`
- Zmodyfikuj: `components/api_json/workout_plan_json.c:177-199`
- Zmodyfikuj: `components/web_server/web/tablet/js/workout-record.js:9-88`
- Zmodyfikuj: `components/web_server/web/tablet/js/phase-chart-values.js:8-188`
- Zmodyfikuj: `components/web_server/web/tablet/js/phase-chart.js:9-10`
- Zmodyfikuj: `components/web_server/web/tablet/js/workout-screen.js:17`
- Zmodyfikuj: `README.md:42-49`
- Zmodyfikuj: `README.md:387-398`
- Zmodyfikuj: `test/support/http_fakes/http_fakes.c:33`
- Zmodyfikuj: `tools/tablet_chart_harness.mjs`
- Test: `test/test_workout_service/test_main.c:126-129`
- Test: `test/test_workout_service/test_main.c:370-402`
- Test: `test/test_workout_plan_json/test_main.c:235-301`
- Test: `test/test_workout_api/test_main.c:332-367`
- Test: `tools/tablet_pace_line.test.mjs`
- Test: `tools/tablet_phase_chart.test.mjs`
- Test: `tools/tablet_plan_strip.test.mjs:23-220`

**Interfejsy:**

- Konsumuje (z Task 1):
  - `workout.h`: `workout_started_plan_t` z polami `plan` i
    `usual_speeds_kmh[WORKOUT_MAX_STEPS]` (0 = brak)
  - funkcje z tym typem:

    ```c
    void workout_copy_started_plan(const workout_t *w,
                                   workout_started_plan_t *started);
    uint64_t workout_service_copy_plan(workout_started_plan_t *started);
    size_t workout_plan_json_write(const workout_started_plan_t *started,
                                   uint64_t id, char *buf, size_t size);
    ```

  - `phase-chart-values.js`: `paceScale(phase, yOf, speeds)` zwraca funkcję z
    km/h na y, którą `paceGraph` rysuje linię; bez zwykłej prędkości liczy z
    `speeds` przez `speedScale`
  - z `tools/tablet_chart_harness.mjs`: `STEPS` i `PLAN`; `descriptionFor` i
    `NEXT_PLAN` rozszerzają `PLAN`
- Produkuje:
  - pole `workout_limits_t limits` w `workout_started_plan_t`
  - odpowiedź `{"id":"…","speed_min_kmh":1.6,"speed_max_kmh":11.0,"steps":[…]}`
  - `WorkoutRecord.speedLimits` — `{ minKmh, maxKmh }`, przed planem obie 0, tak
    jak `steps` jest wtedy puste
  - `paceScale(phase, yOf, speedLimits)` zamiast `speeds`
  - `phaseChart({ steps, speedLimits, rows, status, isPaceMain })`, a
    `PhaseChart` dostaje `speedLimits` od `WorkoutScreen`

**Wzorce:**

- `components/web_server/web/tablet/js/phase-chart-values.js:77-83` - stała
  skala z `linearY` i obcięciem do krawędzi
- `components/web_server/web/tablet/js/workout-record.js:20-26` - getter z
  wartością sprzed pobrania planu

**Reguły stosowalne:**

- `pokayoke-walidacja-wejscia` — granice sprawdza `WorkoutRecord`, zanim trafią
  do wykresu.
- `zero-martwego-kodu` — `speedScale`, `MIN_SPEED_RANGE_KMH` i argument `speeds`
  znikają.
- `test-straznik-obie-strony` — równe granice są przyjęte, odwrócone odrzucone.
- `tdd-oczekiwane-literalem` — y i teksty odpowiedzi są literałami ze specu.
- `dok-ten-sam-commit` — README zmienia się razem z odpowiedzią i wykresem.

**Tryb wykonania (rekomendacja):** subagent-per-task — zmiana ma własny wynik i
testy.

**Wykonawca (rekomendacja):** claude / standard — kod według przypadków i opisu,
ze wzorcami w repo.

- [ ] **Krok 1: Napisz failing testy**

Plik `test/test_workout_service/test_main.c`:

- `test_copy_plan_keeps_limits_from_start` — `settings_get` zwraca 1,6 i 11,0;
  start; ustawienia zmieniają się na 2,0 i 9,0; wynik: kopia ma nadal 1,6 i
  11,0, także po `workout_service_stop`. Atrapa `settings_get` czyta zmienną,
  którą `reset_service` ustawia na dotychczasowe wartości

Plik `test/test_workout_plan_json/test_main.c`, granice 1,6 i 11,0:

- każdy oczekiwany tekst ma po `id` fragment
  `"speed_min_kmh":1.6,"speed_max_kmh":11.0,`
- `test_64_steps_with_kinds_fit_in_response` — wynik: 5708 B w buforze 6145 B
- `test_limits_are_written_with_one_decimal` — granice 2,0 i 2,04; wynik:
  `"speed_min_kmh":2.0,"speed_max_kmh":2.0,`

Plik `test/test_workout_api/test_main.c`:

- wszystkie teksty odpowiedzi z planem mają po `id` ten sam fragment z granicami
- `test_plan_of_64_steps_is_sent` — `s_workout_id` 0xaa przed GET; pamięć 140
  uderzeń i 9,0 km/h; start grupy z `repeat` 64 i krokiem 138–148, 100 s,
  `recovery`; wynik: 200, tekst zaczyna się od
  `{"id":"00000000000000aa","speed_min_kmh":1.6,"speed_max_kmh":11.0,"steps":[`,
  kończy się `]}`, a `"kind":"recovery","usual_speed_kmh":9.6` występuje 64
  razy. Atrapa HTTP dostaje na odpowiedź 8192 B, bo ta nie mieści się w
  dzisiejszych 4096 B

Plik `tools/tablet_chart_harness.mjs`: `PLAN` dostaje `speed_min_kmh: 1.6` i
`speed_max_kmh: 11`; tak samo plany w `tools/tablet_plan_strip.test.mjs`, także
te dla `OTHER_WORKOUT_ID` i błędne.

Plik `tools/tablet_pace_line.test.mjs`, krok 4, wszystkie kroki z
`usual_speed_kmh: null`, y ±1 px:

- `bez zwykłego tempa skalę dają granice` (zastępuje `cienka linia tempa`) —
  granice 1,6 i 11; wiersze `1100,130,1.6`, `1150,140,6.3`, `1180,143,11`,
  prędkość w statusie 0; wynik: (137, 296), (211, 234), (255, 172), (398, 312)
- `skala z granic nie zmienia się` — granice i prędkość w statusie jak wyżej.
  Odpowiedzi: dwa statusy, z `trace_rows` 3 i 5; dwa przebiegi, `traceOf` z
  trzema wierszami jak wyżej i `traceOf` tylko z nowymi `1200,143,0` i
  `1210,143,13`. Odczyty: po pierwszym statusie, po drugim, a potem po
  `page.reload()` i znowu drugim statusie, bo atrapa po odświeżeniu podaje
  odpowiedzi od początku. Wynik: pierwszy odczyt (137, 296), (211, 234), (255,
  172), (398, 312); drugi i trzeci (137, 296), (211, 234), (255, 172), (284,
  312), (299, 146), (398, 312)
- `równe granice też dają wykres` — obie granice 2; wiersze `1100,130,1.9`,
  `1150,140,2`, `1180,143,2.1`, status 2; wynik: y 312, 234, 146, 234 i 1 pasmo
  celu

Plik `tools/tablet_phase_chart.test.mjs`:

- `plan ze złą prędkością nie daje wykresu` — dochodzą trzy plany, każdy to
  poprawny `PLAN` z jedną zmianą: `speed_min_kmh: 12` (przy
  `speed_max_kmh: 11`), `speed_min_kmh: '1.6'`, brak `speed_max_kmh`. Dla
  każdego po pierwszym statusie 0 pasm i dokładnie 1 ostrzeżenie `console.warn`,
  a po drugim statusie, z poprawnym `PLAN`, 1 pasmo i nadal 1 ostrzeżenie

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
pio test -e native -ftest_workout_{service,plan_json,api}
```

Oczekiwany wynik: kod niezerowy. `test_workout_service` i
`test_workout_plan_json` się nie kompilują, bo `workout_started_plan_t` nie ma
pola `limits`; w `test_workout_api` nie przechodzą testy odpowiedzi z planem,
także z 64 krokami, bo odpowiedź nie ma granic.

```bash
node --test tools/tablet_pace_line.test.mjs tools/tablet_phase_chart.test.mjs
```

Oczekiwany wynik: kod niezerowy, bo skala bez zwykłej prędkości zależy od
pomiarów, a plan z odwróconymi granicami daje wykres.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- `workout_copy_started_plan` kopiuje `limits` zapisane przez `workout_start`;
  trasa i usługa nie czytają ustawień przy odpowiedzi.
- Granice zapisuje ta sama funkcja co `usual_speed_kmh`, z jednym miejscem po
  przecinku. Komentarz `workout_plan_json_write` w `workout_plan_json.h`
  dopisuje oba pola i to, że pochodzą ze startu treningu.
- Tablet przyjmuje plan, gdy obie granice są liczbami skończonymi i
  `speed_min_kmh <= speed_max_kmh`. Odrzucony plan nie zostawia ani kroków, ani
  granic.
- `fetchPlan` zapisuje granice przyjętego planu w `this.workout` razem z
  krokami, a nowy trening zaczyna z obiema równymi 0. Getter `speedLimits`
  oddaje te same wartości także bez treningu.
- `WorkoutScreen` podaje `record.speedLimits` do `PhaseChart`, ten do
  `phaseChart`, a ten do `paceScale`. Bez planu `phaseChart` zwraca `NO_CHART`,
  zanim użyje granic.
- `paceScale` ze zwykłą prędkością działa bez zmian, a bez niej liczy z
  `speedLimits` przez `linearY(minKmh, maxKmh)` i obcina do y 146 i 312. Przy
  równych granicach `linearY` dzieliłoby przez zero, więc ta prędkość dostaje y
  234, wolniejsza 312, a szybsza 146.
- Usuń `speedScale`, `MIN_SPEED_RANGE_KMH` razem z jej komentarzem (linia 15) i
  komentarz o skali „the highest and the lowest speed” (linie 8-9); opisz tam,
  że na tych y leżą też granice prędkości, gdy krok nie ma zwykłej prędkości.

README, opis wykresu: po zdaniu o zwykłym tempie dopisz

```text
Without a remembered speed for the range, the height of the line comes from the
speed limits.
```

README, `GET /api/workout/plan`: przykład dostaje `"speed_min_kmh": 1.6` i
`"speed_max_kmh": 11.0` po `id`, a akapit o `usual_speed_kmh` poprzedza zdanie

```text
`speed_min_kmh` and `speed_max_kmh` are the speed limits of that workout in km/h,
taken at its start.
```

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio test -e native -f "test_workout_*" -f "test_*_api" -f test_pwa_assets
```

Oczekiwany wynik: kod 0, także w testach innych tras na tej samej atrapie HTTP.

```bash
node --test tools/tablet_{pace_line,measure_swap}.test.mjs &&
  node --test tools/tablet_{phase_chart,plan_strip}.test.mjs &&
  pio run &&
  ! grep -q 'speedScale\|MIN_SPEED_RANGE_KMH' components/web_server/web/tablet/js/phase-chart-values.js
```

Oczekiwany wynik: kod 0; stara skala zniknęła, firmware się buduje.

```bash
python3 - <<'PY_CHECK'
import re
text = re.sub(r"\s+", " ", open("README.md", encoding="utf-8").read())
for phrase in [
    "usual pace for that heart rate range",
    "the height of the line comes from the speed limits",
    "are the speed limits of that workout in km/h",
    "is the speed in km/h remembered from earlier workouts",
]:
    assert phrase in text, phrase
PY_CHECK
```

Oczekiwany wynik: kod 0; README opisuje nowe pola i linię tempa.

- [ ] **Krok 5: Commit**

```bash
git add components test tools README.md &&
  git commit -m "tl-g64: bez zapamiętanej prędkości skalę tempa dają granice"
```

Oczekiwany wynik: kod 0; powstaje jeden commit ze wszystkimi zmianami od
poprzedniego commitu tego planu.
