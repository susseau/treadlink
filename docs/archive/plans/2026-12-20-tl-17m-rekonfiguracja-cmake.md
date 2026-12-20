# Rekonfiguracja CMake po zmianie komponentu - plan implementacji (tl-17m)

<!-- markdownlint-configure-file
{ "MD013": { "code_blocks": false } }
-->

**Cel:** `pio run` po zmianie CMakeLists komponentu albo dodaniu lub usunięciu
komponentu sam rekonfiguruje CMake, bez `pio run -t fullclean`.

**Architektura:** PlatformIO przy sprawdzaniu aktualności `CMakeCache.txt`
porównuje tylko główny i `main/` CMakeLists, pomija pliki CMake komponentów, a
brak cache zawsze uruchamia rekonfigurację. Nowy pre-skrypt usuwa
`CMakeCache.txt`, gdy pliki CMake w `components/` lub `cmake/` albo sam katalog
`components/` są od niego nowsze. Decyzję podejmuje czysta funkcja w osobnym
module, testowana `unittest`.

**Stack:** Python 3 (pre-skrypt PlatformIO/SCons, `unittest`), PlatformIO
espressif32 6.13.0.

**Spec:** brak — plan-only z ticketu tl-17m

**Waga review:** solo — T1: nie (nowe pliki; `git grep CMakeCache` poza planem i
jego ustaleniami trafia tylko w archiwalny plan); T1z: nie; T2: nie
(`CMakeCache.txt` to artefakt buildu, który PlatformIO odtwarza przy następnej
konfiguracji)

## Global constraints

- `pio run` po dopisaniu REQUIRES w CMakeLists komponentu buduje bez fullclean.
- `pio run` po usunięciu katalogu komponentu nie odwołuje się do jego źródeł.
- `pio run` bez zmian w plikach CMake nie rekonfiguruje CMake.
- Env `native` bez zmian.

## File Structure

- `tools/cmake_cache_guard.py` (nowy) — rozstrzyga, czy cache CMake jest starszy
  od plików CMake komponentów; zależy od: brak
- `tools/cmake_cache_guard_test.py` (nowy) — dowodzi rozstrzygnięcia na plikach
  z ustawionym mtime; zależy od: `tools/cmake_cache_guard.py`
- `tools/cmake_reconfigure.py` (nowy) — pre-skrypt usuwający nieaktualny
  `CMakeCache.txt`; zależy od: `tools/cmake_cache_guard.py`
- `platformio.ini` — rejestruje pre-skrypty env `seeed_xiao_esp32s3`; zależy od:
  `tools/cmake_reconfigure.py`
- `.github/workflows/build.yml` — uruchamia testy skryptów w CI; zależy od:
  `tools/cmake_cache_guard_test.py`
- `README.md` — opisuje katalog `tools/`; zależy od: brak
- `.gitignore` — wyklucza artefakty lokalne z gita; zależy od: brak

---

## Task 1: Pre-skrypt usuwa nieaktualny cache CMake

**Pliki:**

- Utwórz: `tools/cmake_cache_guard.py`
- Utwórz: `tools/cmake_reconfigure.py`
- Zmodyfikuj: `platformio.ini:13`
- Zmodyfikuj: `.github/workflows/build.yml:27`
- Zmodyfikuj: `README.md:270-271`
- Zmodyfikuj: `.gitignore:29-31`
- Test: `tools/cmake_cache_guard_test.py`

**Interfejsy:**

- Konsumuje: brak
- Produkuje: `cmake_cache_is_stale(project_dir: str, cache_file: str) -> bool` w
  `tools/cmake_cache_guard.py`; pre-skrypt `tools/cmake_reconfigure.py` przy
  usunięciu cache wypisuje linię zaczynającą się od `cmake_reconfigure:` (Task 2
  jej szuka w logu)

**Wzorce:**

- `tools/panel_gzip.py` - nagłówek komentarza pre-skryptu, `Import("env")`,
  `env.subst("$PROJECT_DIR")`, porównanie `os.path.getmtime` wejść z wyjściem
- `cmake/project_version.test.sh:2` - pierwsza linia testu podaje komendę
  uruchomienia

**Reguły stosowalne:**

- `tdd-test-najpierw` — test decyzji na plikach z ustawionym mtime powstaje
  przed modułem.
- `jezyki-artefaktow` — kod, komentarze i komunikat pre-skryptu po angielsku,
  jak reszta `tools/`.
- `dok-ten-sam-commit` — drzewo `tools/` w README dostaje nowe pliki w tym samym
  commicie.

**Tryb wykonania (rekomendacja):** subagent-per-task — izolowany deliverable z
własnym testem.

**Wykonawca (rekomendacja):** claude / cheap — plan podaje kod i testy w
całości.

- [ ] **Krok 1: Napisz failing test**

Utwórz `tools/cmake_cache_guard_test.py`:

```python
"""Tests tools/cmake_cache_guard.py. Run: python3 tools/cmake_cache_guard_test.py"""
import os
import tempfile
import unittest

from cmake_cache_guard import cmake_cache_is_stale

BEFORE_CACHE = 1_000_000
CACHE_WRITTEN = 2_000_000
AFTER_CACHE = 3_000_000


class CmakeCacheIsStaleTest(unittest.TestCase):
    def setUp(self):
        project = tempfile.TemporaryDirectory()
        self.addCleanup(project.cleanup)
        self.project_dir = project.name
        self.cache_file = self._write("build/CMakeCache.txt", CACHE_WRITTEN)
        self.component_cmakelists = self._write("components/probe/CMakeLists.txt", BEFORE_CACHE)
        self.component_source = self._write("components/probe/probe.c", BEFORE_CACHE)
        self.cmake_module = self._write("cmake/version.cmake", BEFORE_CACHE)
        self.components_dir = os.path.join(self.project_dir, "components")
        os.utime(self.components_dir, (BEFORE_CACHE, BEFORE_CACHE))

    def _write(self, relative_path, mtime):
        path = os.path.join(self.project_dir, relative_path)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        open(path, "w").close()
        os.utime(path, (mtime, mtime))
        return path

    def _is_stale_after_changing(self, path):
        os.utime(path, (AFTER_CACHE, AFTER_CACHE))
        return cmake_cache_is_stale(self.project_dir, self.cache_file)

    def test_cache_newer_than_cmake_files_is_fresh(self):
        self.assertFalse(cmake_cache_is_stale(self.project_dir, self.cache_file))

    def test_missing_cache_is_not_stale(self):
        os.remove(self.cache_file)
        self.assertFalse(cmake_cache_is_stale(self.project_dir, self.cache_file))

    def test_changed_component_cmakelists_makes_cache_stale(self):
        self.assertTrue(self._is_stale_after_changing(self.component_cmakelists))

    def test_changed_cmake_module_makes_cache_stale(self):
        self.assertTrue(self._is_stale_after_changing(self.cmake_module))

    def test_added_or_removed_component_makes_cache_stale(self):
        self.assertTrue(self._is_stale_after_changing(self.components_dir))

    def test_changed_component_source_keeps_cache_fresh(self):
        self.assertFalse(self._is_stale_after_changing(self.component_source))


if __name__ == "__main__":
    unittest.main()
```

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
python3 tools/cmake_cache_guard_test.py
```

Oczekiwany output: FAIL,
`ModuleNotFoundError: No module named 'cmake_cache_guard'`

- [ ] **Krok 3: Zaimplementuj minimalnie**

Utwórz `tools/cmake_cache_guard.py`:

```python
"""Decides whether the ESP-IDF CMake cache predates the CMake files of the components.

PlatformIO's staleness check compares CMakeCache.txt only with the top-level and main/
CMakeLists.txt, so a changed component CMakeLists.txt left a stale code model.
"""
import os

WATCHED_DIRS = ("components", "cmake")


def cmake_cache_is_stale(project_dir, cache_file):
    # Without a cache PlatformIO configures from scratch anyway
    if not os.path.isfile(cache_file):
        return False
    cache_mtime = os.path.getmtime(cache_file)
    return any(mtime > cache_mtime for mtime in _cmake_input_mtimes(project_dir))


def _cmake_input_mtimes(project_dir):
    # Adding or removing a component changes only the mtime of components/ itself
    yield os.path.getmtime(os.path.join(project_dir, "components"))
    for watched_dir in WATCHED_DIRS:
        for dir_path, _, file_names in os.walk(os.path.join(project_dir, watched_dir)):
            for file_name in filter(_is_cmake_file, file_names):
                yield os.path.getmtime(os.path.join(dir_path, file_name))


def _is_cmake_file(file_name):
    return file_name == "CMakeLists.txt" or file_name.endswith(".cmake")
```

Utwórz `tools/cmake_reconfigure.py`:

```python
# PlatformIO pre-script: deletes a stale CMake cache, so PlatformIO reconfigures ESP-IDF.
# PlatformIO's staleness check skips component CMake files but reconfigures without a cache;
# without this a changed component REQUIRES or a removed component needed `pio run -t fullclean`.
import os
import sys

Import("env")

project_dir = env.subst("$PROJECT_DIR")
sys.path.insert(0, os.path.join(project_dir, "tools"))
from cmake_cache_guard import cmake_cache_is_stale  # noqa: E402 (needs the path above)

cache_file = os.path.join(env.subst("$BUILD_DIR"), "CMakeCache.txt")
if cmake_cache_is_stale(project_dir, cache_file):
    print("cmake_reconfigure: component CMake files changed, deleting " + cache_file)
    os.remove(cache_file)
```

W `platformio.ini` zamień linię 13:

```ini
extra_scripts = pre:tools/panel_gzip.py
```

na:

```ini
extra_scripts =
    pre:tools/panel_gzip.py
    pre:tools/cmake_reconfigure.py
```

W `.github/workflows/build.yml` zamień linię 27:

```yaml
        run: bash tools/flash/ota_upload.test.sh && bash tools/flash/wifi.test.sh && bash cmake/project_version.test.sh
```

na:

```yaml
        run: bash tools/flash/ota_upload.test.sh && bash tools/flash/wifi.test.sh && bash cmake/project_version.test.sh && python3 tools/cmake_cache_guard_test.py
```

W `README.md` zamień linie 270-271:

```text
├── flash/               # Build and flash over USB or Wi-Fi (OTA), with tests
└── panel_gzip.py        # Gzips the web UI before every pio run build
```

na:

```text
├── flash/               # Build and flash over USB or Wi-Fi (OTA), with tests
├── panel_gzip.py        # Gzips the web UI before every pio run build
├── cmake_reconfigure.py # Forces a CMake reconfigure after component CMake changes
├── cmake_cache_guard.py # Decides whether the CMake cache is stale
└── cmake_cache_guard_test.py # Tests: python3 tools/cmake_cache_guard_test.py
```

Import `cmake_cache_guard` (test i pre-skrypt) tworzy `tools/__pycache__/`. W
`.gitignore` zamień linie 29-31:

```text
# Lokalne artefakty
tmp/
graphify-out/
```

na:

```text
# Lokalne artefakty
tmp/
graphify-out/
__pycache__/
```

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
python3 tools/cmake_cache_guard_test.py
```

Oczekiwany output: PASS, `Ran 6 tests` i `OK`

- [ ] **Krok 5: Commit**

```bash
git add tools/cmake_cache_guard.py tools/cmake_cache_guard_test.py tools/cmake_reconfigure.py platformio.ini .github/workflows/build.yml README.md .gitignore &&
  git commit -m "fix(build): reconfigure CMake after component CMake changes (tl-17m)"
```

---

## Task 2: Weryfikacja na realnym buildzie

**Pliki:** brak nowych/zmienionych — wynik: raport tasku

**Interfejsy:**

- Konsumuje: pre-skrypt `tools/cmake_reconfigure.py` z Task 1 i jego linia logu
  `cmake_reconfigure:`
- Produkuje: brak

**Wzorce:**

- `components/api_json/CMakeLists.txt` - format `idf_component_register` dla
  komponentu próbnego

**Reguły stosowalne:**

- Brak — task tylko uruchamia build i nie zmienia plików repo.

**Tryb wykonania (rekomendacja):** inline-batch — długie buildy i stan `.pio/`
sesji prowadzącej.

**Wykonawca (rekomendacja):** claude / trivial — plan podaje komendy dosłownie.

Każdy build to `pio run` bez `fullclean`; log trafia do
`/tmp/tl-17m-<krok>.log`. Komponent próbny `tl17m_probe` i zmiany w
`components/api_json/` są tymczasowe: kroki 4 i 5 je usuwają, a przerwanie po
kroku 2 sprząta komenda
`git restore components/api_json && rm -rf components/tl17m_probe` (krok 1
potwierdza, że przed próbą obie ścieżki są czyste).

- [ ] **Krok 1: Build bazowy na czystym repo**

```bash
test -z "$(git status --porcelain)" && test ! -e components/tl17m_probe && pio run
```

Oczekiwany output: `SUCCESS`, exit 0

- [ ] **Krok 2: Nowy komponent ze źródłem buduje się bez fullclean**

```bash
mkdir -p components/tl17m_probe/include && printf 'idf_component_register(SRCS "tl17m_probe.c" INCLUDE_DIRS "include")\n' > components/tl17m_probe/CMakeLists.txt && printf '#pragma once\nint tl17m_probe(void);\n' > components/tl17m_probe/include/tl17m_probe.h && printf '#include "tl17m_probe.h"\nint tl17m_probe(void) { return 1; }\n' > components/tl17m_probe/tl17m_probe.c && ( set -o pipefail; pio run 2>&1 | tee /tmp/tl-17m-2.log ) && grep -q '^cmake_reconfigure:' /tmp/tl-17m-2.log && grep -q tl17m_probe.c .pio/build/seeed_xiao_esp32s3/.cmake/api/v1/reply/target-__idf_tl17m_probe-*.json
```

Oczekiwany output: `SUCCESS`, exit 0; model CMake zawiera cel i źródło sondy.

- [ ] **Krok 3: Sam dopisany REQUIRES buduje się bez fullclean**

Katalog `components/` się nie zmienia, więc rekonfigurację wymusza tylko nowszy
`components/api_json/CMakeLists.txt`.

```bash
sed -i 's/REQUIRES json workout/REQUIRES tl17m_probe json workout/' components/api_json/CMakeLists.txt && sed -i '1i #include "tl17m_probe.h"' components/api_json/api_json.c && ( set -o pipefail; pio run 2>&1 | tee /tmp/tl-17m-3.log ) && grep -q '^cmake_reconfigure:' /tmp/tl-17m-3.log
```

Oczekiwany output: `SUCCESS`, exit 0 (bez pre-skryptu build pada na
`tl17m_probe.h: No such file or directory`)

- [ ] **Krok 4: Cofnięty REQUIRES buduje się bez fullclean**

```bash
git restore components/api_json/CMakeLists.txt components/api_json/api_json.c && ( set -o pipefail; pio run 2>&1 | tee /tmp/tl-17m-4.log ) && grep -q '^cmake_reconfigure:' /tmp/tl-17m-4.log
```

Oczekiwany output: `SUCCESS`, exit 0

- [ ] **Krok 5: Usunięty komponent znika z modelu CMake bez fullclean**

```bash
rm -r components/tl17m_probe && ( set -o pipefail; pio run 2>&1 | tee /tmp/tl-17m-5.log ) && grep -q '^cmake_reconfigure:' /tmp/tl-17m-5.log && ls .pio/build/seeed_xiao_esp32s3/.cmake/api/v1/reply/codemodel-v2-*.json && ! grep -q __idf_tl17m_probe .pio/build/seeed_xiao_esp32s3/.cmake/api/v1/reply/codemodel-v2-*.json
```

Oczekiwany output: `SUCCESS`, exit 0; model CMake istnieje i nie ma celu sondy
(bez pre-skryptu build pada na brakującym `tl17m_probe.c`).

- [ ] **Krok 6: Build bez zmian nie rekonfiguruje, repo czyste**

```bash
CACHE=.pio/build/seeed_xiao_esp32s3/CMakeCache.txt && BEFORE=$(stat -c %Y "$CACHE") && ( set -o pipefail; pio run 2>&1 | tee /tmp/tl-17m-6.log ) && ! grep -q '^cmake_reconfigure:' /tmp/tl-17m-6.log && test "$(stat -c %Y "$CACHE")" = "$BEFORE" && test -z "$(git status --porcelain)"
```

Oczekiwany output: `SUCCESS`, exit 0; mtime `CMakeCache.txt` bez zmian.

- [ ] **Krok 7: Zapisz wynik**

Wynik kroków 1-6 (exit i czas każdego buildu) wpisz do raportu tasku, nie do
pliku planu.
