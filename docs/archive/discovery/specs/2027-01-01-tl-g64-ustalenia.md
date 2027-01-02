# Ustalenia: tl-g64

## Obszary

### Jak działa dziś skala tempa

- `speedScale(speeds)` bierze najmniejszą i największą prędkość z widocznych
  pomiarów, co najmniej 1 km/h różnicy
  (`components/web_server/web/tablet/js/phase-chart-values.js:181`), więc nowe
  skrajne tempo przesuwa całą linię.
- Widoczne pomiary to także końcówka poprzedniej fazy, od lewej krawędzi
  rysunku (`components/web_server/web/tablet/js/phase-chart-values.js:88`).
- Linia rysowana jest z prędkości: szybciej znaczy wyżej
  (`components/web_server/web/tablet/js/phase-chart-values.js:175`).
- Skrajne wartości leżą na y 172 i 296
  (`components/web_server/web/tablet/js/phase-chart-values.js:10`). Tętno poza
  skalą staje na krawędzi y 146 albo 312
  (`components/web_server/web/tablet/js/phase-chart-values.js:13`); tempo nie
  ma takiej granicy.
- Skala tempa nie ma na ekranie żadnych podpisów: podpisy pasma to tętno
  (`components/web_server/web/tablet/js/phase-chart.js:58`).
- Zatrzymany pas daje prędkość 0
  (`components/web_server/web/tablet/js/workout-values.js:48`).
- Zamiana tętna i tempa zmienia tylko, która linia jest gruba; skale zostają
  (`components/web_server/web/tablet/js/phase-chart-values.js:46`).

### Co urządzenie pamięta o prędkości

- Pamięć ma jeden, najnowszy punkt (tętno, prędkość) na każde 5 uderzeń
  (`components/workout/include/hr_speed_memory.h:8`).
- Punkt to średnia z ostatnich 60 s fazy, która trwała co najmniej 180 s, nie
  miała przerwy i skończyła się w swoim zakresie
  (`components/workout/step_points.c:3`).
- `bool hr_speed_memory_find(const hr_speed_memory_t *m, float center_bpm,
  speed_point_t *point)` daje punkt najbliższy środkowi zakresu, najdalej 10
  uderzeń od niego (`components/workout/hr_speed_memory.c:33`).
- Skok prędkości przelicza punkt na środek zakresu: 5 uderzeń na 1 km/h
  (`components/workout/speed_jump.c:40`).
- Pamięć zmienia się dopiero po końcu treningu
  (`components/workout/workout.c:170`), więc w trakcie treningu wynik dla fazy
  jest stały.
- Pamięć przeżywa restart (`components/workout_service/workout_service.c:100`).
- Pamięć nie zawiera rozrzutu prędkości, tylko jeden punkt na przedział
  (`components/workout/include/hr_speed_memory.h:16`).

### Kontrakty, których zmiana dotknie

- `GET /api/workout/plan` oddaje `id` i kroki `hr_low`, `hr_high`,
  `duration_s`, `kind` (`components/api_json/include/workout_plan_json.h:16`);
  opis w `README.md:384`.
- Odpowiedź ma bufor 6145 B (`components/web_server/workout_api.c:21`); 64
  kroki to dziś 4195 B (`test/test_workout_plan_json/test_main.c:283`), zostaje
  około 30 B na krok.
- `uint64_t workout_service_copy_plan(workout_plan_t *plan)` kopiuje plan pod
  jedną blokadą (`components/workout_service/workout_service.c:203`).
- Żadna trasa nie podaje pamięci prędkości
  (`components/web_server/workout_api.c:138`).
- Tablet pobiera plan raz na trening, także po odświeżeniu strony
  (`components/web_server/web/tablet/js/workout-record.js:42`), i sprawdza
  tylko pola tętna i czasu
  (`components/web_server/web/tablet/js/workout-record.js:82`).
- Granice prędkości z ustawień podaje konfiguracja
  (`components/api_json/api_json.c:145`).

## Istniejące odpowiedniki

- `components/workout/workout_jump.c` — szuka zapamiętanej prędkości dla kroku,
  ale funkcje są prywatne i służą skokowi
  (`components/workout/workout_jump.c:50`)
- `heartRateScale` — stała skala fazy z obcięciem do krawędzi, tylko dla tętna
  (`components/web_server/web/tablet/js/phase-chart-values.js:77`)

## Reguły

- `clean-code` — zmiana w C i JS; odczyt, decyzja i render osobno
- `tdd`, `tests` — testy native i testy strony w Chrome
- `documentation` — README opisuje odpowiedź `/api/workout/plan`
- `kaizen` — najpierw wzorce repo, YAGNI
- `languages` — kod i komentarze po angielsku, dokumenty po polsku

## Luki

- Rzeczywisty rozrzut prędkości użytkownika w fazie: w repo nie ma przebiegów
  CSV.

## Otwarte decyzje

- Skala bez zapamiętanej prędkości — oszacowanie z innego punktu, granice z
  ustawień albo pierwsze pomiary (`components/workout/workout_jump.c:50`).
- Szerokość zakresu — stała albo z szerokości zakresu tętna
  (`components/workout/speed_jump.c:8`).
- Tempo poza skalą — na krawędzi jak tętno albo ucięta linia
  (`components/web_server/web/tablet/js/phase-chart-values.js:82`).
