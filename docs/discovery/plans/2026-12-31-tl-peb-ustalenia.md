# Ustalenia: tl-peb

## Obszary

### Skąd bierze się tempo rozbiegu

- Regulator PI liczy prędkość zadaną co 5 s, a komendę wysyła najczęściej co
  15 s (`components/hr_regulator/hr_regulator.c:15-23`, `:133-137`).
- Zmianę w komendzie tnie limit: 0,1 km/h przy średnim tętnie w zakresie,
  0,5 km/h poza nim, tak samo w górę i w dół
  (`components/hr_regulator/hr_regulator.c:140-153`).
- Nadwyżka ponad limit przepada, więc nie kumuluje się w całce
  (`components/hr_regulator/hr_regulator.c:75-81`).
- Limit liczony jest od prędkości z telemetrii
  (`components/workout/workout.c`, funkcja `regulate`).
- Powrót po ochronie `hr_high` idzie tym samym `hr_reg_step` po
  `hr_reg_resync` (`components/workout/workout.c`, `on_hr_within_max`).
- Skok między krokami treningu omija regulator
  (`components/workout/workout_jump.c`, `workout_jump_drive`).

### Ślad biegu 2026-12-26

Plik poza repo: `tmp/bieg-2026-12-26/proba-4/trace-koniec.csv` w głównym
katalogu projektu.

- Start: składowa całkująca 0,55–0,87 km/h na cykl 5 s, czyli ok. 2 km/h na
  15 s; komendy cięte do 0,5. Prędkość 5,1 km/h w 95. s przy tętnie 92.
- Powrót po zrzucie: 1,6 km/h w 1120. s, 5,3 km/h w 1250. s. Do 1155. s tętno
  było w zakresie albo tuż pod nim, więc regulator ledwo przyspieszał;
  później składowa 0,2–0,45 na cykl i komendy po 0,5.

### Kontrakt regulatora

- `hr_reg_params_t` ma `step_in_range_kmh` i `step_out_of_range_kmh`
  (`components/hr_regulator/include/hr_regulator.h:16-25`).
- Wartości domyślne: `HR_REG_DEFAULT_PARAMS`
  (`components/hr_regulator/hr_regulator.c:15-24`).

### Testy i komendy jakości

- Jednostkowe: `test/test_hr_regulator/test_main.c`; limit 0,5 sprawdzany od
  6,0 i 8,0 km/h, czyli ponad 5 km/h.
- Symulator: `test/test_regulator_sim/test_main.c`; scenariusze ruszają od
  6,0 i 7,0 km/h, żaden od 1,6.
- `test_console_below_min_is_not_raised` obniża `step_out_of_range_kmh` do 0,3
  i oczekuje pierwszej komendy poniżej 1,6 km/h
  (`test/test_workout_core/test_main.c:375-405`).
- Komenda: `pio test -e native -f <katalog testu>`; pełna bramka w
  `.aby/settings.json`.

### Pomiar wariantów na symulatorze

Kopia regulatora poza repo, start 1,6 km/h, zakres 115–138, 20 ziaren szumu
× stałe czasowe 40, 65 i 90 s. Najgorszy czas dojścia do 5 km/h i najwyższe
tętno do 400. s:

| Model (bpm na km/h) | krok 0,5    | krok 1,0   | krok 1,5   |
| ------------------- | ----------- | ---------- | ---------- |
| domyślny (7)        | 100 s / 136 | 55 s / 137 | 40 s / 137 |
| słaby (5)           | 100 s / 132 | 55 s / 133 | 55 s / 133 |
| mocny (10)          | 100 s / 142 | 55 s / 142 | 40 s / 142 |
| STRONG (11)         | 100 s / 142 | 55 s / 143 | 40 s / 143 |
| wrażliwy (15)       | 100 s / 143 | 55 s / 145 | 40 s / 148 |

- Modele mocny, STRONG i wrażliwy przekraczają 138 także przy dzisiejszym
  kroku 0,5.
- Powrót od 1,6 km/h i tętna 125, model domyślny: 150 s przy kroku 0,5, 120 s
  przy 1,0 i tyle samo przy 1,5; resztę zajmuje spadek tętna pod zakres.

### Wariant użytkownika na symulatorze

Od razu 2,5 km/h, potem po 0,5; ten sam zestaw modeli, opóźnienie pasa 3 i 5 s.

- Odstęp 10 s: 5 km/h najpóźniej w 62. s, najwyższe tętno 137 (domyślny), 142
  (mocny), 143 (STRONG), 146 (wrażliwy).
- Odstęp 5 s: 35–50 s, tętno 137 / 142 / 144 / 148.
- Powrót od tętna 125, model domyślny: 117 s przy 10 s, 112 s przy 5 s.
- Kolejka komend czeka na potwierdzenie 6 s
  (`components/cmd_queue/cmd_queue.c:5`).
- Cztery istniejące testy zakładają dawne tempo:
  `test_commands_at_least_15_s_apart`, `test_regulator_continues_from_late_speed`,
  `test_hr_lost_ends_jump`, `test_hr_high_ends_jump`.

## Zmieniane frazy

- `step_out_of_range_kmh` — `components/hr_regulator/hr_regulator.c:22`, `:149`,
  `components/hr_regulator/include/hr_regulator.h:24`,
  `test/test_workout_core/test_main.c:224`, `:380`
- `0.5 km/h outside` — `README.md:420`,
  `components/hr_regulator/include/hr_regulator.h:9`

## Istniejące odpowiedniki

- `components/workout/speed_jump.c` — skok przy zmianie kroku treningu; nie
  działa na starcie ani po zrzucie.

## Reguły

- `clean-code` — nowy kod C: krótkie funkcje, nazwy.
- `tdd` — zachowanie regulatora testowane przed kodem.
- `languages` — kod i README po angielsku.
- `documentation` — README opisuje limit 0,5 km/h.
- `test-straznik-obie-strony` — nowy limit ma warunek prędkości i tętna.

## Luki

- Prawdziwa reakcja tętna w marszu 1,6–5 km/h: jest tylko jeden bieg, po covid.

## Otwarte decyzje

- Sposób: większy krok albo krótszy odstęp komend
  (`components/hr_regulator/hr_regulator.c:20-22`).
- Wielkość kroku: 1,0 albo 1,5 km/h.
