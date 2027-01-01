# Płynny czas na tablecie - plan implementacji (tl-d1a)

**Cel:** Czasy na ekranie treningu tabletu idą co sekundę o 1 s, niezależnie od
tego, jak szybko odpowiada urządzenie.

**Architektura:** Nowa klasa `WorkoutClock` sama odlicza sekundy między
odpowiedziami `/api/status` i co sekundę prosi stronę o rysowanie. Każda
odpowiedź wyznacza najwcześniejszy i najpóźniejszy możliwy koniec treningu;
zegar przesuwa swój koniec tylko wtedy, gdy wypada poza te granice. Gdy po
przesunięciu jest spóźniony, dogania urządzenie po 1 s, trochę krótszymi
sekundami. Ekran treningu bierze z zegara trzy czasy, a całą resztę dalej ze
statusu.

**Stack:** JavaScript bez modułów (skrypty z `app.js.list`), Preact, testy
`node --test` w headless Chrome.

**Spec:** brak — plan-only z ticketu tl-d1a

**Waga review:** solo — T1: nie (`workoutValues` i `startStatusPolling` mają
użycia tylko w plikach planu); T1z: nie; T2: nie (strona nie zapisuje stanu)

## Global constraints

- Gdy pas stoi, czas na tablecie płynie dalej, tak jak w urządzeniu. Firmware
  bez zmian.
- Gdy urządzenie nie odpowiada, czas płynie do utraty połączenia (dwa nieudane
  pytania z rzędu, pasek pokazuje brak połączenia), potem stoi na ostatniej
  wartości.
- Zakres: tylko strona tabletu (`components/web_server/web/tablet`) i jej
  testy.

## File Structure

- `components/web_server/web/tablet/js/workout-clock.js` (nowy) — odlicza czas
  treningu między odpowiedziami urządzenia; zależy od:
  `components/web_server/web/tablet/js/workout-values.js`
- `components/web_server/web/tablet/app.js.list` — ustala kolejność skryptów;
  zależy od: `components/web_server/web/tablet/js/workout-clock.js`
- `components/web_server/web/tablet/js/status-poll.js` — odpytuje urządzenie o
  status; zależy od: brak
- `components/web_server/web/tablet/js/workout-values.js` — liczy teksty ekranu
  treningu; zależy od: brak
- `components/web_server/web/tablet/js/workout-screen.js` — rysuje ekran
  treningu; zależy od: `components/web_server/web/tablet/js/workout-values.js`
- `components/web_server/web/tablet/js/app.js` — łączy części strony tabletu;
  zależy od: `components/web_server/web/tablet/js/workout-clock.js`,
  `components/web_server/web/tablet/js/status-poll.js`,
  `components/web_server/web/tablet/js/workout-screen.js`
- `tools/tablet_workout_clock.test.mjs` (nowy) — dowodzi płynnego czasu na
  stronie; zależy od: `components/web_server/web/tablet/js/app.js`
- `tools/tablet_workout.test.mjs` — dowodzi liczb i przycisku ekranu treningu;
  zależy od: `components/web_server/web/tablet/js/app.js`; ponad progiem: 706
  linii → bez kodu: zmieniają się tylko czasy w statusach dwóch testów
- `tools/tablet_fonts.test.mjs` — dowodzi czcionek strony; zależy od:
  `components/web_server/web/tablet/js/app.js`
- `tools/quick_test.sh` — wybiera testy do zmienionych plików; zależy od:
  `tools/tablet_workout_clock.test.mjs`
- `.aby/settings.json` — ustawia bramki projektu; zależy od:
  `tools/tablet_workout_clock.test.mjs`
- `.github/workflows/build.yml` — uruchamia bramki w CI; zależy od:
  `tools/tablet_workout_clock.test.mjs`
- `README.md` — opisuje projekt; zależy od:
  `tools/tablet_workout_clock.test.mjs`

---

## Task 1: Czasy treningu idą co sekundę między odpowiedziami urządzenia

**Pliki:**

- Utwórz: `components/web_server/web/tablet/js/workout-clock.js`
- Zmodyfikuj: `components/web_server/web/tablet/app.js.list:8-9`
- Zmodyfikuj: `components/web_server/web/tablet/js/status-poll.js:7-49`
- Zmodyfikuj: `components/web_server/web/tablet/js/workout-values.js:24-34`
- Zmodyfikuj: `components/web_server/web/tablet/js/workout-screen.js:10-11`
- Zmodyfikuj: `components/web_server/web/tablet/js/app.js:4-32`
- Zmodyfikuj: `components/web_server/web/tablet/js/app.js:73-78`
- Test: `tools/tablet_workout_clock.test.mjs`
- Zmodyfikuj: `tools/tablet_workout.test.mjs:57-58`
- Zmodyfikuj: `tools/tablet_workout.test.mjs:385-386`
- Zmodyfikuj: `tools/tablet_fonts.test.mjs:115-116`
- Zmodyfikuj: `tools/quick_test.sh:36`
- Zmodyfikuj: `.aby/settings.json:41`
- Zmodyfikuj: `.github/workflows/build.yml:36`
- Zmodyfikuj: `README.md:567`

**Interfejsy:**

- Konsumuje: `isWorkoutInProgress(status)` z `workout-values.js`; w testach
  `withTabletPage(options, runScenario)`, `late(reply, delayMs)`,
  `pageSetup(helpers, installers)`, `isVisible`, `shownText` z
  `tools/tablet_harness.mjs`.
- Produkuje w `workout-clock.js`: `class WorkoutClock` z
  `constructor(onSecond)`, `followStatus(status, askedAtMs)`, `stop()` i
  getterem `times`, który zwraca `{ remaining_s, step_remaining_s }` w pełnych
  sekundach.
- Zmienia w `status-poll.js`: `onStatus(status, askedAtMs)`, gdzie `askedAtMs`
  to `performance.now()` tuż przed wysłaniem pytania; `onSilence()` bez zmian.
- Zmienia w `workout-values.js`: `workoutValues(status, times)`; `remaining_s`
  i `step_remaining_s` bierze z `times`, resztę ze `status`.
- Zmienia w `workout-screen.js`: `WorkoutScreen` dostaje dodatkową właściwość
  `times`.

**Wzorce:**

- `components/web_server/web/tablet/js/workout-record.js` - klasa idąca za
  statusami przez `followStatus`, z funkcją zwrotną w konstruktorze.
- `tools/tablet_plan_strip.test.mjs` - nagłówek pliku testów,
  `RUNNING_IN_STEP_4`, `withWorkout`, `openPage` i czytniki instalowane w
  stronie.

**Reguły stosowalne:**

- `test-naglowek` — pierwsze linie nowego testu podają zakres, sprzątanie i
  komendę uruchomienia.
- `testy-podlaczenie-kontrolera-do-modulu` — testy czytają liczby z całej
  strony, więc dowodzą też podłączenia zegara w `app.js`.

**Tryb wykonania (rekomendacja):** subagent-per-task — jedyny task, zamknięty w
stronie tabletu i jej testach.

**Wykonawca (rekomendacja):** claude / standard — kod według przypadków i
opisu, ze wzorcem klasy i testów w repo.

- [ ] **Krok 1: Napisz failing test**

Plik `tools/tablet_workout_clock.test.mjs`. Status bazowy jak `RUNNING` w
`tools/tablet_workout.test.mjs`: `state` `running`, `duration_s` 3000,
`remaining_s` 1722, `step_remaining_s` 45. Zapis „45/1722” to
`step_remaining_s`/`remaining_s`. Odczyt co 50 ms zbiera kolejne różne wartości
razem z chwilą zmiany. Przypadki:

- `wolne odpowiedzi nie dają przeskoku` — wejście: odpowiedzi po 500 ms
  (`late`): 45/1722, 44/1721, 42/1719, 41/1718, 39/1716; odczyt przez 5,3 s od
  pierwszej odpowiedzi; wynik: „Do końca fazy” kolejno 0:45, 0:44, 0:43, 0:42,
  0:41, 0:40, „Do końca treningu” od 28:42 do 28:37, „Od startu” od 21:18 do
  21:23 (zawsze z „/ 50:00”), za każdym razem o 1 s; odstępy między zmianami od
  900 do 1100 ms.
- `jedno nieudane pytanie nie zatrzymuje czasu` — wejście: 45/1722,
  `'offline'`, 43/1720, 42/1719; odczyt przez 3,5 s od pierwszej odpowiedzi;
  wynik: 0:45, 0:44, 0:43, 0:42.
- `po utracie połączenia czas stoi, a potem wraca do urządzenia` — wejście:
  45/1722, trzy razy `'offline'`, 30/1707, 29/1706; wynik: po trzeciej
  odpowiedzi 0:43, po czwartej nadal 0:43, po piątej 0:30 i 28:27, a 1100 ms
  później 0:29.
- `spóźniony zegar dogania urządzenie po sekundzie` — trzy wejścia osobno:
  (a) 45/1722 po 500 ms, 42/1719 po 570 ms; (b) 45/1722 po 500 ms, `'offline'`,
  42/1719 po 20 ms; (c) po 500 ms kolejno 45/1722, 43/1720, 42/1719, 40/1717;
  odczyt przez 3,5 s od pierwszej odpowiedzi, w (c) przez 5 s; wynik: (a) i (b)
  0:45, 0:44, 0:43, 0:42, (c) od 0:45 do 0:40, za każdym razem o 1 s; odstępy
  między zmianami od 800 do 1100 ms.
- `duża różnica jest przyjmowana od razu` — wejście: 45/1722, potem 30/1707;
  wynik: po drugiej odpowiedzi 0:30 i 28:27.
- `inny trening zaczyna od swoich czasów` — wejście: 45/1722 z `id` `A`, potem
  45/1722 z `id` `B` po 500 ms; wynik: 1200 ms po pierwszej odpowiedzi 0:44,
  po drugiej 0:45 i 28:42.
- `przy stojącym pasie czas płynie` — wejście: 45/1722 z `belt_stopped: true`,
  potem 42/1719 z `belt_stopped: true` po 2000 ms; wynik: 1500 ms po pierwszej
  odpowiedzi 0:44.
- `po końcu treningu czas stoi` — dla `stopped` i `finished` osobno, wejście:
  45/1722 `running`, potem 44/1721 w tym stanie; wynik: po drugiej i po
  czwartej odpowiedzi 0:44 i 28:41.
- `koniec fazy czeka na urządzenie` — wejście: 2/240, potem 237/237 po 2500 ms;
  wynik: 2600 ms po pierwszej odpowiedzi „Do końca fazy” 0:00 i „Do końca
  treningu” 3:58, po drugiej odpowiedzi oba 3:57.
- `czas nie cofa się o sekundę` — wejście: zawsze 45/1722; odczyt przez 3,5 s
  od pierwszej odpowiedzi; wynik: 0:45, 0:44, 0:43 i nic więcej.

W `tools/tablet_workout.test.mjs` dwa testy obniżają dziś samo
`step_remaining_s`, czego urządzenie nie wysyła. Obniż razem z nim
`remaining_s`, oczekiwane teksty zostają:

- `wartości zmieniają się bez odświeżania` — drugi status 44/1721.
- `nowy status nie kasuje pytania` — statusy 45/1722, 44/1721, 43/1720.

W `tools/tablet_fonts.test.mjs` test `cyfry mają stałą szerokość` czeka 1100 ms
i szuka 0:45 i 28:42. Daj mu `RUNNING` ze `state` `finished`, bo wtedy czas
stoi; oczekiwane teksty zostają.

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
node --test tools/tablet_workout_clock.test.mjs
```

Oczekiwany wynik: kod niezerowy, bo czas zmienia się tylko z odpowiedzią (w
pierwszym przypadku brakuje 0:43 i 0:40).

- [ ] **Krok 3: Zaimplementuj minimalnie**

Zegar (`workout-clock.js`):

- Czas mierzy `performance.now()`, nie `Date`: zegar tabletu może się
  przestawić w trakcie treningu, a testy zatrzymują `Date`.
- Stan to chwila końca treningu `endMs` i pokazywane `remaining_s`. Trening w
  trakcie (`isWorkoutInProgress`) bez `endMs` albo z innym `workout.id` niż
  poprzedni zaczyna od `endMs = now + remaining_s * 1000` i pokazuje
  `remaining_s` ze statusu.
- Kolejny status zawęża `endMs`. Urządzenie podaje pełne sekundy i odczytało
  czas między pytaniem a odpowiedzią, więc prawdziwy koniec leży w tych
  granicach:

```js
const earliestEndMs = askedAtMs + (remaining_s - 1) * 1000;
const latestEndMs = now + remaining_s * 1000;
this.endMs = Math.min(Math.max(this.endMs, earliestEndMs), latestEndMs);
```

- Obliczone `remaining_s` to `Math.ceil((endMs - now) / 1000)`, najmniej 0.
  Pokazywane idzie za nim tak:
  - obliczone mniejsze o 1 do 4: pokazywane spada o 1, najwcześniej 900 ms po
    poprzedniej zmianie, i tak aż do wyrównania. Pierwszy status mógł zawyżyć
    koniec o niepełną sekundę i czas odpowiedzi (do 3 s), więc zegar odrabia to
    bez przeskoku;
  - obliczone większe dokładnie o 1: pokazywane zostaje, czas się nie cofa;
  - większa różnica w dowolną stronę: pokazywane od razu przyjmuje obliczone.
    Tak jest po powrocie do ukrytej karty, w której przeglądarka wstrzymuje
    timery.
- `step_remaining_s` to wartość z ostatniego statusu pomniejszona o tyle, o ile
  pokazywane `remaining_s` jest mniejsze od `remaining_s` z tego statusu,
  najmniej 0. Gdy pokazywane jest większe, bo zegar jeszcze dogania, różnica
  się dodaje. Jeden zegar dla obu czasów, więc zmieniają się razem.
- Następne tyknięcie planuje jeden `setTimeout` na chwilę, w której pokazywane
  ma spaść o 1: gdy obliczone zejdzie poniżej pokazywanego, ale nie wcześniej
  niż 900 ms po poprzedniej zmianie i najwcześniej za 1 ms, bo timer może
  odpalić ułamek ms za wcześnie. Tyknięcie najpierw przelicza wartość i planuje
  następne, potem woła `onSecond()`. Przy `remaining_s` 0 nie planuje.
  `followStatus` zastępuje zaplanowane tyknięcie i nie woła `onSecond`.
- `stop()` kasuje tyknięcie i `endMs`, a pokazywane wartości zostawia; następny
  status zaczyna od nowa.
- Status treningu, który nie jest w trakcie, działa jak `stop()`, a `times`
  podaje wtedy wartości ze statusu. Status bez `workout` nie może rzucić
  wyjątku.

Podłączenie:

- `app.js`: `workoutClock = new WorkoutClock(renderApp)` obok `workoutRecord`;
  `showStatus(status, askedAtMs)` woła `workoutClock.followStatus` przed
  `renderApp`; `showSilence` woła `workoutClock.stop()` przed `renderApp`;
  `WorkoutScreen` dostaje `times=${workoutClock.times}`.
- `PhaseChart` i `PlanStrip` dalej dostają dane ze statusu, bez `times`.
- `app.js.list`: `js/workout-clock.js` zaraz po `js/workout-values.js`.
- `node --test tools/tablet_workout_clock.test.mjs` zaraz po
  `tools/tablet_workout.test.mjs` w `gates.check` i w `build.yml`;
  `workout_clock` po `workout` w `tablet_tests` w `quick_test.sh`.
- `README.md`, po linii `tablet_workout.test.mjs`:

```text
├── tablet_workout_clock.test.mjs # Tests of the workout times between two statuses
```

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
node --test tools/tablet_workout_clock.test.mjs &&
  node --test tools/tablet_workout.test.mjs &&
  node --test tools/tablet_fonts.test.mjs &&
  node --test tools/tablet_page.test.mjs &&
  node --test tools/tablet_plan_strip.test.mjs &&
  node --test tools/tablet_phase_chart.test.mjs &&
  node --test tools/tablet_before_workout.test.mjs &&
  bash tools/quick_test.test.sh &&
  python3 tools/panel_bundle_test.py &&
  grep -q 'tablet_workout_clock.test.mjs' .aby/settings.json &&
  grep -q 'tablet_workout_clock.test.mjs' .github/workflows/build.yml &&
  bash tools/quick_test.sh --list components/web_server/web/tablet/js/app.js |
  grep -q 'tablet_workout_clock.test.mjs'
```

Oczekiwany wynik: kod 0, przechodzą przypadki z Kroku 1, dwa poprawione testy
w `tools/tablet_workout.test.mjs`, jeden w `tools/tablet_fonts.test.mjs` i
pozostałe, niezmienione testy tabletu.

- [ ] **Krok 5: Commit**

```bash
git add components/web_server/web/tablet tools/tablet_workout_clock.test.mjs &&
  git add tools/tablet_workout.test.mjs tools/tablet_fonts.test.mjs &&
  git add tools/quick_test.sh .aby/settings.json .github/workflows/build.yml &&
  git add README.md &&
  git commit -m "tl-d1a: czasy treningu na tablecie idą co sekundę"
```

## Odstępstwa

- **Pas stoi** — ticket: w opisie czas „stoi, gdy pas stoi” → plan: czas płynie
  dalej. Powód: decyzja użytkownika w notatkach, urządzenie liczy czas także
  podczas postoju. Constraint: brak. Taski: 1.
- **Zmiana fazy** — ticket: kryterium 1, każdy czas idzie co sekundę → plan:
  „Do końca fazy” stoi na 0:00 do statusu z nową fazą, do ok. 1,5 s, dłużej
  przy wolnej albo nieudanej odpowiedzi. Powód: decyzja autora planu w
  notatkach, liczenie nowej fazy na tablecie to większa zmiana. Constraint:
  brak. Taski: 1.
- **Doganianie urządzenia** — ticket: kryterium 1, czas idzie co sekundę →
  plan: spóźniony zegar skraca sekundę do 900 ms, aż się wyrówna. Gdy w tym
  czasie zmieni się faza, „Do końca fazy” może przez chwilę pokazać więcej niż
  długość fazy, np. 5:01 zamiast 5:00. Powód: inaczej czas przeskakiwałby o
  2 s; zmiana fazy w trakcie doganiania jest rzadka, a różnica sama znika.
  Constraint: brak. Taski: 1.

## Po wydaniu

Strona testowa nie pokaże prawdziwych opóźnień sieci podczas biegu.

### Krok 1: Próba na tablecie w biegu

**Gdzie:** tablet na bieżni, strona `/tablet`, urządzenie z wydanym firmware.

Podczas treningu patrz kilka minut na czasy, także w drugiej połowie biegu i
przy zmianie fazy. Mają iść co sekundę; krótki postój „Do końca fazy” na 0:00
przy zmianie fazy jest zamierzony. Przeskok zapisz w tl-d1a razem z tym,
czy wskaźnik Wi-Fi pokazał wtedy brak połączenia.
