# Zapis treningów z TreadLink na NAS - plan implementacji (tl-i3p)

**Cel:** Po każdym treningu komplet danych z TreadLink leży na NAS bez udziału
użytkownika.

**Architektura:** `garmin-sync` dostaje pętlę w tle, która pyta TreadLink o stan
i po treningu raz pobiera komplet danych do osobnego katalogu. TreadLink nadaje
treningowi losowy numer przy starcie, a NAS rozpoznaje po nim, co już zapisał.

**Stack:** Go (biblioteka standardowa), C (ESP-IDF, cJSON), Unity przez
`pio test -e native`.

**Spec:** brak — plan-only z ticketu tl-i3p

**Waga review:** solo — T1: nie (`git grep api_json_workout` pokazuje użycia tylko
w plikach planu, a `workout.id` jest nowym polem); T1z: nie; T2: nie (nowy
katalog danych, bez istniejących zapisów)

## Global constraints

- Skończony trening zapisuje się raz, w osobnym katalogu z datą w data/, także
  gdy trwał krócej niż 10 min, a urządzenie nadal działa.
- Ten sam trening nie zapisuje się drugi raz, także po restarcie usługi.
- Brak odpowiedzi TreadLink albo nieudane pobranie nie zatrzymuje usługi ani
  pobierania treningu z Garmina; pobranie jest ponawiane.
- Pusty adres TreadLink wyłącza zapis.
- Zapis nie zawiera haseł ani tokenów.
- README opisuje włączenie i miejsce danych.
- Numer treningu jest losowy i niepowtarzalny: 64 bity, tekst z 16 małych
  znaków szesnastkowych.

## File Structure

- `garmin-sync/internal/treadlink/client.go` (nowy) — czyta odpowiedzi HTTP
  TreadLink; zależy od: brak
- `garmin-sync/internal/treadlink/client_test.go` (nowy) — sprawdza klienta na
  podstawionym TreadLink; zależy od: `garmin-sync/internal/treadlink/client.go`
- `garmin-sync/internal/recording/store.go` (nowy) — trzyma zapisane treningi
  w katalogach; zależy od: brak
- `garmin-sync/internal/recording/store_test.go` (nowy) — sprawdza zapis na
  katalogu tymczasowym; zależy od: `garmin-sync/internal/recording/store.go`
- `garmin-sync/internal/recording/recorder.go` (nowy) — decyduje, kiedy pobrać
  trening; zależy od: `garmin-sync/internal/treadlink/client.go`,
  `garmin-sync/internal/recording/store.go`
- `garmin-sync/internal/recording/recorder_test.go` (nowy) — sprawdza decyzje
  o pobraniu; zależy od: `garmin-sync/internal/recording/recorder.go`
- `garmin-sync/cmd/server/main.go` — składa usługę z konfiguracji; zależy od:
  `garmin-sync/internal/recording/recorder.go`
- `garmin-sync/cmd/server/main_test.go` — sprawdza złożoną usługę; zależy od:
  `garmin-sync/cmd/server/main.go`
- `garmin-sync/deploy/garmin-sync.env.example` — pokazuje konfigurację usługi;
  zależy od: `garmin-sync/cmd/server/main.go`
- `README.md` — opisuje projekt użytkownikowi; zależy od:
  `garmin-sync/deploy/garmin-sync.env.example`
- `components/api_json/workout_status_json.c` (nowy) — buduje JSON stanu
  treningu; zależy od: `components/api_json/include/api_json.h`
- `components/api_json/api_json.c` — buduje JSON odpowiedzi API; ponad progiem:
  335 linii → podział: Task 3; zależy od:
  `components/api_json/include/api_json.h`
- `components/api_json/CMakeLists.txt` — wymienia źródła komponentu; zależy od:
  `components/api_json/workout_status_json.c`
- `components/api_json/include/api_json.h` — deklaruje funkcje JSON API; zależy
  od: brak
- `components/workout_service/workout_service.c` — prowadzi trening na
  urządzeniu; zależy od:
  `components/workout_service/include/workout_service.h`
- `components/workout_service/include/workout_service.h` — deklaruje usługę
  treningu; zależy od: brak
- `components/web_server/workout_api.c` — obsługuje HTTP treningu; zależy od:
  `components/api_json/include/api_json.h`,
  `components/workout_service/include/workout_service.h`
- `test/test_api_json/test_main.c` — sprawdza JSON API; ponad progiem: 688
  linii → jeden moduł: jeden plik Unity na komponent, zmiana dokłada tylko
  numer do istniejących przypadków; zależy od:
  `components/api_json/include/api_json.h`
- `test/test_workout_api/test_main.c` — sprawdza HTTP treningu; zależy od:
  `components/web_server/workout_api.c`

---

## Task 1: Skończony trening trafia na NAS

**Pliki:**

- Utwórz: `garmin-sync/internal/treadlink/client.go`
- Utwórz: `garmin-sync/internal/recording/store.go`
- Utwórz: `garmin-sync/internal/recording/recorder.go`
- Zmodyfikuj: `garmin-sync/cmd/server/main.go:28-66`
- Zmodyfikuj: `garmin-sync/deploy/garmin-sync.env.example`
- Zmodyfikuj: `README.md:193-256`
- Test: `garmin-sync/internal/treadlink/client_test.go`
- Test: `garmin-sync/internal/recording/store_test.go`
- Test: `garmin-sync/internal/recording/recorder_test.go`
- Test: `garmin-sync/cmd/server/main_test.go`

**Interfejsy:**

- Konsumuje: HTTP TreadLink. `GET /api/status` ma obiekt `workout` z polami
  `state` (`idle`, `armed`, `running`, `hr_lost`, `hr_high`, `stopped`,
  `finished`), `trace_rows` (liczba) i `id` (16 małych znaków szesnastkowych,
  `null` bez treningu, brak pola w starym firmware). `GET /api/workout/trace`
  zwraca CSV, `GET /api/log` i `GET /api/config` zwracają JSON.
- Produkuje, pakiet `treadlink`:
  - `type Client struct { HTTP *http.Client; BaseURL string }`
  - `type Workout struct { ID, State string; TraceRows int }`
  - `func (w Workout) IsOver() bool`
  - `func (c *Client) Workout(ctx context.Context) (Workout, error)`
  - `func (c *Client) Files(ctx context.Context) (map[string][]byte, error)`
  - `var ErrNoWorkoutID error` o treści
    `TreadLink gives no workout id, update its firmware`
- Produkuje, pakiet `recording`:
  - `type Store struct { Dir string }`
  - `func (s Store) Has(id string) (bool, error)`
  - `func (s Store) Save(at time.Time, id string, files map[string][]byte) error`
  - `type Recorder struct` z polami `TreadLink *treadlink.Client`, `Store Store`
    i `Now func() time.Time`
  - `func (r *Recorder) Check(ctx context.Context) (pending bool, err error)`
  - `func (r *Recorder) Run(ctx context.Context)`
- Produkuje, `cmd/server`: `func newRecorder(settings config) *recording.Recorder`,
  `nil` przy pustym adresie; pola `config`: `treadlinkURL`, `recordingsDir`.

**Wzorce:**

- `garmin-sync/internal/garmin/client.go` - klient HTTP z polem `HTTP`, limitem
  rozmiaru odpowiedzi i błędami z kontekstem
- `garmin-sync/internal/token/file.go` - zapis obok celu i `os.Rename`
- `garmin-sync/cmd/server/main_test.go` - `httptest.NewServer`, który odrzuca
  nieoczekiwane żądania

**Reguły stosowalne:**

- `test-naglowek` — każdy nowy plik testu zaczyna się od zakresu, sprzątania
  i komendy uruchomienia.
- `test-bash-stub-scisly` — podstawiony TreadLink odpowiada tylko na cztery
  ścieżki GET, a inne żądanie kończy test błędem.
- `testy-podlaczenie-kontrolera-do-modulu` — test `cmd/server` sprawdza zapis
  przez `newRecorder`, nie tylko sam pakiet.

**Tryb wykonania (rekomendacja):** subagent-per-task — zamknięty zakres w Go.

**Wykonawca (rekomendacja):** claude / standard — wzorce klienta i zapisu są
w repo.

- [ ] **Krok 1: Napisz failing test**

Plik `garmin-sync/internal/treadlink/client_test.go`, przypadki:

- `finished run` — `state` = `"idle"`, `trace_rows` = 482, `id` =
  `"00ab34cd56ef7890"`; wynik: `Workout` z tymi wartościami, `IsOver()` = true
- `over states` — `IsOver()` jest true dla `idle` i `stopped`, a false dla
  `armed`, `running`, `hr_lost`, `hr_high` i `finished`
- `no run since start` — `id` = `null`, `trace_rows` = 0; wynik: `ID` = `""`,
  bez błędu
- `old firmware` — bez pola `id`, `trace_rows` = 482; wynik: `ErrNoWorkoutID`
- `malformed id` — `id` = `"../../etc"`; wynik: błąd, który nie jest `ErrNoWorkoutID`
- `files` — wynik: dokładnie klucze `status.json`, `workout-trace.csv`,
  `log.json`, `config.json` z bajtami równymi odpowiedziom
- `failed file` — `/api/log` odpowiada 500; wynik: błąd zawierający `/api/log`
  i `500`
- `cut trace` — serwer zrywa połączenie w środku `/api/workout/trace`; wynik: błąd

Plik `garmin-sync/internal/recording/store_test.go`, przypadki:

- `save and find` — `Dir` jeszcze nie istnieje, test ustawia `time.Local` na
  stałą strefę UTC+1 i przywraca ją na końcu, `at` = 2026-12-30 17:05:12 UTC,
  `id` = `00ab34cd56ef7890`; wynik: katalog
  `2026-12-30T18-05-12_00ab34cd56ef7890` z podanymi plikami, `Has(id)` = true,
  `Has("ffffffffffffffff")` = false
- `missing directory` — `Has` na nieistniejącym `Dir`; wynik: false bez błędu
- `leftover of an interrupted save` — `Dir` ma ukryty katalog tymczasowy
  przerwanego zapisu tego samego `id`; wynik: `Has(id)` = false, a po `Save`
  true i zostaje tylko gotowy katalog
- `failed save leaves nothing` — nazwa pliku `brak/plik.json`; wynik: błąd,
  `Has(id)` = false, `Dir` pusty

Plik `garmin-sync/internal/recording/recorder_test.go`, przypadki `Check`:

- `finished run is saved once` — zakończony trening, dwa wywołania; wynik: jeden
  katalog, drugie wywołanie pyta tylko o `/api/status`, `pending` = false
- `restart` — nowy `Recorder` na tym samym `Dir`; wynik: nadal jeden katalog
- `next run` — po zapisie inne `id`, ta sama liczba wierszy; wynik: dwa katalogi
- `run in progress` — `state` = `running`, 100 wierszy; wynik: brak katalogu,
  brak żądań innych niż `/api/status`, `pending` = true
- `no run` — `idle`, `trace_rows` = 0, osobno dla `id` = `null` i dla `id` =
  `00ab34cd56ef7890` (start przerwany przed biegiem); wynik: brak katalogu,
  żądanie tylko do `/api/status`, `pending` = false
- `run started during download` — status przed pobraniem ma `idle`, a po nim
  `armed` z innym `id`; wynik: brak katalogu, `pending` = true, błąd
- `failed download` — `/api/workout/trace` odpowiada 500; wynik: błąd,
  `pending` = true, brak katalogu; po naprawie serwera następne `Check` zapisuje

Plik `garmin-sync/cmd/server/main_test.go`, przypadki w `TestServer`:

- `finished run reaches the recordings` — `newRecorder` z adresem podstawionego
  TreadLink i katalogiem z `t.TempDir()`; wynik: po `Check` jeden katalog
- `recording is off without an address` — `treadlinkURL` = `""`; wynik: `nil`
- w `configuration`: bez zmiennych `treadlinkURL` = `""`, a `recordingsDir` =
  `/data/workouts`; `TREADLINK_URL` = `http://tread.local/` daje
  `http://tread.local`; `TREADLINK_URL` = `tread.local` daje błąd
  `TREADLINK_URL is not an http address: "tread.local"`

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
go -C garmin-sync test -race ./...
```

Oczekiwany wynik: kod niezerowy, bo nie ma pakietów `treadlink` i `recording`.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- `Client` ogranicza każdą odpowiedź do 1 MiB, a dłuższa jest błędem, nie
  uciętym plikiem. Status inny niż 200 jest błędem ze ścieżką i kodem.
- `Workout` przyjmuje `id` tylko jako 16 małych znaków szesnastkowych, bo trafia
  ono do nazwy katalogu. `ErrNoWorkoutID` zwraca tylko przy `trace_rows` > 0.
- `Check` kolejno: stan, `Has`, `Files`, ponowny stan, `Save`. Zapisuje tylko
  wtedy, gdy oba stany są równe; inaczej pliki mogą pochodzić z dwóch treningów.
- Zakończony trening z `trace_rows` = 0 nie jest zapisywany ani oczekujący.
- Zapis rusza w stanie `idle` albo `stopped`: w `finished` przebieg jeszcze
  rośnie, dopóki pas jedzie.
- `pending` jest true, gdy trening trwa albo zakończony nie jest zapisany.
  Błąd pierwszego odczytu stanu daje `pending` = false.
- `Save` zapisuje pliki w ukrytym katalogu tymczasowym w `Dir`, synchronizuje je
  i zmienia nazwę na końcu, więc przerwany zapis nie wygląda na gotowy. Po
  błędzie usuwa katalog tymczasowy, a na początku usuwa resztki przerwanych
  zapisów. `Has` pomija katalogi ukryte. Prawa: katalogi 0700, pliki 0600.
- `recordingsDir` to zawsze `/data/workouts`, bez zmiennej środowiskowej.
- Data w nazwie to chwila zapisu w strefie procesu, czyli `at.Local()`.
- `Run` woła `Check` od razu, a potem co 10 min, aż skończy się `ctx`. Jedno
  sprawdzenie ma limit 30 s. Błąd i udany zapis wypisuje przez `log.Printf`.
- `main` uruchamia `Run` w gorutynie z kontekstem `terminated`, gdy
  `newRecorder` nie zwraca `nil`.
- `garmin-sync.env.example` dostaje na końcu:

```text
# Address of TreadLink in the home network, as seen from the NAS. After every
# workout the service saves its data to data/workouts/. Empty turns it off
TREADLINK_URL=
# Time zone of the dates in data/workouts/
TZ=Europe/Warsaw
```

- `README.md` dostaje przed `### Proxy` sekcję:

````markdown
### Saving workouts

TreadLink keeps the last workout only until a restart or the next start. The
service can save every workout to the NAS: set `TREADLINK_URL` in
`garmin-sync.env` to the fixed address of TreadLink, such as
`http://192.168.1.50`, and restart the service as above. An empty address turns
saving off.

Each finished workout gets its own directory in
`/volume2/docker/garmin-sync/data/workouts/`, named with the date of saving and
the workout id. It holds the workout trace (`workout-trace.csv`), the event log
(`log.json`), the status with the firmware version (`status.json`) and the
settings (`config.json`), without passwords. Nothing is deleted automatically.

The service asks TreadLink for its state every 10 minutes, and every minute
during a workout. Leave TreadLink powered for a minute after the run, or for 10
minutes when the workout was shorter than that. Wait as long before starting the
next workout: a new start erases the previous one from TreadLink.
````

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
test -z "$(gofmt -l garmin-sync)" &&
  go -C garmin-sync vet ./... &&
  go -C garmin-sync test -race ./...
```

Oczekiwany wynik: kod 0, przechodzą wszystkie przypadki z Kroku 1.

- [ ] **Krok 5: Commit**

```bash
git add garmin-sync README.md
git commit -m "tl-i3p: garmin-sync zapisuje skończony trening z TreadLink na NAS"
```

## Task 2: Rytm sprawdzania i odporność na błędy

**Pliki:**

- Zmodyfikuj: `garmin-sync/internal/recording/recorder.go`
- Test: `garmin-sync/internal/recording/recorder_test.go`

**Interfejsy:**

- Konsumuje: z `garmin-sync/internal/recording/recorder.go`
  `func (r *Recorder) Check(ctx context.Context) (pending bool, err error)`;
  `pending` jest true, gdy trening trwa albo zakończony nie jest zapisany,
  a false także przy błędzie pierwszego odczytu stanu.
- Produkuje: `func (r *Recorder) Run(ctx context.Context)` bez zmiany sygnatury.

**Wzorce:**

- `garmin-sync/internal/token/source.go` - pętla `Run` kończona kontekstem

**Reguły stosowalne:**

- `test-straznik-obie-strony` — test ograniczenia wpisów sprawdza wpis pominięty
  i wpis, który ma się pojawić.

**Tryb wykonania (rekomendacja):** subagent-per-task — jedna pętla i jej test.

**Wykonawca (rekomendacja):** claude / standard — pętla ma wzorzec w repo.

- [ ] **Krok 1: Napisz failing test**

Plik `garmin-sync/internal/recording/recorder_test.go`, przypadki `Run` w
`testing/synctest`, z TreadLink podstawionym jako `http.RoundTripper` (gniazda
sieciowe nie działają z czasem `synctest`); czasy liczone od startu `Run`:

- `quiet when idle` — `idle` bez wierszy; wynik: pytania o stan w 0, 10 i 20 min
- `every minute during a run` — w 0 min `idle`, od 5. min `running`, od 13. min
  `idle` z nowym `id`; wynik: pytania w 0, 10, 11, 12 i 13 min, zapis w 13. min,
  następne pytanie w 23. min
- `retry after a failed download` — zakończony trening, `/api/workout/trace`
  odpowiada 500 w 0. min, potem poprawnie; wynik: zapis w 1. min
- `lost connection during a run` — w 0. min `running`, potem błąd połączenia;
  wynik: pytania co minutę od 1. do 10. min, następne w 20. min
- `repeated error is logged once` — ten sam błąd w 0. i 10. min, inny w 20.;
  wynik: dwa wpisy w dzienniku
- `error is logged again after a success` — błąd w 0. min, poprawna odpowiedź
  w 10., ten sam błąd w 20.; wynik: dwa wpisy
- `stops with the context` — koniec `ctx` w 5. min; wynik: `Run` wraca, bez
  kolejnych pytań

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
go -C garmin-sync test -race ./internal/recording
```

Oczekiwany wynik: kod niezerowy, bo `Run` pyta zawsze co 10 min.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- Następne sprawdzenie jest za 1 min, gdy od ostatniego `pending` = true minęło
  mniej niż 10 min, inaczej za 10 min. Zapisany trening kasuje ten czas od razu.
- Odstęp liczy się od początku sprawdzenia, więc jego długość nie przesuwa rytmu.
- Błąd trafia do dziennika tylko wtedy, gdy jego tekst różni się od błędu
  z poprzedniego sprawdzenia; udane sprawdzenie czyści zapamiętany tekst.
- Błąd nigdy nie kończy `Run`.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
test -z "$(gofmt -l garmin-sync)" &&
  go -C garmin-sync vet ./... &&
  go -C garmin-sync test -race ./...
```

Oczekiwany wynik: kod 0, przechodzą wszystkie przypadki z Kroku 1.

- [ ] **Krok 5: Commit**

```bash
git add garmin-sync/internal/recording
git commit -m "tl-i3p: Częstsze sprawdzanie w trakcie treningu i ponawianie po błędzie"
```

## Task 3: TreadLink nadaje treningowi numer

**Pliki:**

- Utwórz: `components/api_json/workout_status_json.c`
- Zmodyfikuj: `components/api_json/api_json.c:7-11`
- Zmodyfikuj: `components/api_json/api_json.c:38-49`
- Zmodyfikuj: `components/api_json/api_json.c:111-172`
- Zmodyfikuj: `components/api_json/CMakeLists.txt`
- Zmodyfikuj: `components/api_json/include/api_json.h:38-41`
- Zmodyfikuj: `components/workout_service/workout_service.c:107-124`
- Zmodyfikuj: `components/workout_service/include/workout_service.h:16-27`
- Zmodyfikuj: `components/web_server/workout_api.c:100-106`
- Test: `test/test_api_json/test_main.c`
- Test: `test/test_workout_api/test_main.c`

**Interfejsy:**

- Konsumuje: z `components/workout_service/include/workout_service.h`
  `workout_service_start(const workout_plan_t *plan)`, które zwraca
  `workout_start_result_t`
- Produkuje:
  - `uint64_t workout_service_workout_id(void)` — numer treningu, którego
    przebieg jest w pamięci; 0 przed pierwszym startem
  - `api_json_workout` zwraca `cJSON *` i ma parametry
    `const workout_status_t *status, uint64_t workout_id, unsigned trace_rows`;
    pole `id` tuż po `state`: 16 małych znaków szesnastkowych z zerami
    wiodącymi, a `null` dla 0; `NULL` przy braku pamięci

**Wzorce:**

- `components/api_json/workout_plan_json.c` - osobny plik JSON treningu
  w komponencie `api_json`
- `components/workout_service/workout_service.c` - odczyt stanu pod `s_mutex`,
  jak `workout_service_trace_rows`

**Reguły stosowalne:**

- `test-naglowek` — nagłówki zmienianych testów zostają zgodne z ich zakresem.

**Tryb wykonania (rekomendacja):** subagent-per-task — osobna warstwa w C.

**Wykonawca (rekomendacja):** claude / standard — wzorce są w tych samych
plikach.

- [ ] **Krok 1: Podziel plik bez zmiany zachowania**

Do `workout_status_json.c` przenieś `api_json_workout`, `add_workout_fields`,
`add_idle_workout_fields`, `add_repeat_fields`, `add_next_step_fields`
i `add_null_next_step_fields`. `add_rounded` zostaje w `api_json.c`: jedyne
zaokrąglenie nowego pliku, `target_kmh` do 0,1, zapisz tam wprost. Dopisz plik
do `SRCS`.

```bash
pio test -e native -f test_api_json &&
  git add components/api_json &&
  git commit -m "refactor: tl-i3p: Status treningu w JSON w osobnym pliku (tl-t6a)"
```

Oczekiwany wynik: kod 0 bez zmian w testach.

- [ ] **Krok 2: Napisz failing test**

Plik `test/test_api_json/test_main.c`, przypadki:

- `test_status_keeps_panel_keys` — `workout_id` = 0; wynik: po
  `"state":"idle"` stoi `"id":null`
- `test_workout_without_target`, `test_workout_in_group_with_next_step`,
  `test_last_step_outside_group` — `workout_id` = `0x00ab34cd56ef7890`; wynik: po
  `"state":"running"` stoi `"id":"00ab34cd56ef7890"`
- `test_workout_with_target_rounds_to_one_decimal` — tylko nowy argument

Plik `test/test_workout_api/test_main.c`, przypadek:

- `test_status_holds_workout_id` — podstawione `workout_service_workout_id`
  zwraca `0xfedcba9876543210`; wynik: `workout_api_status_json()` ma `id` =
  `"fedcba9876543210"`

- [ ] **Krok 3: Uruchom, potwierdź fail**

```bash
pio test -e native -f test_api_json -f test_workout_api
```

Oczekiwany wynik: kod niezerowy, bo `api_json_workout` ma dwa argumenty.

- [ ] **Krok 4: Zaimplementuj minimalnie**

- Numer losuje `esp_fill_random` w `workout_service_start`, tylko po
  `WORKOUT_START_OK` i pod tym samym `s_mutex`, pod którym czyści się przebieg.
  Wylosowane 0 losuj ponownie.
- `workout_service_stop` i koniec treningu nie zmieniają numeru: opisuje on
  przebieg, który zostaje w pamięci.
- `workout_api_status_json` czyta numer po stanie, przed `trace_rows`.
- Uzupełnij komentarze pól w `api_json.h` i `workout_service.h`.

- [ ] **Krok 5: Uruchom, potwierdź pass**

```bash
pio test -e native && pio run
```

Oczekiwany wynik: kod 0, testy przechodzą, a firmware się buduje. Samego
losowania testy na komputerze nie obejmują, bo `workout_service.c` wymaga
urządzenia; sprawdzają je Kroki 1 i 3 sekcji `## Po wydaniu`.

- [ ] **Krok 6: Commit**

```bash
git add components test
git commit -m "tl-i3p: Losowy numer treningu w /api/status"
```

## Odstępstwa

- **Numer treningu z firmware** — ticket: „bez zmian w firmware” → plan:
  TreadLink nadaje treningowi losowy numer. Powód: decyzja użytkownika
  z 2026-12-30. Constraint: brak. Taski: 3.
- **Start następnego treningu przed sprawdzeniem** — ticket: każdy skończony
  trening się zapisuje → plan: trening przepada, gdy następny ruszy, zanim NAS
  go pobierze (do 1 min, a po treningu krótszym niż 10 min do 10 min). Powód:
  start czyści przebieg w pamięci TreadLink, a rytm sprawdzania wybrał
  użytkownik. Constraint: „Skończony trening zapisuje się raz, w osobnym
  katalogu z datą w data/, także gdy trwał krócej niż 10 min, a urządzenie nadal
  działa.” Taski: 1, 2.

## Po wydaniu

Numer treningu podaje dopiero nowy firmware, a adres TreadLink leży tylko
w konfiguracji na NAS.

### Krok 1: Wgrać firmware na TreadLink

**Oczekiwane:** `Running <wersja>`, a po starcie `id` = `null`

```bash
tools/flash/wifi.sh &&
  host="$(head -n 1 ~/.config/treadlink/host)" &&
  curl -fsS --max-time 10 "http://$host/api/status" |
  jq -e '.workout | has("id") and .id == null'
```

### Krok 2: Włączyć zapis na NAS

**Oczekiwane:** NAS odczytuje stan TreadLink, a dziennik ma wpis
`garmin-sync <wersja> listens on` z wersją wydaną w tym zadaniu

```bash
host="$(head -n 1 ~/.config/treadlink/host)" &&
  ip="$(getent ahostsv4 "$host" | awk 'NR == 1 { print $1 }')" &&
  test -n "$ip" &&
  ssh ds220 "curl -fsS --max-time 10 -o /dev/null http://$ip/api/status &&
    cd /volume2/docker/garmin-sync &&
    { grep -q '^TREADLINK_URL=' garmin-sync.env ||
      { echo; echo TREADLINK_URL=http://$ip; echo TZ=Europe/Warsaw;
      } >> garmin-sync.env; } &&
    grep -q '^TREADLINK_URL=http://$ip\$' garmin-sync.env &&
    /usr/local/bin/docker compose up -d && sleep 10 &&
    /usr/local/bin/docker logs --tail 20 garmin-sync"
```

### Krok 3: Sprawdzić zapis po następnym treningu

Człowiek kończy dowolny trening, zatrzymuje go w panelu i zostawia TreadLink pod
prądem na 10 minut, a potem robi to samo z drugim treningiem. Agent sprawdza na
`ds220` w `/volume2/docker/garmin-sync/data/workouts/`:

- jest po jednym nowym katalogu na trening, każdy z czterema plikami
- `status.json` ma to samo `id`, co nazwa katalogu, inne niż same zera
- numery obu treningów są różne
