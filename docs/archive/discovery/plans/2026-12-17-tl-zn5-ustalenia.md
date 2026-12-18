# Ustalenia: tl-zn5

## Obszary

### Jak skan psuje stan połączonej bieżni

- `ftms_client_scan_start` nie sprawdza stanu poza RECONNECTING, czyści wyniki i
  ustawia SCANNING także przy żywym łączu
  (`components/ble_ftms_client/ble_ftms_client.c:515-530`)
- przy błędzie `ble_gap_disc` stan przechodzi na IDLE bez względu na łącze
  (`components/ble_ftms_client/ble_ftms_client.c:539-543`)
- koniec skanu zmienia SCANNING na IDLE
  (`components/ble_ftms_client/ble_ftms_client.c:360-365`)
- skan w RECONNECTING zatrzymuje timer i kasuje `s_should_reconnect` na stałe
  (`components/ble_ftms_client/ble_ftms_client.c:518-521`)
- `ftms_client_is_connected` liczy połączenie ze stanu, nie z `s_conn_handle`
  (`components/ble_ftms_client/ble_ftms_client.c:625-628`), więc po IDLE panel
  widzi rozłączenie
- `ftms_client_disconnect` przy stanie IDLE nie woła `ble_gap_terminate`
  (`components/ble_ftms_client/ble_ftms_client.c:606-623`): łącze zostaje bez
  wyjścia
- `connect_to` przy żywym łączu dostaje błąd `ble_gap_connect` i ustawia IDLE
  (`components/ble_ftms_client/ble_ftms_client.c:581-602`); ten sam skutek ma
  `POST /api/connect` przy połączonej bieżni
- `connect_to` woła `ble_gap_disc_cancel`
  (`components/ble_ftms_client/ble_ftms_client.c:583`)
- HTTP: `handler_scan` zwraca 500 `scan_failed` przy każdym błędzie
  (`components/web_server/web_server.c:127-141`)
- panel pokazuje skan tylko w widoku rozłączonym; przy połączeniu „Switch
  treadmill” najpierw rozłącza (`components/web_server/web/index.html:192-214`,
  `:692-702`)

### Polityka ponawiania połączenia

- stałe: 2 s po utracie działającego łącza, 5 s po nieudanym, maks. 60 s
  (`components/ble_ftms_client/ble_ftms_client.c:62-64`)
- nieudane połączenie: licznik prób +1, podwojenie opóźnienia do 60 s
  (`components/ble_ftms_client/ble_ftms_client.c:400-418`)
- rozłączenie: zerowanie licznika i opóźnienia, start timera
  (`components/ble_ftms_client/ble_ftms_client.c:421-438`)
- udane połączenie zeruje opóźnienie i licznik
  (`components/ble_ftms_client/ble_ftms_client.c:370-375`)
- każda próba to `ble_gap_connect` z limitem 3000 ms
  (`components/ble_ftms_client/ble_ftms_client.c:594-595`)
- timer budzi `reconnect_task`, który woła `connect_to` z zapisanym adresem
  (`components/ble_ftms_client/ble_ftms_client.c:243-253`, `:290-295`)
- błąd synchronicznego `ble_gap_connect` w ponawianiu daje IDLE przy
  `s_should_reconnect == true`: ponawianie umiera
  (`components/ble_ftms_client/ble_ftms_client.c:596-600`; opisane w tl-2cm.9)
- auto-connect po starcie: `main/main.c:139-148`
- skan i łączenie zatrzymują reklamowanie RSC dla zegarka; main wznawia je poza
  SCANNING i CONNECTING (`main/main.c:72-82`)

### Kontrakt dla panelu

- `/api/status` ma `reconnecting` i `reconnect_attempts`
  (`components/web_server/web_server.c:62-83`)
- widok ponownego łączenia: „Stop Reconnecting” i „Scan for different treadmill”
  (`components/web_server/web/index.html:198-204`), tekst „Attempt N…”
  (`:565-570`)
- `POST /api/connect` wymaga `addr` i `addr_type`
  (`components/web_server/web_server.c:170-186`); `/api/status` i `/api/config`
  nie podają `addr_type`, zapisany adres i typ zna klient BLE
  (`components/ble_ftms_client/ble_ftms_client.c:52-53`)
- serwer ma `max_uri_handlers = 20` (`components/web_server/web_server.c:414`),
  dziś 16 tras (10 w `web_server.c:425-428`, 3 workout, 2 config, 1 ota)

### Testy i komendy jakości

- testy native: `pio test -e native`; środowisko linkuje tylko czyste komponenty
  (`platformio.ini:15-31`), `ble_ftms_client` w nim nie jest
- build ESP-IDF: `pio run`; CI uruchamia oba (`.github/workflows/build.yml:24`,
  `:30`)
- komponent BLE: `components/ble_ftms_client/CMakeLists.txt:1-5`

## Zmieniane frazy

- `RECONNECT_MAX_MS` — `components/ble_ftms_client/ble_ftms_client.c:64`,
  `:410-413`
- `ftms_client_scan_start` — `components/ble_ftms_client/ble_ftms_client.c:515`,
  `components/ble_ftms_client/include/ble_ftms_client.h:34`,
  `components/web_server/web_server.c:130`
- `exponential backoff` — `README.md:33`

## Istniejące odpowiedniki

- `components/hr_regulator` — czysty moduł z testem native, wzór dla wydzielonej
  polityki (`platformio.ini:26`)
- tl-2cm.9 — planowany czysty `reconnect_policy` z testem backoffu (ticket, bez
  kodu)
- `doStopReconnect` w panelu używa `/api/disconnect`
  (`components/web_server/web/index.html:688-690`)

## Reguły

- `clean-code` — zmiana kodu C i JS
- `tdd` — nowa logika polityki ponawiania z testem native
- `documentation` — README opisuje auto-reconnect (`README.md:33`)

## Luki

- dokładny kod błędu `ble_gap_disc` przy aktywnym `ble_gap_connect` i przy żywym
  łączu nie ustalony bez urządzenia; w teście tl-2cm.3 seria skanów dała 500

## Otwarte decyzje

- skan przy połączeniu: odmowa (409) albo skan bez zmiany stanu
  (`components/ble_ftms_client/ble_ftms_client.c:515-545`)
- skan w RECONNECTING: kasuje ponawianie jak dziś albo wznawia je po skanie
  (`components/ble_ftms_client/ble_ftms_client.c:518-521`)
- polityka: czysty moduł z testem native albo zmiana stałych w miejscu
  (`components/ble_ftms_client/ble_ftms_client.c:400-438`)
- „Connect now”: nowa trasa z zapisanym adresem albo `/api/connect` z
  `addr_type` w statusie (`components/web_server/web_server.c:170-186`, `:414`)
- naprawa obumierania ponawiania przy synchronicznym błędzie connect tu albo w
  tl-2cm.9 (`components/ble_ftms_client/ble_ftms_client.c:596-600`)
