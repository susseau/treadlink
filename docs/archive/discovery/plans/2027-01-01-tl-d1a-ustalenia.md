# Ustalenia: tl-d1a

## Obszary

### Skąd ekran treningu bierze czas

- Następne pytanie o status wychodzi 1 s po odpowiedzi
  (`components/web_server/web/tablet/js/status-poll.js:30`), a pytanie bez
  odpowiedzi kończy się po 3 s
  (`components/web_server/web/tablet/js/status-poll.js:52`).
- Druga nieudana odpowiedź z rzędu wywołuje `onSilence` tylko raz
  (`components/web_server/web/tablet/js/status-poll.js:46`).
- `showStatus` zapisuje status i rysuje stronę
  (`components/web_server/web/tablet/js/app.js:20`); między odpowiedziami nic
  nie zmienia czasu.
- `workoutValues(status)` liczy teksty czasów z `remaining_s`, `duration_s` i
  `step_remaining_s`
  (`components/web_server/web/tablet/js/workout-values.js:24`).
- Pasek planu i wykres czytają `step_remaining_s` same
  (`components/web_server/web/tablet/js/plan-strip.js:25`,
  `components/web_server/web/tablet/js/phase-chart-values.js:65`).

### Jak czas liczy urządzenie

- Czas treningu to zegar od startu, także przy stojącym pasie
  (`components/workout/workout_report.c:106`); 10 s postoju kończy trening
  (`components/workout/workout.c:11`).
- `remaining_s` to długość planu minus pełne sekundy od startu, najmniej 0
  (`components/workout/workout_report.c:102`).
- `step_remaining_s` to `remaining_s` minus dalsze fazy, najmniej 0
  (`components/workout/workout_report.c:42`), więc w jednej fazie różnica obu
  jest stała.
- Po końcu treningu oba czasy stoją (`components/workout/workout_report.c:99`).

### Testy i komendy jakości

- Obudowa testów podaje odpowiedzi z opóźnieniem przez `late(reply, delayMs)`
  (`tools/tablet_harness.mjs:146`).
- Obudowa podmienia `Date`, nie `performance`
  (`tools/tablet_harness_page.mjs:142`).
- Nowy plik testów wpisuje się w cztery miejsca: `.aby/settings.json:41`,
  `.github/workflows/build.yml:36`, `tools/quick_test.sh:36`, `README.md:565`.
- Testy wykresu powtarzają ten sam status i porównują miejsca punktów
  (`tools/tablet_phase_chart.test.mjs:167`).

## Zmieniane frazy

- `workoutValues(` —
  `components/web_server/web/tablet/js/workout-screen.js:11`,
  `components/web_server/web/tablet/js/workout-values.js:24`
- `startStatusPolling(` — `components/web_server/web/tablet/js/app.js:16`,
  `components/web_server/web/tablet/js/status-poll.js:8`

## Istniejące odpowiedniki

- `components/web_server/web/tablet/js/workout-record.js` — klasa, która idzie
  za statusami i woła `onChange`; nie ma zegara
  (`components/web_server/web/tablet/js/workout-record.js:14`).

## Reguły

- `test-naglowek` — powstaje nowy plik testów.
- `testy-podlaczenie-kontrolera-do-modulu` — zegar sprawdzany jest na całej
  stronie.

## Luki

- Przyczyna przeskoku o 3 s w biegu nie była mierzona; szukano w notatkach
  tl-d1a i tl-ymh.

## Otwarte decyzje

- Wyrównywanie do urządzenia — doskok do każdej odpowiedzi albo korekta tylko
  poza granicami, które wynikają z odpowiedzi
  (`components/workout/workout_report.c:102`).
- Granica fazy — stanie na 0:00 do następnego statusu albo liczenie nowej fazy
  z planu (`components/web_server/web/tablet/js/workout-record.js:21`).
- Pasek planu i wykres — dalej ze statusu albo z odliczania
  (`components/web_server/web/tablet/js/phase-chart-values.js:65`).
