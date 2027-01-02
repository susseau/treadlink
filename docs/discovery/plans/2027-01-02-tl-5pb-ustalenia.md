# Ustalenia: tl-5pb

## Obszary

### Przepływ usługi

- `main` składa klienta Garmina, źródło tokenu, `today.Service` i handler, a
  potem uruchamia w tle `tokens.Run` i `recorder.Run`
  (`garmin-sync/cmd/server/main.go:44`).
- `newService(tokens, garminClient, now)` i `newHandler(settings, service,
  tokens)` to szwy testów całej usługi (`garmin-sync/cmd/server/main.go:123`,
  `garmin-sync/cmd/server/main.go:143`,
  `garmin-sync/cmd/server/main_test.go:276`).
- Zamykanie czeka 20 s na trwające żądania, nie na prace w tle
  (`garmin-sync/cmd/server/main.go:154`).
- `api.New(Config)` dostaje funkcje, nie serwisy; `allowOrigins` tylko dodaje
  nagłówki, niczego nie odrzuca (`garmin-sync/internal/api/handler.go:25`,
  `garmin-sync/internal/api/handler.go:89`).

### Kontrakty Garmina i tokenu

- `Client.Plan(ctx, accessToken, date string) ([]PlanEntry, error)`; `PlanEntry`
  ma `Date`, `WorkoutUUID`, `Sport`, `IsRestDay`, bez nazwy i czasu
  (`garmin-sync/internal/garmin/client.go:42`,
  `garmin-sync/internal/garmin/client.go:71`).
- `Client.send` daje `ErrUnauthorized` przy 401 i czyta najwyżej 1 MB, czyli 60
  aktywności po ok. 5 KB się mieści (`garmin-sync/internal/garmin/client.go:23`,
  `garmin-sync/internal/garmin/client.go:117`).
- Interfejs `today.Tokens`: `Access(ctx)`, `Renew(ctx, access)`,
  `Reject(access)` (`garmin-sync/internal/today/today.go:42`).
- `Reject` zmienia stan `/api/health` na `login_required`, więc nie może go
  wywołać odmowa samej historii (`garmin-sync/internal/token/source.go:58`).
- `Renew` z tym samym starym tokenem daje token już odnowiony albo dołącza do
  trwającego odnowienia (`garmin-sync/internal/token/source.go:50`,
  `garmin-sync/internal/token/source.go:148`).
- Brak tokenu i odrzucone odnowienie to `garmin.ErrLoginRequired`
  (`garmin-sync/internal/token/file.go:20`,
  `garmin-sync/internal/token/source.go:169`).
- Reguła dnia i ponowienie z tokenem są prywatne w pakiecie `today`
  (`garmin-sync/internal/today/today.go:76`,
  `garmin-sync/internal/today/today.go:115`).

### Przepływ strony

- `BeforeWorkout.render`: czekanie na pas, plan na dziś albo `MessageScreen`
  (`components/web_server/web/tablet/js/before-workout.js:90`).
- Komponent znika na czas treningu, a dane poza nim zostają w zmiennej modułu
  (`components/web_server/web/tablet/js/before-workout.js:22`).
- Ustawienia czyta `refreshConfig`, które pomija spóźnioną odpowiedź
  (`components/web_server/web/tablet/js/before-workout.js:151`).
- Strona rysuje się po każdym statusie i co zmianę minuty, więc północ nie
  wymaga osobnego zegara (`components/web_server/web/tablet/js/app.js:37`).
- Odmowa z dniem wolnym gaśnie o północy, inne odmowy nie
  (`components/web_server/web/tablet/js/before-workout.js:251`); spec chce końca
  o północy dla każdej.
- `withTimeout(ms, send)`, `readFromDevice(path)`, `localDate(time)`,
  `currentClock()` i `NO_VALUE` są wspólne dla skryptów strony
  (`components/web_server/web/tablet/js/device-requests.js:58`,
  `components/web_server/web/tablet/js/saved-plan.js:62`).

### Pliki podawane przez urządzenie

- Nowy skrypt wymaga tylko wpisu w `app.js.list`
  (`components/web_server/web/tablet/app.js.list:23`).
- Nowy plik CSS wymaga wpisów w `components/web_server/CMakeLists.txt:16`,
  `components/web_server/pwa_assets.c:20`, `platformio.ini:19`,
  `tools/panel_gzip.py:28`, `test/test_pwa_assets/test_main.c:27` i
  `components/web_server/web/tablet/tablet.html:25`.

### Testy, komendy i limity

- Plik strony ma najwyżej 500 linii (`tools/panel_size.test.mjs:1`);
  `before-workout.css` ma 234, `before-workout.js` 327.
- Podstawiona usługa zna tylko `/api/workout/today` i zgłasza błąd przy innym
  adresie (`tools/tablet_harness_page.mjs:18`,
  `tools/tablet_harness_page.mjs:67`).
- Scenariusz ma 30 s czasu strony, więc odczyt co 15 min wymaga innego sterowania
  czasem (`tools/tablet_harness.mjs:47`).
- Nowy plik testu strony wymaga wpisu w `.aby/settings.json`,
  `.github/workflows/build.yml` i `tools/quick_test.sh:36`; zgodność pilnuje
  `tools/quick_test.test.sh:25`.
- Testy Go sterują czasem przez `testing/synctest`
  (`garmin-sync/internal/api/handler_test.go:70`).
- Test układu sprawdza dziś położenie tytułu i przycisku zaproszenia
  (`tools/tablet_before_workout.test.mjs:699`).

## Zmieniane frazy

- `Gotowy do pobrania` — `components/web_server/web/tablet/js/before-workout.js:30`,
  `tools/tablet_before_workout.test.mjs:703`,
  `tools/tablet_before_workout.test.mjs:885`
- `message-title` — `components/web_server/web/tablet/before-workout.css:8`,
  `components/web_server/web/tablet/js/message-screen.js:4`
- `MessageScreen` — `components/web_server/web/tablet/js/before-workout.js:132`,
  `components/web_server/web/tablet/js/message-screen.js:1`

## Istniejące odpowiedniki

- `garmin-sync/internal/today/today.go` — ponowienie z tokenem i wybór biegu dnia,
  ale tylko dla dzisiejszego treningu (`garmin-sync/internal/today/today.go:76`)
- `garmin-sync/internal/token/file.go` — zapis przez plik tymczasowy i zmianę
  nazwy, związany z tokenem (`garmin-sync/internal/token/file.go:61`)
- `garmin-sync/internal/recording/store.go` — ta sama sekwencja zapisu, dla pliku
  w katalogu treningu (`garmin-sync/internal/recording/store.go:98`)
- `garmin-sync/internal/token/source.go` — jedno wspólne odnowienie, które
  przeżywa żądanie (`garmin-sync/internal/token/source.go:148`)
- `components/web_server/web/tablet/js/today-workout.js` — żądanie do usługi z
  limitem 20 s i tekstami odmów, dla jednego treningu
  (`components/web_server/web/tablet/js/today-workout.js:31`)
- `components/web_server/web/tablet/js/saved-plan.js` — zapis w przeglądarce,
  ważny tylko dziś (`components/web_server/web/tablet/js/saved-plan.js:5`)

## Reguły

- `clean-code` — nowe moduły Go i JS, wydzielenie drugiego użycia
- `tdd`, `tests` — testy usługi i strony, ścisły podstawiony Garmin
- `documentation` — README i `DESIGN.md` w tym samym commicie co zmiana
- `languages` — teksty ekranu po polsku, kod i README po angielsku
- `kaizen` — podział pliku przed dołożeniem kodu, małe kroki

## Luki

- Kształt odpowiedzi listy aktywności znany z jednego zapisu spoza gita
  (`docs/discovery/specs/2027-01-01-tl-5pb-ustalenia.md:38`).

## Otwarte decyzje

- Pakiety usługi: nowy pakiet obok `today` albo rozbudowa `today`
  (`garmin-sync/internal/today/today.go:50`).
- Wspólny zapis pliku z tl-eav teraz albo trzecia kopia sekwencji
  (`garmin-sync/internal/token/file.go:61`,
  `garmin-sync/internal/recording/store.go:98`).
- Nowy plik CSS albo dopisanie do `before-workout.css`
  (`components/web_server/web/tablet/before-workout.css:1`).
- Podział `before-workout.js` według tl-2fr przed zmianą albo nowe skrypty obok
  (`components/web_server/web/tablet/js/before-workout.js:38`).
