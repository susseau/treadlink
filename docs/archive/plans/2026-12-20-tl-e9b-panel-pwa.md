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
- `tools/pwa_assets_test.py` (nowy) — test plików PWA panelu; zależy od:
  `components/web_server/web/manifest.webmanifest`,
  `components/web_server/web/icon-192.png`,
  `components/web_server/web/icon-512.png`,
  `components/web_server/web/index.html`
- `tools/panel_wake_lock_test.mjs` (nowy) — test bloku Wake Lock panelu;
  zależy od: `components/web_server/web/index.html`
- `.github/workflows/build.yml` — CI uruchamia testy skryptów; zależy od:
  `tools/pwa_assets_test.py`, `tools/panel_wake_lock_test.mjs`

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
- Utwórz: `tools/pwa_assets_test.py`
- Zmodyfikuj: `.github/workflows/build.yml:27`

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

Handlery C zależą od `esp_http_server`, którego natywne testy nie budują;
test tasku sprawdza kontrakt plików (manifest, ikony, link w HTML), a trasy na
urządzeniu sprawdza Task 3.

- [ ] **Krok 1: Napisz failing test**

Utwórz `tools/pwa_assets_test.py` (wzorzec: `tools/cmake_cache_guard_test.py`):

```python
"""Tests the PWA files of the panel. Run: python3 tools/pwa_assets_test.py"""
import json
import os
import struct
import unittest

WEB_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "components", "web_server", "web")
PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"


def read_web_file(name, mode="r"):
    with open(os.path.join(WEB_DIR, name), mode) as f:
        return f.read()


def png_size(name):
    data = read_web_file(name, "rb")
    if data[:8] != PNG_SIGNATURE:
        raise AssertionError(name + " is not a PNG file")
    return struct.unpack(">II", data[16:24])


class PwaAssetsTest(unittest.TestCase):
    def setUp(self):
        self.manifest = json.loads(read_web_file("manifest.webmanifest"))

    def test_manifest_describes_standalone_app(self):
        self.assertEqual(self.manifest["name"], "TreadLink")
        self.assertEqual(self.manifest["display"], "standalone")
        self.assertEqual(self.manifest["start_url"], "./")

    def test_icons_exist_with_declared_size_and_purpose(self):
        declared = set()
        for icon in self.manifest["icons"]:
            width, height = (int(v) for v in icon["sizes"].split("x"))
            self.assertEqual(png_size(icon["src"]), (width, height), icon["src"])
            declared.add((icon["sizes"], icon["purpose"]))
        self.assertEqual(declared, {("192x192", "any"), ("512x512", "any"), ("192x192", "maskable"), ("512x512", "maskable")})

    def test_panel_links_manifest(self):
        self.assertIn('<link rel="manifest" href="manifest.webmanifest">', read_web_file("index.html"))

    def test_panel_links_apple_touch_icon(self):
        self.assertIn('<link rel="apple-touch-icon" href="icon-192.png">', read_web_file("index.html"))


if __name__ == "__main__":
    unittest.main()
```

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
python3 tools/pwa_assets_test.py
```

Oczekiwany output: `FAILED (errors=4)` — `FileNotFoundError` dla
`manifest.webmanifest`.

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
#include "esp_log.h"
#include <stdint.h>

static const char *TAG = "pwa_assets";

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
    esp_err_t err = httpd_resp_set_type(req, asset->content_type);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "%s: setting Content-Type failed: %s", req->uri, esp_err_to_name(err));
        return err;
    }
    // The files change only with a firmware update, so a day of caching costs nothing
    err = httpd_resp_set_hdr(req, "Cache-Control", "max-age=86400");
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "%s: setting Cache-Control failed: %s", req->uri, esp_err_to_name(err));
        return err;
    }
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

W `.github/workflows/build.yml` na końcu komendy kroku „Test scripts”
(linia 27) dopisz `&& python3 tools/pwa_assets_test.py` (poprzedzone spacją).

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
python3 tools/pwa_assets_test.py &&
  pio run -e seeed_xiao_esp32s3
```

Oczekiwany output: `OK` (4 testy), potem `SUCCESS` buildu firmware.

- [ ] **Krok 5: Commit**

```bash
git add components/web_server/web/icon.svg components/web_server/web/icon-192.png components/web_server/web/icon-512.png components/web_server/web/manifest.webmanifest components/web_server/pwa_assets.h components/web_server/pwa_assets.c components/web_server/CMakeLists.txt platformio.ini components/web_server/web_server.c components/web_server/web/index.html README.md tools/pwa_assets_test.py .github/workflows/build.yml &&
  git commit -m "tl-e9b: panel instalowalny jako PWA: manifest i ikony stopera"
```

---

## Task 2: Wake Lock przy połączonej bieżni

**Pliki:**

- Zmodyfikuj: `components/web_server/web/index.html:536-546`
- Zmodyfikuj: `components/web_server/web/index.html:1138-1145`
- Zmodyfikuj: `README.md:165-185`
- Utwórz: `tools/panel_wake_lock_test.mjs`
- Zmodyfikuj: `.github/workflows/build.yml:27`

**Interfejsy:**

- Konsumuje: zmienną `tmConnected` ustawianą w `updateStatus(d)`
  (`components/web_server/web/index.html:537`).
- Produkuje: `syncWakeLock(connected)` — wywoływana w `updateStatus` po
  każdym pollu; blok między znacznikami `// wake-lock:start` i
  `// wake-lock:end` w `index.html`, ładowany przez test.

**Wzorce:**

- `components/web_server/web/index.html:640-656` — `async function` z
  `try/catch`
  i `console.error` dla błędu, który nie jest utratą połączenia.

**Reguły stosowalne:**

- `clean-code` — decyzja (`wakeLockWanted`) oddzielona od nałożenia i
  zwolnienia blokady (`acquireWakeLock`, `releaseWakeLock`).
- `tdd-test-najpierw` — test bloku Wake Lock przed implementacją.
- `documentation` — README opisuje trzymanie ekranu w tym samym commicie.

**Tryb wykonania (rekomendacja):** inline-batch — kilkanaście linii JS w jednym
pliku.

**Wykonawca (rekomendacja):** claude / cheap — kod podany w całości.

Panel nie ma testów JS; task dodaje pierwszy: test w Node ładuje z
`index.html` tylko blok Wake Lock (między znacznikami) z atrapami `navigator`
i `document`. Blok nie czyta zmiennych panelu, stan połączenia dostaje
argumentem.

- [ ] **Krok 1: Napisz failing test**

Utwórz `tools/panel_wake_lock_test.mjs`:

```js
// Tests the Wake Lock block of the panel. Run: node --test tools/panel_wake_lock_test.mjs
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

const html = readFileSync(new URL('../components/web_server/web/index.html', import.meta.url), 'utf8');
const block = html.match(/\/\/ wake-lock:start[\s\S]*?\/\/ wake-lock:end/);

class FakeLock extends EventTarget {
  released = false;

  async release() {
    if (this.released) return;
    this.released = true;
    this.dispatchEvent(new Event('release'));
  }
}

// answers: queued functions that replace the next request() result; by default it grants a new lock
function loadPanel({ withApi = true } = {}) {
  assert.ok(block, 'index.html has no wake-lock block');
  const page = { hidden: false, requests: 0, answers: [], lock: null };
  const wakeLock = {
    request() {
      page.requests++;
      const answer = page.answers.shift();
      if (answer) return answer();
      page.lock = new FakeLock();
      return Promise.resolve(page.lock);
    }
  };
  const navigator = withApi ? { wakeLock } : {};
  const console = { warn() {} };
  const panel = new Function('navigator', 'document', 'console',
    block[0] + '\nreturn { syncWakeLock, held: () => wakeLock };')(navigator, page, console);
  return { page, panel };
}

test('connected treadmill takes the lock once', async () => {
  const { page, panel } = loadPanel();
  await panel.syncWakeLock(true);
  await panel.syncWakeLock(true);
  assert.equal(page.requests, 1);
  assert.equal(panel.held(), page.lock);
});

test('disconnect releases the lock', async () => {
  const { page, panel } = loadPanel();
  await panel.syncWakeLock(true);
  const lock = page.lock;
  await panel.syncWakeLock(false);
  assert.equal(lock.released, true);
  assert.equal(panel.held(), null);
});

test('returning to the tab takes the lock again', async () => {
  const { page, panel } = loadPanel();
  await panel.syncWakeLock(true);
  page.hidden = true;
  await page.lock.release(); // the browser drops the lock with a hidden tab
  await panel.syncWakeLock(true);
  assert.equal(page.requests, 1);
  page.hidden = false;
  await panel.syncWakeLock(true);
  assert.equal(page.requests, 2);
  assert.equal(panel.held(), page.lock);
});

test('refused request is retried on the next status', async () => {
  const { page, panel } = loadPanel();
  page.answers.push(() => Promise.reject(new Error('battery saver')));
  await panel.syncWakeLock(true);
  assert.equal(panel.held(), null);
  await panel.syncWakeLock(true);
  assert.equal(page.requests, 2);
  assert.equal(panel.held(), page.lock);
});

test('disconnect during a pending request releases the granted lock', async () => {
  const { page, panel } = loadPanel();
  let grant;
  page.answers.push(() => new Promise(resolve => { grant = resolve; }));
  const pending = panel.syncWakeLock(true);
  await panel.syncWakeLock(false);
  const lock = new FakeLock();
  grant(lock);
  await pending;
  assert.equal(lock.released, true);
  assert.equal(panel.held(), null);
});

test('browser without Wake Lock API keeps working', async () => {
  const { panel } = loadPanel({ withApi: false });
  await panel.syncWakeLock(true);
  assert.equal(panel.held(), null);
});
```

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
node --test tools/panel_wake_lock_test.mjs
```

Oczekiwany output: `fail 6`, każdy test z `index.html has no wake-lock block`.

- [ ] **Krok 3: Zaimplementuj minimalnie**

W `components/web_server/web/index.html` przed `function updateStatus(d) {`
dodaj:

```js
// wake-lock:start (tools/panel_wake_lock_test.mjs loads this block on its own)
// Keeps the phone screen on while the treadmill is connected; navigator.wakeLock exists only
// over HTTPS, and the browser drops the lock itself when the tab is hidden
let wakeLock = null;
let wakeLockPending = false;
let wakeLockConnected = false;

function wakeLockWanted() {
  return wakeLockConnected && !document.hidden;
}

async function syncWakeLock(connected) {
  wakeLockConnected = connected;
  if (!('wakeLock' in navigator) || wakeLockPending) return;
  if (wakeLockWanted() && !wakeLock) await acquireWakeLock();
  // Also covers a disconnect reported while the request was pending
  if (!wakeLockWanted() && wakeLock) await releaseWakeLock();
}

async function acquireWakeLock() {
  wakeLockPending = true;
  try {
    const lock = await navigator.wakeLock.request('screen');
    lock.addEventListener('release', function() { if (wakeLock === lock) wakeLock = null; });
    wakeLock = lock;
  } catch(e) {
    // A refused lock (battery saver, hidden tab) only costs the screen; the next poll retries
    console.warn('Wake Lock unavailable', e);
  } finally {
    wakeLockPending = false;
  }
}

async function releaseWakeLock() {
  const lock = wakeLock;
  wakeLock = null;
  await lock.release();
}
// wake-lock:end

```

W `updateStatus(d)` pod linią `tmConnected = d.treadmill_connected;` dodaj:

```js
  syncWakeLock(tmConnected);
```

W handlerze `visibilitychange`, w gałęzi `else` pod linią `poll(); pollLog();`,
dodaj:

```js
    // Retake the lock at once; a failed first poll after waking must not leave the screen unlocked
    syncWakeLock(tmConnected);
```

W `README.md` na końcu akapitu o instalacji (kończy się „only add a bookmark
shortcut.”)
dopisz zdanie:

```markdown
Over HTTPS the panel also keeps the screen on while the treadmill is connected.
```

W `.github/workflows/build.yml` na końcu komendy kroku „Test scripts” dopisz
`&& node --test tools/panel_wake_lock_test.mjs` (poprzedzone spacją).

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
node --test tools/panel_wake_lock_test.mjs &&
  python3 tools/pwa_assets_test.py &&
  python3 -c "import re;s=open('components/web_server/web/index.html').read();open('/tmp/tl-e9b-panel.js','w').write(re.search(r'<script>(.*)</script>',s,re.S).group(1))" &&
  node --check /tmp/tl-e9b-panel.js &&
  pio run -e seeed_xiao_esp32s3
```

Oczekiwany output: `pass 6`, `OK` testu PWA, brak błędów `node --check`,
potem `SUCCESS` buildu firmware.

- [ ] **Krok 5: Commit**

```bash
git add components/web_server/web/index.html README.md tools/panel_wake_lock_test.mjs .github/workflows/build.yml &&
  git commit -m "tl-e9b: panel trzyma ekran włączony przy połączonej bieżni"
```

---

## Task 3: Weryfikacja na telefonie

**Pliki:** brak nowych/zmienionych — wynik: raport tasku

**Interfejsy:**

- Konsumuje: trasy z Task 1 i `syncWakeLock(connected)` z Task 2 we wgranym firmware.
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
bash -c 'set -euo pipefail; check() { h=$(curl -fsS -o /dev/null -D - "http://tread.local/$1"); grep -q "^HTTP/1.1 200" <<<"$h"; grep -qi "^Content-Type: $2" <<<"$h"; grep -qi "^Cache-Control: max-age=86400" <<<"$h"; echo "$1 OK"; }; check manifest.webmanifest application/manifest+json; check icon-192.png image/png; check icon-512.png image/png'
```

Oczekiwany output: trzy linie `<plik> OK`; brak nagłówka albo status inny niż
200 kończy krok błędem.

- [ ] **Krok 3: Test użytkownika na telefonie**

Poproś użytkownika, by na telefonie w Chrome otworzył <https://tread.m27.casa> i
potwierdził:
(1) menu oferuje „Zainstaluj aplikację”; (2) zainstalowana aplikacja startuje
bez paska adresu z ikoną stopera; (3) przy połączonej bieżni ekran nie gaśnie
dłużej niż ustawiony czas wygaszania; (4) po przejściu do innej aplikacji i
powrocie, przy nadal połączonej bieżni, ekran znów nie gaśnie; (5) po
rozłączeniu bieżni ekran gaśnie po ustawionym czasie; (6)
<http://tread.local> w przeglądarce działa jak dotąd, status się odświeża, a
konsola nie pokazuje błędu JS. Wynik każdej próby zapisz osobno w raporcie
tasku.
