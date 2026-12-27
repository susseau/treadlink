# Ustalenia: tl-eo6

## Obszary

### Serwer sondy

- `make_server(out_dir, tablet, port)` tworzy `TraceServer`; `main` czyta
  argumenty `<output-dir> <tablet-ip> [port]`
  (`tools/tablet-probe/trace_server.py:106`,
  `tools/tablet-probe/trace_server.py:111`).
- Pisać może tylko jeden adres IP: inny klient dostaje 403, zła ścieżka 404
  (`tools/tablet-probe/trace_server.py:81`). GET stron nie ma ograniczenia
  adresu.
- `do_POST` bierze najpierw jedno z 4 miejsc zapisu, bez wolnego odpowiada 503
  (`tools/tablet-probe/trace_server.py:55`).
- Nazwa sesji zapisu: 1–40 znaków `[0-9A-Za-z-]`, plik `ftms-trace-<sesja>.txt`
  (`tools/tablet-probe/trace_server.py:15`,
  `tools/tablet-probe/trace_server.py:39`).

### API TreadLinka

- `GET /api/status` niesie `speed_kmh`, `distance_m`, `incline_pct`,
  `elapsed_s`, `belt_stopped`, `treadmill_connected`, `garmin_connected`,
  `has_control`, `version` (`components/api_json/api_json.c:167`,
  `components/web_server/web_server.c:26`).
- `GET /api/log?after=<id>` zwraca `[{"id","level","text"}]` bez czasu; bufor ma
  50 wpisów, id rosną od 1 po każdym starcie urządzenia
  (`components/web_server/web_server.c:52`,
  `components/event_log/include/event_log_ring.h:10`).
- `POST /api/control` przyjmuje JSON do 127 bajtów:
  `{"action":"set_speed","speed_kmh"}`,
  `{"action":"set_incline","incline_pct"}`, `{"action":"stop"}`; brak sterowania
  to 409 (`components/web_server/control_api.c:20`,
  `components/treadmill_limits/treadmill_limits.c:18`).
- Odpowiedź 200 znaczy „w kolejce”, nie „bieżnia wykonała”: skutek widać tylko w
  statusie (`components/cmd_queue/cmd_queue.c:55`).
- Stojący pas: status podaje `belt_stopped=true` i prędkość 0
  (`components/device_status/device_status.c:7`); próg to 3 s bez zmiany
  `elapsed_s`
  (`components/treadmill_telemetry/include/treadmill_telemetry.h:12`).

### Wpisy dziennika

- `Treadmill in self-test (speed range 0), reconnecting`,
  `Treadmill max speed <n>`, `Treadmill control granted [80 00 01]` albo
  `… granted after <n> attempts [..]` (`components/ftms_cp/ftms_cp.c:131`,
  `components/ftms_cp/ftms_cp.c:166`, `components/ftms_cp/ftms_cp.c:220`).
- `Treadmill rejected [<komenda>]: [<odpowiedź>]` powstaje przy każdym wyniku
  innym niż 0x01; 0x04 jest pomijane tylko dla prędkości, nie dla nachylenia
  (`components/ftms_cp/ftms_cp.c:252`).
- Bieżnia odpowiada 0x04 na każde udane nachylenie
  (`docs/discovery/plans/tl-no5-proby/2026-12-26-proba-4-po-autotescie.txt`),
  więc udane nachylenie 2% zawsze zostawi wpis
  `Treadmill rejected [03 14 00]: [80 03 04 ..]`.
- `Bieżnia nie przyjęła prędkości <x> km/h` po 2 próbach po 6 s;
  `Pominięto prędkość <x> km/h: czeka komenda bezpieczeństwa`
  (`components/cmd_queue/cmd_queue.c:114`,
  `components/cmd_queue/cmd_queue.c:50`).
- `Treadmill connected` i `Treadmill disconnected` (`main/main.c:60`).

### Testy i komendy jakości

- Testy stron ładują skrypty strony do `vm` z atrapą DOM; skrypty z `src`
  czytają z pliku (`tools/tablet_probe_pages.test.mjs:18`,
  `tools/tablet_probe_pages.test.mjs:85`).
- Testy serwera idą przez prawdziwe HTTP na wolnym porcie
  (`tools/tablet-probe/trace_server_test.py:31`).
- CI uruchamia testy sondy (`.github/workflows/build.yml:27`), bramka
  `gates.check` nie (`.aby/settings.json:41`).

## Zmieniane frazy

- `make_server(` — `tools/tablet-probe/trace_server.py:106`,
  `tools/tablet-probe/trace_server.py:115`,
  `tools/tablet-probe/trace_server_test.py:31`

## Istniejące odpowiedniki

- `tools/tablet-probe/ftms-trace.html` — prowadzi krok po kroku i zapisuje linie
  na serwer, ale rozmawia z bieżnią przez Web Bluetooth i niczego nie ocenia
- `components/web_server/web/js/status.js` — odpytuje status i dziennik; nie
  wykrywa restartu urządzenia i nie zapisuje czasu wpisów

## Reguły

- `modul-odczyt-decyzja-render` — strona czyta API, ocenia próbę i pokazuje
  wynik
- `jedna-odpowiedzialnosc` — pośrednik to inna rola niż zapis śladu
- `funkcja-krotka`, `nazwy-wg-obserwacji`, `jezyki-artefaktow` — nowy kod JS i
  Python
- `bledy-zewnetrzne-api`, `pokayoke-walidacja-wejscia` — pośrednik woła
  urządzenie po HTTP
- `tdd-test-najpierw`, `tdd-first`, `tdd-oczekiwane-literalem`, `test-naglowek`,
  `test-straznik-obie-strony`, `test-bash-stub-scisly` — nowe testy
- `dok-ten-sam-commit`, `dok-w-planie` — opis uruchomienia
- `standard-wzorce-repo` — wzorzec sondy i jej testów

## Luki

- Chwili włączenia zasilania i chwili naciśnięcia Stop na konsoli API nie
  podaje; pierwszy ślad to odpowiednio `Treadmill connected` i zatrzymanie
  `elapsed_s` ok. 2 s po Stop
- Odliczania po Start API nie odróżnia od postoju: prędkość i czas są zerem
- Nie wiadomo, czy TreadLink jest zasilany z bieżni i restartuje się razem z nią

## Otwarte decyzje

- skąd czas włączenia i Stop na konsoli — dotknięcie przycisku na telefonie albo
  pierwszy ślad w API
- ocena wpisu `Treadmill rejected` po udanym nachyleniu — błąd, wyjątek w
  stronie albo zmiana firmware
- jak strona zapowiada komendy, które sama wysyła do bieżni
