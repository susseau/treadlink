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

**Waga review:** solo — T1: nie (sygnatury `hr_reg_*` bez zmian, a
`components/workout/workout.c` tylko przekazuje wynik `hr_reg_step` dalej);
T1z: nie; T2: nie (parametry są stałą w kodzie, nic nie jest zapisywane)

## Global constraints

- Rozbieg dochodzi do ok. 5 km/h wyraźnie szybciej niż w 95 s.
- Szybszy start sam nie przekracza górnej granicy tętna.
- Nastawy kp/ki bez zmian.
- Sprawdzone symulatorem regulatora i testem native.
- Po starcie od razu z 1,6 do 2,5 km/h, potem po 0,5 km/h co 5-10 s.
- To samo dotyczy powrotu po zrzucie prędkości.

## File Structure

- `components/hr_regulator/include/hr_regulator.h` — opisuje kontrakt
  regulatora tętna; zależy od: brak
- `components/hr_regulator/hr_regulator.c` — wylicza prędkość pasa z tętna;
  zależy od: `components/hr_regulator/include/hr_regulator.h`
- `test/test_hr_regulator/test_main.c` — sprawdza pojedyncze komendy
  regulatora; zależy od: `components/hr_regulator/include/hr_regulator.h`
- `test/test_regulator_sim/test_main.c` — sprawdza strojenie regulatora na
  symulowanym biegaczu; zależy od: `components/hr_regulator/hr_regulator.c`
- `test/test_workout_console/test_main.c` — sprawdza rozpoznawanie ręcznej
  zmiany prędkości; zależy od: `components/hr_regulator/hr_regulator.c`
- `test/test_workout_jump/test_main.c` — sprawdza skok prędkości przy zmianie
  kroku; zależy od: `components/hr_regulator/hr_regulator.c`
- `README.md` — opisuje użytkownikowi działanie urządzenia; zależy od: brak

---

## Task 1: Szybki rozbieg pod zakresem tętna

**Pliki:**

- Zmodyfikuj: `components/hr_regulator/include/hr_regulator.h:6-25`
- Zmodyfikuj: `components/hr_regulator/hr_regulator.c:15-153`
- Zmodyfikuj: `README.md:417-420`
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

Plik `test/test_hr_regulator/test_main.c`, zakres 117–137, próbka co 1 s od
0 ms, prędkość podąża za komendą od razu:

- `test_ramp_enters_2_5_at_once` — wejście: tętno 90, prędkość 1,6; wynik:
  pierwsza komenda w 0 ms, 2,5 km/h
- `test_ramp_speeds_up_every_10_s_to_5_kmh` — wejście: tętno 90, prędkość 1,6,
  70 s; wynik: dokładnie 7 komend: 2,5 w 0 s, 3,0 w 10 s, 3,5 w 20 s, 4,0
  w 30 s, 4,5 w 40 s, 5,0 w 50 s i 5,5 w 65 s (od 5,0 znów odstęp 15 s)
- `test_no_ramp_in_range` — wejście: tętno 120, prędkość 1,6; wynik: pierwsza
  komenda 1,7 km/h
- `test_no_ramp_above_range` — wejście: tętno 150, prędkość 4,0, 40 s; wynik:
  co najmniej 2 komendy, każda co najmniej 15 s po poprzedniej
- `test_ramp_never_above_max` — wejście: tętno 90, prędkość 1,6, `max_kmh` 2,0;
  wynik: komenda 2,0 km/h
- `test_commands_at_least_15_s_apart` — zmień prędkość początkową z 4,0 na 6,0,
  bo poniżej 5 km/h obowiązuje teraz odstęp 10 s; asercje bez zmian

Plik `test/test_regulator_sim/test_main.c`, model `default_sim_params()`,
trening 600 s w zakresie 115–138, limity 11,0 / 1,6 km/h i tętno maks. 180,
ziarna szumu 1–20, prędkość początkowa 1,6. W każdej sekundzie odczyt tętna
najwyżej 138:

- `test_ramp_from_start_reaches_5_kmh_within_70_s` — wejście: tętno 89,2; wynik:
  5,0 km/h najpóźniej w 70. s
- `test_ramp_after_slowdown_reaches_5_kmh_within_110_s` — wejście: tętno 125,
  jak po zrzucie prędkości; wynik: 5,0 km/h najpóźniej w 110. s

Istniejące asercje, które zakładały pierwszy krok 0,5 od 1,6 km/h:

- `test_regulator_continues_from_late_speed`
  (`test/test_workout_console/test_main.c`) — komenda o indeksie 2 to 2,5
  zamiast 2,1
- `assert_no_jump_after_return_at_min_speed`
  (`test/test_workout_jump/test_main.c`) — górna granica komend 2,5 zamiast 2,1

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_hr_regulator -f test_regulator_sim -f test_workout_console
```

Oczekiwany wynik: kod niezerowy, bo padają asercje `test_ramp_enters_2_5_at_once`,
`test_ramp_speeds_up_every_10_s_to_5_kmh`, obu testów rozbiegu na symulatorze
i `test_regulator_continues_from_late_speed`. Pozostałe przypadki pilnują
granic i przechodzą także przed zmianą.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- Rozbieg trwa, gdy średnie tętno jest poniżej `hr_low`, a `current_kmh` poniżej
  `ramp_end_kmh`. Liczy się go od nowa w każdym cyklu, bez pola stanu w `hr_reg_t`.
- W rozbiegu odstęp od ostatniej komendy to `ramp_gap_ms`, poza nim
  `command_gap_ms`. Zegar ostatniej komendy jest wspólny.
- Gdy w rozbiegu `current_kmh` jest niższe od `ramp_first_kmh` o co najmniej
  `HR_REG_MIN_CHANGE_KMH`, komendą jest `ramp_first_kmh`, niezależnie od
  prędkości zadanej i limitu kroku. Przechodzi przez `hr_reg_round_speed`
  z granicami `floor_kmh` i `max_kmh`, jak każda komenda.
- W pozostałych cyklach rozbiegu komenda powstaje jak dotąd, z limitem
  `step_out_of_range_kmh`. Ostatni krok może minąć 5 km/h (np. 4,6 → 5,1).
- Nadwyżka prędkości zadanej przepada jak dziś (`accept_command`).
- `kp_kmh_per_bpm`, `ki_kmh_per_bpm_s` i `advance_setpoint` bez zmian.
- Komentarz przy nowych wartościach podaje powód 10 s: to więcej niż 6 s,
  przez które kolejka komend czeka na potwierdzenie z bieżni.
- Opis na początku `hr_regulator.h` wymienia rozbieg obok odstępu 15 s.

W `README.md`, po punkcie „Pulls towards the middle of the range”, dopisz:

```markdown
- **Gets going quickly** — while the heart rate is below the range and the
  belt is slower than 5 km/h, TreadLink goes to 2.5 km/h at once and then
  speeds up by up to 0.5 km/h every 10 s. This also applies after a slowdown.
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

## Decyzje autora

- Odstęp 10 s z podanych przez użytkownika 5-10 s: na symulatorze 5 km/h jest po
  ok. 60 s, a następna komenda nie wyprzedza potwierdzenia poprzedniej.
- Rozbieg działa też po zrzucie prędkości i po ręcznym zwolnieniu na konsoli:
  zależy tylko od tętna i prędkości.

## Po wydaniu

Prawdziwą reakcję tętna w marszu pokaże dopiero bieg z nowym firmware.

### Krok 1: Bieg próbny

**Gdzie:** bieżnia użytkownika, panel TreadLinka

Wgraj aktualny `main` skillem `flash-firmware`. Uruchom trening z zakresem
115–138 na co najmniej 10 min, zacznij od 1,6 km/h i nie zmieniaj prędkości
ręcznie. Pobierz przebieg z panelu i sprawdź: 2,5 km/h do 20. s, 5 km/h do 75. s,
tętno po rozbiegu nie wyżej niż 138. Zapytaj użytkownika, czy skok do 2,5 i tempo
rozbiegu są wygodne.
