# Strona próby na bieżni - plan implementacji (tl-eo6)

**Cel:** strona na telefonie prowadzi przez 9 punktów próby po wydaniu tl-no5,
sama ocenia wynik i zapisuje raport na laptopie.

**Architektura:** `trace_server.py` podaje stronę i przekazuje jej zapytania do
API TreadLinka. Strona co ok. 0,5 s czyta status i dziennik, dopisuje je do
listy zdarzeń z czasem, a czysta funkcja punktu liczy z tej listy instrukcję,
komendę do wysłania i werdykt. Raport powstaje z gotowych wyników.

**Stack:** Python 3.11 (biblioteka standardowa), JavaScript w przeglądarce bez
bibliotek, testy `unittest` i `node --test`.

**Spec:** brak — plan-only z ticketu tl-eo6

**Waga review:** solo — T1: nie (`make_server` bez zmian, `trace_server.py`
dostaje tylko opcjonalny argument); T1z: nie; T2: nie (nowe pliki zapisu, bez
zmiany istniejących danych)

## Global constraints

- strona w tools/tablet-probe/ (wzorem ftms-trace.html), która prowadzi przez 9
  punktów próby na bieżni z sekcji Po wydaniu planu tl-no5 i sama ocenia wynik
- strona serwowana przez trace_server.py z laptopa, otwierana na telefonie
- rozmawia z API TreadLinka (/api/status, /api/log, /api/control) przez trasę
  pośredniczącą w trace_server.py, bo firmware nie wystawia CORS i ma zostać bez
  zmian
- odpytuje status i dziennik co ok. 0,5 s i zapisuje je z czasem do pliku
- wykrywa sama wyłączenie/włączenie bieżni, start pasa, belt_stopped
- wysyła komendy (2,0 km/h w rozbiegu, 2,5 km/h, nachylenie 2%, Stop)
- mierzy czasy (włączenie→control granted, komenda→prędkość, Stop→pas stoi ≤ 6
  s)
- werdykt na punkt (wymagane wpisy dziennika, brak Treadmill rejected i
  Pominięto prędkość, stały dystans podczas postoju)
- raport końcowy z wycinkami dziennika
- Ręcznie zostaje: czynności na konsoli i dwie obserwacje (nietypowe zachowanie
  bieżni, wskazanie zegarka po Stop) wpisywane na stronie
- Kryteria: testy node strony na fałszywym API i test trasy pośredniczącej;
  próba tl-no5 da się przejść z telefonu od początku do raportu

## Odstępstwa

- **Odrzucone nachylenie z kodem 0x04** — ticket: brak wpisu
  `Treadmill rejected` → plan: wpis z komendą `03` i odpowiedzią `80 03 04` jest
  ostrzeżeniem, gdy status pokaże 2% w 10 s; każdy inny wpis oblewa punkt.
  Powód: bieżnia odpowiada tak także na udane nachylenie, a firmware ma zostać
  bez zmian; uzgodnione z sesją tl-no5. Constraint: brak. Taski: 3.
- **Odrzucenia w punktach 2, 3, 8 i 9** — ticket: brak wpisu
  `Treadmill rejected` → plan: w tych punktach wpis jest ostrzeżeniem. Powód:
  plan tl-no5 każe je tam najwyżej zanotować, a rozstrzyga odzyskane sterowanie,
  osiągnięta prędkość albo obserwacja. Constraint: brak. Taski: 2, 3, 5.
- **Chwila komendy 2,0 km/h** — plan tl-no5: w odliczaniu i w rozbiegu → plan:
  od razu po ruszeniu pasa. Powód: komendy wysłane w odliczaniu giną, a ticket
  mówi o rozbiegu. Constraint: brak. Taski: 3.
- **Dotknięcia telefonu** — ticket: ręcznie tylko czynności na konsoli i dwie
  obserwacje → plan: dotknięcie przycisku przy włączeniu, Stop i pauzie, a obok
  niego pomiar z pierwszego śladu w API. Powód: decyzja użytkownika; API nie
  podaje chwili naciśnięcia. Constraint: brak. Taski: 2, 4, 5.

## File Structure

- `tools/tablet-probe/treadlink_proxy.py` (nowy) — przekazuje dozwolone
  zapytanie do API TreadLinka; zależy od: brak
- `tools/tablet-probe/trace_server.py` — obsługuje zapytania HTTP telefonu;
  zależy od: `tools/tablet-probe/treadlink_proxy.py`
- `tools/tablet-probe/treadlink_proxy_test.py` (nowy) — testuje trasę
  pośredniczącą przez HTTP; zależy od: `tools/tablet-probe/trace_server.py`
- `tools/tablet-probe/trial-steps.js` (nowy) — ocenia punkty próby na podstawie
  zapisanych zdarzeń; zależy od: brak
- `tools/tablet_probe_trial_steps.test.mjs` (nowy) — testuje ocenę punktów
  próby; zależy od: `tools/tablet-probe/trial-steps.js`
- `tools/tablet-probe/trial-report.js` (nowy) — układa tekst raportu z wyników;
  zależy od: brak
- `tools/tablet_probe_trial_report.test.mjs` (nowy) — testuje tekst raportu;
  zależy od: `tools/tablet-probe/trial-report.js`
- `tools/tablet-probe/treadlink-trial.html` (nowy) — prowadzi użytkownika przez
  próbę; zależy od: `tools/tablet-probe/trial-steps.js`,
  `tools/tablet-probe/trial-report.js`, `tools/tablet-probe/trace_server.py`
- `tools/tablet_probe_trial_page.test.mjs` (nowy) — testuje stronę na fałszywym
  API; zależy od: `tools/tablet-probe/treadlink-trial.html`
- `.github/workflows/build.yml` — uruchamia testy w CI; zależy od:
  `tools/tablet-probe/treadlink_proxy_test.py`,
  `tools/tablet_probe_trial_steps.test.mjs`,
  `tools/tablet_probe_trial_page.test.mjs`,
  `tools/tablet_probe_trial_report.test.mjs`
- `.aby/settings.json` — ustawia lokalną bramkę testów; zależy od:
  `tools/tablet-probe/treadlink_proxy_test.py`,
  `tools/tablet_probe_trial_steps.test.mjs`,
  `tools/tablet_probe_trial_page.test.mjs`,
  `tools/tablet_probe_trial_report.test.mjs`
- `README.md` — opisuje uruchomienie próby; zależy od:
  `tools/tablet-probe/trace_server.py`,
  `tools/tablet-probe/treadlink-trial.html`

---

## Task 1: Strona pokazuje wynik punktu 1 przez pośrednika

**Pliki:**

- Utwórz: `tools/tablet-probe/treadlink_proxy.py`
- Utwórz: `tools/tablet-probe/trial-steps.js`
- Utwórz: `tools/tablet-probe/treadlink-trial.html`
- Zmodyfikuj: `tools/tablet-probe/trace_server.py:1-119`
- Zmodyfikuj: `.github/workflows/build.yml:27`
- Zmodyfikuj: `.aby/settings.json:41`
- Test: `tools/tablet-probe/treadlink_proxy_test.py`
- Test: `tools/tablet_probe_trial_steps.test.mjs`
- Test: `tools/tablet_probe_trial_page.test.mjs`

**Interfejsy:**

- Konsumuje: `make_server(out_dir, tablet, port)`, `Handler.read_body()` (`None`
  przy niepełnej treści) z `tools/tablet-probe/trace_server.py`;
  `POST /log/<sesja>` dopisuje treść do `ftms-trace-<sesja>.txt`.
- Produkuje w `treadlink_proxy.py`:
  - `ProxyRequest = namedtuple("ProxyRequest", "method path body")` i
    `ProxyReply = namedtuple("ProxyReply", "status body")`, oba `body` to
    `bytes`;
  - `is_allowed(method, path) -> bool`;
  - `forward(treadlink, request) -> ProxyReply`; `treadlink` to `host` albo
    `host:port`; brak odpowiedzi to wyjątek `TreadLinkUnreachable` z tekstem
    `TreadLink (<treadlink>) nie odpowiada na <METHOD> <path>: <przyczyna>`.
- Produkuje w `trace_server.py`: atrybut serwera `treadlink`, który
  `make_server` ustawia na `"tread.local"`, a test i `main` mogą zmienić, oraz
  wywołanie `trace_server.py <output-dir> <tablet-ip> [port] [treadlink-host]`.
- Produkuje w `trial-steps.js`: tablicę `TRIAL_STEPS` obiektów
  `{id, title, evaluate(events, now)}`, dostępną jako globalna w stronie i przez
  `module.exports` w testach.
- Zdarzenia (`at` i `now` w ms z `performance.now()`):
  - `{at, kind: 'status', status}` — ciało `/api/status`, `at` z chwili jego
    odebrania;
  - `{at, kind: 'log', id, level, text}` — wpis dziennika, `at` z chwili
    odebrania dziennika;
  - `{at, kind: 'log_break'}` — dziennik stracił ciągłość: restart TreadLinka
    albo nadpisane wpisy;
  - `{at, kind: 'unreachable', error}` — nieudane odpytanie.
- Ocena zwracana przez `evaluate`:
  `{instruction, verdict, reasons, warnings, measures}`; `verdict` to
  `'pending' | 'ok' | 'error' | 'note'`, trzy ostatnie pola to tablice tekstów
  (puste, gdy nic nie ma).
- Strona: globalne funkcje `poll()` (jedno odpytanie, zwraca Promise) i `tick()`
  (ocena i odświeżenie widoku) oraz elementy o id `state`, `instruction`,
  `steps`.

**Wzorce:**

- `tools/tablet-probe/ftms-trace.html` - układ strony, styl kroków, nazwa sesji,
  kolejka `pending` i `flush()`; tu zapis czeka na potwierdzenie.
- `tools/tablet-probe/ftms-parse.js` - skrypt wspólny dla strony i `require`.
- `tools/tablet-probe/trace_server_test.py` - test serwera przez prawdziwe HTTP
  na wolnym porcie.
- `tools/tablet_probe_pages.test.mjs` - ładowanie skryptów strony do `vm` z
  atrapą DOM.

**Reguły stosowalne:**

- `modul-odczyt-decyzja-render` — `trial-steps.js` nie woła `fetch`, zegara ani
  DOM; odczyt i widok są w stronie.
- `jedna-odpowiedzialnosc` — wywołanie TreadLinka jest w `treadlink_proxy.py`,
  serwer tylko je podłącza.
- `bledy-zewnetrzne-api` — brak odpowiedzi TreadLinka daje własny błąd z nazwą
  operacji, nie wyjątek `http.client`.
- `pokayoke-walidacja-wejscia` — trasa i długość treści są sprawdzone przed
  wysłaniem do TreadLinka.
- `test-straznik-obie-strony` — test trasy sprawdza przepuszczone i odrzucone
  zapytania.
- `test-bash-stub-scisly` — fałszywe API odpowiada tylko na oczekiwane ścieżki.
- `test-naglowek` — nagłówek każdego pliku testu podaje zakres, komendę i
  sprzątanie.

**Tryb wykonania (rekomendacja):** subagent-per-task — osobny, zamknięty wynik z
trzema plikami testów.

**Wykonawca (rekomendacja):** claude / standard — kod według przypadków, wzorce
są w repo.

- [ ] **Krok 1: Napisz failing testy**

Najpierw sama przeróbka, bez nowego zachowania: z `Handler.refusal()` wydziel
sprawdzenie adresu i sprawdzenie długości z limitem w parametrze.
`python3 tools/tablet-probe/trace_server_test.py` ma dać kod 0 przed nią i po
niej.

Plik `tools/tablet-probe/treadlink_proxy_test.py`. Fałszywy TreadLink to osobny
serwer HTTP na wolnym porcie, który zapisuje metodę, ścieżkę i treść każdego
zapytania. Odpowiada tylko na zapytania zaprogramowane w teście; inne dostaje
599 i oblewa test w `tearDown`. Adres telefonu `127.0.0.1`, inny klient
`127.0.0.2`.

- `test_status_answer_reaches_the_phone` — `GET /api/status`, TreadLink
  odpowiada 200 i `{"version":"0.1.32"}`; wynik: 200, ta sama treść,
  `Content-Type: application/json`.
- `test_log_query_is_forwarded` — `GET /api/log?after=12`; TreadLink dostaje
  dokładnie `/api/log?after=12`.
- `test_control_body_is_forwarded` — `POST /api/control` z
  `{"action":"set_speed","speed_kmh":2}`; TreadLink dostaje te same bajty,
  telefon 200.
- `test_control_conflict_keeps_its_status_and_body` — `POST /api/control` z
  `{"action":"stop"}`, TreadLink odpowiada 409 i `{"error":"no_control"}`;
  wynik: 409 i ta sama treść, a TreadLink dostał tę ścieżkę i treść.
- `test_other_client_cannot_reach_treadlink` — `GET /api/status` i
  `POST /api/control` z `127.0.0.2`; wynik: 403, TreadLink nie dostał nic.
- `test_other_api_paths_are_not_forwarded` — `GET /api/config`,
  `GET /api/log?after=x`, `POST /api/ota`, `GET /api/control`; wynik: 404,
  TreadLink nie dostał nic.
- `test_control_body_of_127_bytes_passes_and_128_is_refused` — treść to
  `{"action":"stop"}` dopełnione spacjami, TreadLink odpowiada 200 i
  `{"status":"ok"}`; wynik: 200, potem 413; TreadLink dostał tylko pierwszą.
- `test_control_without_length_is_refused` — wynik: 411.
- `test_short_control_body_is_not_forwarded` — `Content-Length: 40`, 10 bajtów i
  zamknięcie strony wysyłającej; wynik: 400, TreadLink nie dostał nic.
- `test_silent_treadlink_gives_502_with_a_reason` — port, na którym nic nie
  słucha; wynik: 502 i JSON z `error` równym `treadlink_unreachable` oraz `msg`
  zaczynającym się od
  `TreadLink (127.0.0.1:<port>) nie odpowiada na GET /api/status:`.
- `test_control_passes_while_all_trace_writes_are_taken` — 4 niedokończone
  `POST /log/s1`, potem `POST /api/control`; wynik: 200.
- `test_command_line_takes_the_treadlink_address` — podproces
  `trace_server.py <katalog> 127.0.0.1 <wolny port> 127.0.0.1:<port TreadLinka>`;
  wynik: `GET /api/status` trafia do fałszywego TreadLinka; `tearDown` kończy
  podproces.
- `test_default_treadlink_address` — `make_server` bez zmiany atrybutu; wynik:
  `treadlink` równe `tread.local`.
- `test_pages_are_still_served` — `GET /ftms-trace.html` z `127.0.0.2`;
  wynik: 200.

Plik `tools/tablet_probe_trial_steps.test.mjs`, punkt 1. Status bazowy testów:
`treadmill_connected: true`, `has_control: true`, `belt_stopped: false`,
`speed_kmh: 0`, `distance_m: 0`, `elapsed_s: 0`, `incline_pct: 0`,
`garmin_connected: false`, `version: '0.1.32'`.

- `point 1 waits for the treadmill` — status z `treadmill_connected: false`;
  wynik: `pending`, instrukcja `Połącz TreadLink z bieżnią z panelu.`
- `point 1 waits for control` — status z `has_control: false`; wynik: `pending`,
  instrukcja `Bieżnia połączona, czekam na sterowanie.`
- `point 1 passes with control and belt state` — status bazowy; wynik: `ok`,
  `measures` równe `['Firmware 0.1.32']`.
- `point 1 fails on firmware without belt state` — status bez `belt_stopped`,
  `version: '0.1.23-g1926be3'`; wynik: `error`, powód
  `Firmware 0.1.23-g1926be3 nie podaje stanu pasa: wgraj 0.1.32 albo nowszy.`
- `point 1 without any status is pending` — pusta lista zdarzeń; wynik:
  `pending`, instrukcja `Czekam na odpowiedź TreadLinka.`

Plik `tools/tablet_probe_trial_page.test.mjs`. Fałszywe API odpowiada tylko na
`/api/status`, `/api/log?after=<n>` i `/api/control`, a `POST /log/<sesja>` daje
204; zegar strony (`performance.now`) i odpalanie `setTimeout` ustawia test.
Test ładuje skrypty wskazane przez `<script src>` strony, w kolejności z HTML.

- `point 1 turns green on a connected treadmill` — status bazowy, pusty
  dziennik, `await poll()`; wynik: wiersz punktu 1 zawiera `ZALICZONY`.
- `lost connection is shown` — `/api/status` odpowiada 502 z `msg` równym
  `TreadLink (tread.local) nie odpowiada`; wynik: `state` zawiera ten tekst.
- `status and log entries are recorded with time` — dziennik z wpisem
  `{id: 7, level: 'I', text: 'Treadmill connected'}`; wynik: po `poll()` i
  `flush()` ścieżka pasuje do `/log/tl-no5-<data>`, a treść ma wiersz ze
  statusem i wiersz z `Treadmill connected`.
- `a log entry is taken once` — dwa odpytania, ten sam wpis o id 7; wynik: w
  zapisie jeden wiersz z tym tekstem, a drugie zapytanie to `/api/log?after=6`.
- `an empty answer breaks the log` — pierwsze odpytanie daje wpisy o id 6 i 7, a
  drugie (`after=6`) pustą listę, potem `after=0` daje
  `{id: 1, level: 'I', text: 'TreadLink starting'}`; wynik: w zapisie zdarzenie
  `log_break` i po nim `TreadLink starting`.
- `other text under the same id breaks the log` — drugie odpytanie (`after=6`)
  daje pod id 7 tekst `TreadLink ready`; wynik: zapytanie `after=0` i zdarzenie
  `log_break`.
- `an empty log from the start is not a break` — dwa odpytania z pustym
  dziennikiem; wynik: oba pytają `after=0`, brak `log_break`.
- `skipped entries break the log` — drugie odpytanie (`after=6`) daje wpisy od
  id 60; wynik: zdarzenie `log_break`, a po nim te wpisy, każdy raz.
- `status keeps its own time` — status odebrany w 5800 ms, dziennik w 6300 ms;
  wynik: w zapisie status ma `at` 5800, a wpis 6300.
- `the recording is sent every second` — zegary strony ruszają bez wywołania
  `flush()` z testu; wynik: `POST` na sesję próby, a wiersz zaczyna się od `at`
  w pełnych ms.
- `a refused recording is kept and shown` — pierwszy zapis dostaje 503, drugi
  204; `state` zawiera `Zapis przebiegu nie działa: HTTP 503`, a drugi `POST` ma
  te same wiersze i czyści komunikat.
- `leaving the page sends what is not confirmed` — jeden wiersz w kolejce i
  `pagehide`; wynik: `sendBeacon` na sesję próby z tym wierszem. Raz zwraca
  `true`, raz `false`; po powrocie wiersz idzie też następnym `POST`.
- `screen lock is requested again after return` — `navigator.wakeLock` jest;
  wynik: jedno żądanie na starcie, drugie po `visibilitychange` na widoczną.
- `missing screen lock is shown` — raz bez `navigator.wakeLock`, raz z odmową;
  wynik: strona pokazuje `Nie wygaszaj ekranu: uśpiona strona nie mierzy.`

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
python3 tools/tablet-probe/treadlink_proxy_test.py
```

Oczekiwany wynik: kod niezerowy, bo serwer nie zna tras `/api/`.

```bash
node --test tools/tablet_probe_trial_steps.test.mjs
node --test tools/tablet_probe_trial_page.test.mjs
```

Oczekiwany wynik: kod niezerowy, bo nie ma `trial-steps.js` ani
`treadlink-trial.html`.

- [ ] **Krok 3: Zaimplementuj minimalnie**

Pośrednik i serwer:

- Dozwolone są dokładnie: `GET /api/status`, `GET /api/log`,
  `GET /api/log?after=<1-10 cyfr>`, `POST /api/control`.
- `forward` otwiera nowe połączenie na zapytanie, limit czasu 3 s, i nie
  ponawia: powtórzona komenda mogłaby cofnąć późniejszą.
- `GET` spod `/api/` obsługuje pośrednik, pozostałe ścieżki jak dotąd pliki
  stron. Kolejność odmów: 403 (adres), 404 (trasa), 411, 413.
- Trasy `/api/` używają obu metod wydzielonych w Kroku 1, nie `refusal()`, która
  zna tylko `/log/`. Niepełna treść komendy daje 400 i nie idzie do TreadLinka.
- `POST /api/control` nie zajmuje miejsca zapisu `free_writes`: Stop nie może
  dostać 503. Limit 127 bajtów to bufor `handler_control` w firmware.
- Docstring `trace_server.py` podaje czwarty argument.

Strona:

- Skrypt `trial-steps.js` w `<script src>`, reszta w skrypcie strony.
- Odpytanie czyta najpierw status, potem dziennik, i dopisuje oba naraz, po
  odebraniu dziennika: ocena nigdy nie widzi skutku komendy bez wpisów, które go
  poprzedziły. Nieudany dowolny z odczytów dopisuje samo `unreachable`.
- Lista jest uporządkowana po `at`, a przy równych `at` po kolejności dopisania;
  zdarzenie z wcześniejszym `at` trafia na swoje miejsce. Ocena najpierw szuka w
  całej liście punktu wpisów, które oblewają, a dopiero potem daje `ok`; wynik
  utrwala się tylko po dopisaniu całego odpytania albo jego błędu, a od razu
  jedynie po STOP. `tick()` w trakcie odpytania odświeża widok i wysyła należną
  komendę, ale nie zamyka punktu.
- Następne odpytanie rusza 500 ms po końcu poprzedniego. `tick()` idzie po
  każdym odpytaniu i co 250 ms.
- Dziennik: zapytanie `after=<ostatnie id - 1>`, więc odpowiedź zaczyna się od
  ostatniego znanego wpisu; bez znanego wpisu `after=0`, a pusta odpowiedź nic
  wtedy nie znaczy. Gdy strona zna ostatni wpis, pusta odpowiedź, inny tekst pod
  ostatnim id albo pierwszy wpis z większym id to utrata ciągłości: dopisz
  `log_break`, zapytaj `after=0` i weź wszystkie wpisy. Restartu od nadpisania
  API nie rozróżnia, a w obu razach brakuje wpisów do oceny.
- Wpisy z pierwszego odczytu dziennika po otwarciu strony idą tylko do zapisu,
  nie do zdarzeń punktu: powstały przed próbą.
- Odpytanie należy w całości do punktu bieżącego w chwili dopisania, także to,
  które dało jego wynik; następny punkt zaczyna się zaraz po nim, bez jego
  zdarzeń. Bieżący punkt to pierwszy bez wyniku; `ok` i `note` zapisują wynik i
  od razu przechodzą dalej, `error` zapisuje wynik i zatrzymuje się na punkcie.
- Wiersz punktu pokazuje numer, tytuł i `ZALICZONY`, `OBLANY`, `ZANOTOWANY` albo
  `TERAZ`; tytuł punktu 1 to `Firmware i połączenie`.
- `state` podaje `treadmill_connected`, prędkość, dystans i `pas stoi` z
  ostatniego statusu, a pod nimi komunikaty, każdy w swoim wierszu, naraz. Błąd
  odpytania znika po następnym udanym, a błąd zapisu przebiegu po 204.
- Sesja zapisu to `tl-no5-` i czas ISO z myślnikami zamiast `:` i `.`. Każde
  zdarzenie, także z późniejszych tasków, i każdy wynik punktu to wiersz: `at` w
  pełnych ms, godzina, rodzaj, JSON.
- `flush()` idzie co 1 s: jeden `fetch` naraz, najwyżej 500 wierszy, a wiersze
  schodzą z kolejki dopiero po 204. Błąd zostawia je na następny raz i pokazuje
  się w `state`. Przy `pagehide` niepotwierdzone wiersze wysyła `sendBeacon` i
  zostają w kolejce, bo strona może wrócić; powtórzone wiersze są dopuszczalne.
  Zapis po zamknięciu strony nie jest gwarantowany: gdy serwer albo przeglądarka
  go odrzuci, ginie najwyżej to, czego nie potwierdził ostatni cykl.
- Blokada wygaszania: `navigator.wakeLock.request('screen')` przy starcie i po
  powrocie na stronę; gdy jej brak albo odmówi, strona pokazuje
  `Nie wygaszaj ekranu: uśpiona strona nie mierzy.`

Testy w CI i bramce to komendy łączone przez `&&` w jednej linii. W
`.github/workflows/build.yml:27` po
`python3 tools/tablet-probe/trace_server_test.py` wstaw kolejno:

- `python3 tools/tablet-probe/treadlink_proxy_test.py`
- `node --test tools/tablet_probe_trial_steps.test.mjs`
- `node --test tools/tablet_probe_trial_page.test.mjs`

W `gates.check` (`.aby/settings.json:41`) po
`python3 tools/panel_bundle_test.py` wstaw kolejno:

- `python3 tools/tablet-probe/trace_server_test.py`
- `python3 tools/tablet-probe/treadlink_proxy_test.py`
- `node --test tools/tablet_probe_pages.test.mjs`
- `node --test tools/tablet_probe_parse.test.mjs`
- `node --test tools/tablet_probe_trial_steps.test.mjs`
- `node --test tools/tablet_probe_trial_page.test.mjs`

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
python3 tools/tablet-probe/treadlink_proxy_test.py &&
  python3 tools/tablet-probe/trace_server_test.py &&
  node --test tools/tablet_probe_trial_steps.test.mjs &&
  node --test tools/tablet_probe_trial_page.test.mjs &&
  node --test tools/tablet_probe_pages.test.mjs &&
  python3 -m json.tool .aby/settings.json /dev/null
```

Oczekiwany wynik: kod 0, przechodzą przypadki z Kroku 1 i dotychczasowe testy
sondy.

- [ ] **Krok 5: Commit**

```bash
git add tools/tablet-probe .github/workflows/build.yml .aby/settings.json
git add tools/tablet_probe_trial_steps.test.mjs
git add tools/tablet_probe_trial_page.test.mjs
git commit -m "tl-eo6: strona próby pokazuje wynik punktu 1 przez pośrednika"
```

## Task 2: Punkt 2 mierzy powrót sterowania po włączeniu bieżni

**Pliki:**

- Zmodyfikuj: `tools/tablet-probe/trial-steps.js`
- Zmodyfikuj: `tools/tablet-probe/treadlink-trial.html`
- Test: `tools/tablet_probe_trial_steps.test.mjs`
- Test: `tools/tablet_probe_trial_page.test.mjs`

**Interfejsy:**

- Konsumuje: `TRIAL_STEPS`, zdarzenia `status`, `log`, `unreachable`,
  `log_break` i ocenę `{instruction, verdict, reasons, warnings, measures}` z
  `trial-steps.js`; `poll()` i `tick()` strony.
- Produkuje dwa zdarzenia: `{at, kind: 'tap', name}` i
  `{at, kind: 'answer', text}`.
- Produkuje opcjonalne pole oceny `excerpt: {since, from, to}`: wycinek
  dziennika do raportu, `since` to nazwa początku, `from` i `to` są w ms, oba
  włącznie; `to` równe `Infinity` to koniec razem z wynikiem punktu. Punkt 2
  daje `since` równe `pierwszego połączenia`, od pierwszego połączenia do
  sterowania.
- Produkuje dwa opcjonalne pola oceny: `tap: {name, label}` (strona pokazuje
  przycisk) i `question: string` (strona pokazuje pole tekstowe). Brak pola
  chowa element.
- Strona: elementy o id `tap`, `question`, `answer`, `send-answer`.

**Wzorce:**

- `tools/tablet-probe/trial-steps.js` - punkt 1: ocena liczona od nowa z całej
  listy zdarzeń, bez własnego stanu.
- `components/ftms_cp/ftms_cp.c` - dokładne teksty wpisów dziennika.

**Reguły stosowalne:**

- `nazwy-wg-obserwacji` — czas z dziennika nazywa się „od pierwszego
  połączenia”, nie „od włączenia”.
- `tdd-oczekiwane-literalem` — teksty wpisów i czasy w testach są literałami.
- `funkcja-krotka` — fazy punktu to osobne nazwane funkcje.

**Tryb wykonania (rekomendacja):** subagent-per-task — osobny punkt próby z
własnymi testami.

**Wykonawca (rekomendacja):** claude / standard — kod według przypadków i wzorca
punktu 1.

- [ ] **Krok 1: Napisz failing testy**

Plik `tools/tablet_probe_trial_steps.test.mjs`, punkt 2, tytuł
`Włączenie bieżni`. Przebieg wzorcowy (sekundy): 0 status bazowy; 5 wpis
`Treadmill disconnected` i status z `treadmill_connected: false`; 16 dotknięcie
`power_on`; 20 `Treadmill connected`; 21
`Treadmill in self-test (speed range 0), reconnecting`; 24
`Treadmill disconnected`; 26 `Treadmill connected`; 27
`Treadmill max speed 1600`; 28 `Treadmill control granted [80 00 01]`.

- `asks to switch the treadmill off` — do 0 s; instrukcja
  `Wyłącz bieżnię wyłącznikiem.`
- `counts down 10 s after the treadmill went off` — zdarzenia do 5 s, `now` 8 s;
  instrukcja `Poczekaj z włączeniem jeszcze 7 s.`, brak pola `tap`.
- `offers the power-on tap after the countdown` — zdarzenia do 5 s, `now` 15 s;
  instrukcja `Włącz bieżnię i w tej samej chwili dotknij przycisku.`, `tap`
  równe `{name: 'power_on', label: 'Włączam'}`.
- `a device that goes dark with the treadmill is guided on` — same `unreachable`
  od 5 s co 0,5 s; `now` 6,9 s: `Wyłącz bieżnię wyłącznikiem.`; `now` 8 s:
  `Poczekaj z włączeniem jeszcze 7 s.`; `now` 15 s: `tap` `power_on`; dotknięcie
  w 16 s, w 20 s `log_break`, potem wpisy przebiegu wzorcowego od 20 s i
  odpowiedź; wynik: `ok`, pierwszy pomiar
  `Od dotknięcia „Włączam” do sterowania: 12,0 s`.
- `a short network gap is not a switch-off` — `unreachable` od 5 do 8 s, w 8,5 s
  status z `treadmill_connected: true` bez `log_break`; wynik: `pending`,
  instrukcja `Wyłącz bieżnię wyłącznikiem.`
- `a status read just before the switch-off is not a return` — status z
  `treadmill_connected: true` w 5,0 s i z tego samego odpytania wpis
  `Treadmill disconnected` w 5,1 s, w 5,6 s kolejny status `true`, w 6,1 s
  `false`; `now` 8 s; wynik: `pending`, instrukcja
  `Poczekaj z włączeniem jeszcze 8 s.`
- `a status that returns too early fails` — `treadmill_connected: false` w 5 s,
  `true` w 9 s, bez wpisów; wynik: `error`, powód
  `Bieżnia połączyła się 4,0 s po wyłączeniu, potrzeba 10 s.`
- `a log break without lost connection fails` — `log_break` w 5 s bez
  `unreachable`, status dalej `treadmill_connected: true`; wynik: `error`, powód
  `Dziennik stracił ciągłość: TreadLink mógł się uruchomić ponownie.`
- `a log break after a lost connection counts as switched off` — `unreachable` w
  5 s, `log_break` w 7 s, bez `Treadmill disconnected`; `now` 8 s; instrukcja
  `Poczekaj z włączeniem jeszcze 7 s.` i ostrzeżenie
  `Dziennik stracił ciągłość: TreadLink mógł się uruchomić ponownie.`
- `switching on too early fails` — `Treadmill connected` w 14,9 s; wynik:
  `error`, powód `Bieżnia połączyła się 9,9 s po wyłączeniu, potrzeba 10 s.`
- `switching on after exactly 10 s is accepted` — `Treadmill connected` w 15 s;
  wynik: `pending`.
- `asks about the behaviour once control is back` — przebieg wzorcowy; wynik:
  `pending`, `question` równe `Czy bieżnia zachowywała się inaczej niż zwykle?`
- `passes with both times and the answer` — przebieg i odpowiedź `nie` w 40 s;
  wynik: `ok`, `measures` równe
  `['Od dotknięcia „Włączam” do sterowania: 12,0 s', 'Od pierwszego połączenia
  do sterowania: 8,0 s', 'Obserwacja: nie']`.
- `an empty answer in point 2 is noted` — przebieg i pusta odpowiedź; wynik:
  `ok`, ostatni pomiar `Obserwacja: bez uwag`.
- `point 2 excerpt runs from the connection to control` — przebieg wzorcowy;
  `excerpt` równe `{since: 'pierwszego połączenia', from: 20000, to: 28000}`.
- `without the tap reports only the observed time` — przebieg bez dotknięcia;
  `measures` zaczynają się od `Bez dotknięcia „Włączam”` i
  `Od pierwszego połączenia do sterowania: 8,0 s`.
- `control granted after several attempts counts` — ostatni wpis
  `Treadmill control granted after 2 attempts [80 00 01]`; wynik po odpowiedzi:
  `ok`.
- `point 2 keeps a rejection as a warning` — przebieg z wpisem
  `Treadmill rejected [00]: [80 00 05]` w 27,5 s i odpowiedź; wynik: `ok`,
  ostrzeżenie to ten wpis.
- `fails without the self-test entry` — przebieg bez wpisu z 21 s; wynik po
  odpowiedzi: `error`, powód
  `Brak wpisu: Treadmill in self-test (speed range 0), reconnecting`.
- `fails without the speed range entry` — bez wpisu z 27 s; powód
  `Brak wpisu: Treadmill max speed 1600`.
- `entries in the wrong order fail` — `Treadmill max speed 1600` tylko w 20,5 s,
  przed autotestem; powód jak wyżej.
- `fails when control does not come back` — zdarzenia do 21 s, `now` 197 s;
  wynik: `error`, powód `Brak sterowania 180 s po włączeniu.`

Plik `tools/tablet_probe_trial_page.test.mjs`:

- `tap and answer reach point 2` — fałszywe API odtwarza przebieg wzorcowy,
  `getElementById('tap').onclick()` w 16 s, tekst `nie` i
  `getElementById('send-answer').onclick()`; wynik: wiersz punktu 2 zawiera
  `ZALICZONY`.

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
node --test tools/tablet_probe_trial_steps.test.mjs
node --test tools/tablet_probe_trial_page.test.mjs
```

Oczekiwany wynik: kod niezerowy, bo `TRIAL_STEPS` nie ma punktu 2.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- Wyłączenie to pierwsze z trzech: status z `treadmill_connected: false`, wpis
  `Treadmill disconnected`, zdarzenie `log_break` tuż po `unreachable`, z chwilą
  pierwszego z tych `unreachable`: TreadLink zasilany z bieżni gaśnie razem z
  nią. Dopóki łączności brak, wyłączeniem jest już ciąg `unreachable` trwający 2
  s, liczony od pierwszego; gdy wróci bez `log_break` i ze statusem
  `treadmill_connected: true`, była to przerwa sieci, a odliczanie i dotknięcie
  z niej przepadają. `log_break` bez `unreachable` oblewa punkt, bo mógł zgubić
  wymagane wpisy. Odliczanie zaokrągla resztę sekund w górę.
- Połączenie po wyłączeniu to wpis `Treadmill connected` albo status z
  `treadmill_connected: true` po statusie z `false`; status `true` bez
  wcześniejszego `false` go nie dowodzi. Połączenie przed upływem 10 s od
  wyłączenia oblewa punkt. Dotknięcie `power_on` liczy się tylko po odliczaniu,
  a wpisy tylko od pierwszego połączenia po nim.
- Pierwsze połączenie, autotest, zakres i sterowanie szukane są po wyłączeniu, a
  trzy ostatnie w tej kolejności. Sterowanie to wpis `Treadmill control granted`
  z opcjonalnym `after <n> attempts` i odpowiedzią `[80 00 01]`.
- Limit 180 s liczy się od dotknięcia, a bez niego od końca odliczania 10 s.
- Pytanie pada po ustaleniu wyniku maszynowego, także przy brakującym wpisie;
  przy przekroczonym limicie werdykt jest od razu. Pusta odpowiedź zapisuje się
  jako `bez uwag`.
- Czasy: sekundy z jednym miejscem po przecinku i przecinkiem dziesiętnym.
- Strona czyści pole odpowiedzi po wysłaniu.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
node --test tools/tablet_probe_trial_steps.test.mjs &&
  node --test tools/tablet_probe_trial_page.test.mjs
```

Oczekiwany wynik: kod 0, przechodzą przypadki obu punktów.

- [ ] **Krok 5: Commit**

```bash
git add tools/tablet-probe
git add tools/tablet_probe_trial_steps.test.mjs
git add tools/tablet_probe_trial_page.test.mjs
git commit -m "tl-eo6: punkt 2 mierzy powrót sterowania po włączeniu bieżni"
```

## Task 3: Punkty 3 i 4 wysyłają prędkość i nachylenie

**Pliki:**

- Zmodyfikuj: `tools/tablet-probe/trial-steps.js`
- Zmodyfikuj: `tools/tablet-probe/treadlink-trial.html`
- Test: `tools/tablet_probe_trial_steps.test.mjs`
- Test: `tools/tablet_probe_trial_page.test.mjs`

**Interfejsy:**

- Konsumuje: `TRIAL_STEPS`, zdarzenia `status`, `log`, `log_break` i ocenę z
  `trial-steps.js`; `poll()` i `tick()` strony; `POST /api/control` pośrednika.
- Produkuje trzy zdarzenia: `{at, kind: 'command', command}` (`at` to początek
  wysyłania, zdarzenie powstaje po odpowiedzi 200),
  `{at, kind: 'command_failed', command, error}` i
  `{at, kind: 'emergency_stop'}`.
- Produkuje opcjonalne pole oceny `send: {command, dueAt}`; `command` to treść
  `POST /api/control`, `dueAt` liczy się tylko ze zdarzeń, więc jest stałe
  między ocenami.
- Produkuje funkcje wspólne punktów, wszystkie na zdarzeniach punktu:
  - `interruption(events) -> string[]` — powody przerwania punktów 3-9, puste
    bez przerwania: `emergency_stop`, `log_break`, `command_failed`, wpis
    `Treadmill disconnected` albo status z `treadmill_connected: false`;
  - `beltStart(events, after) -> number` — `at` pierwszego statusu z prędkością
    większą od 0 po postoju, oba nie wcześniej niż `after`; postój to statusy z
    `treadmill_connected: true` i prędkością 0 bez przerwy, od pierwszego z nich
    do ruszenia co najmniej 2 s; `Infinity`, gdy pas jeszcze nie ruszył;
  - `speedReached(events, command) -> number` — `at` pierwszego statusu po
    zdarzeniu `command`, który ma jej prędkość z tolerancją 0,15 km/h;
    `Infinity`, gdy jeszcze jej nie ma.
- `emergency_stop` oblewa także punkty 1 i 2.
- Strona: elementy o id `stop`, `stop-warning` i `next`.

**Wzorce:**

- `tools/tablet-probe/trial-steps.js` - punkty 1 i 2: ocena z listy zdarzeń.
- `components/cmd_queue/cmd_queue.c` - tolerancja 0,15 km/h i teksty wpisów.

**Reguły stosowalne:**

- `test-straznik-obie-strony` — wyjątek dla `80 03 04` ma test wpisu, który
  przechodzi, i wpisów, które oblewają.
- `dry-drugie-wystapienie` — czekanie na prędkość i ocena przerwania to wspólne
  funkcje obu punktów.
- `bledy-fail-fast` — nieudana komenda oblewa punkt z treścią błędu, bez
  ponawiania.

**Tryb wykonania (rekomendacja):** subagent-per-task — wysyłanie komend do
bieżni zasługuje na osobne review.

**Wykonawca (rekomendacja):** claude / standard — kod według przypadków i wzorca
wcześniejszych punktów.

- [ ] **Krok 1: Napisz failing testy**

Plik `tools/tablet_probe_trial_steps.test.mjs`. Punkt 3, tytuł
`2,0 km/h w rozbiegu`; przebieg wzorcowy: 0 s status bazowy (pas stoi), 10 s
`speed_kmh: 1.6`.

- `point 3 asks to stop a moving belt first` — pierwszy status ma
  `speed_kmh: 3`; instrukcja `Zatrzymaj pas i zamknij podsumowanie na konsoli.`,
  brak `send`.
- `point 3 asks for a start on a standing belt` — do 0 s; instrukcja
  `Uruchom pas z konsoli.`
- `a zero right after a reconnect is not a standing belt` — prędkość 0 w 0 s,
  prędkość 10 w 0,5 s, bez zmian do 5 s; wynik: `pending`, brak `send`,
  instrukcja `Zatrzymaj pas i zamknij podsumowanie na konsoli.`
- `point 3 sends 2.0 as soon as the belt moves` — przebieg wzorcowy; `send`
  równe `{command: {action: 'set_speed', speed_kmh: 2}, dueAt: 10000}`.
- `point 3 passes when the belt reaches 2.0` — `command` w 10 s, status 1.9 w
  11,5 s; wynik: `ok`, `measures` równe `['Prędkość 2,0 km/h po 1,5 s']`.
- `point 3 keeps a rejection as a warning` — jak wyżej z wpisem
  `Treadmill rejected [02 C8 00]: [80 02 03]` w 11 s; wynik: `ok`, ostrzeżenie
  to ten wpis.
- `point 3 fails when the treadmill does not take the speed` — wpis
  `Bieżnia nie przyjęła prędkości 2.0 km/h` w 22 s; wynik: `error`, powód to ten
  wpis.
- `point 3 fails after 15 s without the speed` — `now` 25,1 s, prędkość dalej
  1.6; powód `Prędkość 2,0 km/h nie weszła w 15 s.`

Punkt 4, tytuł `2,5 km/h i nachylenie 2%`; przebieg wzorcowy: 0 s
`speed_kmh: 2`; komenda 2,5 w 3 s; 4 s `speed_kmh: 2.5`; komenda nachylenia w 7
s; 8 s `speed_kmh: 2.5`, `incline_pct: 2`.

- `point 4 asks for a running belt` — pierwszy status ma prędkość 0; instrukcja
  `Uruchom pas z konsoli.`
- `point 4 announces 2.5 three seconds ahead` — do 0 s; `send` równe
  `{command: {action: 'set_speed', speed_kmh: 2.5}, dueAt: 3000}`.
- `point 4 announces the incline after the speed` — do 4 s; `send` równe
  `{command: {action: 'set_incline', incline_pct: 2}, dueAt: 7000}`.
- `point 4 passes with both values` — przebieg wzorcowy; wynik: `ok`, `measures`
  równe `['Prędkość 2,5 km/h po 1,0 s', 'Nachylenie 2% po 1,0 s']`.
- `point 4 warns about the known incline answer` — wpis
  `Treadmill rejected [03 14 00]: [80 03 04 00 00]` w 8 s; wynik: `ok`,
  ostrzeżenie to ten wpis.
- `the known incline answer does not excuse a missing incline` — ten sam wpis,
  `incline_pct` zostaje 0, `now` 17,1 s; wynik: `error`, powód
  `Nachylenie 2% nie weszło w 10 s.`, a wpis zostaje ostrzeżeniem.
- `values reached exactly at the limit pass` — 2,5 km/h w 18,0 s, komenda
  nachylenia w 21 s, 2% w 31,0 s; wynik: `ok`.
- `values reached after the limit fail` — pierwszy status 2,5 km/h w 18,1 s;
  powód `Prędkość 2,5 km/h nie weszła w 15 s.`; w drugim przebiegu pierwsze 2% w
  17,1 s; powód `Nachylenie 2% nie weszło w 10 s.`
- `the known incline answer before the incline command fails` — wpis
  `Treadmill rejected [03 14 00]: [80 03 04 00 00]` w 3,5 s; wynik: `error`,
  powód to ten wpis.
- `point 4 fails on another incline rejection` —
  `Treadmill rejected [03 14 00]: [80 03 03]`; wynik: `error`, powód to ten
  wpis.
- `point 4 fails on a speed rejection` —
  `Treadmill rejected [02 FA 00]: [80 02 03]`; wynik: `error`, powód to ten
  wpis.
- `a rejection read after the final status still fails` — status z 2% w 8,0 s i
  z tego samego odpytania wpis `Treadmill rejected [02 FA 00]: [80 02 03]` w 8,3
  s; wynik: `error`, powód to ten wpis.
- `point 4 fails on a skipped speed` — wpis
  `Pominięto prędkość 2.5 km/h: czeka komenda bezpieczeństwa` w 3,5 s; wynik:
  `error`, powód to ten wpis.
- `a stopped belt ends point 4` — status z prędkością 0 w 5 s; powód
  `Pas stanął w trakcie punktu.`

Przerwania, sprawdzone na punkcie 4 po 0 s:

- `emergency stop fails the point` — powód `Przerwano przyciskiem STOP.`, brak
  `send`; to samo w punktach 1 i 2.
- `lost treadmill fails the point` — wpis `Treadmill disconnected`; powód
  `Bieżnia się rozłączyła.`
- `log break fails the point` — powód
  `Dziennik stracił ciągłość: TreadLink mógł się uruchomić ponownie.`
- `lost connection in the status fails the point` — status z
  `treadmill_connected: false` bez wpisu; powód `Bieżnia się rozłączyła.`
- `refused command fails the point` — `command_failed` z `error` równym
  `HTTP 409: no_control`; powód
  `Komenda 2,5 km/h nie poszła: HTTP 409: no_control`.

Plik `tools/tablet_probe_trial_page.test.mjs`:

- `a due command is posted once` — punkt 3 dochodzi do `send`; kilka `tick()` w
  trakcie wysyłania; wynik: jedno `POST /api/control` z
  `{"action":"set_speed","speed_kmh":2}`.
- `a value read in time is not lost to a slow log` — komenda 2,5 w 3 s, status
  2,5 odebrany w 17,9 s, `tick()` w 18,1 s, dziennik w 18,3 s; wynik: punkt 4
  nie ma `OBLANY` i zapowiada nachylenie.
- `the countdown is shown before the command` — punkt 4, 1 s po ruszeniu;
  `instruction` zawiera `Za 2 s: 2,5 km/h`, brak `POST`.
- `incline and stop have their own names` — punkt 4 na 2 s przed nachyleniem;
  `instruction` zawiera `Za 2 s: nachylenie 2%`. Punkt podstawiony w
  `TRIAL_STEPS` z `send` `{command: {action: 'stop'}, dueAt}`: `Za 2 s: Stop`, a
  po 409 `command_failed` z tą komendą.
- `no command goes out on stale data` — ostatni status sprzed 2,1 s, `dueAt`
  minął; wynik: brak `POST`, `state` zawiera
  `Komenda czeka: brak świeżego odczytu`; po świeżym statusie z jadącym pasem
  komenda idzie, a tekst znika.
- `no command goes out without connection, control or a moving belt` — w trakcie
  odliczania punktu 4 świeży status ma kolejno `treadmill_connected: false`,
  `has_control: false`, `speed_kmh: 0`, a w czwartym przebiegu ostatnie
  odpytanie jest nieudane; wynik: za każdym razem brak `POST`, a gdy termin
  minął i punkt trwa, `state` zawiera dla `has_control: false`
  `Komenda czeka: brak sterowania`, a dla nieudanego odpytania
  `Komenda czeka: brak świeżego odczytu`. Rozłączenie i prędkość 0 oblewają
  punkt.
- `STOP during a command is repeated after its answer` — `POST` prędkości wisi,
  dotknięcie STOP; trzy przebiegi: prędkość kończy się 200, HTTP 502 i wyjątkiem
  `fetch`; wynik za każdym razem: `stop` idzie od razu, a po zakończeniu
  prędkości drugi `stop`; żadna inna komenda nie idzie. Przy 502 i wyjątku
  `stop-warning` zawiera `Komenda bez potwierdzenia: sprawdź, czy pas stoi.`
- `STOP in point 2 holds the trial` — wynik: punkt 2 `OBLANY`, brak
  automatycznych komend mimo jadącego pasa, dopóki test nie dotknie `next`.
- `STOP after the last point still posts stop` — wszystkie punkty mają wynik;
  wynik: `POST` z `{"action":"stop"}`, wyniki bez zmian.
- `STOP posts stop at once and fails the point` —
  `getElementById('stop').onclick()`; wynik: `POST` z `{"action":"stop"}`,
  wiersz punktu zawiera `OBLANY`.
- `a refused STOP is shown` — `/api/control` odpowiada 409; `stop-warning`
  zawiera `STOP nie poszedł: HTTP 409: no_control. Zatrzymaj pas z konsoli!`
- `the STOP warning stays while the belt moves` — odrzucony STOP, potem `tick()`
  i udany `poll()` z prędkością 2; ostrzeżenie zostaje. Zostaje też po statusach
  z prędkością 0 i `belt_stopped: false`: najpierw z
  `treadmill_connected: false`, potem z `true` i `has_control: false`, potem z
  `true` i `has_control: true`. Znika po `belt_stopped: true`, a w drugim
  przebiegu po `onclick()` na `stop-warning`. To samo dla
  `Komenda bez potwierdzenia`.
- `next leaves a failed point` — po `OBLANY` `getElementById('next').onclick()`;
  wynik: `TERAZ` ma następny punkt.
- `tapping a finished point repeats it` — `onclick` wiersza punktu 1 z `confirm`
  zwracającym `true`; wynik: wiersz punktu 1 ma `TERAZ`; przy `false` bez zmian.

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
node --test tools/tablet_probe_trial_steps.test.mjs
node --test tools/tablet_probe_trial_page.test.mjs
```

Oczekiwany wynik: kod niezerowy, bo `TRIAL_STEPS` nie ma punktów 3 i 4.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- Pas jedzie, gdy status ma `speed_kmh` większe od 0. Start pasa w punkcie 3
  podaje `beltStart`; pas jadący bez niego dostaje instrukcję zatrzymania.
- Prędkość weszła, gdy status po komendzie różni się od celu najwyżej o 0,15
  km/h; nachylenie, gdy o najwyżej 0,05. Limity: 15 s na prędkość, 10 s na
  nachylenie, włącznie. Decyduje `at` pierwszego pasującego statusu minus `at`
  komendy, nie chwila oceny.
- `Pas stanął w trakcie punktu.` pada, gdy prędkość 0 przyjdzie po ruszeniu, w
  punkcie 3 i 4.
- Wpisy `Pominięto prędkość` i `Bieżnia nie przyjęła prędkości` oblewają punkty
  3 i 4 swoim tekstem.
- Wyjątek obejmuje wyłącznie wpis z komendą zaczynającą się od `03`, odpowiedzią
  zaczynającą się od `80 03 04` i `at` nie wcześniejszym niż komenda nachylenia
  w tym punkcie.
- Zdarzenia przerwania sprzed rozpoczęcia punktu się nie liczą.
- Strona wysyła, gdy `now >= dueAt`, żadna komenda nie jest w drodze, ostatnie
  odpytanie się udało, a jego status ma najwyżej 2 s i pokazuje
  `treadmill_connected`, `has_control` i prędkość większą od 0. Bez tego komenda
  czeka, a `state` podaje do jej wysłania `Komenda czeka:` i pierwszy brak:
  `brak świeżego odczytu` albo `brak sterowania`; rozłączenie i stojący pas
  zamykają punkt, więc tekstu nie mają. Komenda nie jest ponawiana.
- `STOP nie poszedł…` i `Komenda bez potwierdzenia…` zostają do pierwszego
  późniejszego statusu z `belt_stopped: true` albo do dotknięcia: stoją w
  osobnym elemencie o id `stop-warning`, z dopiskiem `Dotknij, gdy pas stoi.`
  Sama prędkość 0 ich nie zdejmuje: bez połączenia i tuż po nim, przed pierwszym
  pomiarem, API podaje 0, choć pas może jechać.
- Z tego samego powodu `interruption` ma pierwszeństwo przed każdą oceną
  prędkości, a `beltStart` pomija statusy z `treadmill_connected: false`.
- STOP jest widoczny przez całą próbę, duży i czerwony, i idzie także wtedy, gdy
  inna komenda jest w drodze. Zdarzenie `emergency_stop` powstaje od razu po
  dotknięciu, przed odpowiedzią. Ręczny STOP nie sprawdza żadnych warunków.
- Po STOP strona stoi na oblanym punkcie, także gdy STOP się nie udał; automat
  rusza dopiero po `next` albo powtórzeniu punktu. Drugi `stop` idzie po każdym
  zakończeniu wiszącej komendy, także błędem, bo mogła dotrzeć po pierwszym.
- Błąd komendy to `HTTP <kod>: <pole error odpowiedzi>`, a bez odpowiedzi tekst
  wyjątku.
- Nazwy komend w zapowiedzi `Za <n> s: <nazwa>` i w powodzie
  `Komenda <nazwa> nie poszła: <błąd>`: `2,5 km/h` (prędkość z jednym miejscem),
  `nachylenie 2%` i `Stop`. Strona obsługuje w `send` także `{action: 'stop'}`;
  punkt z taką komendą dochodzi w Tasku 4.
- `next` widać tylko przy oblanym punkcie. Powtórzenie punktu kasuje jego wynik;
  po nim strona wraca do pierwszego punktu bez wyniku.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
node --test tools/tablet_probe_trial_steps.test.mjs &&
  node --test tools/tablet_probe_trial_page.test.mjs
```

Oczekiwany wynik: kod 0, przechodzą przypadki punktów 1-4.

- [ ] **Krok 5: Commit**

```bash
git add tools/tablet-probe
git add tools/tablet_probe_trial_steps.test.mjs
git add tools/tablet_probe_trial_page.test.mjs
git commit -m "tl-eo6: punkty 3 i 4 wysyłają prędkość i nachylenie"
```

## Task 4: Punkty 5-7 oceniają postój, ponowny start i Stop ze strony

**Pliki:**

- Zmodyfikuj: `tools/tablet-probe/trial-steps.js`
- Test: `tools/tablet_probe_trial_steps.test.mjs`

**Interfejsy:**

- Konsumuje z `trial-steps.js`:
  - `TRIAL_STEPS`, tablica `{id, title, evaluate(events, now)}`;
  - zdarzenia `{at, kind: 'status', status}`,
    `{at, kind: 'log', id, level, text}`, `{at, kind: 'tap', name}`,
    `{at, kind: 'command', command}`;
  - ocenę `{instruction, verdict, reasons, warnings, measures}` z opcjonalnymi
    `tap: {name, label}` i `send: {command, dueAt}`;
  - `interruption(events) -> string[]` (puste bez przerwania),
    `beltStart(events, after) -> number` i
    `speedReached(events, command) -> number` (`Infinity`, gdy jeszcze nie
    nastąpiło; start wymaga wcześniej co najmniej 2 s prędkości 0 przy
    połączonej bieżni).
- Jednostki: `at`, `now` i `dueAt` są w ms, przypadki testów podają sekundy (30
  s to `at` 30000), a 0 s to rozpoczęcie punktu; ocena dostaje tylko zdarzenia
  od tej chwili.
- Produkuje: punkty o `id` 5, 6 i 7 w `TRIAL_STEPS`; punkty 5 i 7 dają pole
  oceny `excerpt: {since: 'Stop', from, to}`, wycinek dziennika do raportu w ms.

**Wzorce:**

- `tools/tablet-probe/trial-steps.js` - punkt 2 (dotknięcie i ślad), punkty 3 i
  4 (komenda i czekanie na skutek).
- `docs/discovery/plans/tl-no5-proby/2026-12-26-proba-1-start-stop.txt` -
  prawdziwy przebieg Stop: licznik czasu idzie jeszcze ok. 2 s.

**Reguły stosowalne:**

- `dry-drugie-wystapienie` — punkty 5 i 7 dzielą wykrycie postoju, punkty 3, 6 i
  7 wykrycie startu, punkty 3, 4 i 7 czekanie na prędkość.
- `komentarz-dlaczego` — stała 2 s dostaje komentarz ze źródłem pomiaru.
- `tdd-oczekiwane-literalem` — czasy w testach są policzone ręcznie.

**Tryb wykonania (rekomendacja):** subagent-per-task — trzy punkty na wspólnym
wykrywaniu postoju, bez zmian strony.

**Wykonawca (rekomendacja):** claude / standard — kod według przypadków i wzorca
wcześniejszych punktów.

- [ ] **Krok 1: Napisz failing testy**

Plik `tools/tablet_probe_trial_steps.test.mjs`. Punkt 5, tytuł `Stop z konsoli`;
przebieg wzorcowy: 0 s prędkość 2.5, `elapsed_s` 60, `distance_m` 100; 10 s
dotknięcie `console_stop`; 12 s `elapsed_s` 72, `distance_m` 108; 15 s
`belt_stopped: true`, prędkość 0, `elapsed_s` 72, `distance_m` 110; od 15 do 25
s status co 1 s bez zmian. Przypadek ze zmianą w postoju zmienia statusy od
podanej chwili.

- `point 5 asks for the stop` — do 0 s; instrukcja
  `Zatrzymaj pas z konsoli i w tej samej chwili dotknij przycisku. Nie zamykaj podsumowania.`,
  `tap` równe `{name: 'console_stop', label: 'Stop wciśnięty'}`.
- `point 5 watches the standing belt for 10 s` — do 15 s, `now` 18 s; `pending`,
  instrukcja `Nie zamykaj podsumowania: sprawdzam postój jeszcze 7 s.`
- `point 5 passes with both times` — przebieg wzorcowy; wynik: `ok`, `measures`
  równe
  `['Od dotknięcia do „pas stoi”: 5,0 s', 'Od zatrzymania licznika (plus 2 s) do
  „pas stoi”: 5,0 s', 'Dystans w postoju: 110 m']`.
- `point 5 excerpt starts at the tap` — przebieg wzorcowy; `excerpt` równe
  `{since: 'Stop', from: 10000, to: Infinity}`; bez dotknięcia `from` to 10000,
  czyli ostatnia zmiana `elapsed_s` minus 2 s.
- `point 5 accepts the shorter time` — dotknięcie w 8 s; pomiary 7,0 s i 5,0 s;
  wynik: `ok`.
- `point 5 fails when both times exceed 6 s` — dotknięcie w 8 s, ostatnia zmiana
  `elapsed_s` w 10 s; wynik: `error`, powód `„Pas stoi” po 7,0 s, limit 6 s.`
- `point 5 works without the tap` — wynik: `ok`, pierwszy pomiar to
  `Bez dotknięcia „Stop wciśnięty”`.
- `a tap after the belt stopped is ignored` — dotknięcie dopiero w 16 s; wynik
  jak bez dotknięcia.
- `point 5 waits for a sample at the end` — statusy do 24 s, `now` 25,5 s;
  wynik: `pending`.
- `point 5 fails on a gap in the samples` — brak statusów między 17 a 25 s;
  wynik: `error`, powód
  `Przerwa w odczytach podczas postoju: 8,0 s, dopuszczalne 2 s.`
- `point 5 fails on a gap that lasts` — ostatni status w 17 s, `now` 19,1 s;
  wynik: `error`, powód
  `Przerwa w odczytach podczas postoju: 2,1 s, dopuszczalne 2 s.`
- `point 5 fails on a stop state with speed` — w 15 s, a w drugim przebiegu w 20
  s, `belt_stopped: true` i `speed_kmh: 2.5`; wynik: `error`, powód
  `Panel pokazuje „pas stoi” przy prędkości 2,5 km/h.`
- `point 5 fails when the distance grows` — w 20 s `distance_m` 112; powód
  `Dystans zmienił się w postoju: 110 → 112 m.`
- `point 5 fails when the time moves` — w 20 s `elapsed_s` 74; powód
  `Czas zmienił się w postoju: 72 → 74 s.`
- `point 5 fails when the summary is closed early` — w 20 s
  `belt_stopped: false`, prędkość 0, `elapsed_s` 0; powód
  `„Pas stoi” zniknęło przed końcem sprawdzania.`
- `point 5 fails when the panel never shows the stop` — dotknięcie w 10 s,
  prędkość dalej 2.5, `now` 20,1 s; powód `Brak „pas stoi” 10 s po dotknięciu.`
- `point 5 fails on zero speed without the stop state` — 13 s prędkość 0,
  `belt_stopped: false`; powód `Prędkość spadła do 0 bez „pas stoi”.`

Punkt 6, tytuł `Ponowny start`; przebieg: 0 s `belt_stopped: true` i prędkość 0;
10 s prędkość 0, `belt_stopped: false`; 20 s prędkość 1.6.

- `point 6 asks to close the summary and start` — do 0 s; instrukcja
  `Zamknij podsumowanie i uruchom pas z konsoli.`
- `point 6 asks to stop a moving belt first` — pierwszy status ma prędkość 2 i
  `belt_stopped: false`; `pending`, instrukcja
  `Zatrzymaj pas i zamknij podsumowanie na konsoli.`; po prędkości 0 zwykła
  instrukcja startu. Tak samo prędkość 0 w 0 s i 10 w 0,5 s: `pending` z tą
  instrukcją, nie zaliczony start.
- `point 6 waits 3 s after the start` — do 20 s, `now` 22 s; `pending`.
- `point 6 passes when the belt keeps moving` — status 1.6 w 23 s; wynik: `ok`,
  `measures` równe `['Prędkość po starcie: 1,6 km/h']`.
- `point 6 fails on a moving belt with the stop state` — pierwszy status ruchu w
  20 s ma `speed_kmh: 1.6` i `belt_stopped: true`; wynik: `error`, powód
  `Panel pokazuje „pas stoi” przy prędkości 1,6 km/h.`
- `point 6 needs a sample after 3 s` — ostatni status w 22 s, `now` 24 s; wynik:
  `pending`.
- `point 6 fails when the belt stops again` — prędkość 0, `belt_stopped: false`
  w 22 s; powód `Pas stanął w ciągu 3 s od startu.`
- `point 6 fails when the stop state comes back` — `belt_stopped: true` i
  prędkość 0 w 22 s; jedyny powód `„Pas stoi” wróciło po ruszeniu pasa.`

Punkt 7, tytuł `Stop ze strony`; przebieg: 0 s prędkość 1.6; komenda `stop` w 3
s; 8 s `belt_stopped: true` i prędkość 0; 20 s prędkość 0,
`belt_stopped: false`; 30 s prędkość 1.6; komenda 2,0 w 30 s; 31 s prędkość 2.

- `point 7 announces the stop` — do 0 s; `send` równe
  `{command: {action: 'stop'}, dueAt: 3000}`.
- `point 7 asks for the next start after the stop` — do 8 s; instrukcja
  `Zamknij podsumowanie i uruchom pas z konsoli.`
- `point 7 sends 2.0 after the restart` — do 30 s; `send` równe
  `{command: {action: 'set_speed', speed_kmh: 2}, dueAt: 30000}`.
- `point 7 passes with both times` — przebieg wzorcowy; wynik: `ok`, `measures`
  równe `['Od Stop do „pas stoi”: 5,0 s', 'Prędkość 2,0 km/h po 1,0 s']`.
- `point 7 excerpt runs from the stop to the result` — przebieg wzorcowy;
  `excerpt` równe `{since: 'Stop', from: 3000, to: Infinity}`.
- `point 7 accepts exactly 6 s` — `belt_stopped: true` i prędkość 0 dopiero w 9
  s; do 9 s: `pending` z instrukcją ponownego startu.
- `point 7 fails when the stop takes too long` — `belt_stopped: true` i prędkość
  0 dopiero w 9,5 s; powód `„Pas stoi” po 6,5 s, limit 6 s.`
- `point 7 fails when the belt stops before the stop` — prędkość 0 w 2 s, przed
  komendą; wynik: `error`, powód `Pas stanął w trakcie punktu.`, brak `send`.
- `point 7 fails when the belt stops after the restart` — prędkość 0 w 30,5 s;
  wynik: `error`, powód `Pas stanął w trakcie punktu.`
- `point 7 fails when the stop is refused` — `command_failed` z komendą `stop` i
  `error` równym `HTTP 409: no_control`; powód
  `Komenda Stop nie poszła: HTTP 409: no_control`.
- `point 7 fails when the stop does not work` — prędkość dalej 1.6, `now` 13,1
  s; powód `Brak „pas stoi” 10 s po Stop.`
- `point 7 accepts 2.0 exactly at the limit` — pierwszy status 2,0 w 45,0 s;
  wynik: `ok`.
- `point 7 fails when 2.0 comes too late` — pierwszy status 2,0 w 45,1 s, a w
  drugim przebiegu brak go przy `now` 45,1 s; wynik: `error`, powód
  `Prędkość 2,0 km/h nie weszła w 15 s.`
- `point 7 fails on a skipped speed` — wpis
  `Pominięto prędkość 2.0 km/h: czeka komenda bezpieczeństwa` w 30,5 s; powód to
  ten wpis.
- `point 7 fails on a rejection` — wpis `Treadmill rejected [08 01]: [80 08 05]`
  w 3,5 s; powód to ten wpis.

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
node --test tools/tablet_probe_trial_steps.test.mjs
```

Oczekiwany wynik: kod niezerowy, bo `TRIAL_STEPS` nie ma punktów 5-7.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- `interruption` ma pierwszeństwo przed oceną prędkości: bez połączenia z
  bieżnią API podaje prędkość 0, choć pas może jechać.
- `Pas stoi` to `belt_stopped: true` i prędkość 0 w tym samym statusie. Status z
  `belt_stopped: true` i prędkością większą od 0 oblewa punkty 5, 6 i 7.
- Punkty 5 i 7 zaczynają od jadącego pasa; gdy stoi, instrukcja to
  `Uruchom pas z konsoli.`
- Pomiar ze śladu w punkcie 5: `belt_stopped` minus ostatnia zmiana `elapsed_s`
  przed nim, plus 2 s, bo licznik bieżni idzie po Stop jeszcze ok. 2 s.
- Limit 6 s dotyczy krótszego pomiaru, a powód podaje ten krótszy. Przekroczony
  limit oblewa punkt od razu, bez sprawdzania postoju.
- Dystans i czas porównuje się z pierwszym statusem `belt_stopped` w tym
  punkcie, przez 10 s; zalicza dopiero status odebrany co najmniej 10 s po nim.
  Zniknięcie `pas stoi` sprawdza się przed dystansem i czasem.
- Prędkość 2,0 km/h w punkcie 7 ma limit 15 s włącznie, od `at` komendy do `at`
  pierwszego pasującego statusu.
- Sprawdzenie postoju ma tylko punkt 5. Punkt 7 od razu po `pas stoi` w limicie
  każe zamknąć podsumowanie, a zniknięcie `pas stoi` jest tam oczekiwane.
- W punktach 5, 6 i 7 każdy wpis `Treadmill rejected`, `Pominięto prędkość` i
  `Bieżnia nie przyjęła prędkości` oblewa punkt swoim tekstem.
- W punkcie 7 prędkość 0 jest oczekiwana tylko między komendą `stop` a drugim
  startem. Po ruszeniu, a przed `stop`, i po drugim starcie oblewa punkt powodem
  `Pas stanął w trakcie punktu.`

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
node --test tools/tablet_probe_trial_steps.test.mjs &&
  node --test tools/tablet_probe_trial_page.test.mjs
```

Oczekiwany wynik: kod 0, przechodzą przypadki punktów 1-7.

- [ ] **Krok 5: Commit**

```bash
git add tools/tablet-probe tools/tablet_probe_trial_steps.test.mjs
git commit -m "tl-eo6: punkty 5-7 oceniają postój, ponowny start i Stop ze
  strony"
```

## Task 5: Punkty 8 i 9 oraz raport zamykają próbę

**Pliki:**

- Utwórz: `tools/tablet-probe/trial-report.js`
- Zmodyfikuj: `tools/tablet-probe/trial-steps.js`
- Zmodyfikuj: `tools/tablet-probe/treadlink-trial.html`
- Zmodyfikuj: `.github/workflows/build.yml:27`
- Zmodyfikuj: `.aby/settings.json:41`
- Zmodyfikuj: `README.md:276-331`
- Test: `tools/tablet_probe_trial_report.test.mjs`
- Test: `tools/tablet_probe_trial_steps.test.mjs`
- Test: `tools/tablet_probe_trial_page.test.mjs`

**Interfejsy:**

- Konsumuje z `trial-steps.js`: `TRIAL_STEPS`, tablica
  `{id, title, evaluate(events, now)}`; zdarzenia
  `{at, kind: 'status', status}`, `{at, kind: 'log', id, level, text}`,
  `{at, kind: 'tap', name}`, `{at, kind: 'answer', text}`; ocenę
  `{instruction, verdict, reasons, warnings, measures}` z opcjonalnymi
  `tap: {name, label}` i `question: string`; `interruption(events) -> string[]`,
  puste bez przerwania.
- Konsumuje ze strony: wyniki punktów (ostatnia ocena punktu z jego zdarzeniami)
  i `POST /log/<sesja>` (204 to zapisane).
- Jednostki: `at`, `now` i `dueAt` są w ms, przypadki testów podają sekundy (30
  s to `at` 30000), a 0 s to rozpoczęcie punktu; ocena dostaje tylko zdarzenia
  od tej chwili.
- Produkuje w `trial-report.js`: `buildTrialReport(trial, results) -> string`;
  `trial` to `{startedAt: string, version: string}`, a `results` to tablica
  `{id, title, verdict, reasons, warnings, measures, logSince, log}` po jednym
  wpisie na punkt; `verdict` ma dodatkowo wartość `'pending'` dla punktu
  niewykonanego, a `log` to `[{afterMs, level, text}]` z czasem od chwili
  nazwanej w `logSince`.
- Strona: elementy o id `report` i `save-report`.

**Wzorce:**

- `tools/tablet-probe/trial-steps.js` - punkt 5: wykrycie postoju i dotknięcie;
  punkt 2: pytanie.
- `tools/tablet-probe/ftms-parse.js` - skrypt wspólny dla strony i `require`.

**Reguły stosowalne:**

- `modul-odczyt-decyzja-render` — `buildTrialReport` dostaje gotowe wyniki,
  niczego nie ocenia i nie czyta zegara.
- `dok-ten-sam-commit`, `dok-w-planie` — `README.md` opisuje uruchomienie w tym
  samym commicie.
- `test-kazdy-rodzaj` — test raportu ma punkt z każdym werdyktem.

**Tryb wykonania (rekomendacja):** subagent-per-task — domyka próbę i
dokumentację.

**Wykonawca (rekomendacja):** claude / standard — kod według przypadków i wzorca
wcześniejszych punktów.

- [ ] **Krok 1: Napisz failing testy**

Plik `tools/tablet_probe_trial_steps.test.mjs`. Punkt 8, tytuł
`Pauza na konsoli`; przebieg: 0 s prędkość 2, 10 s dotknięcie `pause`, 15 s
`belt_stopped: true` i prędkość 0.

- `point 8 asks for the pause` — do 0 s; instrukcja
  `Wciśnij pauzę na konsoli i w tej samej chwili dotknij przycisku.`, `tap`
  równe `{name: 'pause', label: 'Pauza wciśnięta'}`.
- `point 8 notes the stop state` — przebieg wzorcowy; wynik: `note`, `measures`
  równe
  `['Po pauzie panel pokazuje „pas stoi”', 'Od dotknięcia do „pas stoi”: 5,0
  s']`.
- `point 8 notes a missing stop state` — prędkość dalej 2, `now` 20,1 s; wynik:
  `note`, `measures` równe
  `['Po pauzie panel nie pokazuje „pas stoi” przez 10 s']`.
- `point 8 notes zero speed` — 13 s prędkość 0, `belt_stopped: false`; wynik:
  `note`, `measures` równe `['Po pauzie prędkość spadła do 0 bez „pas stoi”']`.

Punkt 9, tytuł `Zegarek po Stop`.

- `point 9 needs a standing belt` — `garmin_connected: true`, prędkość 2;
  instrukcja `Zatrzymaj pas z konsoli.`, brak `tap` i `question`.
- `point 9 asks for Finish on a standing belt` — `garmin_connected: true`,
  prędkość 0, raz z `belt_stopped: true`, raz z `false`; instrukcja
  `Wybierz Finish na konsoli, nie zamykaj podsumowania i dotknij przycisku.`,
  `tap` równe `{name: 'finish', label: 'Finish wybrany'}`, brak `question`.
- `point 9 asks what the watch shows after Finish` — jak wyżej i dotknięcie
  `finish` w 5 s; `question` równe `Co pokazuje zegarek?`, brak `tap`.
- `a lost treadmill is not a standing belt` — `treadmill_connected: false` i
  prędkość 0; wynik: `error`, powód `Bieżnia się rozłączyła.`, brak `tap`.
- `an empty answer in point 9 is noted` — `finish` w 5 s, pusta odpowiedź w 7 s;
  wynik: `note`, `measures` równe `['Zegarek: bez odpowiedzi']`.
- `a moving belt cancels Finish` — po dotknięciu `finish` w 5 s status z
  prędkością 2 w 6 s; instrukcja `Zatrzymaj pas z konsoli.`, brak `question`; po
  prędkości 0 w 9 s znów `tap` `finish`.
- `an answer on a moving belt does not count` — `finish` w 5 s, prędkość 2 w 6
  s, odpowiedź w 7 s; wynik: `pending`.
- `point 9 notes the answer` — po dotknięciu `finish` odpowiedź
  `2,0 km/h do zamknięcia podsumowania`; wynik: `note`, `measures` równe
  `['Zegarek: 2,0 km/h do zamknięcia podsumowania']`.
- `point 9 can be skipped without a watch` — `garmin_connected: false`;
  instrukcja
  `Zegarek nie jest połączony. Połącz go jako czujnik albo pomiń punkt.`, `tap`
  równe `{name: 'no_watch', label: 'Pomiń'}`, brak `question`; po dotknięciu
  wynik: `note`, `measures` równe `['Pominięto: zegarek niepołączony']`.

Plik `tools/tablet_probe_trial_report.test.mjs`:

- `report lists verdicts, measures and log excerpts` — `trial`
  `{startedAt: '2026-12-27 10:11:12', version: '0.1.32'}`; pięć wyników o treści
  jak niżej, punkt 5 z `logSince: 'Stop'` i pustym `log`, reszta z
  `logSince: 'rozpoczęcia punktu'`; wynik to dokładnie:

```text
Próba na bieżni (tl-no5), 2026-12-27 10:11:12
Firmware: 0.1.32
Zaliczone: 2, oblane: 1, zanotowane: 1, niewykonane: 1

1. Firmware i połączenie: ZALICZONY
   Pomiar: Firmware 0.1.32

4. 2,5 km/h i nachylenie 2%: OBLANY
   Powód: Nachylenie 2% nie weszło w 10 s.
   Ostrzeżenie: Treadmill rejected [03 14 00]: [80 03 04 00 00]
   Pomiar: Prędkość 2,5 km/h po 1,0 s
   Dziennik od rozpoczęcia punktu:
     +8,0 s W Treadmill rejected [03 14 00]: [80 03 04 00 00]

5. Stop z konsoli: ZALICZONY
   Dziennik od Stop: brak wpisów

8. Pauza na konsoli: ZANOTOWANY
   Pomiar: Po pauzie panel pokazuje „pas stoi”

9. Zegarek po Stop: NIEWYKONANY
```

Plik `tools/tablet_probe_trial_page.test.mjs`:

- `the excerpt of point 2 keeps both ends` — punkt 2 zaliczony; wynik: raport ma
  `Dziennik od pierwszego połączenia:`, `+0,0 s I Treadmill connected` i
  `Treadmill control granted [80 00 01]`.
- `an excerpt counts from the stop` — punkt 7 zaliczony, `stop` wysłany 3 s po
  rozpoczęciu, wpis `Treadmill stop` odebrany 1 s po nim; status z prędkością 2
  kończący punkt i wpis `Treadmill max speed 1600` z tego samego odpytania,
  odebrany 300 ms po nim; wynik: raport zawiera `Dziennik od Stop:`,
  `+1,0 s I Treadmill stop` i ten drugi wpis.
- `a whole trial on a fake device ends with a saved report` — zegarek połączony,
  odpytanie co 500 ms, przebieg według listy pod przypadkami; wynik: `POST` na
  ścieżkę zakończoną `-raport`, w treści
  `Zaliczone: 7, oblane: 0, zanotowane: 2, niewykonane: 0`, ten sam tekst w
  `report`.
- `a retry after progress saves the current report` — po całej próbie
  powtórzenie punktu 1, zapis raportu dostaje 413, punkt 1 dostaje wynik; wynik:
  następny `POST` i `report` mają `niewykonane: 0`.
- `an unsaved report can be saved again` — `POST` raportu odpowiada 413; `state`
  zawiera `Raport nie zapisany: HTTP 413`; po
  `getElementById('save-report').onclick()` i 204 `state` zawiera
  `Raport zapisany`; bez zmian w próbie drugi zapis ma tę samą treść.
- `a report before the first status lists nine pending points` —
  `getElementById('save-report').onclick()` przed `poll()`; wynik: treść zawiera
  `Firmware: nieznana` i
  `Zaliczone: 0, oblane: 0, zanotowane: 0, niewykonane: 9`.
- `a repeated point is pending until its new result` — po całej próbie
  powtórzenie punktu 1 i zapis raportu; wynik:
  `1. Firmware i połączenie: NIEWYKONANY`; po nowym wyniku strona sama zapisuje
  raport raz.

Test całej próby używa atrapy z tego samego pliku: fałszywe `/api/status` i
`/api/log` zwracają stan ustawiony przez test, `POST /api/control` zapisuje
komendę i daje 200, a test przesuwa zegar strony i odpala jej `setTimeout`.
Status bazowy: `treadmill_connected: true`, `has_control: true`,
`belt_stopped: false`, `speed_kmh: 0`, `distance_m: 0`, `elapsed_s: 0`,
`incline_pct: 0`, `version: '0.1.32'`. Czynności: `onclick()` na `tap`,
`send-answer` (tekst w `answer.value`), `stop`, `next` i `save-report`; punkt
powtarza `onclick()` jego wiersza w `steps`, gdy `confirm` zwraca `true`.

Przebieg całej próby na fałszywym API. Kolumna „po” liczy się od poprzedniego
wiersza; pole trzyma wartość do następnej zmiany. `v` to `speed_kmh`, `stop` to
`belt_stopped`, a `elapsed_s` rośnie o 1 na sekundę tylko od `licznik idzie` do
`licznik stoi`; `distance_m` rośnie razem z nim.

| Po   | Zmiana na urządzeniu albo czynność testu                    | Punkt |
| ---- | ----------------------------------------------------------- | ----- |
| 0 s  | status bazowy, `garmin_connected: true`                     | 1     |
| 2 s  | `treadmill_connected: false`, `has_control: false`, wpis    | 2     |
|      | `Treadmill disconnected`                                    |       |
| 11 s | dotknięcie `Włączam`                                        | 2     |
| 4 s  | `treadmill_connected: true`, wpis `Treadmill connected`     | 2     |
| 1 s  | wpis `Treadmill in self-test (speed range 0), reconnecting` | 2     |
| 1 s  | wpis `Treadmill max speed 1600`                             | 2     |
| 1 s  | `has_control: true` i wpis                                  | 2     |
|      | `Treadmill control granted [80 00 01]`                      |       |
| 2 s  | odpowiedź `nie`                                             | 2     |
| 10 s | `v` 1.6, licznik idzie                                      | 3     |
| 1 s  | po komendzie 2,0: `v` 2                                     | 3     |
| 1 s  | po komendzie 2,5: `v` 2.5                                   | 4     |
| 1 s  | po komendzie nachylenia: `incline_pct` 2                    | 4     |
| 2 s  | dotknięcie `Stop wciśnięty`                                 | 5     |
| 2 s  | licznik stoi                                                | 5     |
| 3 s  | `v` 0, `stop` true                                          | 5     |
| 12 s | `stop` false                                                | 6     |
| 8 s  | `v` 1.6, licznik idzie                                      | 6     |
| 5 s  | po komendzie `stop`: `v` 0, `stop` true, licznik stoi       | 7     |
| 5 s  | `stop` false                                                | 7     |
| 8 s  | `v` 1.6, licznik idzie                                      | 7     |
| 1 s  | po komendzie 2,0: `v` 2                                     | 7     |
| 2 s  | dotknięcie `Pauza wciśnięta`                                | 8     |
| 5 s  | `v` 0, `stop` true, licznik stoi                            | 8     |
| 2 s  | dotknięcie `Finish wybrany`                                 | 9     |
| 2 s  | odpowiedź `2,0 km/h`                                        | 9     |

W wierszach „po komendzie” czas liczy się od jej `POST`, który wysyła strona.

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
node --test tools/tablet_probe_trial_steps.test.mjs
node --test tools/tablet_probe_trial_report.test.mjs
node --test tools/tablet_probe_trial_page.test.mjs
```

Oczekiwany wynik: kod niezerowy, bo nie ma `trial-report.js` ani punktów 8 i 9.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- Punkt 8 zaczyna od jadącego pasa, jak punkt 5. Bez dotknięcia czeka na
  `pas stoi` albo prędkość 0 bez limitu czasu i nie podaje pomiaru od
  dotknięcia.
- W punktach 8 i 9 wpisy `Treadmill rejected` są ostrzeżeniami: oba punkty tylko
  zapisują obserwację. `interruption` działa w obu i ma pierwszeństwo przed
  oceną prędkości: bez połączenia z bieżnią API podaje prędkość 0, choć pas może
  jechać. Po niej wynik to `error`.
- W punkcie 9 dotknięcie `finish` liczy się, gdy od niego nie było statusu z
  prędkością większą od 0, a odpowiedź, gdy przyszła po takim dotknięciu. Pusta
  odpowiedź zapisuje się jako `bez odpowiedzi`.
- Wiersze punktu w raporcie idą w kolejności: powody, ostrzeżenia, pomiary,
  dziennik; sekcji bez treści nie ma, poza pustym dziennikiem liczonym od innej
  chwili niż rozpoczęcie punktu: ten daje `brak wpisów`. Dziennik punktu to
  wpisy z okna `excerpt: {since, from, to}` jego oceny, oba końce w ms i
  włącznie, `to` równe `Infinity` to koniec razem z odpytaniem, które dało
  wynik; bez tego pola wszystkie od rozpoczęcia do wyniku, najstarsze najpierw.
- `startedAt` to lokalny czas otwarcia strony, `version` pochodzi z ostatniego
  statusu, a bez statusu to `nieznana`. `results` ma zawsze dziewięć pozycji;
  punkt bez wyniku, także powtarzany, ma `pending` i puste tablice.
- Raport zapisuje się sam raz, gdy ostatni brakujący punkt dostaje wynik, więc
  także po powtórzeniu. Strona zapisuje go przez `fetch`
  `POST /log/<sesja próby>-raport`, żeby znać wynik zapisu: `state` podaje
  `Raport zapisany` albo `Raport nie zapisany: <HTTP kod lub tekst wyjątku>`, a
  ponowienie jest ręczne. Komunikat zostaje do następnego zapisu raportu. Serwer
  dopisuje, więc kolejny raport ląduje pod poprzednim.
- `save-report` widać przez całą próbę. Każdy zapis buduje raport od nowa z
  bieżących wyników, także ponowienie po odmowie; `report` pokazuje treść
  ostatniego zapisu, udanego albo nie.

Test raportu w CI i bramce: w `.github/workflows/build.yml:27` i w `gates.check`
(`.aby/settings.json:41`) po
`node --test tools/tablet_probe_trial_page.test.mjs` wstaw, łącząc przez `&&`,
`node --test tools/tablet_probe_trial_report.test.mjs`.

W `README.md` przed `## Architecture` wstaw

````markdown
## Treadmill trial page

`tools/tablet-probe/treadlink-trial.html` guides a phone user through the nine
checks of a treadmill trial, sends the speed, incline and stop commands itself
and saves a report on the computer. Run it on a computer in the same network:

```bash
python3 tools/tablet-probe/trace_server.py tmp/ftms-trace <phone-ip>
```

Then open `http://<computer-ip>:8000/treadlink-trial.html` on the phone. Only
that phone can reach TreadLink through the server. The recording and the report
land in `tmp/ftms-trace/`. TreadLink's speed limits must allow 2.0 and 2.5 km/h.
When `tread.local` does not resolve, pass the port and the TreadLink address:
`trace_server.py tmp/ftms-trace <phone-ip> 8000 <treadlink-ip>`.
````

a w drzewie `tools/` po wierszu `flash/` wiersz

```text
├── tablet-probe/        # Treadmill probe and trial pages with their server
```

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
node --test tools/tablet_probe_trial_steps.test.mjs &&
  node --test tools/tablet_probe_trial_report.test.mjs &&
  node --test tools/tablet_probe_trial_page.test.mjs &&
  python3 tools/tablet-probe/treadlink_proxy_test.py &&
  python3 -m json.tool .aby/settings.json /dev/null &&
  bunx markdownlint-cli2 README.md
```

Oczekiwany wynik: kod 0, przechodzi cała próba na fałszywym urządzeniu.

- [ ] **Krok 5: Commit**

```bash
git add tools/tablet-probe .github/workflows/build.yml .aby/settings.json
git add README.md tools/tablet_probe_trial_steps.test.mjs
git add tools/tablet_probe_trial_report.test.mjs
git add tools/tablet_probe_trial_page.test.mjs
git commit -m "tl-eo6: punkty 8 i 9 oraz raport zamykają próbę"
```

## Po wydaniu

Próba wymaga prawdziwej bieżni i wgranego firmware 0.1.32 albo nowszego; kroki
wykonuje użytkownik.

- [ ] Wgraj aktualny firmware na TreadLinka i połącz zegarek jako czujnik. W
      ustawieniach TreadLinka minimalna prędkość ma być najwyżej 2,0 km/h, a
      maksymalna co najmniej 2,5 km/h.
- [ ] Uruchom serwer i otwórz stronę na telefonie według sekcji
      `Treadmill trial     page` w `README.md`.
- [ ] Przejdź 9 punktów do raportu. Raport z `tmp/ftms-trace/` dołącz do notatek
      tl-no5; zanotuj w tl-eo6 miejsca, w których strona źle oceniła albo źle
      poprowadziła.
