# Stop i kontrola bieżni - plan implementacji (tl-no5)

**Cel:** Panel pokazuje stojący pas jako prędkość 0 z napisem „pas stoi”, a
sterowanie działa także po połączeniu zestawionym w autoteście bieżni (tl-irv).

**Architektura:** `treadmill_telemetry` oznacza próbkę jako „pas stoi”, gdy
prędkość jest dodatnia, a pole czasu bieżni nie rośnie od 3 s; `device_status`
zeruje wtedy prędkość dla panelu, strumień RSC zostaje bez zmian. Klient FTMS po
subskrypcji Control Point czyta zakres prędkości (2AD4); zakres 0 oznacza
połączenie z autotestu, więc `ftms_cp` po 3 s każe je zamknąć, a nasłuch
łączy ponownie.

**Stack:** C (ESP-IDF, NimBLE), testy native PlatformIO (Unity), panel w czystym
JS z testami `node --test`.

**Spec:** brak — plan-only z ticketu tl-no5

**Waga review:** trójka — T1: tak (`speed_kmh` z `/api/status` zmienia
znaczenie, a czyta je niezmieniany `components/web_server/web/js/status.js:10`);
T1z: nie; T2: nie (brak zapisanych danych i operacji nie do cofnięcia)

## Global constraints

- Pas stoi po stopie z konsoli albo z panelu: /api/status i panel pokazują
  prędkość 0 i kadencję 0 oraz stan 'pas stoi' najpóźniej po kilku sekundach,
  bez rozłączania bieżni; dystans i czas zostają.
- Po ponownym ruszeniu pasa panel wraca do bieżącej prędkości bez ponownego
  łączenia.
- Zegarek: strumień RSC bez zmian (żadnej dodatkowej notyfikacji z zerem); test
  native.
- Włączona bieżnia, połączenie, start pasa z konsoli: prędkość i nachylenie z
  panelu działają bez ponownego łączenia.
- Zachowanie po odpowiedzi 0x03 pokryte testem native.
- Dziennik panelu pokazuje surowe bajty Control Point: odrzuconej komendy z
  odpowiedzią oraz odpowiedzi na Request Control (przejęcie sterowania).
- Instrukcja próby na bieżni w sekcji 'Po wydaniu' planu.

## Odstępstwa

- **Bez wariantu ciszy** — ticket: wygaszenie działa także przy braku pakietów
  2ACD → plan: wygaszenie tylko przy pakietach ze stojącym polem czasu. Powód: w
  pięciu próbach sondą bieżnia nadawała 2ACD bez przerwy. Constraint: brak.
  Taski: 1.
- **Potwierdzanie Stop** — ticket: nie obejmuje kolejki komend → plan: kolejka
  uznaje Stop po `belt_stopped`, a przy prędkości 0 już po jednym pakiecie, bez
  dzisiejszego warunku stojącego pola czasu. Powód: bieżnia po Stop trzyma
  ostatnią prędkość, więc Stop byłby ponawiany bez końca i blokował prędkości;
  regułę stojącego czasu niesie teraz `belt_stopped`, a prędkość 0 sama znaczy
  stojący pas. Constraint: brak. Taski: 3.
- **Przerwa przed ponownym połączeniem** — ticket tl-irv: rozłączyć i połączyć
  ponownie po kilku s → plan: łącze z zakresem 0 trzymane 3 s, potem zamknięte,
  nasłuch łączy od razu. Powód: odstęp między połączeniami jest ten sam, a
  reguła zostaje w czystym `ftms_cp` z testem native, bez zmian w nasłuchu;
  trzymanie łącza w autoteście nie szkodzi (próba 5: 105 s). Constraint: brak.
  Taski: 4.

## File Structure

- `components/treadmill_telemetry/include/treadmill_telemetry.h` — kontrakt
  próbki telemetrii z polem `belt_stopped`; zależy od: brak
- `components/treadmill_telemetry/treadmill_telemetry.c` — przelicza pakiety
  FTMS na próbkę; zależy od:
  `components/treadmill_telemetry/include/treadmill_telemetry.h`
- `test/test_treadmill_telemetry/test_main.c` — testy próbki telemetrii; zależy
  od: `components/treadmill_telemetry/include/treadmill_telemetry.h`
- `components/device_status/device_status.c` — reguły widoku stanu urządzenia;
  zależy od: `components/treadmill_telemetry/include/treadmill_telemetry.h`
- `test/test_device_status/test_main.c` — testy reguł widoku stanu; zależy od:
  `components/device_status/device_status.c`
- `components/api_json/include/api_json.h` — kontrakt struktur JSON API z polem
  `belt_stopped`; zależy od: brak
- `components/api_json/api_json.c` — buduje JSON API; zależy od:
  `components/api_json/include/api_json.h`
- `test/test_api_json/test_main.c` — testy JSON API; zależy od:
  `components/api_json/include/api_json.h`
- `components/web_server/web_server.c` — przepisuje stan urządzenia do
  `/api/status`; zależy od: `components/api_json/include/api_json.h`,
  `components/treadmill_telemetry/include/treadmill_telemetry.h`
- `components/web_server/web/js/telemetry.js` — rysuje siatkę pomiarów panelu;
  zależy od: brak
- `tools/panel_render.test.mjs` — testy renderowania panelu; zależy od:
  `components/web_server/web/js/telemetry.js`
- `components/cmd_queue/include/cmd_queue.h` — kontrakt kolejki komend; zależy
  od: brak
- `components/cmd_queue/cmd_queue.c` — kolejka komend z potwierdzaniem z
  telemetrii; zależy od: `components/cmd_queue/include/cmd_queue.h`
- `test/test_cmd_queue/test_main.c` — testy kolejki komend; zależy od:
  `components/cmd_queue/include/cmd_queue.h`
- `components/ble_ftms_client/include/ftms_cmd.h` — kontrakt wejścia komend
  bieżni; zależy od: brak
- `components/ble_ftms_client/ftms_cmd.c` — spina kolejkę komend z Control
  Point; zależy od: `components/cmd_queue/include/cmd_queue.h`,
  `components/ftms_cp/include/ftms_cp.h`,
  `components/ble_ftms_client/ftms_gatt.h`,
  `components/ftms_parse/include/ftms_parse.h`
- `main/main.c` — przekazuje pakiety bieżni do modułów; zależy od:
  `components/ble_ftms_client/include/ftms_cmd.h`,
  `components/treadmill_telemetry/include/treadmill_telemetry.h`
- `components/ftms_parse/include/ftms_parse.h` — kontrakt parsera FTMS z
  zakresem prędkości; zależy od: brak
- `components/ftms_parse/ftms_parse.c` — parsuje ramki FTMS; zależy od:
  `components/ftms_parse/include/ftms_parse.h`
- `test/test_ftms_parse/test_main.c` — testy parsera FTMS; zależy od:
  `components/ftms_parse/include/ftms_parse.h`
- `components/ftms_cp/include/ftms_cp.h` — kontrakt protokołu Control Point;
  zależy od: brak
- `components/ftms_cp/ftms_cp.c` — protokół Control Point ze stanem kontroli;
  zależy od: `components/ftms_cp/include/ftms_cp.h`
- `test/test_ftms_cp/test_main.c` — testy protokołu Control Point; zależy od:
  `components/ftms_cp/include/ftms_cp.h`
- `components/ble_ftms_client/ftms_gatt.h` — kontrakt strony GATT łącza z
  bieżnią; zależy od: brak
- `components/ble_ftms_client/ftms_gatt.c` — discovery, subskrypcje, odczyty
  GATT bieżni; zależy od: `components/ble_ftms_client/ftms_gatt.h`

---

## Task 1: `/api/status` podaje stojący pas

**Pliki:**

- Zmodyfikuj:
  `components/treadmill_telemetry/include/treadmill_telemetry.h:24-62`
- Zmodyfikuj: `components/treadmill_telemetry/treadmill_telemetry.c:107-154`
- Zmodyfikuj: `components/device_status/device_status.c:3-9`
- Zmodyfikuj: `components/api_json/include/api_json.h:17-34`
- Zmodyfikuj: `components/api_json/api_json.c:167-176`
- Zmodyfikuj: `components/web_server/web_server.c:28-40`
- Test: `test/test_treadmill_telemetry/test_main.c`
- Test: `test/test_device_status/test_main.c`
- Test: `test/test_api_json/test_main.c`

**Interfejsy:**

- Konsumuje: `telemetry_update` (pakiet `ftms_treadmill_data_t` i czas `now_ms`)
  z `components/treadmill_telemetry/include/treadmill_telemetry.h`; pola
  `has_elapsed`, `elapsed_s`, `speed_001kmh` z `ftms_treadmill_data_t`.
- Produkuje: pole `bool belt_stopped` w `telemetry_sample_t`; stałą
  `#define TELEMETRY_BELT_STALL_MS 3000u` w `treadmill_telemetry.h`; pole
  `bool belt_stopped` w `api_status_t`; klucz JSON `"belt_stopped"` (bool) w
  `/api/status`.

**Wzorce:**

- `test/test_treadmill_telemetry/test_main.c` - budowa pakietu
  `ftms_treadmill_data_t` w teście, czas podawany jako argument `now_ms`.
- `components/device_status/device_status.c` - reguła widoku jako czysta funkcja
  na kopii `device_status_t`.
- `components/api_json/api_json.c` - łańcuch `&&` w `add_live_fields`.

**Reguły stosowalne:**

- `tdd` — każdy przypadek najpierw jako failing test native.
- `tests` — jeden przypadek sprawdza jedno zachowanie, nazwa testu mówi wynik.

**Tryb wykonania (rekomendacja):** subagent-per-task — zmiana zamknięta w
czystych modułach z testami native.

**Wykonawca (rekomendacja):** claude / standard — kod według przypadków
testowych w obszarze ze wzorcem.

- [ ] **Krok 1: Napisz failing test**

Plik `test/test_treadmill_telemetry/test_main.c`, przypadki (pakiety z
`has_elapsed = true`, prędkość 3,00 km/h, o ile nie podano inaczej):

- `test_belt_not_stopped_while_elapsed_rises` — pakiety w 0, 1000, 2000, 3000,
  4000 ms z `elapsed_s` 10, 11, 12, 13, 14; wynik: `belt_stopped == false` w
  każdej próbce.
- `test_belt_stopped_after_elapsed_stalls_3s` — pakiet w 0 ms z `elapsed_s` 10,
  potem co 100 ms z `elapsed_s` 10; wynik: `belt_stopped == false` w 2900 ms,
  `true` w 3000 ms.
- `test_belt_stopped_keeps_rsc_values` — stan jak wyżej w 3000 ms; wynik:
  `speed_kmh` 3,0, `rsc.speed_256ths_mps` 213, `rsc.is_running == false` (próg
  biegu to 6 km/h), `rsc.cadence_spm` równe wartości z pierwszej próbki.
- `test_belt_running_again_clears_stopped` — po stanie „pas stoi” pakiet w 3100
  ms z `elapsed_s` 11; wynik: `belt_stopped == false`.
- `test_zero_speed_is_not_belt_stopped` — prędkość 0, `elapsed_s` 0, pakiety od
  0 do 5000 ms; wynik: `belt_stopped == false`.
- `test_belt_start_counts_stall_from_first_moving_packet` — prędkość 0 i
  `elapsed_s` 0 od 0 do 8000 ms, potem prędkość 1,60 i `elapsed_s` 0 w 8100 i
  10000 ms; wynik: `belt_stopped == false` w obu.
- `test_no_elapsed_field_is_never_belt_stopped` — `has_elapsed = false`,
  prędkość 3,00, pakiety od 0 do 5000 ms; wynik: `belt_stopped == false`.
- `test_packet_without_elapsed_does_not_count_as_progress` — `elapsed_s` 10 w 0
  ms, pakiet z `has_elapsed = false` w 1500 ms, `elapsed_s` 10 w 3000 ms; wynik:
  `belt_stopped == false` w 1500 ms, `true` w 3000 ms.
- `test_simulated_sample_is_never_belt_stopped` — `telemetry_simulate` z tym
  samym pakietem w 0 i 5000 ms; wynik: `belt_stopped == false`.
- `test_forget_sample_restarts_stall_tracking` — stan „pas stoi”,
  `telemetry_forget_sample`, pakiet w 4000 ms z `elapsed_s` 10; wynik:
  `belt_stopped == false`.

Plik `test/test_device_status/test_main.c`:

- `test_visible_zeroes_speed_when_belt_stopped` — połączona bieżnia, próbka:
  `speed_kmh` 3,0, `rsc.cadence_spm` 150, `distance_m` 420, `elapsed_s` 18,
  `belt_stopped` true; wynik: `speed_kmh` 0, `rsc.cadence_spm` 0, `distance_m`
  420, `elapsed_s` 18, `belt_stopped` true.
- `test_visible_hides_belt_stopped_when_down` — `TREADMILL_LINK_DOWN`, próbka z
  `belt_stopped` true; wynik: `belt_stopped` false. Zachowanie daje już dzisiejszy
  kod (zeruje całą próbkę poza `TREADMILL_LINK_CONNECTED`); test pilnuje go dla
  nowego pola.

Plik `test/test_api_json/test_main.c`:

- `test_status_has_belt_stopped` — `api_status_t` z `belt_stopped` true; wynik:
  klucz `belt_stopped` jest JSON true; z false: JSON false.
- `test_status_keeps_panel_keys` (istniejący) — oczekiwany tekst dostaje
  `"belt_stopped":false` zaraz po `"elapsed_s":130`; to jedyna zmiana tego
  testu.

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_treadmill_telemetry -f test_device_status -f test_api_json
```

Oczekiwany wynik: kod niezerowy, bo `telemetry_sample_t` i `api_status_t` nie
mają pola `belt_stopped`.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- `treadmill_telemetry` pamięta ostatnie `elapsed_s` i czas ostatniego postępu.
  Postęp to: pierwszy pakiet po `telemetry_init` albo `telemetry_forget_sample`,
  pakiet z prędkością 0, pakiet z `elapsed_s` innym niż zapamiętane. Pakiet z
  `has_elapsed = false` nie zmienia zapamiętanego `elapsed_s` ani czasu
  ostatniego postępu.
- `belt_stopped` jest prawdą, gdy pakiet ma `has_elapsed`, prędkość w km/h jest
  większa od 0 i od ostatniego postępu minęło co najmniej
  `TELEMETRY_BELT_STALL_MS`; różnicę czasu licz bez znaku, żeby przetrwała
  przepełnienie zegara ms.
- Śledzenie postępu prowadzi tylko `telemetry_update`; `telemetry_simulate`
  zwraca `belt_stopped == false` i nie zmienia śledzenia.
- `telemetry_reset_distance` i `telemetry_set_config` nie ruszają śledzenia.
- Wartości `rsc` próbki nie zależą od `belt_stopped`.
- `device_status_visible`: przy `TREADMILL_LINK_CONNECTED` i `belt_stopped`
  zeruje w kopii `sample.speed_kmh` i `sample.rsc.cadence_spm`; w pozostałych
  stanach łącza zostaje dzisiejsze zerowanie całej próbki; komentarz nagłówka w
  `components/device_status/include/device_status.h` zostaje bez zmian.
- `web_server.c` przepisuje `device.sample.belt_stopped` do `api_status_t`.
- `"belt_stopped"` dopisz w `add_live_fields` po `elapsed_s`.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio test -e native -f test_treadmill_telemetry -f test_device_status -f test_api_json
```

Oczekiwany wynik: kod 0, przechodzą wszystkie przypadki z Kroku 1.

- [ ] **Krok 5: Commit**

```bash
git add components/treadmill_telemetry components/device_status &&
  git add components/api_json components/web_server/web_server.c &&
  git add test/test_treadmill_telemetry test/test_device_status &&
  git add test/test_api_json &&
  git commit -m "tl-no5: /api/status podaje stojący pas"
```

## Task 2: Panel pokazuje „pas stoi”

**Pliki:**

- Zmodyfikuj: `components/web_server/web/js/telemetry.js:21-36`
- Test: `tools/panel_render.test.mjs`

**Interfejsy:**

- Konsumuje: pole `belt_stopped` (bool) obiektu statusu z `/api/status`; przy
  `true` `speed_kmh` i `cadence_spm` są już zerami.
- Produkuje: tekst `pas stoi` w elemencie `src-speed` panelu.

**Wzorce:**

- `tools/panel_render.test.mjs` - `loadPanel()` z `tools/panel_harness.mjs`,
  wywołanie funkcji panelu przez `context`, asercja na
  `getElementById(id).textContent`.
- `components/web_server/web/js/telemetry.js` - `setDataSource` ustawia podpisy
  `src-*` pod wartościami siatki.

**Reguły stosowalne:**

- `tdd` — test renderowania przed zmianą skryptu.
- `tests` — asercja na widoczny tekst, nie na szczegół implementacji.

**Tryb wykonania (rekomendacja):** subagent-per-task — jedna funkcja panelu i
jej test.

**Wykonawca (rekomendacja):** claude / cheap — zmiana mechaniczna według wzorca
`setDataSource`.

- [ ] **Krok 1: Napisz failing test**

Plik `tools/panel_render.test.mjs`, status bazowy: prędkość 0, kadencja 0,
`distance_m: 420`, `incline_pct: 0`, `hr_bpm: 0`, `elapsed_s: 18`, przypadki:

- `stopped belt shows pas stoi under speed` —
  `context.updateDataGrid({ ...bazowy, belt_stopped: true }, 'live')`; wynik:
  `src-speed` ma tekst `pas stoi`, `val-speed` ma `0.0`, `val-distance` ma
  liczbę 420 (harness trzyma w `textContent` wartość bez zamiany na tekst).
- `moving belt clears pas stoi` — najpierw wywołanie jak wyżej, potem
  `updateDataGrid({ ...bazowy, speed_kmh: 3, belt_stopped: false }, 'live')`;
  wynik: `src-speed` ma pusty tekst, `val-speed` ma `3.0`.
- `status without belt_stopped shows no label` —
  `updateDataGrid(bazowy, 'live')`; wynik: `src-speed` ma pusty tekst.

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
node --test tools/panel_render.test.mjs
```

Oczekiwany wynik: kod niezerowy, bo `src-speed` ma pusty tekst zamiast
`pas stoi`.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- Podpis `pas stoi` trafia tylko do `src-speed` i tylko dla źródła `'live'`;
  pozostałe podpisy `src-*` zostają jak dziś.
- Dla źródła `'sim'` podpis `src-speed` zostaje `SIM`.
- Tekst dosłownie: `pas stoi`.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
node --test tools/panel_render.test.mjs &&
  node --test tools/panel_size.test.mjs &&
  node --test tools/panel_layout.test.mjs
```

Oczekiwany wynik: kod 0, przechodzą przypadki z Kroku 1 oraz testy rozmiaru i
układu panelu.

- [ ] **Krok 5: Commit**

```bash
git add components/web_server/web/js/telemetry.js tools/panel_render.test.mjs
git commit -m "tl-no5: panel pokazuje „pas stoi”"
```

## Task 3: Stop potwierdzany stojącym pasem

**Pliki:**

- Zmodyfikuj: `components/cmd_queue/include/cmd_queue.h:33-53`
- Zmodyfikuj: `components/cmd_queue/cmd_queue.c:79-94`
- Zmodyfikuj: `components/ble_ftms_client/include/ftms_cmd.h:25`
- Zmodyfikuj: `components/ble_ftms_client/ftms_cmd.c:181-186`
- Zmodyfikuj: `main/main.c:38-44`
- Test: `test/test_cmd_queue/test_main.c`

**Interfejsy:**

- Konsumuje: pole `bool belt_stopped` w `telemetry_sample_t`
  (`components/treadmill_telemetry/include/treadmill_telemetry.h`), prawdziwe,
  gdy prędkość jest dodatnia, a pole czasu bieżni stoi od 3 s.
- Produkuje:
  `void cmdq_on_telemetry(cmdq_t *q, float speed_kmh, bool belt_stopped)`;
  `void ftms_cmd_on_telemetry(float speed_kmh, bool belt_stopped)`.

**Wzorce:**

- `test/test_cmd_queue/test_main.c` - `stop_command()`, tablica `writes`,
  przesuwanie czasu przez `cmdq_tick`.

**Reguły stosowalne:**

- `tdd` — nowy warunek potwierdzenia najpierw jako failing test.
- `tests` — istniejące wywołania `cmdq_on_telemetry` tracą argumenty `elapsed_s`
  i `now_ms` i dostają `belt_stopped = false`; wyjątkiem jest test zastąpiony w
  Kroku 1.

**Tryb wykonania (rekomendacja):** subagent-per-task — zmiana sygnatury z trzema
wywołującymi.

**Wykonawca (rekomendacja):** claude / standard — kod według przypadków w
obszarze ze wzorcem.

- [ ] **Krok 1: Napisz failing test**

Plik `test/test_cmd_queue/test_main.c`, przypadki:

- `test_stop_confirmed_when_belt_stopped_at_last_speed` — Stop wysłany w 0 ms,
  zapis zakończony, `cmdq_on_telemetry(&queue, 1.6f, true)`, `cmdq_tick` w 6000
  ms; wynik: jeden zapis Stop, brak ponowienia.
- `test_stop_not_confirmed_while_belt_moves` — jak wyżej z
  `cmdq_on_telemetry(&queue, 1.6f, false)`; wynik: w 6000 ms drugi zapis Stop.
- `test_stop_confirmed_at_zero_speed` — zastępuje
  `test_stop_confirmed_when_elapsed_stalls_at_zero_speed`:
  `cmdq_on_telemetry(&queue, 0.0f, false)`; wynik: brak ponowienia w 6000 ms.
- `test_normal_accepted_after_stop_confirmed_by_stopped_belt` — po potwierdzeniu
  jak w pierwszym przypadku `cmdq_push` prędkości 2,0 o priorytecie
  `CMDQ_NORMAL`; wynik: zapis `CMDQ_SET_SPEED`, brak wpisu „Pominięto prędkość”.

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_cmd_queue
```

Oczekiwany wynik: kod niezerowy, bo `cmdq_on_telemetry` przyjmuje cztery
argumenty.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- Stop jest potwierdzony, gdy `speed_kmh <= STOPPED_SPEED_KMH` albo
  `belt_stopped`.
- Potwierdzenie prędkości (`CMDQ_SET_SPEED`) zostaje bez zmian i nie zależy od
  `belt_stopped`.
- Pola `has_previous_elapsed` i `previous_elapsed_s` znikają z `cmdq_t`.
- `main/main.c` przekazuje `sample.belt_stopped` z próbki
  `telemetry_service_on_ftms`; ścieżka symulacji dalej nie potwierdza komend.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio test -e native -f test_cmd_queue && pio run
```

Oczekiwany wynik: kod 0, przechodzą przypadki z Kroku 1, a firmware buduje się z
nową sygnaturą.

- [ ] **Krok 5: Commit**

```bash
git add components/cmd_queue components/ble_ftms_client/include/ftms_cmd.h &&
  git add components/ble_ftms_client/ftms_cmd.c main/main.c &&
  git add test/test_cmd_queue &&
  git commit -m "tl-no5: Stop potwierdzany stojącym pasem"
```

## Task 4: Zakres prędkości 0 zamyka połączenie z autotestu

**Pliki:**

- Zmodyfikuj: `components/ftms_parse/include/ftms_parse.h:21-49`
- Zmodyfikuj: `components/ftms_parse/ftms_parse.c:1-107`
- Zmodyfikuj: `components/ftms_cp/include/ftms_cp.h:40-81`
- Zmodyfikuj: `components/ftms_cp/ftms_cp.c:102-107`
- Zmodyfikuj: `components/ftms_cp/ftms_cp.c:194-213`
- Zmodyfikuj: `components/ble_ftms_client/ftms_gatt.h:18-30`
- Zmodyfikuj: `components/ble_ftms_client/ftms_gatt.c:13-28`
- Zmodyfikuj: `components/ble_ftms_client/ftms_gatt.c:112-123`
- Zmodyfikuj: `components/ble_ftms_client/ftms_gatt.c:286-298`
- Zmodyfikuj: `components/ble_ftms_client/ftms_gatt.c:381-390`
- Zmodyfikuj: `components/ble_ftms_client/ftms_cmd.c:21-25`
- Zmodyfikuj: `components/ble_ftms_client/ftms_cmd.c:50-55`
- Zmodyfikuj: `components/ble_ftms_client/ftms_cmd.c:107-118`
- Test: `test/test_ftms_parse/test_main.c`
- Test: `test/test_ftms_cp/test_main.c`

**Interfejsy:**

- Konsumuje: `void ftms_cp_on_ready(ftms_cp_t *cp, uint32_t now_ms)` (wysyła
  Request Control); `esp_err_t ftms_client_terminate_link(void)` z
  `components/ble_ftms_client/ftms_client_internal.h` (po zamknięciu łącza
  klient sam wraca do nasłuchu; `ESP_FAIL`, gdy NimBLE odmawia); zdarzenie
  `on_ready` w `ftms_gatt_cp_events_t`; `ftms_cp_tick` wołane co 500 ms.
- Produkuje:
  `bool ftms_parse_speed_range_max(const uint8_t *data, uint16_t len, uint16_t *max_units)`
  — false, gdy `len < 4`;
  `void ftms_cp_on_speed_range(ftms_cp_t *cp, uint16_t max, uint32_t now_ms)` —
  zakres niezerowy: wpis `I` `Treadmill max speed <max>` i Request Control jak
  w `ftms_cp_on_ready`; zakres 0: bez
  zapisu, `ftms_cp_tick` zamyka łącze po `FTMS_CP_ZERO_RANGE_HOLD_MS`; pole
  `bool (*close_link)(void *ctx)` w `ftms_cp_io_t` (zaczyna zamykanie łącza,
  false = nie zaczęło); stałe `#define FTMS_CP_ZERO_RANGE_HOLD_MS 3000u` i
  `#define FTMS_CP_ZERO_RANGE_MAX_MS 120000u`; zdarzenie
  `void (*on_speed_range)(const uint8_t *data, size_t len)` w
  `ftms_gatt_cp_events_t`.

**Wzorce:**

- `test/test_ftms_cp/test_main.c` - fałszywe `io.write` i `io.log` z tablicą
  `log_texts`, czas jako argument.
- `components/ftms_cp/ftms_cp.c` - `elapsed()` dla różnicy czasu. `warn_once` i
  `logged_failures` się tu nie nadają: kasuje je `ftms_cp_reset`, a seria ma go
  przetrwać.
- `components/ble_ftms_client/ftms_gatt.c` - `track_characteristic` zapamiętuje
  uchwyty, `ftms_gatt_reset` je czyści, wywołania `ble_gattc_*` z funkcją
  zwrotną i logiem przy błędzie.

**Reguły stosowalne:**

- `tdd` — parser zakresu i reguła zamykania łącza najpierw jako failing testy
  native.
- `tests` — czas i odpowiedzi bieżni podawane wprost w teście.
- `clean-code` — `ftms_gatt.c` tylko czyta charakterystykę; decyzję podejmuje
  `ftms_cp`.

**Tryb wykonania (rekomendacja):** subagent-per-task — łańcuch GATT bez testu
native wymaga uważnego wykonawcy z pełnym kontekstem tasku.

**Wykonawca (rekomendacja):** claude / capable — nowy odczyt GATT w łańcuchu
zdarzeń NimBLE bez wzorca odczytu w repo.

- [ ] **Krok 1: Napisz failing test**

Plik `test/test_ftms_parse/test_main.c`, przypadki:

- `test_speed_range_max_after_self_test` — dane `00 00 40 06 00 00`; wynik:
  true, `max_units == 1600`.
- `test_speed_range_max_zero_in_self_test` — dane `00 00 00 00 00 00`; wynik:
  true, `max_units == 0`.
- `test_speed_range_too_short` — dane `00 00 40`; wynik: false.

Plik `test/test_ftms_cp/test_main.c`, przypadki:

Fałszywe `io.close_link` liczy wywołania i zwraca ustawiony wynik (domyślnie
true). „Zero” i „1600” to `ftms_cp_on_speed_range` z tym maksimum.

- `test_nonzero_speed_range_requests_control` — 1600 w 0 ms; wynik: zapisana
  ramka `00`, stan `FTMS_CP_REQUESTING`, wpis `I` `Treadmill max speed 1600`,
  `close_link` niewołane także po `ftms_cp_tick` w 3000 ms.
- `test_zero_speed_range_waits_without_request` — zero w 0 ms; wynik: brak
  zapisu, stan `FTMS_CP_UNSUPPORTED`, `close_link` niewołane, wpis `W`
  `Treadmill in self-test (speed range 0), reconnecting`.
- `test_zero_speed_range_closes_link_after_3s` — zero w 0 ms, `ftms_cp_tick` w
  2999, 3000 i 3500 ms; wynik: `close_link` niewołane w 2999 ms, wołane raz w
  3000 ms, dalej raz w 3500 ms; brak zapisu.
- `test_reset_during_hold_cancels_close` — zero w 0 ms, `ftms_cp_reset`,
  `ftms_cp_tick` w 3000 ms; wynik: `close_link` niewołane.
- `test_failed_close_requests_control` — `close_link` zwraca false; zero w 0 ms,
  `ftms_cp_tick` w 3000 ms; wynik: wpis `E`
  `Treadmill link close failed, taking control anyway`, zapisana ramka `00`,
  stan `FTMS_CP_REQUESTING`.
- `test_zero_speed_range_logs_once_per_series` — zero w 0 ms, `ftms_cp_reset`,
  zero w 4000 ms; wynik: brak zapisu, jeden wpis w dzienniku.
- `test_nonzero_range_after_zero_starts_new_series` — zero w 0 ms,
  `ftms_cp_reset`, 1600 w 4000 ms, `ftms_cp_reset`, zero w 8000 ms; wynik:
  ramka `00` w 4000 ms, łącznie dwa wpisy
  `Treadmill in self-test (speed range 0), reconnecting`.
- `test_zero_speed_range_gives_up_after_120s` — zero w 0 ms, `ftms_cp_reset`,
  zero w 119999 ms (brak zapisu), `ftms_cp_reset`, zero w 120000 ms; wynik:
  zapisana ramka `00`, stan `FTMS_CP_REQUESTING`, wpis `W`
  `Treadmill speed range still 0, taking control anyway`.
- `test_zero_speed_range_after_giving_up_requests_control` — po poprzednim
  stanie `ftms_cp_reset` i zero w 125000 ms; wynik: zapisana ramka `00`, żadnego
  nowego wpisu w dzienniku.
- `test_zero_long_after_previous_zero_starts_new_series` — zero w 0 ms,
  `ftms_cp_reset`, zero w 120000 ms (ramka `00`), `ftms_cp_reset`, zero w
  3600000 ms, `ftms_cp_tick` w 3603000 ms; wynik: po trzecim zerze brak nowego
  zapisu, nowy wpis `Treadmill in self-test (speed range 0), reconnecting`,
  `close_link` wołane raz w 3603000 ms.

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_ftms_parse -f test_ftms_cp
```

Oczekiwany wynik: kod niezerowy, bo nie ma `ftms_parse_speed_range_max` ani
`ftms_cp_on_speed_range`.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- Supported Speed Range (0x2AD4): trzy pola uint16 little-endian (minimum,
  maksimum, krok) w jednostkach prędkości bieżni; parser zwraca maksimum.
- Każdy niezerowy zakres daje wpis `I` `Treadmill max speed <max>` (surowa
  wartość dziesiętnie, bez jednostki), a potem Request Control jak w
  `ftms_cp_on_ready`.
- Seria zerowych zakresów zaczyna się od pierwszego zera i trwa przez
  `ftms_cp_reset`; kończy ją niezerowy zakres. Po `FTMS_CP_ZERO_RANGE_MAX_MS` od
  początku serii każde zero prosi o kontrolę, aż przyjdzie niezerowy zakres.
- Zero, które przychodzi później niż `FTMS_CP_ZERO_RANGE_MAX_MS` po poprzednim
  zerze, zaczyna nową serię (stara nie może po godzinach dać od razu Request
  Control na połączeniu z autotestu).
- Stan serii (czas początku, czy wpis o autoteście już padł, czy wpis
  `taking control anyway` już padł) żyje we własnych polach `ftms_cp_t`, których
  `ftms_cp_reset` ani `forget_attempts` nie kasują; kasuje je tylko niezerowy
  zakres albo początek nowej serii. Oba wpisy padają raz na serię.
- Zero przed upływem `FTMS_CP_ZERO_RANGE_MAX_MS`: stan zostaje
  `FTMS_CP_UNSUPPORTED`, a `ftms_cp_tick` po `FTMS_CP_ZERO_RANGE_HOLD_MS` woła
  raz `io.close_link`. Wynik false: wpis `E` i Request Control jak w
  `ftms_cp_on_ready`. `ftms_cp_reset` odwołuje czekające zamknięcie.
- `ftms_gatt.c`: zapamiętaj uchwyt 0x2AD4 przy discovery, wyczyść go w
  `ftms_gatt_reset`. Po udanej subskrypcji Control Point: bez uchwytu wołaj
  `on_ready` jak dziś; z uchwytem zacznij odczyt (`ble_gattc_read`). Wynik
  odczytu: sukces → `on_speed_range(dane, długość)`; błąd odczytu albo odmowa
  startu → ostrzeżenie w logu i `on_ready`.
- `ftms_cmd.c`, obsługa `on_speed_range` pod `s_mutex`: dane nieparsowalne →
  `ftms_cp_on_ready`; inaczej `ftms_cp_on_speed_range`. `io.close_link` woła
  `ftms_client_terminate_link()` i zwraca true przy `ESP_OK`; wołanie pod
  `s_mutex` jest bezpieczne, bo zamknięcie tylko się zaczyna, a rozłączenie
  przychodzi osobnym zdarzeniem.
- Strumień 2ACD i stan `STREAMING` nie zależą od odczytu zakresu.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
pio test -e native -f test_ftms_parse -f test_ftms_cp &&
  pio test -e native -f test_ftms_listen && pio run
```

Oczekiwany wynik: kod 0, przechodzą przypadki z Kroku 1 i testy nasłuchu, a
firmware buduje się z nowym zdarzeniem.

- [ ] **Krok 5: Commit**

```bash
git add components/ftms_parse components/ftms_cp components/ble_ftms_client &&
  git add test/test_ftms_parse test/test_ftms_cp &&
  git commit -m "tl-irv: zakres prędkości 0 zamyka połączenie z autotestu"
```

## Task 5: Dziennik pokazuje bajty Control Point

**Pliki:**

- Zmodyfikuj: `components/ftms_cp/include/ftms_cp.h:48-81`
- Zmodyfikuj: `components/ftms_cp/ftms_cp.c:132-186`
- Zmodyfikuj: `components/ble_ftms_client/ftms_cmd.c:27-30`
- Test: `test/test_ftms_cp/test_main.c`

**Interfejsy:**

- Konsumuje: `ftms_cp_frame_t` (`bytes`, `len`, najwyżej `FTMS_CP_FRAME_MAX`
  bajtów) i `ftms_cp_on_indication` z `components/ftms_cp/include/ftms_cp.h`;
  surowe bajty odpowiedzi to pola `data` i `len` w `ftms_cp_indication_t`.
- Produkuje:
  `void ftms_cp_on_command_sent(ftms_cp_t *cp, const ftms_cp_frame_t *frame)`;
  wpisy dziennika `Treadmill rejected [<bajty komendy>]: [<bajty odpowiedzi>]`,
  `Treadmill control granted [<bajty odpowiedzi>]`,
  `Treadmill control granted after <n> attempts [<bajty odpowiedzi>]`,
  `Treadmill refused control [<bajty odpowiedzi>], retrying`.

**Wzorce:**

- `test/test_ftms_cp/test_main.c:200-220` - testy odrzuconej komendy z asercją
  `TEST_ASSERT_EQUAL_STRING` na `log_texts[0]`.

**Reguły stosowalne:**

- `tdd` — nowa treść wpisu najpierw w asercjach.
- `tests` — asercja na pełny tekst wpisu, bo jego brzmienie jest wymaganiem.

**Tryb wykonania (rekomendacja):** subagent-per-task — mała zmiana w jednym
czystym module.

**Wykonawca (rekomendacja):** claude / standard — kod według przypadków w
obszarze ze wzorcem.

- [ ] **Krok 1: Napisz failing test**

Plik `test/test_ftms_cp/test_main.c`, przypadki:

- `test_rejected_speed_logs_command_and_answer_bytes` — to istniejący
  `test_speed_other_error_logs_warning` pod nową nazwą:
  `ftms_cp_on_command_sent` z ramką `02 C8 00`, indykacja `80 02 03`; wynik:
  wpis `W` `Treadmill rejected [02 C8 00]: [80 02 03]`.
- `test_rejected_incline_logs_answer_parameter` — ramka `03 0A 00`, indykacja
  `80 03 04 00 00`; wynik: wpis
  `Treadmill rejected [03 0A 00]: [80 03 04 00 00]`.
- `test_rejected_command_logs_warning` (istniejący, nowa asercja tekstu) — ramka
  `08 01`, indykacja `80 08 05`; wynik:
  `Treadmill rejected [08 01]: [80 08 05]`.
- `test_rejection_without_sent_command_logs_empty_command` — bez
  `ftms_cp_on_command_sent`, indykacja `80 02 03`; wynik:
  `Treadmill rejected []: [80 02 03]`.
- `test_long_answer_is_cut_to_8_bytes` — ramka `02 C8 00`, indykacja 10 bajtów
  `80 02 03 01 02 03 04 05 06 07`; wynik:
  `Treadmill rejected [02 C8 00]: [80 02 03 01 02 03 04 05]`.
- `test_speed_answer_04_stays_silent` — ramka `02 C8 00`, indykacja
  `80 02 04 A0 00`; wynik: brak wpisu.
- `test_grant_logs_answer_bytes` — `ftms_cp_on_ready`, indykacja `80 00 01`;
  wynik: wpis `I` `Treadmill control granted [80 00 01]`.
- `test_refusal_logs_answer_bytes` — `ftms_cp_on_ready`, indykacja `80 00 05`;
  wynik: wpis `W` `Treadmill refused control [80 00 05], retrying`.
- `test_long_control_answer_is_cut_to_8_bytes` — `ftms_cp_on_ready`, indykacja
  `80 00 01 01 02 03 04 05 06 07`; wynik:
  `Treadmill control granted [80 00 01 01 02 03 04 05]`.
- Istniejące asercje tekstów `Treadmill control granted`,
  `Treadmill control granted after <n> attempts` i
  `Treadmill refused control (result 0x..), retrying` dostają nowe brzmienie z
  bajtami odpowiedzi użytej w danym teście; reszta tych testów bez zmian.

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_ftms_cp
```

Oczekiwany wynik: kod niezerowy, bo nie ma `ftms_cp_on_command_sent`.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- `ftms_cp` pamięta ostatnią ramkę zgłoszoną przez `ftms_cp_on_command_sent`;
  `ftms_cp_reset` ją czyści.
- Bajty wielkimi literami szesnastkowo, rozdzielone spacją, najwyżej 8 bajtów
  odpowiedzi; `LOG_TEXT_SIZE` ma mieścić najdłuższy wpis
  (`Treadmill control granted after <n> attempts` z 8 bajtami odpowiedzi) i
  zostać poniżej `EVENT_LOG_TEXT_MAX` (128).
- Warunki, przy których powstaje wpis `Treadmill rejected`, zostają jak dziś:
  wynik inny niż 0x01, a dla Set Speed także inny niż 0x04.
- Wpisy o Request Control powstają w tych samych sytuacjach co dziś (w tym raz
  na połączenie dla odmowy); zmienia się tylko ich brzmienie.
- `ftms_cmd.c`: tylko `send_frame` zgłasza ramkę przez `ftms_cp_on_command_sent`
  przed zapisem; wywołuje go `write_command` z `s_mutex` w ręku. Request Control
  idzie przez `cp_write` z pominięciem `send_frame`, więc nie nadpisuje
  zapamiętanej komendy.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
! grep -q 'rejected command 0x' components/ftms_cp/ftms_cp.c &&
  ! grep -q 'rejected command 0x' test/test_ftms_cp/test_main.c &&
  pio test -e native -f test_ftms_cp && pio run
```

Oczekiwany wynik: kod 0, stary tekst wpisu zniknął, przechodzą przypadki z Kroku
1 i pozostałe testy `test_ftms_cp`, firmware się buduje.

- [ ] **Krok 5: Commit**

```bash
git add components/ftms_cp components/ble_ftms_client/ftms_cmd.c test/test_ftms_cp
git commit -m "tl-irv: dziennik pokazuje bajty Control Point"
```

## Po wydaniu

Próba na bieżni wymaga wgranego firmware z tej gałęzi; kroki wykonuje użytkownik
przy bieżni, z panelem TreadLink otwartym na telefonie.

- [ ] Wgraj firmware i połącz TreadLink z bieżnią z panelu.
- [ ] Wyłącz bieżnię wyłącznikiem, odczekaj 10 s, włącz. W dzienniku panelu ma
      być wpis `Treadmill in self-test (speed range 0), reconnecting`, potem
      `Treadmill max speed 1600` i `Treadmill control granted [80 00 01]`.
      Zanotuj, ile sekund minęło od włączenia do `control granted` i czy bieżnia
      zachowywała się inaczej niż zwykle. Skopiuj z dziennika wpisy z czasem od
      pierwszego `Treadmill connected` do `control granted`.
- [ ] Nie rozłączając TreadLinka, uruchom pas z konsoli. W odliczaniu i w
      rozbiegu, zanim pas dojdzie do prędkości startowej, ustaw z panelu 2,0
      km/h. Zanotuj, czy prędkość weszła i po ilu sekundach; skopiuj wpisy
      `Treadmill rejected [..]: [..]` i `Bieżnia nie przyjęła prędkości`, jeśli
      są.
- [ ] Po rozbiegu ustaw z panelu 2,5 km/h, potem nachylenie 2%. Oba mają
      zadziałać bez ponownego łączenia; w dzienniku nie może być wpisu
      `Treadmill rejected`.
- [ ] Zatrzymaj pas z konsoli i nie zamykaj podsumowania na tablecie. Panel w
      ciągu ok. 6 s ma pokazać prędkość 0,0 z podpisem `pas stoi`; dystans i
      czas zostają. Skopiuj wpisy dziennika z czasem od stopu (`Treadmill`,
      `rejected`, rozłączenia), także gdy nie ma żadnego.
- [ ] Zamknij podsumowanie, uruchom pas ponownie. Podpis `pas stoi` znika, panel
      pokazuje bieżącą prędkość.
- [ ] Zatrzymaj pas przyciskiem Stop w panelu. Panel pokazuje `pas stoi`; po
      zamknięciu podsumowania i ponownym starcie ustaw 2,0 km/h z panelu: w
      dzienniku nie może być `Pominięto prędkość`. Skopiuj wpisy dziennika z
      czasem od naciśnięcia Stop do ustawienia prędkości.
- [ ] Wciśnij pauzę na konsoli w trakcie biegu i zanotuj, czy panel pokazuje
      `pas stoi`.
- [ ] Z zegarkiem połączonym jako czujnik: zanotuj, co zegarek pokazuje po Stop
      (bez zmian względem dziś: ostatnia prędkość do zamknięcia podsumowania).
