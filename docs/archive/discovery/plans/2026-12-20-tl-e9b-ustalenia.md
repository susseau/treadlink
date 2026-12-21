# Ustalenia: tl-e9b

## Obszary

### Jak panel trafia do firmware

- Źródło panelu: jeden plik `components/web_server/web/index.html`
  z inline CSS i JS (`tools/panel_gzip.py:9`).
- Pre-skrypt PlatformIO gzipuje go CMake-iem do `.pio/panel/index.html.gz`
  przy zmianie wejścia (`tools/panel_gzip.py:14-17`, `components/web_server/gzip_file.cmake:1-2`).
- Plik osadza `target_add_binary_data(... BINARY)` (`components/web_server/CMakeLists.txt:9`)
  i `board_build.embed_files` (`platformio.ini:12`); symbol
  `_binary_index_html_gz_start/_end` (`components/web_server/web_server.c:27-28`).
- Zmiana CMake komponentu wymusza rekonfigurację przez `tools/cmake_reconfigure.py:13-16`.

### Kontrakt tras HTTP

- `handler_index` wysyła gzip z `Content-Encoding: gzip`, `Cache-Control: no-cache`
  (`components/web_server/web_server.c:52-59`).
- Trasy `httpd_uri_t` rejestruje `http_routes_register(server, routes, count)`
  (`components/web_server/http_routes.c:4`, `components/web_server/web_server.c:222-225`).
- `config.max_uri_handlers = 20`, `uri_match_fn = httpd_uri_match_wildcard`
  (`components/web_server/web_server.c:211-212`); zarejestrowanych 17 tras
  (4 w `web_server.c`, 2 config, 2 control, 5 treadmill, 3 workout, 1 ota).
- `web_server.c` łączy trasy i stan live data (`components/web_server/web_server.c:30-47`).

### Stan połączenia i cykl życia strony w JS

- `updateStatus(d)` ustawia `tmConnected = d.treadmill_connected` przy każdym pollu
  (`components/web_server/web/index.html:536-538`).
- `poll()` co 1 s (`components/web_server/web/index.html:640`, `:1127`).
- `visibilitychange` zatrzymuje i wznawia polling
  (`components/web_server/web/index.html:1138-1147`);
  przeglądarka zwalnia Wake Lock przy ukryciu karty.
- Nagłówek `<head>` bez manifestu i `theme-color` (`components/web_server/web/index.html:3-6`).

### Testy i komendy jakości

- Testy natywne `pio test -e native` tylko dla czystych komponentów C
  (`platformio.ini:17-39`); `web_server` i panel JS nie mają testów.
- Narzędzia graficzne w systemie: `inkscape`, `magick` (brak `rsvg-convert`).

### Dokumentacja

- README: sekcja HTTPS przez reverse proxy (`README.md:165-185`),
  lista funkcji panelu (`README.md:186-205`), drzewo `tools/` (`README.md:268-273`).

## Zmieniane frazy

- `max_uri_handlers = 20` — `components/web_server/web_server.c:211`
- `board_build.embed_files` — `platformio.ini:12`
- `target_add_binary_data` — `components/web_server/CMakeLists.txt:9`

## Istniejące odpowiedniki

- `handler_index` — serwuje osadzony gzip; manifest i ikony mogą iść tym samym wzorcem
  (`components/web_server/web_server.c:52-59`).
- Manifest PWA, ikony, Wake Lock — brak.

## Reguły

- `clean-code` — nowy kod C i JS.
- `documentation` — README opisuje panel i HTTPS, zmiana w tym samym commicie.

## Luki

- Nie sprawdzono na żywo zachowania Chrome na `https://tread.m27.casa` (domena nie
  rozwiązuje się z maszyny dev).

## Otwarte decyzje

- Format ikon: PNG 192/512 vs SVG w manifeście.
- Generowanie PNG: jednorazowo i commit vs w buildzie
  (`inkscape`/`magick` dostępne lokalnie).
- Osadzanie manifestu i ikon: pliki binarne jak `index.html.gz` vs stała w C.
- Limit tras: nowe trasy vs `max_uri_handlers = 20` (17 zajętych).
