# Ustalenia: tl-vq2

## Obszary

### Układ index.html

- Jeden plik, 1363 linie: `<style>` w liniach 12-109, HTML 110-401, jeden
  `<script>` 402-1361 (`components/web_server/web/index.html:12`, `:109`,
  `:402`, `:1361`).
- Skrypt klasyczny, bez modułów: stan w zmiennych globalnych (`lastLogId`,
  `isMph`, `tmConnected`, `workoutState`), 26 deklaracji na poziomie pliku
  (`components/web_server/web/index.html:403-407`).
- HTML woła funkcje skryptu z 26 atrybutów `onclick`/`oninput`/`onchange`, więc
  funkcje muszą być globalne (`components/web_server/web/index.html:110-401`).
- Sekcje skryptu: dane i telemetria od 409, trening od 526, Wake Lock 710-748,
  status od 750, skan i połączenie od 889, konfiguracja od 959, sterowanie
  bieżnią od 1055, symulacja od 1232
  (`components/web_server/web/index.html:409`, `:526`, `:710`, `:750`, `:889`,
  `:959`, `:1055`, `:1232`).
- Rozruch na końcu skryptu: `simSetupSlider()`, `loadConfig()`,
  `restoreWorkoutText()`, `setInterval(poll, 1000)`,
  `setInterval(pollLog, 2000)`, `beforeunload`, `visibilitychange`
  (`components/web_server/web/index.html:1331-1360`).
- Nagłówek odwołuje się do zasobów ścieżkami względnymi (`favicon.ico`,
  `manifest.webmanifest`) (`components/web_server/web/index.html:7-10`).

### Jak panel trafia do firmware

- `tools/panel_gzip.py` to pre-skrypt PlatformIO: gzipuje jeden plik
  `index.html` do `.pio/panel/index.html.gz`, gdy wejście jest nowsze od wyniku
  (`tools/panel_gzip.py:9-17`).
- Gzip robi CMake:
  `file(ARCHIVE_CREATE ... FORMAT raw COMPRESSION GZip COMPRESSION_LEVEL 9)`
  (`components/web_server/gzip_file.cmake:1-2`).
- Plik osadzają dwa miejsca: `target_add_binary_data`
  (`components/web_server/CMakeLists.txt:10`) i `board_build.embed_files`
  (`platformio.ini:12-18`).
- Pre-skrypty w kolejności `panel_gzip.py`, `cmake_reconfigure.py`
  (`platformio.ini:19-21`); drugi usuwa cache CMake po zmianie plików CMake
  komponentów (`tools/cmake_reconfigure.py:13-16`).
- Slot aplikacji OTA ma 0x3E0000 bajtów (`partitions.csv:5-6`); `index.html` po
  `gzip -9` to 13530 bajtów (pomiar lokalny,
  `components/web_server/web/index.html`).

### Kontrakt tras HTTP zasobów

- `pwa_asset_t` ma pola `start`, `end`, `content_type`, `cache_control`,
  `content_encoding` (NULL: bez nagłówka)
  (`components/web_server/pwa_assets.c:21-27`).
- `index` idzie z `Cache-Control: no-cache` i `Content-Encoding: gzip`, reszta z
  `max-age=86400` (`components/web_server/pwa_assets.c:30-36`).
- `handler_asset(httpd_req_t *req)` bierze zasób z `req->user_ctx` i wysyła go
  jednym `httpd_resp_send` (`components/web_server/pwa_assets.c:66-80`).
- Każdy zasób to osobny `httpd_uri_t` i wpis w tablicy `routes` w
  `pwa_assets_register` (`components/web_server/pwa_assets.c:85-116`).
- Symbole osadzonych plików: `_binary_<nazwa z podkreśleniami>_start/_end`
  (`components/web_server/pwa_assets.c:8-19`).
- Limit tras `config.max_uri_handlers = 24`
  (`components/web_server/web_server.c:160`); zarejestrowanych 21: 3 własne, 2
  control, 4 treadmill, 3 workout, 2 config, 1 ota, 6 PWA
  (`components/web_server/web_server.c:124-128`,
  `components/web_server/pwa_assets.c:111-113`).
- Dopasowanie tras wildcard jest włączone
  (`components/web_server/web_server.c:161`).

### Testy i komendy jakości

- `tools/panel_harness.mjs` czyta `index.html`, wycina skrypt wyrażeniem
  `/<script>([\s\S]*)<\/script>/` i uruchamia go w `vm` na sztucznym DOM;
  eksportuje `html` i `loadPanel(overrides)` (`tools/panel_harness.mjs:5-8`,
  `:29-48`).
- Testy sięgają do funkcji skryptu przez `context.<nazwa>`
  (`tools/panel_render.test.mjs:14-15`).
- `tools/panel_render.test.mjs` wycina też fragment HTML z `html`
  (`tools/panel_render.test.mjs:10`).
- `tools/panel_layout.test.mjs` zapisuje cały `html` do pliku w katalogu
  tymczasowym i mierzy go w headless Chrome; sieć odcina przez
  `html.replace('<script>', ...)` (`tools/panel_layout.test.mjs:90-99`,
  `:135-137`).
- `tools/panel_wake_lock_test.mjs` czyta `index.html` sam i wycina blok między
  znacznikami `// wake-lock:start` i `// wake-lock:end`
  (`tools/panel_wake_lock_test.mjs:6-7`,
  `components/web_server/web/index.html:710`, `:748`).
- `tools/pwa_assets_test.py` sprawdza w `index.html` linki manifestu, ikon i
  logo (`tools/pwa_assets_test.py:41-57`).
- Komenda jakości: `check` w `.aby/settings.json:41`; te same testy w CI
  (`.github/workflows/build.yml:27`), potem `pio run`
  (`.github/workflows/build.yml:30`).
- Żaden test nie ogranicza dziś rozmiaru ani liczby linii plików panelu
  (przeszukano `tools/`).

### Dokumentacja

- README opisuje `panel_gzip.py` jako „Gzips the web UI before every pio run
  build” (`README.md:324`) i `web_server/` jako „HTTP REST API + embedded HTML
  UI” (`README.md:315`).

### Biblioteka komponentów pod ekran z tl-s4z

- Źródło: przegląd w sieci z 2026-12-24 (rejestr npm, bundlephobia, MDN
  browser-compat-data); poza repo, więc bez dowodu `plik:linia`.
- Preact 10.29.8 (npm 2026-08-01) + htm 3.1.1 (2022-04-26): 5,6 KB gzip w dwóch
  plikach UMD, skrypty klasyczne z globalnymi `preact` i `htm`, składnia ES5,
  bez kroku budowania; ładują się w `vm` bez DOM (sprawdzone przez subagenta).
- Preact 11.3.0 (2026-12-05): tylko moduły ES, Chrome 71+, hooks wymagają mapy
  importów (Chrome 89).
- Wymagają nowszego Chrome: lit-html 3.3.3 i VanJS 1.6.2 od 85, Alpine 3.17.6
  od 80 (19 KB), ArrowJS od 86, uhtml od ok. 92.
- Bez utrzymania: petite-vue (ostatnie wydanie 2022), Pico.css (repo
  zarchiwizowane 2026-10-04).
- Solid i Svelte wymagają kompilacji.
- Rekomendacja: Preact 10 + htm jako zwykłe skrypty w `vendor/` panelu (5,6 KB
  gzip, bez kroku budowania), decyzja użytkownika 2026-12-24. Odrzucone: czysty
  JS, odłożenie decyzji. `vendor/` jest poza limitem 500 linii. Wdrożenie przy
  tl-s4z, nie w tl-vq2.
- Wykresy: uPlot 1.6.32 to 21,9 KB i Chrome 85+; godzina treningu co 5 s to 720
  punktów, czyli jedna łamana SVG.
- Panel dziś nie ma bibliotek ani katalogu `vendor/`
  (`components/web_server/web/index.html:402`).
- Gniazda: `CONFIG_LWIP_MAX_SOCKETS=10` (`sdkconfig.seeed_xiao_esp32s3:2000`);
  `web_server_start` nie zmienia `max_open_sockets` ani `lru_purge_enable`
  (`components/web_server/web_server.c:159-164`).

## Zmieniane frazy

- `index.html.gz` — `tools/panel_gzip.py:11`, `platformio.ini:13`,
  `components/web_server/CMakeLists.txt:9-10`
- `index_html_gz_start` — `components/web_server/pwa_assets.c:8`, `:31`
- `<script>` (wycinanie skryptu w testach) — `tools/panel_harness.mjs:8`,
  `tools/panel_layout.test.mjs:136`
- `max_uri_handlers = 24` — `components/web_server/web_server.c:160`
- `wake-lock:start` — `components/web_server/web/index.html:710`,
  `tools/panel_wake_lock_test.mjs:7`

## Istniejące odpowiedniki

- `components/web_server/pwa_assets.c` — tabela zasobów z typem, cache i
  kodowaniem; nowe pliki CSS/JS pasują do niej bez nowego mechanizmu
  (`components/web_server/pwa_assets.c:21-36`).
- `tools/panel_gzip.py` — gzip jednego pliku z warunkiem świeżości; brak pętli
  po wielu plikach (`tools/panel_gzip.py:14-17`).
- `tools/panel_harness.mjs` — ładuje jeden skrypt do jednego kontekstu `vm`;
  brak ładowania wielu plików (`tools/panel_harness.mjs:46`).

## Reguły

- `clean-code` — nowy podział plików JS/CSS, zmiany w C i Pythonie.
- `tdd` — testy panelu zmieniają sposób ładowania skryptu.
- `tests` — zmiana harnessu i testów panelu.
- `documentation` — README opisuje `panel_gzip.py` i osadzony panel.
- `languages` — komentarze i nazwy w nowych plikach.

## Luki

- Wersja Chrome na tablecie bieżni: 159.0.8154.58 (32-bit, Android 10),
  odczytana z `chrome://version` 2026-12-25 przy teście ręcznym tl-vq2; zapisana
  w pamięci beads (`bd memories chrome`). Luka zamknięta.
- Wydajność Preact 10 na Allwinner A133 (Chrome 159) niesprawdzona; zgodność
  składni potwierdzona analizą plików dist, test na urządzeniu przy tl-s4z.

## Otwarte decyzje

- Podział JS: klasyczne skrypty ze wspólnym zakresem globalnym czy moduły ES;
  HTML woła funkcje globalne z atrybutów
  (`components/web_server/web/index.html:110-401`), a testy przez
  `context.<nazwa>` (`tools/panel_render.test.mjs:14`).
- Granice plików JS: sekcje skryptu dają co najmniej 3 pliki pod sufit 500 linii
  (`components/web_server/web/index.html:409`, `:1055`, `:1232`).
- Cache po OTA: `no-cache` jak `index` czy `max-age` z wersją w adresie
  (`components/web_server/pwa_assets.c:30-36`).
- Trasy: osobny `httpd_uri_t` na plik (21 z 24 zajęte) czy jedna trasa wildcard
  dla katalogu (`components/web_server/web_server.c:160-161`).
- Lista plików panelu w trzech miejscach (`tools/panel_gzip.py:9`,
  `platformio.ini:12-18`, `components/web_server/CMakeLists.txt:10`): utrzymywać
  ręcznie czy z jednego źródła.
- Harness testów: sklejać pliki JS w jeden kontekst `vm` w kolejności ze
  znaczników `<script src>` czy z jawnej listy (`tools/panel_harness.mjs:8`,
  `:46`).
- Test układu w Chrome: wstawiać CSS/JS inline do strony tymczasowej czy
  kopiować pliki obok (`tools/panel_layout.test.mjs:90-99`).
- Strażnik sufitu 500 linii: test w `check` czy tylko kryterium ręczne
  (`.aby/settings.json:41`).
- Liczba plików JS a gniazda serwera: każdy plik to osobne żądanie
  (`sdkconfig.seeed_xiao_esp32s3:2000`).
