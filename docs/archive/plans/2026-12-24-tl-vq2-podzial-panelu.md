# Podział panelu na pliki - plan implementacji (tl-vq2)

**Cel:** Panel WWW składa się z plików HTML, CSS i JS poniżej 500 linii, a
urządzenie serwuje go jak dziś.

**Architektura:** Style trafiają do `panel.css`, a skrypt do plików w
`web/js/`. Skrypt budowania skleja pliki JS w jeden `app.js` według listy
`app.js.list` i gzipuje wszystkie trzy pliki panelu. Urządzenie serwuje `/`,
`/panel.css` i `/app.js`; testy ładują skrypt z tej samej listy.

**Stack:** ESP-IDF `esp_http_server`, PlatformIO pre-skrypt w Pythonie, CMake
`file(ARCHIVE_CREATE)`, testy `node --test` i `python3 unittest`.

**Spec:** brak — plan-only z ticketu tl-vq2

**Waga review:** trójka — T1: tak (`export const html` w
`tools/panel_harness.mjs` zmienia treść z surowego `index.html` na stronę
złożoną; `git grep "html.replace"` trafia w `tools/panel_layout.test.mjs:136`,
gdzie plan zmienia tylko komentarz); T1z: nie; T2: nie (brak zmiany zapisanego
stanu)

## Global constraints

- Żaden plik panelu (HTML/CSS/JS) nie przekracza 500 linii.
- Panel wygląda i działa jak dziś, wszystkie obecne testy panelu przechodzą.
- Pliki CSS/JS serwowane z urządzenia osobno, gzip, po wgraniu nowego firmware
  przeglądarka od razu bierze nowe wersje.
- Panel sprawdzony ręcznie na urządzeniu (telefon + tablet bieżni).
- Rekomendacja biblioteki zapisana w tickecie tl-s4z i w ustaleniach planu.
- Pliki JS sklejane przy budowaniu w jeden app.js.
- Limit 500 linii na plik panelu (HTML/CSS/JS, bez vendor/) pilnuje test w
  check i CI.
- Bibliotek ani vendor/ w tym tickecie nie dodajemy.

## File Structure

- `components/web_server/web/index.html` — szkielet HTML panelu; druga
  odpowiedzialność: style ze skryptem w jednym pliku → podział: Task 1; zależy
  od: `components/web_server/web/panel.css`
- `components/web_server/web/panel.css` (nowy) — style panelu; zależy od: brak
- `components/web_server/web/js/common.js` (nowy) — trzyma pomocniki wspólne dla
  skryptów panelu; zależy od: brak
- `components/web_server/web/js/telemetry.js` (nowy) — rysuje siatkę danych
  biegu; zależy od: `components/web_server/web/js/common.js`
- `components/web_server/web/js/workout.js` (nowy) — prowadzi kartę treningu;
  zależy od: `components/web_server/web/js/common.js`
- `components/web_server/web/js/wake-lock.js` (nowy) — utrzymuje włączony ekran
  przy połączonej bieżni; zależy od: brak
- `components/web_server/web/js/status.js` (nowy) — odświeża widok stanu
  urządzenia; zależy od: `components/web_server/web/js/telemetry.js`,
  `components/web_server/web/js/workout.js`,
  `components/web_server/web/js/wake-lock.js`
- `components/web_server/web/js/scan.js` (nowy) — prowadzi wybór bieżni; zależy
  od: `components/web_server/web/js/common.js`
- `components/web_server/web/js/settings.js` (nowy) — prowadzi formularz
  ustawień; zależy od: `components/web_server/web/js/common.js`
- `components/web_server/web/js/control.js` (nowy) — prowadzi ręczne sterowanie
  bieżnią; zależy od: `components/web_server/web/js/common.js`
- `components/web_server/web/js/simulate.js` (nowy) — prowadzi symulację danych
  bieżni; zależy od: `components/web_server/web/js/common.js`
- `components/web_server/web/js/boot.js` (nowy) — uruchamia panel po załadowaniu
  skryptów; zależy od: `components/web_server/web/js/status.js`,
  `components/web_server/web/js/settings.js`,
  `components/web_server/web/js/control.js`,
  `components/web_server/web/js/simulate.js`
- `components/web_server/web/app.js.list` (nowy) — podaje kolejność sklejania
  skryptów panelu; zależy od: brak
- `tools/panel_bundle.py` (nowy) — skleja skrypty panelu według listy; zależy
  od: `components/web_server/web/app.js.list`
- `tools/panel_bundle_test.py` (nowy) — dowodzi sklejania skryptów panelu;
  zależy od: `tools/panel_bundle.py`
- `tools/panel_gzip.py` — przygotowuje pliki panelu do osadzenia w firmware;
  zależy od: `tools/panel_bundle.py`
- `platformio.ini` — wymienia pliki osadzane w firmware; zależy od: brak
- `components/web_server/CMakeLists.txt` — osadza pliki panelu w komponencie;
  zależy od: brak
- `components/web_server/pwa_assets.c` — serwuje osadzone pliki panelu; zależy
  od: brak
- `tools/panel_harness.mjs` — ładuje panel do testów w Node; zależy od:
  `components/web_server/web/index.html`,
  `components/web_server/web/panel.css`, `tools/panel_bundle.py`
- `tools/panel_render.test.mjs` — dowodzi renderowania panelu; zależy od:
  `tools/panel_harness.mjs`
- `tools/panel_workout.test.mjs` — dowodzi karty treningu; → bez kodu:
  komentarz nagłówka; zależy od: `tools/panel_harness.mjs`
- `tools/panel_layout.test.mjs` — mierzy układ widoku treningu w Chrome; → bez
  kodu: komentarz nagłówka; zależy od: `tools/panel_harness.mjs`
- `tools/panel_wake_lock_test.mjs` — dowodzi bloku Wake Lock; → bez kodu:
  ścieżka czytanego pliku; zależy od:
  `components/web_server/web/js/wake-lock.js`
- `tools/pwa_assets_test.py` — dowodzi odwołań strony do plików panelu; zależy
  od: `components/web_server/web/index.html`,
  `components/web_server/web/panel.css`
- `tools/panel_size.test.mjs` (nowy) — pilnuje limitu linii plików panelu;
  zależy od: brak
- `.aby/settings.json` — wymienia testy bramki `check`; zależy od: brak
- `.github/workflows/build.yml` — uruchamia testy w CI; zależy od: brak
- `README.md` — opisuje budowanie panelu; zależy od: brak
- `docs/archive/discovery/plans/2026-12-24-tl-vq2-ustalenia.md` — zapisuje ustalenia
  planu; → bez kodu: rekomendacja biblioteki jako decyzja; zależy od: brak

---

## Task 1: Style panelu w osobnym pliku serwowanym z urządzenia

**Pliki:**

- Utwórz: `components/web_server/web/panel.css`
- Zmodyfikuj: `components/web_server/web/index.html:12-109`
- Zmodyfikuj: `tools/panel_gzip.py:9-17`
- Zmodyfikuj: `platformio.ini:12-18`
- Zmodyfikuj: `components/web_server/CMakeLists.txt:9-10`
- Zmodyfikuj: `components/web_server/pwa_assets.c:8-36`
- Zmodyfikuj: `components/web_server/pwa_assets.c:85-116`
- Zmodyfikuj: `tools/panel_harness.mjs:5-8`
- Test: `tools/pwa_assets_test.py`
- Test: `tools/panel_render.test.mjs`

**Interfejsy:**

- Konsumuje: `export const html` z `tools/panel_harness.mjs:7` (dziś surowa
  treść `index.html`); używają go `tools/panel_render.test.mjs:10` i
  `tools/panel_layout.test.mjs:136`.
- Produkuje: trasa `GET /panel.css` (`Content-Type: text/css`,
  `Content-Encoding: gzip`, `Cache-Control: no-cache`); symbole
  `_binary_panel_css_gz_start` i `_binary_panel_css_gz_end`; plik budowania
  `.pio/panel/panel.css.gz`; `export const html` jako strona z treścią
  `panel.css` w bloku `<style>` zamiast znacznika `<link rel="stylesheet">`;
  `tools/panel_gzip.py` z listą par wejście → wyjście, do której kolejny task
  dopisuje plik.

**Wzorce:**

- `components/web_server/pwa_assets.c` - wpis `s_index` z trasą `uri_index`:
  ten sam układ pól dla nowego zasobu.
- `tools/pwa_assets_test.py` - testy `test_panel_links_*`: asercja dosłownego
  znacznika w `index.html`.

**Reguły stosowalne:**

- `clean-code` — pętla po parach w `panel_gzip.py` zamiast powielonego bloku.
- `tdd` — testy znacznika i strony testowej powstają przed przeniesieniem stylów.
- `tests` — nowe przypadki sprawdzają zachowanie widoczne dla przeglądarki.
- `languages` — komentarze i nazwy w kodzie po angielsku.

**Tryb wykonania (rekomendacja):** subagent-per-task — izolowany wynik z
własnymi testami.

**Wykonawca (rekomendacja):** claude / standard — kod według przypadków i
wzorca `pwa_assets.c`.

- [ ] **Krok 1: Napisz failing test**

Plik `tools/pwa_assets_test.py`, przypadki:

- `test_panel_links_stylesheet` — wynik: `index.html` zawiera dosłownie
  `<link rel="stylesheet" href="panel.css">`
- `test_panel_has_no_inline_styles` — wynik: `index.html` nie zawiera `<style`
- `test_stylesheet_has_rules` — wynik: `panel.css` zawiera `.multi-step .wk-row`

Plik `tools/panel_render.test.mjs`, przypadek:

- `test page carries the styles inline` — wynik: `html` zawiera `<style>` oraz
  `.multi-step .wk-row`, nie zawiera `href="panel.css"`

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
python3 tools/pwa_assets_test.py
```

Oczekiwany wynik: kod niezerowy, bo `index.html` nie ma znacznika arkusza, a
`panel.css` nie istnieje.

```bash
node --test tools/panel_render.test.mjs
```

Oczekiwany wynik: kod 0. Przypadek `test page carries the styles inline`
przechodzi już przed zmianą, bo `html` to dziś `index.html` ze stylami w
`<style>`: to strażnik kontraktu `html`, z którego korzysta
`tools/panel_layout.test.mjs:136`. Ma przechodzić także po przeniesieniu
stylów; pada, gdy `index.html` dostanie znacznik arkusza, a harness nie wstawi
treści `panel.css`.

- [ ] **Krok 3: Zaimplementuj minimalnie**

- `panel.css` dostaje treść bloku `<style>` z `index.html` bez zmian, bez
  znaczników `<style>` i `</style>`; w `index.html` blok zastępuje jedna linia
  `<link rel="stylesheet" href="panel.css">` w tym samym miejscu `<head>`.
- `tools/panel_gzip.py` gzipuje listę par: `index.html` →
  `.pio/panel/index.html.gz`, `panel.css` → `.pio/panel/panel.css.gz`; warunek
  świeżości z linii 14-17 liczy się osobno dla każdej pary.
- `platformio.ini` i `CMakeLists.txt` dostają wpis `.pio/panel/panel.css.gz`
  obok `index.html.gz`; komentarz w `CMakeLists.txt:9` obejmuje oba pliki.
- `pwa_assets.c`: zasób `s_panel_css` z `content_type` `text/css`,
  `cache_control` `no-cache`, `content_encoding` `gzip`; trasa `/panel.css`
  dopisana do tablicy `routes`. Komentarz nad `s_index` obejmuje oba zasoby.
- `tools/panel_harness.mjs`: `html` powstaje z `index.html` przez zamianę
  znacznika arkusza na `<style>` + treść `panel.css` + `</style>`. Zamiana
  używa funkcji jako drugiego argumentu `replace`, bo treść może zawierać `$`.
  Brak znacznika w `index.html` rzuca błąd
  `index.html has no panel.css link`.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
python3 tools/pwa_assets_test.py &&
  node --test tools/panel_render.test.mjs &&
  node --test tools/panel_workout.test.mjs &&
  node --test tools/panel_layout.test.mjs &&
  pio run
```

Oczekiwany wynik: kod 0; test układu przechodzi tylko ze stylami na stronie, a
`pio run` dowodzi osadzenia symbolu `_binary_panel_css_gz_start`.

- [ ] **Krok 5: Commit**

```bash
git add components/web_server/web/panel.css &&
git add components/web_server/web/index.html &&
git add tools/panel_gzip.py &&
git add platformio.ini &&
git add components/web_server/CMakeLists.txt &&
git add components/web_server/pwa_assets.c &&
git add tools/panel_harness.mjs &&
git add tools/pwa_assets_test.py &&
git add tools/panel_render.test.mjs &&
  git commit -m "refactor: tl-vq2 style panelu w panel.css"
```

---

## Task 2: Skrypt panelu w plikach sklejanych w app.js

**Pliki:**

- Utwórz: `components/web_server/web/js/common.js`
- Utwórz: `components/web_server/web/js/telemetry.js`
- Utwórz: `components/web_server/web/js/workout.js`
- Utwórz: `components/web_server/web/js/wake-lock.js`
- Utwórz: `components/web_server/web/js/status.js`
- Utwórz: `components/web_server/web/js/scan.js`
- Utwórz: `components/web_server/web/js/settings.js`
- Utwórz: `components/web_server/web/js/control.js`
- Utwórz: `components/web_server/web/js/simulate.js`
- Utwórz: `components/web_server/web/js/boot.js`
- Utwórz: `components/web_server/web/app.js.list`
- Utwórz: `tools/panel_bundle.py`
- Zmodyfikuj: `components/web_server/web/index.html`
- Zmodyfikuj: `tools/panel_gzip.py`
- Zmodyfikuj: `platformio.ini:12-18`
- Zmodyfikuj: `components/web_server/CMakeLists.txt:9-10`
- Zmodyfikuj: `components/web_server/pwa_assets.c`
- Zmodyfikuj: `tools/panel_harness.mjs:1-8`
- Zmodyfikuj: `tools/panel_wake_lock_test.mjs:6-21`
- Zmodyfikuj: `tools/panel_render.test.mjs:1`
- Zmodyfikuj: `tools/panel_workout.test.mjs:1`
- Zmodyfikuj: `tools/panel_layout.test.mjs:1`
- Zmodyfikuj: `.aby/settings.json:41`
- Zmodyfikuj: `.github/workflows/build.yml:27`
- Zmodyfikuj: `README.md:315-327`
- Test: `tools/panel_bundle_test.py`
- Test: `tools/pwa_assets_test.py`

**Interfejsy:**

- Konsumuje: `tools/panel_gzip.py` z listą par wejście → wyjście i warunkiem
  świeżości na parę; `export const html` z `tools/panel_harness.mjs` jako strona
  ze stylami inline; tabela zasobów i tablica `routes` w
  `components/web_server/pwa_assets.c`.
- Produkuje: `bundle_scripts(web_dir) -> str` w `tools/panel_bundle.py`: treść
  plików z `app.js.list` w kolejności listy; błąd to wyjątek
  `PanelBundleError` z komunikatem.
- Produkuje: `python3 tools/panel_bundle.py` wypisuje sklejony skrypt panelu na
  stdout, kod 0; przy błędzie `panel_bundle: <komunikat>` na stderr, kod 1.
  Program nie przyjmuje argumentów: bierze `components/web_server/web`
  względem położenia własnego pliku, więc działa z każdego katalogu roboczego.
- Produkuje: format `app.js.list`: jedna ścieżka względem
  `components/web_server/web/` na linię, puste linie pomijane.
- Produkuje: trasa `GET /app.js` (`Content-Type: text/javascript`,
  `Content-Encoding: gzip`, `Cache-Control: no-cache`); symbole
  `_binary_app_js_gz_start` i `_binary_app_js_gz_end`; pliki budowania
  `.pio/panel/app.js` i `.pio/panel/app.js.gz`.
- Produkuje: `export const html` jako strona ze skryptem inline między
  `<script>` a `</script>`; `loadPanel(overrides)` bez zmiany sygnatury.

**Wzorce:**

- `tools/cmake_cache_guard.py` z `tools/cmake_reconfigure.py` - czysta logika w
  module testowanym przez `unittest`, pre-skrypt importuje ją przez
  `sys.path.insert`.
- `tools/cmake_cache_guard_test.py` - testy na katalogu tymczasowym.
- `components/web_server/pwa_assets.c` - wpis zasobu z trasą.

**Reguły stosowalne:**

- `clean-code` — każdy plik `js/` ma jedną odpowiedzialność z listy w Kroku 3.
- `tdd` — testy sklejania i znacznika powstają przed przeniesieniem skryptu.
- `tests` — testy panelu ładują ten sam sklejony skrypt, który trafia do
  firmware.
- `documentation` — README i komentarze nagłówków testów opisują nowe źródło
  skryptu w tym samym commicie.
- `languages` — komentarze, nazwy i komunikaty błędów po angielsku.

**Tryb wykonania (rekomendacja):** subagent-per-task — duży, izolowany wynik.

**Wykonawca (rekomendacja):** claude / standard — przeniesienie kodu według
listy plus mały moduł według przypadków testowych.

- [ ] **Krok 1: Napisz failing test**

Plik `tools/panel_bundle_test.py` (katalog tymczasowy jako `web_dir`),
przypadki:

- `test_bundle_follows_list_order` — stan: `js/a.js` = `let a;\n`, `js/b.js` =
  `let b;\n`, lista `js/b.js`, `js/a.js`; wynik: `let b;\nlet a;\n`
- `test_file_without_final_newline_gets_one` — stan: `js/a.js` = `let a;`,
  `js/b.js` = `let b;\n`, lista `js/a.js`, `js/b.js`; wynik: `let a;\nlet b;\n`
- `test_blank_list_lines_are_skipped` — stan: lista z pustą linią między
  wpisami; wynik: jak bez pustej linii
- `test_listed_file_must_exist` — stan: lista `js/a.js`, brak pliku; wynik:
  `PanelBundleError` z komunikatem `js/a.js from app.js.list does not exist`
- `test_missing_list_is_an_error` — stan: katalog bez `app.js.list`; wynik:
  `PanelBundleError` z komunikatem `app.js.list does not exist`
- `test_script_outside_list_is_an_error` — stan: `js/a.js` i `js/b.js`, lista
  `js/a.js`; wynik: `PanelBundleError` z komunikatem
  `js/b.js is missing from app.js.list`
- `test_panel_bundle_holds_every_script` — stan: prawdziwy
  `components/web_server/web`; wynik: tekst zawiera `function poll(` oraz
  `function renderWorkout(`

Plik `tools/pwa_assets_test.py`, przypadki:

- `test_panel_loads_bundled_script` — wynik: `index.html` zawiera dosłownie
  `<script src="app.js"></script>`
- `test_panel_has_no_inline_script` — wynik: `index.html` nie zawiera `<script>`

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
python3 tools/panel_bundle_test.py
```

Oczekiwany wynik: kod niezerowy, bo moduł `panel_bundle` nie istnieje.

```bash
python3 tools/pwa_assets_test.py
```

Oczekiwany wynik: kod niezerowy, bo `index.html` nie ma znacznika
`<script src="app.js"></script>` i nadal zawiera `<script>`.

- [ ] **Krok 3: Zaimplementuj minimalnie**

Skrypt z `index.html` (blok między `<script>` a `</script>`) trafia do plików
bez zmiany treści funkcji; w `index.html` blok zastępuje jedna linia
`<script src="app.js"></script>`. Podział:

- `js/common.js`: `$`, zmienne `isMph`, `tmConnected`, `workoutState`,
  `showToast`, `esc`, `toggleSettings`, `toggleLog`, `toggleCtrl`, `toggleSim`.
- `js/telemetry.js`: od `setVal` do `clearDataGrid`.
- `js/workout.js`: od `WORKOUT_VIEWS` do `stopWorkout`.
- `js/wake-lock.js`: blok od `// wake-lock:start` do `// wake-lock:end` razem ze
  znacznikami; komentarz znacznika początku nadal wskazuje test.
- `js/status.js`: `lastLogId`, od `updateStatus` do `pollLog`.
- `js/scan.js`: `rssiIcon`, od `doScan` do `doDisconnectAndScan`.
- `js/settings.js`: `loadConfig`, `saveConfig`, `toggleStaFields`.
- `js/control.js`: sekcja `// --- Treadmill Control ---` bez końcowych wywołań
  `ctrlSetupSlider();` i `buildPresets();`.
- `js/simulate.js`: sekcja `// --- Simulate ---` do końca `simStop`.
- `js/boot.js`: `ctrlSetupSlider();`, `buildPresets();`, potem reszta skryptu od
  `simSetupSlider();` do końca, w tej kolejności.

`app.js.list` wymienia pliki w kolejności powyższej listy.

- `bundle_scripts`: plik bez końcowego znaku nowej linii dostaje go przy
  sklejaniu; kontrola plików spoza listy obejmuje pliki `*.js` w `js/`
  rekurencyjnie i biegnie po kontroli istnienia wpisów.
- `tools/panel_gzip.py` zapisuje wynik `bundle_scripts` do `.pio/panel/app.js`
  tylko wtedy, gdy treść różni się od zapisanej, potem gzipuje parę
  `.pio/panel/app.js` → `.pio/panel/app.js.gz` zwykłym warunkiem świeżości.
  `PanelBundleError` przerywa budowanie: `panel_bundle: <komunikat>` na stderr,
  potem `env.Exit(1)`.
- `tools/panel_bundle.py` uruchomiony jako program wyznacza katalog panelu z
  `os.path.dirname(os.path.abspath(__file__))`, nie z katalogu roboczego.
- `platformio.ini`, `CMakeLists.txt`: wpis `.pio/panel/app.js.gz` obok
  pozostałych plików panelu.
- `pwa_assets.c`: zasób `s_app_js` z `content_type` `text/javascript`,
  `cache_control` `no-cache`, `content_encoding` `gzip`; trasa `/app.js` w
  tablicy `routes`. `max_uri_handlers` zostaje: 23 trasy z 24.
- `tools/panel_harness.mjs`: skrypt to stdout komendy
  `python3 <ścieżka bezwzględna tools/panel_bundle.py>` uruchomionej przez
  `spawnSync`; ścieżka powstaje z `import.meta.url` jak `INDEX_HTML`, więc
  testy działają z każdego katalogu roboczego. Kod niezerowy rzuca błąd z
  treścią stderr. `html` dostaje `<script>` + skrypt + `</script>` w miejscu
  znacznika `<script src="app.js"></script>`, zamiana przez funkcję jako drugi
  argument `replace` (treść skryptu może zawierać sekwencje `$` traktowane
  specjalnie przez `replace`). Brak znacznika `<script src="app.js"></script>`
  w `index.html` rzuca błąd `index.html has no app.js script tag`. Komentarz w
  linii 1 opisuje nowe źródło skryptu.
- `tools/panel_render.test.mjs:1`, `tools/panel_workout.test.mjs:1`,
  `tools/panel_layout.test.mjs:1`: komentarz nagłówka wskazuje panel
  (`index.html` ze skryptami `js/` z `app.js.list`) zamiast skryptu w
  `index.html`; reszta pliku bez zmian.
- `tools/panel_wake_lock_test.mjs`: czyta `js/wake-lock.js`; komunikat asercji
  to `js/wake-lock.js has no wake-lock block`.
- `.aby/settings.json:41` i `.github/workflows/build.yml:27`: po
  `python3 tools/pwa_assets_test.py` dochodzi
  `&& python3 tools/panel_bundle_test.py`.
- `README.md`: wiersz `panel_gzip.py` drzewa `tools/` brzmi
  `# Bundles and gzips the web UI before every pio run build`; nowy wiersz
  `panel_bundle.py` z opisem `# Joins the panel scripts listed in app.js.list`;
  wiersz `web_server/` bez zmian.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
python3 tools/panel_bundle_test.py &&
  python3 tools/pwa_assets_test.py &&
  node --test tools/panel_wake_lock_test.mjs &&
  node --test tools/panel_render.test.mjs &&
  node --test tools/panel_workout.test.mjs &&
  node --test tools/panel_layout.test.mjs &&
  ! grep -q '<script>' components/web_server/web/index.html &&
  pio run
```

Oczekiwany wynik: kod 0; testy panelu przechodzą na sklejonym skrypcie, a
`pio run` dowodzi osadzenia `_binary_app_js_gz_start`.

- [ ] **Krok 5: Commit**

```bash
git add components/web_server/web &&
git add tools/panel_bundle.py &&
git add tools/panel_bundle_test.py &&
git add tools/panel_gzip.py &&
git add platformio.ini &&
git add components/web_server/CMakeLists.txt &&
git add components/web_server/pwa_assets.c &&
git add tools/panel_harness.mjs &&
git add tools/panel_wake_lock_test.mjs &&
git add tools/panel_render.test.mjs &&
git add tools/panel_workout.test.mjs &&
git add tools/panel_layout.test.mjs &&
git add tools/pwa_assets_test.py &&
git add .aby/settings.json &&
git add .github/workflows/build.yml &&
git add README.md &&
  git commit -m "refactor: tl-vq2 skrypt panelu w plikach sklejanych w app.js"
```

---

## Task 3: Test limitu 500 linii w bramce check i CI

**Pliki:**

- Zmodyfikuj: `.aby/settings.json:41`
- Zmodyfikuj: `.github/workflows/build.yml:27`
- Zmodyfikuj: `README.md:315-327`
- Test: `tools/panel_size.test.mjs`

**Interfejsy:**

- Konsumuje: katalog `components/web_server/web/` z plikami `index.html`,
  `panel.css`, `js/*.js`, każdy poniżej 500 linii.
- Produkuje: komenda `node --test tools/panel_size.test.mjs` z kodem 0, gdy
  żaden plik panelu nie przekracza limitu.

**Wzorce:**

- `tools/panel_wake_lock_test.mjs` - nagłówek z komendą uruchomienia, układ
  `node:test` z `node:assert/strict`.

**Reguły stosowalne:**

- `tests` — test dowodzi też własnej reguły na katalogu tymczasowym, nie tylko
  bieżącego stanu repo.
- `documentation` — README wymienia nowy test w drzewie `tools/`.

**Tryb wykonania (rekomendacja):** subagent-per-task — osobny plik testu.

**Wykonawca (rekomendacja):** claude / standard — test według przypadków.

**Bez TDD:** produktem tasku jest sam test, który na podzielonym panelu od
razu przechodzi; jego regułę dowodzą przypadki na katalogu tymczasowym.

- [ ] **Krok 3: Zaimplementuj minimalnie**

Plik `tools/panel_size.test.mjs`, przypadki (funkcja pomocnicza w pliku testu
zwraca pliki ponad limitem dla podanego katalogu):

- `panel files stay within 500 lines` — stan: prawdziwy
  `components/web_server/web`; wynik: brak plików ponad limitem, komunikat
  asercji wymienia każdy plik jako `<ścieżka> has <n> lines, the limit is 500`
- `a file of 501 lines is reported` — stan: katalog tymczasowy z `js/big.js` o
  501 liniach; wynik: lista z `js/big.js`
- `a file of 500 lines passes` — stan: `page.html` o 500 liniach; wynik: pusta
  lista
- `vendor files are skipped` — stan: `vendor/lib.js` o 501 liniach; wynik:
  pusta lista
- `other file types are skipped` — stan: `icon.svg` o 501 liniach; wynik: pusta
  lista

- Sprawdzane rozszerzenia: `.html`, `.css`, `.js`; katalogi przeglądane
  rekurencyjnie, katalog o nazwie `vendor` pomijany na każdym poziomie.
- Liczba linii to liczba znaków nowej linii plus jeden, gdy plik nie kończy się
  znakiem nowej linii.
- `.aby/settings.json:41` i `.github/workflows/build.yml:27`: po
  `node --test tools/panel_layout.test.mjs` dochodzi
  `&& node --test tools/panel_size.test.mjs`.
- `README.md`: drzewo `tools/` dostaje wiersz `panel_size.test.mjs` z opisem
  `# Fails when a panel file exceeds 500 lines`.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
node --test tools/panel_size.test.mjs &&
  grep -q 'panel_size.test.mjs' .aby/settings.json &&
  grep -q 'panel_size.test.mjs' .github/workflows/build.yml
```

Oczekiwany wynik: kod 0, przechodzą wszystkie przypadki z Kroku 3.

- [ ] **Krok 5: Commit**

```bash
git add tools/panel_size.test.mjs &&
git add .aby/settings.json &&
git add .github/workflows/build.yml &&
git add README.md &&
  git commit -m "tl-vq2: test limitu 500 linii plików panelu"
```

---

## Task 4: Panel sprawdzony na urządzeniu

**Pliki:**

- Zmodyfikuj: `docs/archive/discovery/plans/2026-12-24-tl-vq2-ustalenia.md:98-112`
- Zmodyfikuj: `docs/archive/discovery/plans/2026-12-24-tl-vq2-ustalenia.md:157-182`

**Interfejsy:**

- Konsumuje: firmware z trasami `/`, `/panel.css`, `/app.js`.
- Konsumuje: notatka ticketu tl-s4z zaczynająca się od
  `Rekomendacja biblioteki pod wdrożenie tego ekranu (z tl-vq2` — już zapisana
  (`bd show tl-s4z`), task jej nie dopisuje, tylko sprawdza.
- Produkuje: wpis pamięci beads z wersją Chrome tabletu bieżni.
- Produkuje: rekomendacja biblioteki w ustaleniach planu jako decyzja, nie
  pytanie otwarte.

**Wzorce:**

- `tools/tablet-probe/index.html` - strona wypisująca `navigator.userAgent` na
  tablecie.

**Reguły stosowalne:**

- `documentation` — ustalenia przestają podawać rozstrzygniętą decyzję jako
  otwartą.

**Tryb wykonania (rekomendacja):** inline-batch — wymaga użytkownika przy
bieżni.

**Wykonawca (rekomendacja):** claude / standard — prowadzenie testu ręcznego z
użytkownikiem.

**Bez TDD:** wyglądu na prawdziwym telefonie i tablecie nie sprawdzi skrypt.

- [ ] **Krok 3: Wgraj firmware i sprawdź panel**

- Wgraj firmware z brancha skillem `flash-firmware`.
- Sprawdź odpowiedzi urządzenia komendą z Kroku 4.
- Poproś użytkownika o otwarcie panelu na telefonie i na tablecie bieżni.
  Lista do potwierdzenia na każdym: strona wygląda jak przed zmianą; status i
  dane odświeżają się co sekundę; karty Ustawienia, Log, Sterowanie i Symulacja
  rozwijają się; skan bieżni działa; konsola przeglądarki bez błędów.
- Poproś o otwarcie panelu na telefonie i tablecie naraz: oba odświeżają status.
- Poproś o wersję Chrome z tabletu (`chrome://version` albo strona
  `tools/tablet-probe`).
- `docs/archive/discovery/plans/2026-12-24-tl-vq2-ustalenia.md`: sekcja
  `### Biblioteka komponentów pod ekran z tl-s4z` dostaje punkt zaczynający
  się dosłownie od `Rekomendacja: Preact 10 + htm` z treścią decyzji z notatek
  tl-vq2: zwykłe skrypty w `vendor/` panelu, 5,6 KB gzip, bez kroku budowania,
  decyzja użytkownika 2026-12-24; odrzucone: czysty JS, odłożenie decyzji;
  `vendor/` poza limitem 500 linii; wdrożenie przy tl-s4z. Z sekcji
  `## Otwarte decyzje` znika punkt `Biblioteka pod ekran z tl-s4z`.

- [ ] **Krok 4: Zweryfikuj i zapisz wynik**

```bash
check() {
  curl -fsS --compressed -o /dev/null -D /tmp/h.txt "http://tread.local/$1" &&
    grep -qi '^content-encoding: gzip' /tmp/h.txt &&
    grep -qi '^cache-control: no-cache' /tmp/h.txt
}
check panel.css && check app.js
```

Oczekiwany wynik: kod 0, bo obie odpowiedzi to 2xx (`-f` daje kod niezerowy
przy 404 albo 500) i niosą `Content-Encoding: gzip` oraz
`Cache-Control: no-cache`.

```bash
bd remember --key centr-runr-s-tablet-chrome "<wersja Chrome z tabletu>" &&
  bd memories chrome
```

Oczekiwany wynik: kod 0; lista zawiera wpis z wersją. Wynik testu ręcznego
trafia do raportu tasku.

```bash
FINDINGS=docs/discovery/plans/2026-12-24-tl-vq2-ustalenia.md &&
  bd show tl-s4z > /tmp/tl-s4z.txt &&
  grep -q 'Rekomendacja biblioteki' /tmp/tl-s4z.txt &&
  grep -q 'Rekomendacja: Preact 10 + htm' "$FINDINGS" &&
  ! grep -q 'Biblioteka pod ekran z tl-s4z: Preact' "$FINDINGS"
```

Oczekiwany wynik: kod 0; rekomendacja biblioteki stoi w tickecie tl-s4z i w
ustaleniach planu, a ustalenia nie wymieniają jej już jako pytania otwartego.

- [ ] **Krok 5: Commit**

```bash
git add docs/discovery/plans/2026-12-24-tl-vq2-ustalenia.md &&
  git commit -m "docs: tl-vq2 rekomendacja biblioteki w ustaleniach"
```
