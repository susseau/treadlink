# Ustalenia: tl-i3p

## Obszary

### Kiedy trening jest skończony i co zostaje w pamięci TreadLink

- Koniec prowadzi do stanu `idle`: Stop z panelu
  (`components/workout/workout.c:90`), stojący pas
  (`components/workout/workout.c:206`), utrata bieżni
  (`components/workout/workout.c:282`).
- `finished` nie jest końcem przebiegu: wiersze dochodzą, dopóki pas jedzie.
  `stopped` nie dopisuje wierszy, bo tick od razu wraca
  (`components/workout/workout.c:287`).
- Przebieg czyści tylko start następnego treningu
  (`components/workout_service/workout_service.c:120`), a leży w RAM, więc
  znika po restarcie.
- Przebieg nie ma identyfikatora ani daty: kolumny zaczynają się od `t_s`,
  czyli sekund od startu
  (`components/workout_trace/include/workout_trace.h:20`).

### Kontrakt HTTP TreadLink

- `GET /api/status` zwraca `version`, `wifi_ssid` i `workout.state` z
  `workout.trace_rows` (`components/web_server/web_server.c:25`,
  `components/api_json/api_json.c:38`).
- `GET /api/workout/trace` zwraca CSV: nagłówek i tyle wierszy, ile podaje
  `trace_rows`; przerwane pobranie kończy połączenie bez ostatniego chunka
  (`components/web_server/workout_api.c:65`).
- `GET /api/log` zwraca tablicę JSON z najwyżej 50 wpisami
  (`components/web_server/web_server.c:52`,
  `components/event_log/include/event_log_ring.h:9`).

### Usługa garmin-sync

- `main` uruchamia pętlę tokenu w gorutynie z kontekstem kończonym przez
  SIGTERM (`garmin-sync/cmd/server/main.go:46`); konfigurację czyta
  `loadConfig` ze zmiennych środowiska (`garmin-sync/cmd/server/main.go:54`).
- Kontener widzi zapisywalny katalog `/data`
  (`garmin-sync/deploy/compose.yaml:18`) i sieć NAS
  (`garmin-sync/deploy/compose.yaml:11`).
- Moduł nie ma zależności spoza biblioteki standardowej
  (`garmin-sync/go.mod:1`), a obraz `distroless/static` nie ma powłoki
  (`garmin-sync/Dockerfile:13`).

### Testy i komendy jakości

- `go -C garmin-sync vet ./... && go -C garmin-sync test -race ./...`
  (`.aby/settings.json:41`).
- Testy zastępują zewnętrzny serwer przez `httptest.NewServer` i odrzucają
  nieoczekiwane żądania (`garmin-sync/cmd/server/main_test.go:289`).

## Zmieniane frazy

- `PANEL_ORIGINS` — `README.md:219`,
  `garmin-sync/deploy/garmin-sync.env.example:3`,
  `garmin-sync/cmd/server/main.go:57`

## Istniejące odpowiedniki

- `garmin-sync/internal/token/file.go` — zapis przez plik tymczasowy i
  `os.Rename`, ale dla jednego pliku tokenu, nie katalogu
  (`garmin-sync/internal/token/file.go:47`)
- `garmin-sync/internal/token/source.go` — pętla w tle z tickerem i
  kontekstem, z innym celem (`garmin-sync/internal/token/source.go:85`)

## Reguły

- `test-naglowek` — zmiana dodaje pliki testów
- `test-bash-stub-scisly` — testy zastępują serwer TreadLink
- `testy-podlaczenie-kontrolera-do-modulu` — `main` podłącza nowy moduł
- `test-straznik-obie-strony` — warunek pominięcia zapisanego treningu

## Luki

- brak

## Otwarte decyzje

- Rozpoznanie zapisanego treningu — porównanie treści z ostatnim zapisem albo
  zapamiętana liczba wierszy
  (`components/workout_trace/include/workout_trace.h:20`)
- Zakres zapisywanego statusu — całość z `wifi_ssid` albo bez niego
  (`components/web_server/web_server.c:45`)
