# Ustalenia: tl-ygb

## Obszary

### Skąd status bierze nazwę i adres bieżni

- `handler_status` czyta `treadmill_name`/`treadmill_addr` z kopii
  `s_live_data` (`components/web_server/web_server.c:63-85`)
- kopia ładowana z `settings_get()` w `web_server_init`
  (`components/web_server/web_server.c:193-207`) i nadpisywana callbackiem
  `remember_treadmill` (`components/web_server/web_server.c:130-136`)
- callback wołany przez `save_treadmill` po `settings_save_treadmill`, także
  gdy zapis się nie udał (`components/web_server/treadmill_api.c:73-85`)
- `settings_core_save_treadmill` zmienia konfigurację w RAM tylko po udanym
  zapisie do NVS i po `config_model_sanitize`
  (`components/settings/settings_core.c:207-218`)
- `settings_get()` zwraca kopię konfiguracji pod mutexem
  (`components/settings/settings.c:41-47`)
- `config_api` też czyta `settings_get()`
  (`components/web_server/config_api.c:15`)
- kontrakt callbacku: `treadmill_saved_cb_t`,
  `treadmill_api_register(server, on_saved)`
  (`components/web_server/treadmill_api.h:7-11`)

### Dane na żywo i zerowanie

- `live_data_t` kopiuje pola `telemetry_sample_t`, z `rsc` tylko
  `cadence_spm` (`components/web_server/web_server.c:33-44`,
  `components/treadmill_telemetry/include/treadmill_telemetry.h:24-31`)
- zerowanie przy `!treadmill_connected` w odczycie
  (`components/web_server/web_server.c:89-104`) i w zapisie przy przejściu
  na rozłączony (`components/web_server/web_server.c:275-290`)
- `web_server_update_data` wołane z `publish_telemetry`,
  `web_server_set_connection_status` z callbacków połączeń
  (`main/main.c:45-53`, `main/main.c:91`, `main/main.c:97`)

### Rejestracja tras i obsługa błędów

- 5 bloków `if (err != ESP_OK) { ESP_LOGE; return err; }`
  w `web_server_start` (`components/web_server/web_server.c:228-253`)
- wyniki `http_routes_register` i `control_api_register` ignorowane
  (`components/web_server/web_server.c:226-227`)
- sygnatury `*_register(httpd_handle_t)`: config, control, ota, pwa, workout;
  treadmill ma drugi argument (`components/web_server/treadmill_api.h:11`)
- `http_routes_register` loguje każdy błąd do `event_log` i zwraca pierwszy
  (`components/web_server/http_routes.c:4-16`)
- `max_uri_handlers = 24`, zarejestrowanych tras 24 (4+2+5+3+2+1+5)
  (`components/web_server/web_server.c:212`)

### Odpowiedzi JSON

- `http_json_send(req, status, body)` ustawia typ i status
  (`components/web_server/http_json.c:9-15`)
- ręczne `httpd_resp_sendstr` z domyślnym 200: `handler_simulate`
  (`components/web_server/web_server.c:151-175`), `handler_control`
  (`components/web_server/control_api.c:27-40`)
- panel: `sendControl` czyta `r.json()` i rozróżnia `d.error`, kodu HTTP nie
  sprawdza (`components/web_server/web/index.html:988-1001`)
- `simSend` i stop symulacji ignorują odpowiedź
  (`components/web_server/web/index.html:1119-1126`,
  `components/web_server/web/index.html:1161-1164`)
- `no_callback` niemożliwy w praktyce: `main` ustawia callback przed
  `web_server_start` (`main/main.c:121-125`)

### Strona główna i zasoby statyczne

- `handler_index` wysyła osadzony `index.html.gz` z `Content-Encoding: gzip`
  i `no-cache` (`components/web_server/web_server.c:52-59`)
- `pwa_assets.c` ma tabelę `pwa_asset_t` i wspólny handler
  z `Cache-Control: max-age=86400`, bez `Content-Encoding`
  (`components/web_server/pwa_assets.c:19-46`)

### Parametr `after` w `/api/log`

- `atoi` bez wykrywania błędu (`components/web_server/web_server.c:106-116`)

### Testy i komendy jakości

- `web_server` nie ma testów natywnych: zależy od `esp_http_server`, nie ma
  go w `lib_deps` środowiska `native` (`platformio.ini:22-43`)
- testy natywne `pio test -e native`, build firmware `pio run`
  (`README.md:65`, `README.md:273`)
- `-Wall -Wextra -Werror` tylko w `native` (`platformio.ini:26`)

## Zmieniane frazy

- `remember_treadmill` — `components/web_server/web_server.c:130`,
  `components/web_server/web_server.c:228`
- `treadmill_saved_cb_t` / `s_on_saved` —
  `components/web_server/treadmill_api.h:7`,
  `components/web_server/treadmill_api.c:11`,
  `components/web_server/treadmill_api.c:84`,
  `components/web_server/treadmill_api.c:145-147`
- `treadmill_api_register` — `components/web_server/treadmill_api.h:11`,
  `components/web_server/web_server.c:228`
- `live_data_t` — tylko `components/web_server/web_server.c`
- `index_html_gz_start` — `components/web_server/web_server.c:27-28`,
  `components/web_server/web_server.c:57`
- `httpd_resp_sendstr` (bez chunk) —
  `components/web_server/control_api.c:29-39`,
  `components/web_server/web_server.c:154`,
  `components/web_server/web_server.c:174`
- API `web_server.h` — wołane tylko z `main/main.c:49`, `main/main.c:91`,
  `main/main.c:97`, `main/main.c:121-125`

## Istniejące odpowiedniki

- `pwa_assets.c` — wspólny handler zasobu osadzonego; różni się cache
  i brakiem gzip (`components/web_server/pwa_assets.c:31-46`)
- `http_json_send` — helper odpowiedzi JSON ze statusem
  (`components/web_server/http_json.c:9-15`)
- `http_routes_register` — rejestracja tablicy tras z logowaniem błędów
  (`components/web_server/http_routes.c:4-16`)

## Reguły

- `funkcja-krotka`, `funkcja-early-return` — `web_server_start` ma ~50 linii
  z powtórzeniami
- `zero-martwego-kodu` — kopia nazwy/adresu i podwójne zerowanie
- `tdd-test-najpierw` — wyjątek: refaktor bez zachowania testowalnego
  natywnie, weryfikacja buildem i na urządzeniu
- `tdd-caly-suite` — `pio test -e native` po każdym tasku
- `jezyki-artefaktow` — kod i komentarze po angielsku

## Luki

- brak testu HTTP: endpointy sprawdzalne tylko na urządzeniu (curl po OTA)

## Otwarte decyzje

- kod HTTP dla `no_callback` — 500 albo 503; panel go nie czyta
  (`components/web_server/web/index.html:1119-1126`)
- kody HTTP w `handler_control` (`no_control`, `command_failed`) — zostawić
  200 albo 409/500; panel czyta tylko `d.error`
  (`components/web_server/web/index.html:995-1001`)
- status po nieudanym zapisie bieżni w NVS — dziś nowa nazwa z kopii, po
  zmianie stara z `settings_get()`
  (`components/web_server/treadmill_api.c:80-84`,
  `components/settings/settings_core.c:214-217`)
- `handler_index` w `pwa_assets.c` — rozszerzyć `pwa_asset_t` o gzip i cache
  albo osobny handler (`components/web_server/pwa_assets.c:19-46`)
