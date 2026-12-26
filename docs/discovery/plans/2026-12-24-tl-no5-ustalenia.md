# Ustalenia: tl-no5

## Obszary

### Jak próbka z bieżni trafia do panelu i zegarka

- Pakiet 2ACD: `ftms_on_notify` parsuje i woła `s_data_cb`
  (`components/ble_ftms_client/ftms_gatt.c:56`).
- `on_ble_treadmill_data` liczy próbkę, wysyła RSC do zegarka, potwierdza
  komendy i karmi trening (`main/main.c:37`). RSC idzie tylko przy pakiecie; bez
  pakietu zegarek nie dostaje nic.
- `telemetry_update(t, ftms, now_ms)` zapisuje `last_sample`; struktura nie
  trzyma czasu próbki ani poprzedniego `elapsed_s`
  (`components/treadmill_telemetry/treadmill_telemetry.c:128`,
  `components/treadmill_telemetry/include/treadmill_telemetry.h:35`).
- `telemetry_last_sample(const treadmill_telemetry_t *t)` nie przyjmuje czasu
  (`components/treadmill_telemetry/include/treadmill_telemetry.h:60`);
  opakowanie z mutexem: `telemetry_service_last_sample(void)`
  (`components/telemetry_service/telemetry_service.c:49`).
- Próbkę kasuje tylko rozłączenie: `telemetry_service_forget_sample`
  (`main/main.c:66`).
- `device_status_read` składa stan łącza, kontrolę i próbkę;
  `device_status_visible` zeruje próbkę, gdy bieżnia nie jest połączona
  (`components/device_status/device_status_reader.c:11`,
  `components/device_status/device_status.c:3`). Wołają go `handler_status`
  (`components/web_server/web_server.c:29`) i LED (`main/main.c:26`).
- `/api/status`: `handler_status` przepisuje pola próbki do `api_status_t`
  (`components/web_server/web_server.c:31`); struktura i `api_json_status`
  (`components/api_json/include/api_json.h:17`,
  `components/api_json/api_json.c:50`).
- Panel: `renderSpeedAndDistance` i `renderEffort` pokazują pola statusu
  (`components/web_server/web/index.html:453`,
  `components/web_server/web/index.html:475`).

### Co firmware słyszy z FTMS

- Znane charakterystyki: tylko 2ACD i 2AD9
  (`components/ble_ftms_client/ftms_gatt.c:15`); `track_characteristic` pomija
  resztę (`components/ble_ftms_client/ftms_gatt.c:286`).
- Łańcuch po discovery: CCCD 2ACD, CCCD CP, subskrypcja 2ACD, stan STREAMING,
  subskrypcja CP, `on_ready` wysyła Request Control
  (`components/ble_ftms_client/ftms_gatt.c:98`,
  `components/ble_ftms_client/ftms_gatt.c:112`,
  `components/ftms_cp/ftms_cp.c:106`).
- Routing notyfikacji zna dwa handle:
  `ftms_notify_route(handle, treadmill_data_handle, control_point_handle)`
  (`components/ftms_parse/include/ftms_parse.h:47`); nieznany handle trafia do
  logu DEBUG (`components/ble_ftms_client/ftms_gatt.c:411`).
- Zakres deskryptorów charakterystyki: `ftms_dsc_range_on_decl`,
  `ftms_dsc_range_finish` (`components/ftms_parse/include/ftms_parse.h:33`).
- Indykacja CP: bajty tylko w logu DEBUG UART
  (`components/ble_ftms_client/ftms_gatt.c:397`); `on_command_answer` zapisuje w
  dzienniku sam opcode i wynik (`components/ftms_cp/ftms_cp.c:161`). Typ
  `ftms_cp_indication_t` niesie `data` i `len`.
- Brak odczytów GATT (`ble_gattc_read`) w komponencie: zakresów 2AD4/2AD5 nikt
  nie czyta.

### Dziennik panelu

- Pierścień 50 wpisów po 128 znaków
  (`components/event_log/include/event_log_ring.h:9`);
  `event_log(level, fmt, ...)` bezpieczne z każdego zadania
  (`components/event_log/include/event_log.h:9`).
- Pakiety 2ACD przychodzą ok. 10 razy na sekundę
  (`docs/discovery/plans/tl-no5-proby/2026-12-26-proba-1-start-stop.txt:16`):
  zapis każdego wypchnąłby dziennik w 5 s.

### Istniejące wykrywanie stojącego czasu

- Trening: tętno świeże tylko, gdy `elapsed` rósł w ostatnich 5 s
  (`HR_FRESH_MS`, `components/workout/workout.c:9`,
  `components/workout/workout.c:288`).
- Kolejka komend: Stop potwierdzony, gdy prędkość ≤ próg i `elapsed_s` równe
  poprzedniemu (`components/cmd_queue/cmd_queue.c:79`); porównanie idzie pakiet
  do pakietu (`main/main.c:41`), więc przy 10 pakietach na sekundę warunek czasu
  jest prawie zawsze spełniony.
- Niepotwierdzony Stop o priorytecie bezpieczeństwa wraca do kolejki bez limitu
  prób (`components/cmd_queue/cmd_queue.c:110`) i blokuje zwykłe prędkości
  (`components/cmd_queue/cmd_queue.c:42`).

### Zachowanie bieżni z prób sondą (2026-12-26)

- Po Stop z bieżni prędkość w 2ACD zostaje ostatnia, pole czasu rośnie jeszcze
  ok. 2 s i staje; zera przychodzą po zamknięciu podsumowania
  (`docs/discovery/plans/tl-no5-proby/2026-12-26-proba-1-start-stop.txt:567`,
  `docs/discovery/plans/tl-no5-proby/2026-12-26-proba-1-start-stop.txt:890`).
- Po Stop przez FTMS (`08 01`, odpowiedź `80 08 01 01`) prędkość 1,60 i czas
  stoją do zamknięcia podsumowania
  (`docs/discovery/plans/tl-no5-proby/2026-12-26-proba-1-start-stop.txt:1266`,
  `docs/discovery/plans/tl-no5-proby/2026-12-26-proba-1-start-stop.txt:1577`).
- 2ADA i 2AD3 nie nadały żadnej notyfikacji w pięciu próbach; brak ciszy 2ACD.
- Udana komenda dostaje odpowiedź `80 <op> 04 <poprzednia wartość>`
  (`docs/discovery/plans/tl-no5-proby/2026-12-26-proba-1-start-stop.txt:423`).
- Połączenie zestawione w autoteście po włączeniu: 2AD4 = `00 00 00 00 00 00`
  przez całe połączenie, Request Control przyjęte, Set Speed i Set Incline w
  biegu dostają `80 02 03` i `80 03 03`
  (`docs/discovery/plans/tl-no5-proby/2026-12-26-proba-5-kontrola-w-autotescie-0x03.txt:5`,
  `docs/discovery/plans/tl-no5-proby/2026-12-26-proba-5-kontrola-w-autotescie-0x03.txt:20`,
  `docs/discovery/plans/tl-no5-proby/2026-12-26-proba-5-kontrola-w-autotescie-0x03.txt:1108`,
  `docs/discovery/plans/tl-no5-proby/2026-12-26-proba-5-kontrola-w-autotescie-0x03.txt:2280`).
- Połączenie po autoteście: 2AD4 = `00 00 40 06 00 00` (0–16,00 km/h),
  sterowanie działa
  (`docs/discovery/plans/tl-no5-proby/2026-12-26-proba-4-po-autotescie.txt:5`).
- Ponowne Request Control przy posiadanej kontroli: `80 00 05`, sterowanie
  działa dalej
  (`docs/discovery/plans/tl-no5-proby/2026-12-26-proba-2-odmowy.txt:944`).
- Po utracie łącza klient sam wraca do nasłuchu na zapisaną bieżnię
  (`components/ble_ftms_client/ble_ftms_client.c:90`);
  `ftms_client_terminate_link` zamyka łącze
  (`components/ble_ftms_client/ble_ftms_client.c:140`).

### Testy i komendy jakości

- Bramka: `.aby/settings.json` `gates.check` (`pio test -e native`, testy panelu
  `node --test`, `pio run`).
- Testy native w `test/test_<moduł>/test_main.c`: m.in.
  `test_treadmill_telemetry`, `test_device_status`, `test_ftms_parse`,
  `test_ftms_cp`, `test_api_json`.
- Testy panelu: `tools/panel_render.test.mjs` z `tools/panel_harness.mjs`.
- `ftms_gatt.c` zależy od NimBLE i nie ma testu native; logika testowalna leży w
  `ftms_parse` i `ftms_cp`.

## Zmieniane frazy

- `telemetry_last_sample` —
  `components/telemetry_service/telemetry_service.c:52`,
  `components/treadmill_telemetry/treadmill_telemetry.c:145`, testy
  `test/test_treadmill_telemetry`
- `ftms_notify_route` — `components/ble_ftms_client/ftms_gatt.c:402`,
  `components/ftms_parse/ftms_parse.c`, `test/test_ftms_parse`
- `api_status_t` — `components/web_server/web_server.c:31`,
  `components/api_json/api_json.c:50`, `test/test_api_json`

## Istniejące odpowiedniki

- `components/workout/workout.c` — świeżość po rosnącym `elapsed`, ale tylko dla
  tętna i tylko w trakcie treningu (`components/workout/workout.c:288`)
- `components/cmd_queue/cmd_queue.c` — stojący `elapsed` jako potwierdzenie
  Stop, nie jako stan pasa dla panelu (`components/cmd_queue/cmd_queue.c:79`)
- Parser Machine Status / Training Status — brak
- Odczyt charakterystyki GATT po stronie klienta — brak

## Reguły

- `rules/base/tdd.md`, `rules/packs/tests.md` — nowa logika (wiek próbki,
  routing, dekodowanie statusów) w czystych modułach z testami native
- `rules/base/clean-code.md` — `ftms_gatt.c` ma już kilka odpowiedzialności;
  dokładanie charakterystyk nie może ich mnożyć

## Luki

- Nieznane, czy ponowne Request Control na połączeniu z autotestu coś zmienia:
  zapisy w końcówce próby 5 padły przez błąd sondy.
- Nieznane, ile trwa okno zakresu 0–0: od kilku do ok. 30 s między próbami
  (`docs/discovery/plans/tl-no5-proby/2026-12-26-proba-3-zakresy-zerowe-przerwana.txt:5`).
- Nieznane, dlaczego Set Incline 1% bywa ignorowane (ticket tl-n6g).
- Nieznane, jak wygląda 2ACD przy pauzie z konsoli: prób pauzy nie było.

## Otwarte decyzje

- Rozstrzygnięte w notatkach ticketu tl-no5 (Decyzje użytkownika 2026-12-26):
  naprawa tl-irv w tym planie, bez subskrypcji 2ADA/2AD3, w dzienniku tylko
  bajty Control Point.
- Gdzie liczyć „pas stoi”: w `treadmill_telemetry`
  (`components/treadmill_telemetry/treadmill_telemetry.c:129`) albo w
  `device_status` (`components/device_status/device_status.c:3`).
- Gdzie trzymać regułę ponownego łączenia przy zakresie 0: `ftms_cp`
  (`components/ftms_cp/include/ftms_cp.h:66`) albo `ftms_gatt.c`
  (`components/ble_ftms_client/ftms_gatt.c:112`).
