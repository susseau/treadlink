# Szybszy początek rozbiegu - plan implementacji (tl-peb)

**Cel:** gdy tętno jest pod zakresem, bieżnia od razu wchodzi na 2,5 km/h,
a potem co 10 s przyspiesza o najwyżej 0,5 km/h, aż do ok. 5 km/h.

**Architektura:** regulator tętna dostaje rozbieg: osobny odstęp komend
i pierwszy skok, czynne tylko pod zakresem tętna i poniżej 5 km/h. Obliczanie
prędkości zadanej (kp, ki) i limity kroku zostają. Rozbieg nie pamięta stanu,
więc działa tak samo na starcie i po zrzucie prędkości.

**Stack:** C11, Unity, PlatformIO (`env:native`), symulator biegacza z
`test/support/sim`.

**Spec:** brak — plan-only z ticketu tl-peb

**Waga review:** trójka — T1: tak (`git grep HR_REG_DEFAULT_PARAMS` pokazuje
użycie w `test/test_workout_core/test_main.c`, a `hr_reg_step` woła
`components/workout/workout.c`; oba polegają na tempie komend i zostają bez
zmian); T1z: nie; T2: nie (parametry są stałą w kodzie, nic nie jest zapisywane)

## Global constraints

- Rozbieg dochodzi do ok. 5 km/h wyraźnie szybciej niż w 95 s.
- Szybszy start sam nie przekracza górnej granicy tętna.
- Nastawy kp/ki bez zmian.
- Sprawdzone symulatorem regulatora i testem native.
- Po starcie od razu z 1,6 do 2,5 km/h, potem o najwyżej 0,5 km/h co 10 s
  (użytkownik podał 5-10 s i przyjął konspekt z „najwyżej 0,5”).
- To samo dotyczy powrotu po zrzucie prędkości.

## File Structure

- `components/hr_regulator/include/hr_regulator.h` — opisuje kontrakt
  regulatora tętna; zależy od: brak
- `components/hr_regulator/hr_regulator.c` — wylicza prędkość pasa z tętna;
  zależy od: `components/hr_regulator/include/hr_regulator.h`
- `test/test_hr_regulator/test_main.c` — sprawdza pojedyncze komendy
  regulatora; zależy od: `components/hr_regulator/include/hr_regulator.h`
- `test/test_regulator_sim/test_main.c` — sprawdza strojenie regulatora na
  symulowanym biegaczu; zależy od: brak
- `test/test_workout_console/test_main.c` — sprawdza rozpoznawanie ręcznej
  zmiany prędkości; zależy od: brak
- `test/test_workout_jump/test_main.c` — sprawdza skok prędkości przy zmianie
  kroku; zależy od: brak
- `README.md` — opisuje użytkownikowi działanie urządzenia; zależy od: brak

---

## Task 1: Szybki rozbieg pod zakresem tętna

**Pliki:**

- Zmodyfikuj: `components/hr_regulator/include/hr_regulator.h:6-25`
- Zmodyfikuj: `components/hr_regulator/hr_regulator.c:15-153`
- Zmodyfikuj: `README.md:414-420`
- Test: `test/test_hr_regulator/test_main.c`
- Test: `test/test_regulator_sim/test_main.c`
- Test: `test/test_workout_console/test_main.c:79-89`
- Test: `test/test_workout_jump/test_main.c:516-527`

**Interfejsy:**

- Konsumuje: `bool hr_reg_step(hr_reg_t *reg, const hr_reg_input_t *in, float
  *target_kmh)` z `components/hr_regulator/include/hr_regulator.h`; sygnatura
  i znaczenie wyniku bez zmian.
- Produkuje: trzy nowe pola na końcu `hr_reg_params_t`, z wartościami
  w `HR_REG_DEFAULT_PARAMS`:
  - `float ramp_first_kmh` = 2.5: prędkość, na którą rozbieg wchodzi od razu
  - `float ramp_end_kmh` = 5.0: od tej prędkości rozbiegu nie ma
  - `uint32_t ramp_gap_ms` = 10000: odstęp komend w rozbiegu

**Wzorce:**

- `components/hr_regulator/hr_regulator.c` - krótkie funkcje statyczne
  z deklaracją na górze i nazwą pytania (`is_command_gap_over`), komentarz
  tylko z powodem.
- `test/test_workout_sim/test_main.c` - pętla po 20 ziarnach szumu na
  symulatorze i śledzenie najwyższego tętna.

**Reguły stosowalne:**

- `tdd-test-najpierw` — przypadki z Kroku 1 padają przed zmianą regulatora.
- `test-straznik-obie-strony` — warunek rozbiegu ma testy, w których działa,
  i takie, w których nie wolno mu zadziałać.
- `funkcja-krotka` — warunek rozbiegu to osobna funkcja, nie rozrost
  `limited_command`.
- `dok-ten-sam-commit` — README zmienia się w tym samym commicie.
- `jezyki-artefaktow` — nazwy, komentarze i README po angielsku.

**Tryb wykonania (rekomendacja):** subagent-per-task — jeden zamknięty task.

**Wykonawca (rekomendacja):** claude / standard — zmiana zachowania według
przypadków testowych, w module z gotowym wzorcem.

- [ ] **Krok 1: Napisz failing test**

Plik `test/test_hr_regulator/test_main.c`. Wspólne: zakres 117–137, granice
prędkości 1,6–11,0, świeży regulator z `HR_REG_DEFAULT_PARAMS`, bez poprzedniej
komendy, próbka i `hr_reg_step` co 1 s od 0 ms, prędkość od razu podąża za
komendą. Odstępstwa podaje przypadek:

- `test_ramp_speeds_up_every_10_s_to_5_kmh` — wejście: tętno 90, prędkość 1,6,
  70 s; wynik: dokładnie 7 komend: 2,5 w 0 s, 3,0 w 10 s, 3,5 w 20 s, 4,0
  w 30 s, 4,5 w 40 s, 5,0 w 50 s i 5,5 w 65 s (od 5,0 znów odstęp 15 s)
- `test_ramp_just_below_range_keeps_smaller_steps` — wejście: tętno 116,
  prędkość 1,6, 25 s; wynik: 2,5 w 0 s, 2,8 w 10 s, 3,1 w 20 s
- `test_no_ramp_at_low_limit` — wejście: tętno 117, prędkość 1,6, 20 s; wynik:
  1,7 w 0 s i 1,8 w 15 s
- `test_ramp_stops_at_max_below_2_5` — wejście: tętno 90, prędkość 1,6,
  `max_kmh` 2,3, 60 s; wynik: jedna komenda, 2,3 w 0 s
- `test_slowing_down_in_ramp_keeps_15_s` — wejście: tętno 116, prędkość 1,6
  w 0 s, a od 1. s stale 4,9 niezależnie od komend, 20 s; wynik: 2,5 w 0 s,
  potem 4,4 dopiero w 15 s
- `test_commands_at_least_15_s_apart` — zmień prędkość początkową z 4,0 na 6,0,
  bo poniżej 5 km/h obowiązuje teraz odstęp 10 s; asercje bez zmian

Plik `test/test_regulator_sim/test_main.c`, model `default_sim_params()`
(opóźnienie pasa 3 s), zakres 115–138, prędkości 1,6–11,0, każde z ziaren szumu
1–20 osobno. „5 km/h” to pierwsza sekunda, w której odczyt prędkości pasa jest
co najmniej 5,0 (z `FLOAT_TOLERANCE`):

- `test_ramp_from_start_reaches_5_kmh_within_70_s` — wejście: 1,6 km/h, tętno
  89,2, tętno maks. 180, 600 s; wynik: 5 km/h najpóźniej 70 s od startu
- `test_ramp_from_start_stays_below_high_limit` — wejście: to samo; wynik:
  odczyt tętna przez cały trening najwyżej 138
- `test_ramp_after_slowdown_reaches_5_kmh_within_80_s` — wejście: 7,0 km/h,
  tętno 127, tętno maks. 150; po 60 s test ustawia `sim.runner.true_hr_bpm` na
  165, co wywołuje zrzut, i prowadzi ten sam trening do 900. s; wynik: pas
  schodzi do 1,6, a 5 km/h jest najpóźniej 80 s po pierwszym odczycie tętna
  poniżej 115 od tego zejścia
- `test_ramp_after_slowdown_stays_below_high_limit` — wejście: to samo; wynik:
  od pierwszego odczytu poniżej 115 tętno najwyżej 138

Limit 138 dotyczy tylko modelu domyślnego. Modele z mocniejszą reakcją tętna
przekraczają go już dziś (143 → 146 w najbardziej wrażliwym), co jest znane
i przyjęte w konspekcie.

Istniejące asercje, które zakładały pierwszy krok 0,5 od 1,6 km/h:

- `test_regulator_continues_from_late_speed`
  (`test/test_workout_console/test_main.c`) — komenda o indeksie 2 to 2,5
  zamiast 2,1
- `assert_no_jump_after_return_at_min_speed`
  (`test/test_workout_jump/test_main.c`) — górna granica komend 2,5 zamiast 2,1

Bez zmian zostaje `test_console_below_min_is_not_raised`
(`test/test_workout_core/test_main.c`): pierwsza komenda od 1,2 km/h wychodzi
tam przy średnim tętnie 121, jeszcze w zakresie 117–137, więc rozbieg nie działa
i komendą jest 1,3. Zmierzone na prototypie tego planu.

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_hr_regulator -f test_regulator_sim -f "test_workout_[cj]*"
```

Oczekiwany wynik: kod niezerowy, czerwone:

- `test_ramp_speeds_up_every_10_s_to_5_kmh`: pierwsza komenda to 2,1
- `test_ramp_just_below_range_keeps_smaller_steps`: pierwsza komenda to 1,8
- `test_ramp_stops_at_max_below_2_5`: pierwsza komenda to 2,1
- `test_slowing_down_in_ramp_keeps_15_s`: pierwsza komenda to 1,8
- `test_ramp_from_start_reaches_5_kmh_within_70_s`: 100 s
- `test_ramp_after_slowdown_reaches_5_kmh_within_80_s`: 98–113 s
- `test_regulator_continues_from_late_speed`: 2,1 zamiast 2,5

Zielone już teraz, bo pilnują granic rozbiegu: `test_no_ramp_at_low_limit`, oba
`..._stays_below_high_limit`, `test_commands_at_least_15_s_apart` i cała grupa
`test_workout_jump` (podniesiona górna granica).

- [ ] **Krok 3: Zaimplementuj minimalnie**

- Rozbieg trwa, gdy średnie tętno jest poniżej `hr_low`, a `current_kmh` poniżej
  `ramp_end_kmh`. Liczy się go od nowa w każdym cyklu, bez pola stanu w `hr_reg_t`.
- Komenda podnosząca prędkość w rozbiegu czeka `ramp_gap_ms` od poprzedniej.
  Komenda w dół i każda poza rozbiegiem czeka `command_gap_ms`. Zegar ostatniej
  komendy jest wspólny.
- Gdy w rozbiegu `current_kmh` jest niższe od `ramp_first_kmh` o co najmniej
  `HR_REG_MIN_CHANGE_KMH`, komendą jest `ramp_first_kmh`, niezależnie od
  prędkości zadanej i limitu kroku. Przechodzi przez `hr_reg_round_speed`
  z granicami `floor_kmh` i `max_kmh`. Gdy po tym ograniczeniu różni się od
  `current_kmh` o mniej niż `HR_REG_MIN_CHANGE_KMH`, komendy nie ma, a zegar
  i prędkość zadana zostają.
- W pozostałych cyklach rozbiegu komenda powstaje jak dotąd, z limitem
  `step_out_of_range_kmh`. Ostatni krok może minąć 5 km/h (np. 4,6 → 5,1).
- Nadwyżka prędkości zadanej przepada jak dziś (`accept_command`).
- `kp_kmh_per_bpm`, `ki_kmh_per_bpm_s` i `advance_setpoint` bez zmian.
- Komentarz przy nowych wartościach podaje powód 10 s: to więcej niż 6 s
  pierwszego oczekiwania kolejki komend na potwierdzenie. Bez bramki na
  potwierdzenie: pas zmieniający prędkość dłużej niż 10 s dostanie następną
  komendę wcześniej, tak jak dziś po 15 s.
- Opis na początku `hr_regulator.h` wymienia oba wyjątki rozbiegu: krótszy
  odstęp i pierwszy skok ponad limit kroku. Komentarze pól `command_gap_ms`
  i `step_out_of_range_kmh` też mówią, że rozbieg jest wyjątkiem.

W `README.md` zastąp punkty „Starts from your speed” i „Pulls towards the middle
of the range” trzema:

```markdown
- **Starts from your speed** — when the belt starts, TreadLink keeps the
  speed set on the console and regulates from there. The first correction
  comes with the first heart-rate readings.
- **Gets going quickly** — while the average heart rate is below the range,
  a belt slower than 2.5 km/h goes to 2.5 km/h in one step. From there up to
  5 km/h it speeds up by up to 0.5 km/h every 10 s. This also applies after a
  slowdown. The maximum speed from the settings still holds.
- **Pulls towards the middle of the range** — every 5 s TreadLink compares
  the average heart rate with the middle of the range (±2 bpm counts as on
  target). Apart from getting going, it corrects the speed at most every
  15 s: by 0.1 km/h while the heart rate is inside the range, by up to
  0.5 km/h outside it.
```

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio test -e native && pio run
```

Oczekiwany wynik: kod 0, przechodzą przypadki z Kroku 1 i wszystkie dotychczasowe
testy, a firmware się buduje.

- [ ] **Krok 5: Commit**

```bash
git add components/hr_regulator README.md &&
  git add test/test_hr_regulator test/test_regulator_sim &&
  git add test/test_workout_console test/test_workout_jump &&
  git commit -m "tl-peb: szybszy początek rozbiegu do 5 km/h"
```

Oczekiwany wynik: kod 0, bo commit obejmuje regulator, testy i README z tego
tasku.

## Decyzje autora

- Odstęp 10 s z podanych przez użytkownika 5-10 s: na symulatorze 5 km/h jest po
  ok. 60 s, a odstęp jest dłuższy niż 6 s pierwszego oczekiwania na
  potwierdzenie komendy.
- Tuż pod zakresem kroki są mniejsze niż 0,5 (ok. 0,3), bo liczy je niezmieniony
  regulator.
- Zwalnianie w rozbiegu zostaje przy odstępie 15 s.
- Rozbieg działa też po zrzucie prędkości i po ręcznym zwolnieniu na konsoli:
  zależy tylko od tętna i prędkości.

## Odstępstwa

- Ticket podaje kroki „po 0,5 km/h”, a plan „o najwyżej 0,5”. Użytkownik przyjął
  to brzmienie w konspekcie 2026-12-31. Pełne 0,5 tuż pod zakresem
  przyspieszałoby mocniej, niż chce regulator.

## Po wydaniu

Prawdziwą reakcję tętna w marszu pokaże dopiero bieg z nowym firmware.

### Krok 1: Bieg próbny

**Gdzie:** bieżnia użytkownika, panel TreadLinka

Wgraj aktualny `main` skillem `flash-firmware`. Uruchom trening z zakresem
115–138 na co najmniej 10 min, zacznij od 1,6 km/h i nie zmieniaj prędkości
ręcznie. Pobierz przebieg z panelu i sprawdź: 2,5 km/h do 20. s, 5 km/h do 75. s,
tętno po rozbiegu nie wyżej niż 138. Zapytaj użytkownika, czy skok do 2,5 i tempo
rozbiegu są wygodne.
