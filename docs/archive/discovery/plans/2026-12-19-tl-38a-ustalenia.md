# Ustalenia: tl-38a

## Obszary

### Przepływ /api/status

- `handler_status` buduje `api_status_t` z cache `s_live_data` i getterów
  `ble_ftms_client`, serializuje `api_json_status`
  (`components/web_server/web_server.c:64-85`).
- `web_server` nie zależy od `wifi_manager`: REQUIRES bez niego
  (`components/web_server/CMakeLists.txt:4`).
- `web_server.c` ma 365 linii i kilka odpowiedzialności: status, log, sterowanie
  bieżnią (`components/web_server/web_server.c:64`, `:104`, `:137`).

### Kontrakt api_json statusu

- `api_status_t` to płaska struktura pól statusu
  (`components/api_json/include/api_json.h:15-31`).
- `api_json_status(const api_status_t *, cJSON *workout)` → obiekt albo NULL
  (`components/api_json/include/api_json.h:38`,
  `components/api_json/api_json.c:46-62`).
- Pola połączenia dodaje `add_connection_fields`
  (`components/api_json/api_json.c:133-140`).
- `api_json` bez ESP-IDF, REQUIRES `json workout config_model settings
  event_log` (`components/api_json/CMakeLists.txt:4`); `api_json.c` ma 276
  linii.

### Źródło stanu Wi-Fi

- Publiczne API: `wifi_manager_network_ready()` i
  `wifi_manager_ap_fallback_active()`
  (`components/wifi_manager/include/wifi_manager.h:13-15`).
- Stan wewnętrzny: `s_ap_mode` (AP jedynym interfejsem, z wyboru albo po
  nieudanym starcie STA), `s_sta_connected`, `s_ap_fallback`, `s_sta_ssid[33]`
  (`components/wifi_manager/wifi_manager.c:28`, `:45-49`).
- Po nieudanym starcie STA: `s_ap_mode = true` i `s_ap_fallback = true`
  (`components/wifi_manager/wifi_manager.c:163`, `start_ap_after_failed_sta`).
- SSID jest też w ustawieniach (`settings_get().wifi_ssid`, użycie w
  `main/main.c`).

### Panel

- Karta połączeń: wiersze `conn-row` z `conn-dot`, `conn-label`, `conn-status`
  (`components/web_server/web/index.html:132-143`).
- CSS kropki: `.conn-dot.on` zielona, `.conn-dot.off` czerwona
  (`index.html:16-19`); brak klasy żółtej i szarej; kolor żółty statusu przez
  `style.color = 'var(--yellow)'` (`index.html:548`).
- Render: `renderConnectionStatus(d)` (`index.html:540-555`), wołany z obsługi
  statusu (`index.html:534`).

### Testy i komendy jakości

- Testy native serializacji statusu: `test/test_api_json/test_main.c:92-152`;
  test kluczy panelu porównuje cały wydruk JSON
  (`test/test_api_json/test_main.c:92-106`), więc nowe pola go zmienią.
- Komendy: `pio test -e native`, `pio run -e seeed_xiao_esp32s3`.
- Brak testów JS panelu (`test/` ma tylko katalogi native).

## Zmieniane frazy

- `api_status_t` — `components/api_json/include/api_json.h:31`,
  `components/web_server/web_server.c:67`, `test/test_api_json/test_main.c`
- `renderConnectionStatus` — `components/web_server/web/index.html:534`, `:540`
- `wifi_manager_ap_fallback_active` — `main/main.c:38`,
  `components/wifi_manager/wifi_manager.c:347`

## Istniejące odpowiedniki

- Wiersz bieżni w karcie połączeń — stan `reconnecting` z żółtym tekstem,
  wzorzec dla stanu „Connecting/No connection”
  (`components/web_server/web/index.html:541-551`).
- `reconnecting`/`reconnect_attempts` w `api_status_t` — wzorzec pola stanu
  połączenia w JSON (`components/api_json/api_json.c:138-139`).

## Reguły

- `jedna-odpowiedzialnosc`, `modul-odczyt-decyzja-render` — odczyt stanu Wi-Fi
  (wifi_manager), serializacja (api_json) i render (panel) w osobnych miejscach.
- `modul-podzial-wzdluz-szwow` — `web_server.c` ponad sygnałem rozmiaru.
- `dok-ten-sam-commit` — README opisuje panel i AP z powrotu
  (`README.md:143-149`).
- `tdd-test-najpierw`, `tdd-oczekiwane-literalem` — test kluczy JSON literałem.

## Luki

- Brak testów JS panelu; render weryfikowany ręcznie w przeglądarce.

## Otwarte decyzje

- Kształt API stanu Wi-Fi — enum stanu (AP / łączenie / połączony / AP z
  powrotu) albo kilka booli (`components/wifi_manager/wifi_manager.c:342-350`).
- Pola JSON — jedno pole stanu jako string plus `wifi_ssid`, albo boole
  (`components/api_json/api_json.c:133-140`).
- Źródło SSID — `wifi_manager` (`s_sta_ssid`) albo `settings_get()`.
