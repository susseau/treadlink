# Ustalenia: tl-z8m

## Obszary

### Jak dziś działa połączenie z bieżnią i sterowanie

- Klient FTMS: skan, connect, auto-reconnect z backoffem; stan
  w `ftms_state_t` (`components/ble_ftms_client/include/ble_ftms_client.h`).
- Po subskrypcji CP wysyła Request Control automatycznie
  (`components/ble_ftms_client/ble_ftms_client.c:185`).
- Odpowiedź CP: tylko sukces Request Control ustawia `s_control_acquired`;
  inne kody (np. fałszywe 0x04 bieżni) tylko logowane, bez weryfikacji
  telemetrią (`components/ble_ftms_client/ble_ftms_client.c:440-455`).
- `set_target_speed/incline/start/stop` piszą do CP bez kolejki; równoległe
  zapisy możliwe (`components/ble_ftms_client/ble_ftms_client.c:617-681`).
- Rozłączenie zeruje kontrolę
  (`components/ble_ftms_client/ble_ftms_client.c:421`).

### Jakie dane bieżni są parsowane

- 2ACD: prędkość, dystans, nachylenie; parser kończy na bicie 3 — brak HR
  (bit 8), czasu, energii
  (`components/ble_ftms_client/ble_ftms_client.c:86-125`).
- `ftms_treadmill_data_t` bez pola HR
  (`components/data_bridge/include/data_bridge.h`).

### Footpod dla zegarka

- RSC server działa, notify z `on_treadmill_data` (`main/main.c:47-53`).
- `CONFIG_BT_NIMBLE_MAX_CONNECTIONS=2` — bieżnia + zegarek; pas HR wymaga
  trzeciego połączenia (`sdkconfig.defaults:8`).

### Web UI i API

- Endpointy: `/api/status`, `/api/log`, `/api/scan`, `/api/connect`,
  `/api/disconnect`, `/api/config` GET/POST, `/api/control`,
  `/api/simulate`, `/api/control/status`
  (`components/web_server/web_server.c:558-593`).
- `/api/control` przyjmuje `set_speed` (clamp 0-25), `set_incline` (-5..15),
  `start`, `stop` (`components/web_server/web_server.c:430-490`).
- UI: jeden plik `components/web_server/web/index.html` (905 linii), gzip
  w `index_html.h`.

### Sieć, konfiguracja, zasoby

- WiFi AP albo STA, wybór w configu (`main/main.c:111-116`).
- Brak klienta HTTP, SNTP, mDNS: grep `esp_http_client|sntp|mdns`
  w `components/`, `main/` — brak trafień.
- Config NVS: adres bieżni, kadencja, mph, WiFi; brak pól treningu i HR
  (`components/config_store/include/config_store.h`).
- Partycja app 0x1E0000 (~1,9 MB), bez OTA (`partitions.csv`).

### Testy i jakość

- Brak testów jednostkowych; CI tylko `pio run` (`.github/workflows/`).

## Istniejące odpowiedniki

- Wykonawca treningu, regulator HR, klient HRS — brak.
- Usługa NAS w Go — brak w repo.
- `tl-3m5.1` (cache, subskrypcja CP), `tl-3m5.4` (bezpieczeństwo, stany) —
  otwarte tickety innego epiku, pokrywają część kolejki CP i stanów.

## Reguły

- `clean-code` — nowy kod C i Go.
- `tdd` — kolejność pracy, testy regulatora i parsera.
- `languages` — język kodu i UI.
- `documentation` — README, docs (architektura, uruchomienie usługi NAS).

## Luki

- Format treningu Garmin Coach w API Garmin Connect — poza repo,
  niesprawdzony.
- Czy FR570 przyjmie jednocześnie trening Coach i footpod — test sprzętowy.

## Otwarte decyzje

- Gdzie żyje logika treningu: ESP32 vs NAS (brak klienta HTTP na ESP32).
- Trzecie połączenie BLE (pas) vs HR z FTMS (`sdkconfig.defaults:8`,
  parser `components/ble_ftms_client/ble_ftms_client.c:86`).
- Kolejka CP z weryfikacją telemetrią — tu czy w `tl-3m5.1`.
