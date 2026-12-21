# Ustalenia: tl-5u6

## Obszary

### Przepływ reconnectu dziś

- Reconnect = jednorazowy timer FreeRTOS `ftms_recon` budzi zadanie
  `reconnect_task`, które woła `connect_to(s_saved_addr, …)`
  (`components/ble_ftms_client/ble_ftms_client.c:57-69`, `:87-92`, `:176-181`).
- Jedyne miejsce planowania próby: `schedule_reconnect(delay_ms)` ustawia stan
  `FTMS_STATE_RECONNECTING` i startuje timer (`ble_ftms_client.c:43-49`).
- `connect_to` woła `ble_gap_disc_cancel()`, stan `FTMS_STATE_CONNECTING`,
  zapamiętuje adres, `s_should_reconnect = true`, potem
  `ble_gap_connect(BLE_OWN_ADDR_PUBLIC, &peer, 3000, NULL, …)`
  (`ble_ftms_client.c:239-262`); `NULL` = domyślne parametry NimBLE.
- Nieudane połączenie (`BLE_GAP_EVENT_CONNECT` ze statusem ≠ 0, także timeout 3
  s) → `schedule_reconnect_after_failure()`, licznik prób +1
  (`ble_ftms_client.c:126-134`).
- Zerwanie połączenia: przy `s_should_reconnect` reset polityki i próba po 2 s
  (`RECONNECT_FAST_MS`) gdy był streaming, inaczej po 5 s
  (`ble_ftms_client.c:137-152`, `:33`).
- Udane połączenie zeruje politykę i licznik (`ble_ftms_client.c:99-104`).
- `ftms_client_connect` (panel, auto-connect przy starcie) zeruje politykę i
  licznik, ustawia `s_new_session` (`ble_ftms_client.c:198-220`); auto-connect
  po starcie z `main.c:127-138`.
- `ftms_client_reconnect_now` działa tylko w `RECONNECTING`, zatrzymuje timer i
  budzi zadanie (`ble_ftms_client.c:226-237`, wywołanie w
  `components/web_server/treadmill_api.c:120-126`).
- `ftms_client_disconnect`: `s_should_reconnect = false`, stop timerów, przy
  `CONNECTING` `ble_gap_conn_cancel()`, potem stan `IDLE`
  (`ble_ftms_client.c:265-284`).
- `ftms_client_cancel_reconnect` (wewnętrzne): stop timera,
  `s_should_reconnect = false` (`ble_ftms_client.c:192-196`); woła go tylko
  `ftms_client_scan_start` w stanie `RECONNECTING`
  (`components/ble_ftms_client/ftms_scan.c:38-41`).

### Polityka opóźnień

- `reconnect_policy`: backoff 5 s → 60 s, po 10 min porażek co 5 min, czysty
  moduł (`components/reconnect_policy/include/reconnect_policy.h:7-26`,
  `components/reconnect_policy/reconnect_policy.c:1-25`).
- Testy native: `test/test_reconnect_policy/test_main.c:1-60`.
- Komponent w `env:native` (`platformio.ini:31`).

### Skan i wykluczenia GAP w NimBLE

- Skan panelu: `ble_gap_disc` aktywny (`passive = 0`), 10 s, bez whitelisty
  (`ftms_scan.c:55-72`); filtr FTMS 0x1826 w `on_discovered`
  (`ftms_scan.c:162-178`).
- `ble_gap_connect` zwraca `BLE_HS_EALREADY` przy aktywnym connect i
  `BLE_HS_EBUSY` przy aktywnym skanie
  (`~/.platformio/packages/framework-espidf/components/bt/host/nimble/nimble/nimble/host/src/ble_gap.c:7888-7896`).
- `ble_gap_connect` przyjmuje `duration_ms == BLE_HS_FOREVER` (bez timera)
  (`ble_gap.c:7933-7936`); `ble_gap_disc` też (`ble_gap.c:6997-6999`).
- Domyślne parametry connect NimBLE: `scan_itvl = scan_window = 0x0010` (10
  ms/10 ms, 100% czasu radia) (`ble_gap.c:120-129`).
- Konfiguracja: role central+peripheral+observer,
  `CONFIG_BT_NIMBLE_MAX_CONNECTIONS=2`, koegzystencja Wi-Fi/BT programowa
  (`sdkconfig.seeed_xiao_esp32s3:680-683`, `:714`, `:1153-1154`); brak extended
  adv (`:761`).

### Reklamowanie RSC (zegarek) a stan klienta FTMS

- `main` uznaje centralę za zajętą w `SCANNING` i `CONNECTING`
  (`main/main.c:68-76`), a serwer RSC wtedy nie reklamuje
  (`components/rsc_adv_policy/rsc_adv_policy.c:3-6`,
  `components/ble_rsc_server/ble_rsc_server.c:273-284`).
- Uzasadnienie z tl-2cm.10: „start reklamowania w trakcie przerwałby tę
  procedurę GAP”
  (`docs/archive/plans/2026-12-18-tl-2cm.10-ble-host-start-on-ready.md:404-405`).
- `ble_gap_adv_start` w tej wersji NimBLE zwraca tylko `BLE_HS_EALREADY` przy
  aktywnym reklamowaniu; brak sprawdzenia aktywnego connect/disc w ścieżce
  walidacji (`ble_gap.c:4010`, `:4081`).
- Reklamowanie startuje z `BLE_HS_FOREVER` (`ble_rsc_server.c:263-268`).

### Stan i LED

- Stany:
  `IDLE, SCANNING, CONNECTING, DISCOVERING, SUBSCRIBING, STREAMING, RECONNECTING`
  (`components/ble_ftms_client/include/ble_ftms_client.h:10-18`).
- Zmiana stanu pod mutexem, callback wywoływany pod nim (nie wolno z niego
  zmieniać stanu) (`components/ble_ftms_client/ftms_state.c:27-38`,
  `ble_ftms_client.h:31-35`).
- LED: `CONNECTING` i `RECONNECTING` → szybkie miganie jak skan
  (`main/main.c:36-37`).
- Po resecie hosta NimBLE `on_ble_ready` tylko ponownie wysyła stan; reconnect
  odtwarza sam klient (`main/main.c:140-152`).

### Kontrakt panelu i API

- Status JSON: `reconnecting`, `reconnect_attempts`
  (`components/api_json/include/api_json.h:30-31`,
  `components/api_json/api_json.c:157-158`), wypełniane w
  `components/web_server/web_server.c:79-80`; test
  `test/test_api_json/test_main.c:63-64`, `:106-107`.
- `POST /api/reconnect` → `ftms_client_reconnect_now`, 409 `not_reconnecting`
  poza `RECONNECTING` (`treadmill_api.c:120-126`, `:141-142`, `:149`).
- Panel: blok `tm-reconnecting` z przyciskami Connect now / Stop Reconnecting /
  Scan for different treadmill (`components/web_server/web/index.html:204-211`);
  status „Reconnecting (N)…” (`index.html:553-555`) i „Attempt N…”
  (`index.html:592-596`); `doReconnectNow` (`index.html:733-735`); Stop =
  `/api/disconnect` (`index.html:729-731`).
- README opisuje backoff i Connect now (`README.md:33-35`) oraz
  `reconnect_policy` (`README.md:255`).

### Testy i komendy jakości

- Testy native Unity w `test/test_*`, środowisko `env:native` z symlinkami
  komponentów (`platformio.ini:18-40`); `ble_ftms_client.c` nie jest w native
  (zależy od NimBLE/FreeRTOS).
- Komendy: `pio test -e native`, `pio run -e seeed_xiao_esp32s3`; firmware na
  urządzenie skillem `flash-firmware`.

## Zmieniane frazy

- `reconnect_attempts` — `api_json.h:31`, `api_json.c:158`, `web_server.c:80`,
  `index.html:555`, `:594-595`, `test_api_json/test_main.c:64`, `:107`
- `ftms_client_reconnect_now` — `ble_ftms_client.h:50`, `ble_ftms_client.c:228`,
  `treadmill_api.c:122`
- `ftms_client_get_reconnect_attempts` — `ble_ftms_client.h:57`,
  `ble_ftms_client.c:187`, `web_server.c:80`
- `/api/reconnect` — `treadmill_api.c:142`, `index.html:734`
- `Connect now` — `index.html:209`, `README.md:35`
- `RECONNECT_POLICY_` — `reconnect_policy.h:10-13`, `ble_ftms_client.c:150`,
  `:176`
- `ftms_client_cancel_reconnect` — `ftms_client_internal.h:10`,
  `ble_ftms_client.c:192`, `ftms_scan.c:40`

## Istniejące odpowiedniki

- `ftms_scan.c` — skan GAP z filtrem po UUID; nie filtruje po adresie, czas 10 s
  (`ftms_scan.c:55-72`, `:162-178`).
- `reconnect_policy` — czysty moduł opóźnień z testami native; wzór dla czystej
  logiki nasłuchu (`reconnect_policy.c:1-25`).
- `rsc_adv_policy` — czysta reguła bool z testem native
  (`rsc_adv_policy.c:3-6`).

## Reguły

- `clean-code` — zmiana kodu C i JS panelu.
- `tdd` — czysta logika (np. polityka) z testami native przed kodem.
- `documentation` — README opisuje dzisiejszy backoff i Connect now.
- `languages` — teksty panelu i komentarze.
- `kaizen` — zakres i usuwanie martwego kodu (Connect now, licznik prób).

## Luki

- Czy kontroler ESP32-S3 pozwala jednocześnie reklamować RSC i inicjować
  połączenie (stan `CONNECTING` bez końca); kod hosta NimBLE nie blokuje
  (`ble_gap.c:4010`), ale uzasadnienie z tl-2cm.10 twierdzi, że reklamowanie
  przerywa procedurę GAP — do sprawdzenia na urządzeniu.
- Rzeczywisty wpływ skanu z danym duty cycle na Wi-Fi (panel, OTA) — tylko
  pomiar na urządzeniu.
- Interwał ogłoszeń bieżni Centr Runr-S nieznany (brak w notatkach i pamięci).

## Otwarte decyzje

- Mechanizm nasłuchu — `ble_gap_connect` z `BLE_HS_FOREVER` (kontroler łączy
  przy pierwszym ogłoszeniu, `ble_gap.c:7933`) albo `ble_gap_disc` z filtrem
  adresu + `ble_gap_connect` po trafieniu (`ftms_scan.c:55-72`).
- Duty cycle nasłuchu — `scan_itvl`/`scan_window` w `struct ble_gap_conn_params`
  albo `ble_gap_disc_params` (domyślnie 100%, `ble_gap.c:120-129`) vs kryterium
  ≤10 s i wpływ na Wi-Fi.
- Reklamowanie RSC w czasie nasłuchu — zostawić blokadę w `CONNECTING`
  (`main.c:68-71`) czy odróżnić nasłuch od krótkiego connect.
- Los `reconnect_policy` — usunąć, czy zostawić np. dla ponowień po błędzie
  startu nasłuchu.
- Kontrakt statusu — usunąć `reconnect_attempts` i `/api/reconnect` czy zostawić
  (`api_json.h:31`, `treadmill_api.c:120-142`).
- Szybkie wznowienie po zerwaniu (2 s, `ble_ftms_client.c:150`) — zbędne przy
  nasłuchu od razu.
