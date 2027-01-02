# Ustalenia: tl-g64

## Obszary

### Skąd urządzenie weźmie zwykłą prędkość

- `workout_start` zachowuje pamięć i kopiuje plan oraz granice do `workout_t`
  (`components/workout/workout.c:66`, `components/workout/workout.c:80`,
  `components/workout/workout.c:82`).
- Plan i granice zostają w `workout_t` po końcu treningu, do następnego startu
  (`components/workout/include/workout.h:85`,
  `components/workout/include/workout.h:87`).
- Pamięć zmienia się przy końcu treningu
  (`components/workout/workout.c:172`), więc po nim nie da się z niej odtworzyć
  wartości ze startu.
- `bool hr_speed_memory_find(const hr_speed_memory_t *m, float center_bpm,
  speed_point_t *point)` szuka najbliższego punktu do 10 uderzeń
  (`components/workout/hr_speed_memory.c:33`).
- Przeliczenie na środek jest prywatne: `wanted_speed_kmh(const
  speed_jump_start_t *start)` z `BPM_PER_KMH` 5
  (`components/workout/speed_jump.c:8`, `components/workout/speed_jump.c:37`).
- Zaokrąglenie do 0,1 i granice robi `float hr_reg_round_speed(float speed_kmh,
  hr_reg_speed_limits_t limits)` (`components/hr_regulator/hr_regulator.c:125`).
- Środek zakresu liczy prywatne `step_center_bpm`
  (`components/workout/workout_jump.c:45`).

### Jak plan trafia do odpowiedzi

- `uint64_t workout_service_copy_plan(workout_plan_t *plan)` kopiuje plan i id
  pod jedną blokadą (`components/workout_service/workout_service.c:203`).
- `size_t workout_plan_json_write(const workout_plan_t *plan, uint64_t id,
  char *buf, size_t size)` ma już 4 argumenty
  (`components/api_json/workout_plan_json.c:177`).
- Trasa trzyma plan w statycznym `s_plan`, który służy też do startu
  (`components/web_server/workout_api.c:22`,
  `components/web_server/workout_api.c:56`).
- Bufor ma 6145 B (`components/web_server/workout_api.c:21`), a 64 kroki dziś
  4195 B (`test/test_workout_plan_json/test_main.c:299`).

### Jak tablet rysuje tempo

- `WorkoutRecord` sprawdza kroki i przekazuje dalej samo `steps`
  (`components/web_server/web/tablet/js/workout-record.js:52`,
  `components/web_server/web/tablet/js/workout-record.js:56`).
- `phaseChart({ steps, rows, status, isPaceMain })` składa skalę tętna i tempa
  (`components/web_server/web/tablet/js/phase-chart-values.js:41`); wołający to
  `PhaseChart` (`components/web_server/web/tablet/js/phase-chart.js:10`)
  i `WorkoutScreen` (`components/web_server/web/tablet/js/workout-screen.js:17`).
- `heartRateScale` obcina do y 146 i 312 wewnątrz funkcji, a `linearY` nie
  obcina (`components/web_server/web/tablet/js/phase-chart-values.js:77`,
  `components/web_server/web/tablet/js/phase-chart-values.js:85`).

### Testy i komendy jakości

- Testy native podstawiają własną usługę treningu z tą samą sygnaturą
  (`test/test_workout_api/test_main.c:105`), a `test_workout_service` sprawdza
  kopię planu po starcie i po Stop (`test/test_workout_service/test_main.c:369`).
- Testy wykresu i paska planu podstawiają plan przez `planReplies`
  (`tools/tablet_phase_chart.test.mjs:611`,
  `tools/tablet_plan_strip.test.mjs:282`).
- Oczekiwania zależne od starej skali: „cienka linia tempa”, „dotknięcie
  zamienia linie”, „stojący pas daje kreskę”
  (`tools/tablet_phase_chart.test.mjs:362`,
  `tools/tablet_phase_chart.test.mjs:445`,
  `tools/tablet_phase_chart.test.mjs:532`).
- `tools/tablet_phase_chart.test.mjs` ma 799 linii: wykres, pobieranie przebiegu
  i zamiana miar (`tools/tablet_phase_chart.test.mjs:410`).
- Nowy plik testu trzeba dopisać w czterech miejscach: `gates.check`
  (`.aby/settings.json:41`), CI (`.github/workflows/build.yml:36`), lista
  szybkich testów
  (`tools/quick_test.sh:36`), drzewo plików (`README.md:570`).

## Zmieniane frazy

- `workout_service_copy_plan` —
  `components/workout_service/include/workout_service.h:34`,
  `components/workout_service/workout_service.c:203`,
  `components/web_server/workout_api.c:56`,
  `test/test_workout_api/test_main.c:105`,
  `test/test_workout_service/test_main.c:374`,
  `test/test_workout_service/test_main.c:384`
- `workout_plan_json_write` —
  `components/api_json/include/workout_plan_json.h:19`,
  `components/api_json/workout_plan_json.c:177`,
  `components/web_server/workout_api.c:60`,
  `test/test_workout_plan_json/test_main.c:251`,
  `test/test_workout_plan_json/test_main.c:261`,
  `test/test_workout_plan_json/test_main.c:276`,
  `test/test_workout_plan_json/test_main.c:296`
- `speedScale`, `MIN_SPEED_RANGE_KMH` —
  `components/web_server/web/tablet/js/phase-chart-values.js:16`,
  `components/web_server/web/tablet/js/phase-chart-values.js:177`,
  `components/web_server/web/tablet/js/phase-chart-values.js:181`
- `a thin line shows the pace` — `README.md:44`
- `GET /api/workout/plan` w README — `README.md:387`

## Istniejące odpowiedniki

- `components/workout/speed_jump.c` — liczy tę samą prędkość, ale razem ze stanem
  skoku (`components/workout/speed_jump.c:20`)
- `components/workout/workout_jump.c` — wybiera punkt z pamięci dla bieżącego
  kroku, najpierw z wcześniejszego powtórzenia
  (`components/workout/workout_jump.c:50`)
- `heartRateScale` — stała skala z obcięciem, dla tętna
  (`components/web_server/web/tablet/js/phase-chart-values.js:77`)

## Reguły

- `dry-drugie-wystapienie` — przeliczenie prędkości na środek będzie miało
  drugiego użytkownika
- `dry-jawne-zrodlo-kopii` — 5 uderzeń na 1 km/h trafi też do JS
- `funkcja-malo-argumentow` — zapis odpowiedzi ma już 4 argumenty
- `pokayoke-walidacja-wejscia` — tablet sprawdza nowe pola odpowiedzi
- `test-straznik-obie-strony` — walidacja planu na tablecie
- `tdd-oczekiwane-literalem` — wartości testów ze specu
- `kaizen-boy-scout`, `modul-podzial-wzdluz-szwow` — plik testu wykresu ponad
  sygnałem 500 linii
- `dok-ten-sam-commit` — README razem ze zmianą odpowiedzi i wykresu
- `jezyki-artefaktow` — kod i komentarze po angielsku

## Luki

- brak

## Otwarte decyzje

- Gdzie trzymać zwykłe prędkości ze startu — w `workout_t`
  (`components/workout/include/workout.h:81`) albo w usłudze obok id
  (`components/workout_service/workout_service.c:24`).
- Jak podzielić przeliczenie na środek — funkcja w `speed_jump`
  (`components/workout/speed_jump.c:37`) albo osobny moduł.
- Jak powiązać 5 uderzeń na 1 km/h w JS z firmware — komentarz jak przy
  `MAX_STEPS` (`components/web_server/web/tablet/js/today-workout.js:3`) albo pole
  w odpowiedzi.
- Podział pliku testu wykresu — szew między wykresem i zamianą miar
  (`tools/tablet_phase_chart.test.mjs:410`).
