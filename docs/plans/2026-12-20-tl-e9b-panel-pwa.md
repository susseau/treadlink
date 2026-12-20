# Panel jako PWA - plan implementacji (tl-e9b)

<!-- markdownlint-configure-file
{ "MD013": { "code_blocks": false, "tables": false }, "MD029": false }
-->

**Cel:** panel TreadLink instaluje się na telefonie z <https://tread.m27.casa>
jako aplikacja
z ikoną stopera i nie pozwala ekranowi zgasnąć przy połączonej bieżni.

**Architektura:** manifest i ikony PNG leżą obok `index.html` w
`components/web_server/web/`,
firmware osadza je jak panel i serwuje nowym modułem `pwa_assets.c` (wzorzec
`*_api_register`).
`index.html` linkuje manifest, a JS trzyma Screen Wake Lock, dopóki
`/api/status` zgłasza
połączoną bieżnię.

**Stack:** ESP-IDF `esp_http_server`, CMake `target_add_binary_data`,
PlatformIO,
Web App Manifest, Screen Wake Lock API, Inkscape (jednorazowy eksport PNG).

**Spec:** brak — plan-only z ticketu tl-e9b

**Waga review:** solo — T1: nie (nowe trasy i pliki; `max_uri_handlers` czyta
tylko
`web_server.c`); T1z: nie; T2: nie (nowe artefakty, bez danych)

## Global constraints

- Chrome Android na <https://tread.m27.casa> oferuje „Zainstaluj aplikację”.
- Zainstalowana aplikacja uruchamia się bez paska adresu (standalone) z ikoną
  stopera.
- Przy połączonej bieżni ekran nie gaśnie; po rozłączeniu Wake Lock zwolniony;
  po powrocie
  do karty ponownie nałożony.
- Przez <http://tread.local> panel działa jak dotąd (brak błędów JS, gdy
  wakeLock niedostępny).
- Ikona: własne SVG płaskiego stopera (obudowa czerwono-pomarańczowa, tarcza
  kremowo-błękitna, ciemnoturkusowe wskazówki), nie kopia Flaticon.

## File Structure

- `components/web_server/web/icon.svg` (nowy) — źródło grafiki ikony stopera;
  zależy od: brak
- `components/web_server/web/icon-192.png` (nowy) — ikona 192 px wyeksportowana
  z SVG;
  zależy od: `components/web_server/web/icon.svg`
- `components/web_server/web/icon-512.png` (nowy) — ikona 512 px wyeksportowana
  z SVG;
  zależy od: `components/web_server/web/icon.svg`
- `components/web_server/web/manifest.webmanifest` (nowy) — opisuje aplikację
  dla przeglądarki;
  zależy od: `components/web_server/web/icon-192.png`,
  `components/web_server/web/icon-512.png`
- `components/web_server/pwa_assets.h` (nowy) — deklaruje rejestrację tras PWA;
  zależy od: brak
- `components/web_server/pwa_assets.c` (nowy) — serwuje osadzone pliki PWA;
  zależy od: `components/web_server/pwa_assets.h`,
  `components/web_server/web/manifest.webmanifest`,
  `components/web_server/web/icon-192.png`,
  `components/web_server/web/icon-512.png`,
  `components/web_server/http_routes.h`
- `components/web_server/CMakeLists.txt` — buduje komponent serwera WWW;
  zależy od: `components/web_server/pwa_assets.c`,
  `components/web_server/web/manifest.webmanifest`,
  `components/web_server/web/icon-192.png`,
  `components/web_server/web/icon-512.png`
- `platformio.ini` — konfiguruje build PlatformIO; zależy od:
  `components/web_server/web/manifest.webmanifest`,
  `components/web_server/web/icon-192.png`,
  `components/web_server/web/icon-512.png`
- `components/web_server/web_server.c` — uruchamia serwer HTTP panelu;
  zależy od: `components/web_server/pwa_assets.h`
- `components/web_server/web/index.html` — interfejs panelu w przeglądarce;
  zależy od: `components/web_server/web/manifest.webmanifest`,
  `components/web_server/web/icon-192.png`
- `README.md` — opisuje projekt dla użytkownika; zależy od: brak

---

## Task 1: Instalowalny panel

**Pliki:**

- Utwórz: `components/web_server/web/icon.svg`
- Utwórz: `components/web_server/web/icon-192.png`
- Utwórz: `components/web_server/web/icon-512.png`
- Utwórz: `components/web_server/web/manifest.webmanifest`
- Utwórz: `components/web_server/pwa_assets.h`
- Utwórz: `components/web_server/pwa_assets.c`
- Zmodyfikuj: `components/web_server/CMakeLists.txt:1-9`
- Zmodyfikuj: `platformio.ini:12`
- Zmodyfikuj: `components/web_server/web_server.c:1-22`
- Zmodyfikuj: `components/web_server/web_server.c:209-250`
- Zmodyfikuj: `components/web_server/web/index.html:3-6`
- Zmodyfikuj: `README.md:165-185`

**Interfejsy:**

- Konsumuje: `esp_err_t http_routes_register(httpd_handle_t server, const
  httpd_uri_t *const
  routes[], size_t count)` z `components/web_server/http_routes.h`.
- Produkuje: `esp_err_t pwa_assets_register(httpd_handle_t server)`; trasy GET
  `/manifest.webmanifest`, `/icon-192.png`, `/icon-512.png`.

**Wzorce:**

- `components/web_server/ota_api.h` — nagłówek modułu tras: `#pragma once`,
  include
  `esp_err.h` i `esp_http_server.h`, komentarz nad funkcją `*_register`.
- `components/web_server/web_server.c:27-28` — deklaracja symboli osadzonego
  pliku
  `extern const uint8_t ...[] asm("_binary_<nazwa>_start")`.
- `components/web_server/web_server.c:52-59` — wysyłka osadzonego pliku z
  nagłówkami.
- `components/web_server/web_server.c:233-247` — rejestracja modułu z logiem
  błędu.

**Reguły stosowalne:**

- `clean-code` — handler jeden dla trzech plików przez `user_ctx`, bez kopii
  kodu.
- `documentation` — README opisuje instalację w tym samym commicie.

**Tryb wykonania (rekomendacja):** subagent-per-task — izolowany zestaw nowych
plików i trzech
linii rejestracji.

**Wykonawca (rekomendacja):** claude / cheap — kod podany w całości, zostaje
eksport PNG i build.

**Bez TDD:** handlery zależą od `esp_http_server` i osadzania plików przez build
ESP-IDF,
których natywne testy (`pio test -e native`) nie budują; dowodem jest udany
build firmware,
walidacja manifestu i rozmiarów PNG skryptem, a w Task 3 odpowiedzi tras na
urządzeniu.

- [ ] **Krok 3: Zaimplementuj minimalnie**

Utwórz `components/web_server/web/icon.svg`:

```xml
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 512 512">
  <rect width="512" height="512" fill="#0f1117"/>
  <rect x="134" y="148" width="44" height="44" rx="12" fill="#125a6e" transform="rotate(-45 156 170)"/>
  <rect x="246" y="116" width="20" height="26" fill="#2a8ca0"/>
  <rect x="222" y="96" width="68" height="28" rx="14" fill="#fa6450"/>
  <circle cx="256" cy="286" r="150" fill="#fa6450"/>
  <path d="M256 136a150 150 0 0 1 0 300z" fill="#e0533f"/>
  <circle cx="256" cy="286" r="112" fill="#f3f0e6"/>
  <path d="M256 174a112 112 0 0 1 0 224z" fill="#98d2dc"/>
  <g fill="none" stroke="#125a6e" stroke-width="18" stroke-linecap="round" stroke-linejoin="round">
    <path d="M256 186v22M256 364v22M156 286h22M334 286h22"/>
    <path d="M256 236v50h36"/>
  </g>
</svg>
```

Wyeksportuj PNG (Inkscape jest tylko na maszynie dewelopera; build ich nie
generuje):

```bash
inkscape --export-type=png --export-width=192 --export-filename=components/web_server/web/icon-192.png components/web_server/web/icon.svg &&
  inkscape --export-type=png --export-width=512 --export-filename=components/web_server/web/icon-512.png components/web_server/web/icon.svg
```

Utwórz `components/web_server/web/manifest.webmanifest`:

```json
{
  "id": "./",
  "name": "TreadLink",
  "short_name": "TreadLink",
  "start_url": "./",
  "scope": "./",
  "display": "standalone",
  "background_color": "#0f1117",
  "theme_color": "#0f1117",
  "icons": [
    {"src": "icon-192.png", "sizes": "192x192", "type": "image/png", "purpose": "any"},
    {"src": "icon-512.png", "sizes": "512x512", "type": "image/png", "purpose": "any"},
    {"src": "icon-192.png", "sizes": "192x192", "type": "image/png", "purpose": "maskable"},
    {"src": "icon-512.png", "sizes": "512x512", "type": "image/png", "purpose": "maskable"}
  ]
}
```

Utwórz `components/web_server/pwa_assets.h`:

```c
#pragma once

#include "esp_err.h"
#include "esp_http_server.h"

// Files that make the panel installable as an app: GET /manifest.webmanifest, /icon-192.png, /icon-512.png
esp_err_t pwa_assets_register(httpd_handle_t server);
```

Utwórz `components/web_server/pwa_assets.c`:

```c
#include "pwa_assets.h"
#include "http_routes.h"
#include <stdint.h>

extern const uint8_t manifest_start[] asm("_binary_manifest_webmanifest_start");
extern const uint8_t manifest_end[] asm("_binary_manifest_webmanifest_end");
extern const uint8_t icon_192_start[] asm("_binary_icon_192_png_start");
extern const uint8_t icon_192_end[] asm("_binary_icon_192_png_end");
extern const uint8_t icon_512_start[] asm("_binary_icon_512_png_start");
extern const uint8_t icon_512_end[] asm("_binary_icon_512_png_end");

typedef struct {
    const uint8_t *start;
    const uint8_t *end;
    const char *content_type;
} pwa_asset_t;

static const pwa_asset_t s_manifest = {manifest_start, manifest_end, "application/manifest+json"};
static const pwa_asset_t s_icon_192 = {icon_192_start, icon_192_end, "image/png"};
static const pwa_asset_t s_icon_512 = {icon_512_start, icon_512_end, "image/png"};

static esp_err_t handler_asset(httpd_req_t *req)
{
    const pwa_asset_t *asset = req->user_ctx;
    httpd_resp_set_type(req, asset->content_type);
    // The files change only with a firmware update, so a day of caching costs nothing
    httpd_resp_set_hdr(req, "Cache-Control", "max-age=86400");
    return httpd_resp_send(req, (const char *)asset->start, asset->end - asset->start);
}

static const httpd_uri_t uri_manifest = {
    .uri = "/manifest.webmanifest", .method = HTTP_GET, .handler = handler_asset,
    .user_ctx = (void *)&s_manifest
};
static const httpd_uri_t uri_icon_192 = {
    .uri = "/icon-192.png", .method = HTTP_GET, .handler = handler_asset,
    .user_ctx = (void *)&s_icon_192
};
static const httpd_uri_t uri_icon_512 = {
    .uri = "/icon-512.png", .method = HTTP_GET, .handler = handler_asset,
    .user_ctx = (void *)&s_icon_512
};

esp_err_t pwa_assets_register(httpd_handle_t server)
{
    static const httpd_uri_t *const routes[] = {&uri_manifest, &uri_icon_192, &uri_icon_512};
    return http_routes_register(server, routes, sizeof(routes) / sizeof(routes[0]));
}
```

W `components/web_server/CMakeLists.txt` dopisz `"pwa_assets.c"` na końcu listy
`SRCS`
i pod istniejącym `target_add_binary_data` dodaj:

```cmake
# PWA files are embedded as they are: PNG is already compressed, the manifest is tiny
target_add_binary_data(${COMPONENT_LIB} "${COMPONENT_DIR}/web/manifest.webmanifest" BINARY)
target_add_binary_data(${COMPONENT_LIB} "${COMPONENT_DIR}/web/icon-192.png" BINARY)
target_add_binary_data(${COMPONENT_LIB} "${COMPONENT_DIR}/web/icon-512.png" BINARY)
```

W `platformio.ini` zamień linię `board_build.embed_files` na:

```ini
board_build.embed_files =
    .pio/panel/index.html.gz
    components/web_server/web/manifest.webmanifest
    components/web_server/web/icon-192.png
    components/web_server/web/icon-512.png
```

W `components/web_server/web_server.c` dopisz `#include "pwa_assets.h"` po
`#include "ota_api.h"`, zamień `config.max_uri_handlers = 20;` na:

```c
    config.max_uri_handlers = 24;
```

a po bloku rejestracji `ota_api_register` (przed `ESP_LOGI(TAG, "Web server
started");`)
dodaj:

```c
    err = pwa_assets_register(server);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "PWA assets registration failed: %s", esp_err_to_name(err));
        return err;
    }
```

W `components/web_server/web/index.html` po linii `<title>TreadLink</title>`
dodaj:

```html
<link rel="manifest" href="manifest.webmanifest">
<link rel="apple-touch-icon" href="icon-192.png">
<meta name="theme-color" content="#0f1117">
```

W `README.md` po akapicie kończącym się „the panel has no login.” (sekcja „HTTPS
through
a reverse proxy”) dodaj akapit:

```markdown
Over HTTPS the panel installs as an app: in Chrome choose "Install app", in
Safari "Add to Home Screen". It then opens full screen with its own icon.
Over plain HTTP (`tread.local`) browsers only add a bookmark shortcut.
```

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
python3 -c "import json,struct;m=json.load(open('components/web_server/web/manifest.webmanifest'));assert m['display']=='standalone' and m['start_url']=='./';d='components/web_server/web/';assert struct.unpack('>II',open(d+'icon-192.png','rb').read()[16:24])==(192,192);assert struct.unpack('>II',open(d+'icon-512.png','rb').read()[16:24])==(512,512);print('PWA files OK')" &&
  pio run -e seeed_xiao_esp32s3
```

Oczekiwany output: `PWA files OK`, potem `SUCCESS` buildu firmware.

- [ ] **Krok 5: Commit**

```bash
git add components/web_server/web/icon.svg components/web_server/web/icon-192.png components/web_server/web/icon-512.png components/web_server/web/manifest.webmanifest components/web_server/pwa_assets.h components/web_server/pwa_assets.c components/web_server/CMakeLists.txt platformio.ini components/web_server/web_server.c components/web_server/web/index.html README.md &&
  git commit -m "tl-e9b: panel instalowalny jako PWA: manifest i ikony stopera"
```

---

## Task 2: Wake Lock przy połączonej bieżni

**Pliki:**

- Zmodyfikuj: `components/web_server/web/index.html:377-382`
- Zmodyfikuj: `components/web_server/web/index.html:536-546`
- Zmodyfikuj: `README.md:165-185`

**Interfejsy:**

- Konsumuje: zmienną `tmConnected` ustawianą w `updateStatus(d)`
  (`components/web_server/web/index.html:537`).
- Produkuje: `syncWakeLock()` — wywoływana w `updateStatus` po każdym pollu.

**Wzorce:**

- `components/web_server/web/index.html:640-656` — `async function` z
  `try/catch`
  i `console.error` dla błędu, który nie jest utratą połączenia.

**Reguły stosowalne:**

- `clean-code` — decyzja (`wanted`) oddzielona od nałożenia blokady
  (`acquireWakeLock`).
- `documentation` — README opisuje trzymanie ekranu w tym samym commicie.

**Tryb wykonania (rekomendacja):** inline-batch — kilkanaście linii JS w jednym
pliku.

**Wykonawca (rekomendacja):** claude / cheap — kod podany w całości.

**Bez TDD:** panel nie ma infrastruktury testów JS, a Wake Lock wymaga
przeglądarki z HTTPS
i ekranu; dowodem jest `node --check` skryptu, build firmware i test na
telefonie w Task 3.

- [ ] **Krok 3: Zaimplementuj minimalnie**

W `components/web_server/web/index.html` pod linią `let tmConnected = false;`
dodaj:

```js
// Keeps the phone screen on while the treadmill is connected; navigator.wakeLock exists only
// over HTTPS, and the browser drops the lock itself when the tab is hidden
let wakeLock = null;
let wakeLockPending = false;
```

Przed `function updateStatus(d) {` dodaj:

```js
async function syncWakeLock() {
  if (!('wakeLock' in navigator) || wakeLockPending) return;
  const wanted = tmConnected && !document.hidden;
  if (wanted && !wakeLock) await acquireWakeLock();
  else if (!wanted && wakeLock) await wakeLock.release();
}

async function acquireWakeLock() {
  wakeLockPending = true;
  try {
    wakeLock = await navigator.wakeLock.request('screen');
    wakeLock.addEventListener('release', function() { wakeLock = null; });
  } catch(e) {
    // A refused lock (battery saver, hidden tab) only costs the screen; the next poll retries
    console.warn('Wake Lock unavailable', e);
  } finally {
    wakeLockPending = false;
  }
}

```

W `updateStatus(d)` pod linią `tmConnected = d.treadmill_connected;` dodaj:

```js
  syncWakeLock();
```

Powrót do karty nie potrzebuje osobnego kodu: handler `visibilitychange` woła
`poll()`,
a ten `updateStatus` z `syncWakeLock()`.

W `README.md` na końcu akapitu o instalacji (kończy się „only add a bookmark
shortcut.”)
dopisz zdanie:

```markdown
Over HTTPS the panel also keeps the screen on while the treadmill is connected.
```

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
python3 -c "import re;s=open('components/web_server/web/index.html').read();open('/tmp/tl-e9b-panel.js','w').write(re.search(r'<script>(.*)</script>',s,re.S).group(1))" &&
  node --check /tmp/tl-e9b-panel.js &&
  pio run -e seeed_xiao_esp32s3
```

Oczekiwany output: brak błędów `node --check`, potem `SUCCESS` buildu firmware.

- [ ] **Krok 5: Commit**

```bash
git add components/web_server/web/index.html README.md &&
  git commit -m "tl-e9b: panel trzyma ekran włączony przy połączonej bieżni"
```

---

## Task 3: Weryfikacja na telefonie

**Pliki:** brak nowych/zmienionych — wynik: raport tasku

**Interfejsy:**

- Konsumuje: trasy z Task 1 i `syncWakeLock()` z Task 2 we wgranym firmware.
- Produkuje: brak.

**Wzorce:**

- `skills/flash-firmware` — skill projektu `flash-firmware` wgrywa firmware
  przez OTA.

**Reguły stosowalne:**

- Brak — task tylko weryfikuje, nie zmienia kodu.

**Tryb wykonania (rekomendacja):** inline-batch — wymaga rozmowy z użytkownikiem
przy telefonie.

**Wykonawca (rekomendacja):** claude / cheap — komendy i pytania podane w
całości.

- [ ] **Krok 1: Wgraj firmware przez OTA**

Uruchom skill projektu `flash-firmware` (OTA na `tread.local`).

- [ ] **Krok 2: Sprawdź trasy PWA**

```bash
curl -fsS -o /dev/null -w '%{http_code} %{content_type}\n' http://tread.local/manifest.webmanifest &&
  curl -fsS -o /dev/null -w '%{http_code} %{content_type}\n' http://tread.local/icon-192.png &&
  curl -fsS -o /dev/null -w '%{http_code} %{content_type}\n' http://tread.local/icon-512.png
```

Oczekiwany output: `200 application/manifest+json`, `200 image/png`, `200
image/png`.

- [ ] **Krok 3: Test użytkownika na telefonie**

Poproś użytkownika, by na telefonie w Chrome otworzył <https://tread.m27.casa> i
potwierdził:
(1) menu oferuje „Zainstaluj aplikację”; (2) zainstalowana aplikacja startuje
bez paska adresu
z ikoną stopera; (3) przy połączonej bieżni ekran nie gaśnie dłużej niż
ustawiony czas
wygaszania; (4) <http://tread.local> w przeglądarce działa jak dotąd. Odpowiedzi
zapisz w raporcie
tasku.
