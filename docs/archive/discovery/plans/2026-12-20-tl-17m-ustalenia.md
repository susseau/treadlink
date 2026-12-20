# Ustalenia: tl-17m

## Obszary

### Kiedy PlatformIO rekonfiguruje CMake

- `is_cmake_reconfigure_required()` zwraca prawdę tylko przy braku `reply/`,
  `config/`, `CMakeCache.txt`, `build.ninja`, przy nowszym `sdkconfig`,
  `sdkconfig.defaults`, `dependencies.lock` albo gdy `CMakeLists.txt` projektu,
  `main/CMakeLists.txt`, `config/` lub `FRAMEWORK_DIR` są nowsze od
  `CMakeCache.txt`
  (`~/.platformio/platforms/espressif32/builder/frameworks/espidf.py:135-170`)
- `components/*/CMakeLists.txt`, `*.cmake` i dodanie lub usunięcie katalogu
  komponentu nie są sprawdzane (`espidf.py:137-140`) — przyczyna błędu z ticketu
- rekonfiguracja: `get_cmake_code_model()` woła `run_cmake()` tylko przy
  `is_cmake_reconfigure_required()` (`espidf.py:240-241`); brak `CMakeCache.txt`
  wystarcza (`espidf.py:149-150`)
- `BUILD_DIR = env.subst("$BUILD_DIR")` (`espidf.py:108`), tj.
  `.pio/build/seeed_xiao_esp32s3`

### Pre-skrypt PlatformIO

- jedyny pre-skrypt: `extra_scripts = pre:tools/panel_gzip.py` w env
  `seeed_xiao_esp32s3` (`platformio.ini:13`); env `native` nie ma
  `extra_scripts` (`platformio.ini:15-21`)
- wzorzec: `Import("env")`, `env.subst("$PROJECT_DIR")`, porównanie
  `os.path.getmtime` wejść z wyjściem (`tools/panel_gzip.py:6-16`)
- `extra_scripts` przyjmuje listę skryptów (składnia PlatformIO; brak przykładu
  w repo)

### Pliki CMake wpływające na model

- CMakeLists komponentów jawnie listują `SRCS` i `REQUIRES`, bez `GLOB`
  (`components/api_json/CMakeLists.txt:1-5`,
  `components/web_server/CMakeLists.txt:1-6`)
- pliki `*.cmake`: `cmake/project_version.cmake` (dołączany z
  `CMakeLists.txt:6`), `components/web_server/gzip_file.cmake` (używany przez
  `tools/panel_gzip.py:10`)
- `CMakeLists.txt:8` dodaje `VERSION` do `CMAKE_CONFIGURE_DEPENDS` (działa tylko
  w ninja, nie w sprawdzeniu PIO)

### Testy i komendy jakości

- bramka: `gates.check = "pio run"` (`.aby/settings.json:40`)
- CI: `pio test -e native`, testy skryptów bash (`tools/flash/*.test.sh`,
  `cmake/project_version.test.sh`), `pio run`
  (`.github/workflows/build.yml:24-30`)
- wzorzec testu skryptu: bash z `mktemp -d`, `set -euo pipefail`, licznik
  `failures` (`cmake/project_version.test.sh:1-17`)
- brak testów Pythona w repo

## Zmieniane frazy

- `extra_scripts = pre:tools/panel_gzip.py` — `platformio.ini:13`
- `panel_gzip.py` w drzewie `tools/` — `README.md:271`
- `Test scripts` w CI — `.github/workflows/build.yml:27`

## Istniejące odpowiedniki

- `tools/panel_gzip.py` — pre-skrypt porównujący mtime wejść z wyjściem; robi
  gzip panelu, nie dotyka cache CMake (`tools/panel_gzip.py:14-16`)
- `tools/flash/clean_build.sh` — pełne `pio run -t clean` przed buildem (wersja
  w obrazie); kosztowne, nie dla każdego buildu
  (`tools/flash/clean_build.sh:7-8`)

## Reguły

- `jezyki-artefaktow` — kod i komentarze nowego skryptu
- `tdd-test-najpierw` — logika wykrywania nieaktualnego cache testowalna bez
  PlatformIO
- `dok-ten-sam-commit` — README opisuje `tools/` (`README.md:271`)

## Luki

- nie sprawdzono, czy usunięcie samego `CMakeCache.txt` usuwa nieaktualne `.o`
  usuniętego komponentu z linkowania; ticket (komentarz tl-2cm.7) podaje
  `rm CMakeCache.txt` jako działające obejście

## Otwarte decyzje

- sposób wymuszenia: usunięcie `CMakeCache.txt` (`espidf.py:149-150`) albo
  `touch` na `CMakeLists.txt` projektu (`espidf.py:164-168`)
- zbiór obserwowanych plików: `components/*/CMakeLists.txt`, `*.cmake` w
  `components/` i `cmake/`, mtime katalogu `components/` (dodanie/usunięcie
  komponentu)
- test: logika w funkcji Pythona testowanej z bash-a albo `python -m unittest`
