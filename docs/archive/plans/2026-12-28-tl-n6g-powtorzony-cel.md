# Powtórzony cel bieżni - plan implementacji (tl-n6g)

**Cel:** prędkość i nachylenie wchodzą także wtedy, gdy bieżnia dostała już
wcześniej tę samą wartość.

**Architektura:** Nowy moduł `cmdq_axis` pamięta dla prędkości i nachylenia
ostatni wysłany cel i wartość z telemetrii. Gdy cel jest równy ostatnio
wysłanemu, a bieżnia pokazuje co innego, `cmd_queue` wysyła najpierw wartość
aktualną, a po 600 ms cel. Nachylenie dostaje śledzenie z jednym ponowieniem,
tak jak zwykła prędkość.

**Stack:** C, ESP-IDF, PlatformIO, Unity (testy native).

**Spec:** brak — plan-only z ticketu tl-n6g

**Waga review:** solo — T1: nie (`git grep` pokazuje użycia `cmdq_on_telemetry`
i `ftms_cmd_on_telemetry` tylko w plikach planu); T1z: nie; T2: nie (stan tylko
w pamięci RAM)

## Global constraints

- „gdy cel jest równy ostatnio wysłanemu, a telemetria pokazuje inną wartość,
  wysłać najpierw wartość aktualną z telemetrii (nie zmienia ruchu pasa), potem
  cel; objąć ponowienia, komendy bezpieczeństwa i nachylenie”
- „Nachylenie, które nie weszło, TreadLink ponawia raz, potem ostrzeżenie
  w logu”

## File Structure

- `components/cmd_queue/cmdq_axis.c` (nowy) — ocenia, jak bieżnia reaguje na cel
  jednej wielkości; zależy od: `components/cmd_queue/include/cmdq_axis.h`
- `components/cmd_queue/include/cmdq_axis.h` (nowy) — deklaruje stan jednej
  wielkości; zależy od: brak
- `components/cmd_queue/CMakeLists.txt` — wymienia źródła komponentu; zależy od:
  `components/cmd_queue/cmdq_axis.c`
- `components/cmd_queue/cmd_queue.c` — wysyła komendy bieżni po kolei; zależy
  od: `components/cmd_queue/include/cmd_queue.h`,
  `components/cmd_queue/include/cmdq_axis.h`
- `components/cmd_queue/include/cmd_queue.h` — deklaruje interfejs kolejki;
  zależy od: `components/cmd_queue/include/cmdq_axis.h`
- `components/ble_ftms_client/ftms_cmd.c` — łączy kolejkę z zapisem FTMS; zależy
  od: `components/cmd_queue/include/cmd_queue.h`
- `components/ble_ftms_client/include/ftms_cmd.h` — deklaruje komendy bieżni;
  zależy od: `components/cmd_queue/include/cmd_queue.h`
- `main/main.c` — składa moduły firmware; zależy od:
  `components/ble_ftms_client/include/ftms_cmd.h`
- `test/test_cmd_queue/test_main.c` — sprawdza kolejkę przez jej interfejs;
  zależy od: `components/cmd_queue/include/cmd_queue.h`
- `docs/discovery/plans/tl-n6g-proby/2026-12-28-po-naprawie.txt` (nowy) —
  zapisuje próbę naprawy na bieżni; zależy od: brak

---

## Task 1: Powtórzona prędkość wchodzi

**Pliki:**

- Utwórz: `components/cmd_queue/cmdq_axis.c`
- Utwórz: `components/cmd_queue/include/cmdq_axis.h`
- Zmodyfikuj: `components/cmd_queue/CMakeLists.txt:1-4`
- Zmodyfikuj: `components/cmd_queue/cmd_queue.c:1-155`
- Zmodyfikuj: `components/cmd_queue/include/cmd_queue.h:33-58`
- Test: `test/test_cmd_queue/test_main.c`

**Interfejsy:**

- Konsumuje: brak
- Produkuje (`components/cmd_queue/include/cmdq_axis.h`), jedna wielkość to
  prędkość w km/h albo nachylenie w 0,1%:

```c
typedef struct {
    float tolerance;        // closer than this confirms the target
    float min_difference;   // closer than this is the same value
    bool has_current;
    float current;          // last telemetry
    bool has_target;
    float target;           // last value written to the treadmill
    bool target_reached;
    bool has_start;
    float start;            // current at the write, moving belt only
    bool holding;
    uint32_t hold_until_ms;
} cmdq_axis_t;

void cmdq_axis_init(cmdq_axis_t *axis, float tolerance, float min_difference);
void cmdq_axis_on_telemetry(cmdq_axis_t *axis, float current);
// Link lost: the treadmill still remembers the target, the rest is unknown
void cmdq_axis_on_link_lost(cmdq_axis_t *axis);
void cmdq_axis_on_sent(cmdq_axis_t *axis, float target, bool belt_moving);
// Progress is measured again from the current value
void cmdq_axis_restart_progress(cmdq_axis_t *axis);
bool cmdq_axis_is_approaching(const cmdq_axis_t *axis);
bool cmdq_axis_would_be_skipped(const cmdq_axis_t *axis, float target);
void cmdq_axis_hold(cmdq_axis_t *axis, uint32_t now_ms);
bool cmdq_axis_is_held(const cmdq_axis_t *axis, uint32_t now_ms);
```

- Sygnatury z `cmd_queue.h` bez zmian; `cmdq_t` dostaje pola `cmdq_axis_t
  speed_axis` i `bool belt_moving`.

**Wzorce:**

- `components/cmd_queue/cmd_queue.c` - małe funkcje `static`, stałe `#define` na
  górze, porównanie czasu przez różnicę ze znakiem, komentarz tylko z powodem.

**Reguły stosowalne:**

- `test-straznik-obie-strony` — testy pokazują, kiedy wartość aktualna idzie
  przed celem i kiedy nie.
- `komentarz-dlaczego` — przy wysłaniu wartości aktualnej komentarz podaje
  powód: bieżnia pomija cel równy ostatniemu.
- `modul-gleboki` — porównania wartości stoją w `cmdq_axis.c`, a kolejka pyta
  tylko o wynik.

**Tryb wykonania (rekomendacja):** subagent-per-task — osobny moduł z testami
native.

**Wykonawca (rekomendacja):** claude / standard — kod według przypadków, w
obszarze ze wzorcem.

- [ ] **Krok 1: Napisz failing test**

Plik `test/test_cmd_queue/test_main.c`, każdy test dopisany do `main`. `T(v)` to
`cmdq_on_telemetry(&queue, v, false)`, „zapisy” to kolejne wartości w `writes`,
a każdy zapis kończy `cmdq_on_write_done` 50 ms później. Przypadki:

- `test_skipped_speed_is_retried_through_current` — `T(1.6)`, zwykła 2,0 w 0,
  tick 6000, 6500, 7000; wynik: po 6500 zapisy 2,0; 1,6, a po 7000 zapisy 2,0;
  1,6; 2,0; potem `T(2.0)`, tick 14000: dalej 3 zapisy, 0 wpisów logu
- `test_repeated_safety_goes_through_current` — `T(2.5)`, bezpieczeństwa 1,6 w
  0, `T(1.6)`, `T(2.5)` (konsola), bezpieczeństwa 1,6 w 10000, tick 10600;
  wynik: 1,6; 2,5; 1,6
- `test_new_speed_goes_directly` — `T(1.6)`, zwykła 2,0 w 0, `T(2.0)`, zwykła
  3,0 w 1000; wynik: 2,0; 3,0
- `test_repeated_speed_goes_directly_when_belt_stands` —
  `cmdq_on_telemetry(&queue, 1.6f, true)`, zwykła 2,0 w 0, tick 6000; wynik:
  2,0; 2,0
- `test_speed_sent_to_standing_belt_goes_through_current` — `T(0.0)`, zwykła 2,0
  w 0, `T(1.6)`, zwykła 2,0 w 1000, tick 1600; wynik: 2,0; 1,6; 2,0
- `test_retry_waits_while_speed_approaches` — `T(8.0)`, bezpieczeństwa 1,6 w 0,
  `T(5.0)`, tick 6000: 1 zapis; tick 12000 i 12600; wynik: 1,6; 5,0; 1,6
- `test_repeated_speed_goes_directly_while_approaching` — `T(8.0)`, zwykła 1,6 w
  0, `T(5.0)`, zwykła 1,6 w 1000; wynik: 1,6; 1,6
- `test_repeated_speed_one_step_away_goes_through_current` — `T(1.9)`, zwykła 2,0
  w 0, `T(2.0)`, `T(1.9)` (konsola), zwykła 2,0 w 1000, tick 1600; wynik: 2,0;
  1,9; 2,0
- `test_repeated_speed_goes_directly_within_rounding` — `T(1.6)`, zwykła 2,0 w 0,
  `T(2.01)`, zwykła 2,0 w 1000; wynik: 2,0; 2,0
- `test_stop_is_retried_while_speed_approaches` — `T(8.0)`, bezpieczeństwa 1,6 w
  0, Stop w 1000, `T(5.0)`, tick 7000; wynik: 1,6; `CMDQ_STOP`; `CMDQ_STOP`
- `test_stop_does_not_wait_for_held_speed` — początek jak w
  `test_repeated_safety_goes_through_current` do komendy w 10000, Stop w 10100,
  tick 10600; wynik: 1,6; 2,5; `CMDQ_STOP` i nic więcej
- `test_normal_does_not_replace_held_safety` — ten sam początek, zwykła 3,0 w
  10100, tick 10600; wynik: 1,6; 2,5; 1,6 i jeden wpis logu `W`
- `test_target_is_remembered_after_reset` — `T(1.6)`, zwykła 2,0 w 0,
  `cmdq_reset`, `T(1.6)`, zwykła 2,0 w 1000, tick 1600; wynik: 2,0; 1,6; 2,0
- `test_target_is_remembered_after_cancel_pending` — to samo z
  `cmdq_cancel_pending` i bez drugiego `T(1.6)`; ten sam wynik
- `test_repeated_speed_goes_directly_without_telemetry` — `T(1.6)`, zwykła 2,0 w
  0, `cmdq_reset`, zwykła 2,0 w 1000; wynik: 2,0; 2,0
- `test_failed_current_write_is_repeated` — `T(1.6)`, zwykła 2,0 w 0,
  `failing_writes_left = 1`, zwykła 2,0 w 1000, tick 1500, tick 2100; wynik:
  2,0; 1,6 (nieudany); 1,6; 2,0

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_cmd_queue
```

Oczekiwany wynik: kod niezerowy, bo powtórzona prędkość idzie od razu bez
wartości aktualnej.

- [ ] **Krok 3: Zaimplementuj minimalnie**

`cmdq_axis.c`:

- `would_be_skipped`: cel różni się od ostatniego wysłanego o mniej niż 0,005,
  znana wartość aktualna różni się od niego o więcej niż `min_difference`, a
  bieżnia do niego nie zmierza.
- `is_approaching`: cel jeszcze nieosiągnięty, jest `start`, a odległość
  `current` od celu powiększona o `tolerance` jest mniejsza niż odległość
  `start` od celu.
- `on_telemetry` ustawia `target_reached`, gdy wartość jest w `tolerance` od
  celu; flaga zostaje do następnego `on_sent`, więc późniejsza zmiana na konsoli
  nie wygląda na zmierzanie do celu.
- `on_sent` zapamiętuje cel, zeruje `target_reached` i zapisuje `start` tylko
  przy ruchomym pasie i znanej wartości aktualnej.
- `on_link_lost` zostawia `tolerance`, `min_difference`, `has_target` i
  `target`, resztę zeruje.
- `hold` trwa 600 ms. Komentarz podaje powód: próby potwierdziły przerwę od 0,5
  s, a tick co 500 ms wydłuża ją do 0,6-1,1 s.

`cmd_queue.c`:

- `belt_moving` ustawia telemetria: prędkość powyżej `STOPPED_SPEED_KMH` i brak
  `belt_stopped`. Tolerancja prędkości zostaje `SPEED_TOLERANCE_KMH`, a
  `min_difference` to 0,05 km/h. Komentarz podaje powód: komendy różnią się o
  0,1 km/h, więc próg musi być mniejszy od tego kroku.
- Przed wysłaniem prędkości, gdy pas się rusza i `would_be_skipped`, kolejka
  wysyła komendę z tym samym priorytetem i wartością aktualną. Komenda z celem
  zostaje w slocie z tą samą liczbą prób, prędkość dostaje `hold`, a śledzenie
  poprzedniej prędkości się kończy. Po nieudanym `io.write` stan się nie
  zmienia.
- Wybór slotu pomija komendy prędkości, gdy prędkość jest wstrzymana; Stop,
  start i nachylenie idą bez czekania. `on_sent` woła się po każdym udanym
  zapisie prędkości, także wartości aktualnej.
- Po upływie terminu, gdy śledzona komenda to `CMDQ_SET_SPEED` i prędkość
  zmierza do celu, kolejka przesuwa termin o `CONFIRM_TIMEOUT_MS` i woła
  `restart_progress`, bez ponowienia i bez zwiększania liczby prób.
  Niepotwierdzony Stop wraca zawsze po 6 s, także gdy prędkość spada do
  wcześniejszego celu.
- `cmdq_reset` zachowuje `io` i ostatni cel (`on_link_lost`), a `belt_moving`
  zeruje. `cmdq_cancel_pending` zachowuje `io`, `write_in_progress`,
  `belt_moving` i całe `speed_axis`. Komentarze obu funkcji w `cmd_queue.h`
  mówią o zachowanym celu.

`CMakeLists.txt`: `SRCS "cmd_queue.c" "cmdq_axis.c"`.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio test -e native -f test_cmd_queue && pio run
```

Oczekiwany wynik: kod 0, przechodzą przypadki z Kroku 1 i istniejące, a firmware
się buduje.

- [ ] **Krok 5: Commit**

```bash
git add components/cmd_queue test/test_cmd_queue/test_main.c
git commit -m "tl-n6g: powtórzona prędkość idzie przez wartość aktualną"
```

## Task 2: Powtórzone nachylenie wchodzi

**Pliki:**

- Zmodyfikuj: `components/cmd_queue/cmd_queue.c:1-155`
- Zmodyfikuj: `components/cmd_queue/include/cmd_queue.h:33-58`
- Zmodyfikuj: `components/ble_ftms_client/ftms_cmd.c:211-216`
- Zmodyfikuj: `components/ble_ftms_client/include/ftms_cmd.h:24-25`
- Zmodyfikuj: `main/main.c:37-43`
- Test: `test/test_cmd_queue/test_main.c`

**Interfejsy:**

- Konsumuje: `cmdq_axis_t` i funkcje `cmdq_axis_*` z
  `components/cmd_queue/include/cmdq_axis.h` (Task 1); `ftms_treadmill_data_t` z
  polami `int16_t incline_01pct` i `bool has_incline` z
  `components/ftms_parse/include/ftms_parse.h`
- Produkuje (`cmd_queue.h`, `ftms_cmd.h`):

```c
typedef struct {
    float speed_kmh;
    bool belt_stopped;      // confirms a stop on its own
    bool has_incline;       // false: incline_01pct is unknown, not 0
    int16_t incline_01pct;
} cmdq_telemetry_t;

void cmdq_on_telemetry(cmdq_t *q, const cmdq_telemetry_t *telemetry);
void ftms_cmd_on_telemetry(const cmdq_telemetry_t *telemetry);
```

- Ostrzeżenie `W` w logu: `Bieżnia nie przyjęła nachylenia %.1f%%`, np. `Bieżnia
  nie przyjęła nachylenia 1.0%`

**Wzorce:**

- `components/cmd_queue/cmd_queue.c` - śledzenie i ponowienie zwykłej prędkości;
  nachylenie ma takie samo.

**Reguły stosowalne:**

- `test-straznik-obie-strony` — testy pokazują, kiedy nachylenie wraca i kiedy
  nie.
- `funkcja-malo-argumentow` — telemetria trafia do kolejki jedną strukturą.
- `kaizen-refaktor-osobno` — wydzielenie struktury śledzenia idzie osobnym
  commitem przed zmianą.

**Tryb wykonania (rekomendacja):** subagent-per-task — osobna zmiana z testami
native.

**Wykonawca (rekomendacja):** claude / standard — kod według przypadków i wzorca
prędkości.

- [ ] **Krok 1: Napisz failing test**

Najpierw commit `refactor:` bez zmiany zachowania: pola `tracking`, `tracked`,
`tracked_attempts` i `tracked_deadline_ms` z `cmdq_t` przechodzą do struktury
`cmdq_track_t`, a `cmdq_t` ma jej pole `main_track`. Testy przechodzą przed i
po.

```bash
pio test -e native -f test_cmd_queue &&
  git add components/cmd_queue &&
  git commit -m "refactor: śledzenie komendy w osobnej strukturze"
```

Potem w `test/test_cmd_queue/test_main.c` istniejące wywołania telemetrii
przechodzą na nową sygnaturę z `has_incline = false`. Nowe przypadki: `T(n)` to
telemetria z prędkością 3,0, ruchomym pasem i nachyleniem `n` w 0,1%, komendy to
`incline_command`, a każdy zapis kończy `cmdq_on_write_done` 50 ms później:

- `test_skipped_incline_is_retried_through_current` — `T(0)`, 10 w 0, tick 6000,
  6600, `T(10)`, tick 13000; wynik: 10; 0; 10 i 0 wpisów logu
- `test_incline_warns_after_one_retry` — `T(0)`, 10 w 0, tick 6000, 6600, 12600,
  19000; wynik: 3 zapisy i jeden wpis `W` o treści `Bieżnia nie przyjęła
  nachylenia 1.0%`
- `test_repeated_incline_goes_through_current` — `T(0)`, 10 w 0, `T(10)`, `T(0)`
  (konsola), 10 w 1000, tick 1600; wynik: 10; 0; 10
- `test_new_incline_goes_directly` — `T(0)`, 10 w 0, `T(10)`, 20 w 1000; wynik:
  10; 20
- `test_incline_not_retried_when_belt_stands` — telemetria z `belt_stopped =
  true` i nachyleniem 0, 10 w 0, tick 6000, 12000; wynik: 1 zapis, 0 wpisów;
  potem `T(0)`, 10 w 13000, tick 13600; wynik: 10; 0; 10
- `test_incline_retry_waits_while_approaching` — `T(0)`, 100 w 0, `T(50)`, tick
  6000; wynik: 1 zapis, 0 wpisów
- `test_incline_not_retried_without_incline_telemetry` — telemetria z
  `has_incline = false` i prędkością 3,0, 10 w 0, tick 6000, 10 w 7000; wynik:
  10; 10 i 0 wpisów
- `test_packet_without_incline_keeps_last_incline` — `T(0)`, 10 w 0, telemetria
  z `has_incline = false` i prędkością 3,0, tick 6000; wynik: 10; 0
- `test_normal_speed_does_not_wait_for_held_incline` — początek jak w
  `test_repeated_incline_goes_through_current` do komendy w 1000, zwykła
  prędkość 2,0 w 1100, tick 1600; wynik: 10; 0; prędkość 2,0 zapisana w 1100;
  10
- `test_safety_speed_cancels_held_incline` — ten sam początek, prędkość
  bezpieczeństwa 1,6 w 1100, tick 1600; wynik: 10; 0; prędkość 1,6 i nic więcej
- `test_safety_cancels_incline_retry` — `T(0)`, 10 w 0, prędkość bezpieczeństwa
  1,6 w 100, telemetria z prędkością 1,6 i nachyleniem 0, tick 6000; wynik: 2
  zapisy (nachylenie, prędkość)

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_cmd_queue
```

Oczekiwany wynik: kod niezerowy, bo brakuje typu `cmdq_telemetry_t`.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- `cmdq_t` dostaje `cmdq_axis_t incline_axis` w jednostkach 0,1% z tolerancją 2,
  `min_difference` 0,5 (każda inna wartość z telemetrii) i `cmdq_track_t
  incline_track`. Telemetria aktualizuje `incline_axis` tylko
  przy `has_incline`.
- Wysłanie przez wartość aktualną, `hold`, `on_sent`, przesunięcie terminu przy
  zmierzaniu do celu i zachowanie po `cmdq_reset` oraz `cmdq_cancel_pending`
  działają dla nachylenia tak samo jak dla prędkości, wspólnym kodem. Wstrzymane
  nachylenie nie blokuje prędkości ani startu. Śledzenia obu są niezależne.
  Przesunięcie terminu nachylenia zależy tylko od `incline_axis`.
- Start zastępuje nachylenie czekające we wspólnym `other_slot`, także
  wstrzymane; tak działa kolejka dziś. Przyjęte ograniczenie: Start przy
  ruszającym się pasie w ciągu 600 ms od komendy nachylenia gubi jego cel.
- Śledzenie nachylenia potwierdza telemetria w tolerancji od celu. Po terminie
  kolejka ponawia raz, a po drugim terminie zapisuje ostrzeżenie. Gdy pas stoi
  albo nachylenie nie jest znane, po terminie kończy śledzenie po cichu;
  komentarz podaje powód: przy stojącym pasie bieżnia nie wykonuje nachylenia.
- Ponowienie nie zastępuje komendy czekającej już w `other_slot`. Komenda
  bezpieczeństwa kończy śledzenie nachylenia tak samo, jak kasuje czekające
  komendy.
- Tylko start zostaje potwierdzony samym zapisem.
- `on_ble_treadmill_data` w `main/main.c` składa strukturę: prędkość i
  `belt_stopped` z próbki, nachylenie i `has_incline` z pakietu `ftms`, bo
  próbka daje 0 także przy braku danych.
- Komentarze w `cmd_queue.h` i `ftms_cmd.h` mówią, że telemetria potwierdza
  prędkość, Stop i nachylenie.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio test -e native && pio run
```

Oczekiwany wynik: kod 0, przechodzą przypadki z Kroku 1 i wszystkie testy
native, a firmware się buduje.

- [ ] **Krok 5: Commit**

```bash
git add components/cmd_queue components/ble_ftms_client main/main.c test/test_cmd_queue/test_main.c
git commit -m "tl-n6g: powtórzone nachylenie wchodzi i wraca raz"
```

## Task 3: Próba naprawy na bieżni

**Pliki:**

- Utwórz: `docs/discovery/plans/tl-n6g-proby/2026-12-28-po-naprawie.txt`

**Interfejsy:**

- Konsumuje: `POST /api/control` z `{"action":"set_speed","speed_kmh":2.0}` albo
  `{"action":"set_incline","incline_pct":1}`; `GET /api/status` z polami
  `speed_kmh`, `incline_pct`, `belt_stopped`, `has_control`; `GET /api/log`
- Produkuje: zapis próby

**Wzorce:**

- `docs/discovery/plans/tl-n6g-proby/2026-12-28-przerwa-i-rozlaczenie.txt` -
  układ zapisu: czas, komenda, linia `WYNIK <przypadek>: WESZŁO po <s> s` albo
  `NIE WESZŁO w <s> s`.

**Reguły stosowalne:** brak — task nie zmienia kodu.

**Tryb wykonania (rekomendacja):** inline-batch — próba wymaga rozmowy z
użytkownikiem, który idzie po bieżni.

**Wykonawca (rekomendacja):** claude / standard — skrypt próby według przypadków
i wzorca zapisu.

Bez TDD: wynik zależy od prawdziwej bieżni.

- [ ] **Krok 1: Wgraj firmware**

Zapytaj użytkownika o zgodę na wgranie firmware z tej gałęzi i na próbę w
marszu; bez zgody zatrzymaj task. Po zgodzie:

```bash
bash tools/flash/wifi.sh 192.168.0.94
```

Oczekiwany wynik: kod 0, a `GET /api/status` odpowiada i po połączeniu z bieżnią
ma `has_control` równe `true`.

- [ ] **Krok 2: Wykonaj próbę**

Skrypt w `/tmp/tl-n6g/` wysyła każdą komendę raz, bez własnej wartości
pośredniej. Gdy pas stanie w trakcie próby, zapisuje `PRZERWANE` i kończy.

Każda z sześciu komend z dopiskiem „wchodzi w 5 s” ma jedną linię `WYNIK`.
Przed nią skrypt zapisuje wartość z telemetrii. Gdy jest już równa celowi,
prosi użytkownika o inną wartość na konsoli i dopiero potem wysyła komendę.

Przypadki po kolei:

- pas stoi: nachylenie 1% i prędkość 2,0; skrypt czeka 15 s, aż skończą się
  ponowienia kolejki, i prosi użytkownika o start pasa; 6 s po ruszeniu
  ponownie 1%: wchodzi w 5 s
- ponownie 2,0 km/h: wchodzi w 5 s
- skrypt ustawia 1,6 i 0%; użytkownik ustawia na konsoli 2,5 km/h; komenda 1,6:
  wchodzi w 5 s
- użytkownik ustawia na konsoli 1%; komenda 0%: wchodzi w 5 s
- nowa wartość 2,0 km/h, potem 1,6: każda wchodzi w 5 s

Przypadek `NIE WESZŁO` zatrzymuje task: pokaż użytkownikowi zapis i log
urządzenia.

- [ ] **Krok 3: Sprawdź zapis**

```bash
cd docs/discovery/plans/tl-n6g-proby &&
  test "$(grep -c 'WYNIK .*: WESZŁO po' 2026-12-28-po-naprawie.txt)" -eq 6 &&
  ! grep -q 'NIE WESZŁO\|PRZERWANE' 2026-12-28-po-naprawie.txt
```

Oczekiwany wynik: kod 0, bo weszło wszystkie sześć komend.

- [ ] **Krok 4: Commit**

```bash
git add docs/discovery/plans/tl-n6g-proby/2026-12-28-po-naprawie.txt
git commit -m "docs: tl-n6g próba naprawy na bieżni"
```
