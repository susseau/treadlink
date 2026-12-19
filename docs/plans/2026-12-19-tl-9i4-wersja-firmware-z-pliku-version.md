# Wersja firmware z pliku VERSION - plan implementacji (tl-9i4)

<!-- markdownlint-configure-file
{ "MD013": { "code_blocks": false } }
-->

**Cel:** firmware, `/api/status` i panel pokazują wersję z pliku `VERSION`
(czystą na commicie bumpa, inaczej z sha commita) zamiast `git describe`
z tagiem `v1.0.0` upstream.

**Architektura:** funkcja CMake `treadlink_project_version` liczy napis
wersji z `VERSION` i stanu gita; `CMakeLists.txt` ustawia nim `PROJECT_VER`
przed `project()`, więc ESP-IDF wpisuje go do `esp_app_desc_t`, skąd biorą
go log startu, `/api/status` i skrypt OTA. Panel czyta pole `version`
z `/api/status`.

**Stack:** CMake 3.16+, ESP-IDF 5.5 przez PlatformIO, bash, JS panelu.

**Spec:** brak — plan-only z ticketu tl-9i4

**Waga review:** solo — T1: nie (format napisu zmienia się, ale jedyny
konsument porównujący wersje, `tools/flash/ota_upload.sh`, porównuje je
jako całe napisy; `test/test_api_json` używa własnego literału); T1z: nie;
T2: nie (usunięcie lokalnego tagu `v1.0.0` da się odtworzyć z jego sha,
origin nie ma tagów)

## Global constraints

- Napis wersji: czysta wersja z `VERSION` (np. `0.1.11`) tylko na commicie
  bumpa (HEAD zmienia `VERSION`, czyste drzewo); w pozostałych przypadkach
  `0.1.11-g<sha7>`, z `-dirty` przy niezacommitowanych zmianach.
- Ten sam napis w logu startu, `/api/status` i panelu.
- Tag `v1.0.0` usunąć lokalnie, nie tworzyć nowych tagów.
- `ota_upload.sh` dalej działa dla kolejnych commitów brancha.
- README bez nieaktualnych odwołań do `version.txt` i `git describe`.

## File Structure

- `cmake/project_version.cmake` (nowy) — liczy napis wersji firmware
  z pliku `VERSION` i stanu gita; zależy od: brak
- `cmake/project_version.test.sh` (nowy) — dowodzi napisu wersji na
  tymczasowych repozytoriach git; zależy od: `cmake/project_version.cmake`
- `CMakeLists.txt` — konfiguruje projekt ESP-IDF; zależy od:
  `cmake/project_version.cmake`
- `.github/workflows/build.yml` — buduje i testuje firmware w CI; zależy
  od: `cmake/project_version.test.sh`
- `tools/flash/clean_build.sh` — buduje firmware od zera; → bez kodu:
  komentarz o źródle wersji; zależy od: brak
- `tools/flash/ota_upload.sh` — wgrywa obraz przez Wi-Fi z weryfikacją
  wersji; → bez kodu: komunikat odmowy przy tej samej wersji; zależy od: brak
- `README.md` — opisuje projekt dla użytkownika; zależy od: brak
- `components/web_server/web/index.html` — panel WWW urządzenia; zależy od:
  brak

## Task 1: Wersja z VERSION w obrazie firmware

**Pliki:**

- Utwórz: `cmake/project_version.cmake`
- Utwórz: `cmake/project_version.test.sh`
- Zmodyfikuj: `CMakeLists.txt:1-6`
- Zmodyfikuj: `.github/workflows/build.yml:26-27`
- Zmodyfikuj: `tools/flash/clean_build.sh:6`
- Zmodyfikuj: `tools/flash/ota_upload.sh:68`
- Zmodyfikuj: `README.md:101-115`
- Test: `cmake/project_version.test.sh`

**Interfejsy:**

- Konsumuje: plik `VERSION` (jedna linia, np. `0.1.11`); ESP-IDF 5.5 bierze
  `PROJECT_VER` ustawione przed `project()` zamiast `version.txt`
  i `git describe` (`project.cmake:695`, `project.cmake:731-732`
  w `~/.platformio/packages/framework-espidf/tools/cmake/`).
- Produkuje: funkcja CMake
  `treadlink_project_version(<out_var> <source_dir>)`; napis wersji
  w `esp_app_desc_t.version`, który czytają `/api/status`
  (`components/web_server/web_server.c:68`) i `tools/flash/ota_upload.sh`.

**Wzorce:**

- `tools/flash/ota_upload.test.sh` - struktura testu bash: `WORK` z
  `mktemp -d` i `trap`, licznik `failures`, linie `PASS`/`FAIL`, funkcje
  `test_*` wołane na końcu, `All checks passed`.
- `components/web_server/gzip_file.cmake` - osobny plik CMake obok kodu,
  który go używa.

**Reguły stosowalne:**

- `tdd` — test napisu wersji powstaje przed modułem i najpierw nie
  przechodzi.
- `clean-code` — moduł CMake ma funkcje z jednozdaniowym opisem, bez flag;
  błąd gita prowadzi jawnie do samej wersji z pliku.
- `documentation` — README opisuje źródło wersji i usuwa odesłanie do
  `version.txt`.
- `languages` — komentarze, komunikaty i README po angielsku jak otoczenie.

**Tryb wykonania (rekomendacja):** subagent-per-task — izolowany moduł
builda z własnym testem.

**Wykonawca (rekomendacja):** claude / cheap — plan podaje kod i testy
w całości.

- [ ] **Krok 1: Napisz failing test**

Utwórz `cmake/project_version.test.sh`:

```bash
#!/usr/bin/env bash
# Tests cmake/project_version.cmake on throwaway git repositories. Run: bash cmake/project_version.test.sh
set -uo pipefail

MODULE="$(cd "$(dirname "$0")" && pwd)/project_version.cmake"
CMAKE="${CMAKE:-$(command -v cmake || echo "$HOME/.platformio/packages/tool-cmake/bin/cmake")}"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
# Keeps git from finding a repository above the throwaway ones
export GIT_CEILING_DIRECTORIES="$WORK"
failures=0

cat > "$WORK/print_version.cmake" <<'EOF'
include("${MODULE}")
treadlink_project_version(version "${SOURCE_DIR}")
execute_process(COMMAND "${CMAKE_COMMAND}" -E echo "${version}")
EOF

# Prints the version the module computes for a project directory
project_version() {
  "$CMAKE" -DMODULE="$MODULE" -DSOURCE_DIR="$1" -P "$WORK/print_version.cmake"
}

# Creates a repository whose only commit adds VERSION 0.1.11 and prints its path
make_repo() {
  local dir="$WORK/$1"
  git init -q "$dir"
  git -C "$dir" config user.email test@example.com
  git -C "$dir" config user.name test
  echo "0.1.11" > "$dir/VERSION"
  git -C "$dir" add VERSION
  git -C "$dir" commit -q -m "chore: bump patch"
  echo "$dir"
}

# Prints the first 7 characters of the HEAD commit hash
short_head() {
  local sha
  sha="$(git -C "$1" rev-parse HEAD)"
  echo "${sha:0:7}"
}

check() {
  local name="$1" expected="$2" actual="$3"
  if [[ "$actual" == "$expected" ]]; then
    echo "PASS $name"
  else
    echo "FAIL $name: expected '$expected', got '$actual'"
    failures=$((failures + 1))
  fi
}

test_clean_bump_commit_gives_plain_version() {
  local repo
  repo="$(make_repo bump)"
  check "bump commit" "0.1.11" "$(project_version "$repo")"
}

test_later_commit_appends_commit() {
  local repo
  repo="$(make_repo later)"
  echo "code" > "$repo/main.c"
  git -C "$repo" add main.c
  git -C "$repo" commit -q -m "feat: code"
  check "later commit" "0.1.11-g$(short_head "$repo")" "$(project_version "$repo")"
}

test_uncommitted_change_appends_dirty() {
  local repo
  repo="$(make_repo dirty)"
  echo "code" > "$repo/main.c"
  check "uncommitted change" "0.1.11-g$(short_head "$repo")-dirty" "$(project_version "$repo")"
}

test_shallow_clone_appends_commit() {
  local origin
  origin="$(make_repo shallow-origin)"
  git clone -q --depth 1 "file://$origin" "$WORK/shallow"
  check "shallow clone" "0.1.11-g$(short_head "$WORK/shallow")" "$(project_version "$WORK/shallow")"
}

test_without_git_gives_plain_version() {
  mkdir "$WORK/no-git"
  echo "0.1.11" > "$WORK/no-git/VERSION"
  check "no repository" "0.1.11" "$(project_version "$WORK/no-git")"
}

test_clean_bump_commit_gives_plain_version
test_later_commit_appends_commit
test_uncommitted_change_appends_dirty
test_shallow_clone_appends_commit
test_without_git_gives_plain_version

if [[ "$failures" -gt 0 ]]; then
  echo "$failures check(s) failed"
  exit 1
fi
echo "All checks passed"
```

- [ ] **Krok 2: Uruchom, potwierdź fail**

```bash
bash cmake/project_version.test.sh
```

Oczekiwany output: błędy CMake `include could not find requested file`
(moduł nie istnieje), pięć linii `FAIL …: expected '…', got ''`,
`5 check(s) failed`, exit 1.

- [ ] **Krok 3: Zaimplementuj minimalnie**

Utwórz `cmake/project_version.cmake`:

```cmake
# Firmware version for PROJECT_VER: the VERSION file, plus the commit for any build other
# than the clean commit that last changed VERSION (the version bump)

# Runs git in source_dir with the remaining arguments; out_var gets its trimmed output,
# or an empty string when git fails
function(_treadlink_git out_var source_dir)
  execute_process(
    COMMAND "${GIT_EXECUTABLE}" ${ARGN}
    WORKING_DIRECTORY "${source_dir}"
    RESULT_VARIABLE exit_code
    OUTPUT_VARIABLE output
    ERROR_QUIET
    OUTPUT_STRIP_TRAILING_WHITESPACE)
  if(NOT exit_code EQUAL 0)
    set(output "")
  endif()
  set(${out_var} "${output}" PARENT_SCOPE)
endfunction()

# Sets out_var to the version string of the project in source_dir
function(treadlink_project_version out_var source_dir)
  file(STRINGS "${source_dir}/VERSION" version LIMIT_COUNT 1)
  set(head "")
  find_package(Git QUIET)
  if(GIT_FOUND)
    _treadlink_git(head "${source_dir}" rev-parse HEAD)
  endif()
  if("${head}" STREQUAL "")
    set(${out_var} "${version}" PARENT_SCOPE)
    return()
  endif()

  _treadlink_git(last_version_change "${source_dir}" log -1 --format=%H -- VERSION)
  # A shallow clone shows its oldest commit as adding VERSION, so it cannot prove a bump
  _treadlink_git(shallow "${source_dir}" rev-parse --is-shallow-repository)
  _treadlink_git(changes "${source_dir}" status --porcelain)
  if("${head}" STREQUAL "${last_version_change}" AND "${shallow}" STREQUAL "false"
     AND "${changes}" STREQUAL "")
    set(${out_var} "${version}" PARENT_SCOPE)
    return()
  endif()

  string(SUBSTRING "${head}" 0 7 short_head)
  set(result "${version}-g${short_head}")
  if(NOT "${changes}" STREQUAL "")
    string(APPEND result "-dirty")
  endif()
  set(${out_var} "${result}" PARENT_SCOPE)
endfunction()
```

Zastąp całą treść `CMakeLists.txt`:

```cmake
cmake_minimum_required(VERSION 3.16.0)

set(EXTRA_COMPONENT_DIRS ${CMAKE_SOURCE_DIR}/components)

# Set before project() so ESP-IDF uses it instead of git describe
include(${CMAKE_SOURCE_DIR}/cmake/project_version.cmake)
treadlink_project_version(PROJECT_VER "${CMAKE_SOURCE_DIR}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/VERSION")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(treadlink)
```

W `.github/workflows/build.yml` zastąp krok `Test OTA scripts`
(linie 26-27):

```yaml
      - name: Test scripts
        run: bash tools/flash/ota_upload.test.sh && bash tools/flash/wifi.test.sh && bash cmake/project_version.test.sh
```

W `tools/flash/clean_build.sh` zastąp komentarz z linii 6:

```bash
# A clean build refreshes the version stored in the image (CMake computes it only when it configures)
```

W `tools/flash/ota_upload.sh` zastąp linię 68:

```bash
    echo "Device already runs $expected; commit the change so the image gets a new version" >&2
```

W `README.md` zastąp zdanie z linii 101-102
`The clean build matters: the version stored in the image is cached and would
not change after a new commit.` tekstem:

```markdown
The clean build matters: CMake computes the version stored in the image only
when it configures, so without it the version would not change after a new
commit.
```

W `README.md` zastąp zdanie z linii 113-115
`It refuses an image whose version the device already runs: after a rollback
the result could not be told apart, so commit or set the version in
version.txt first.` (z `version.txt` w backtickach) tekstem:

```markdown
It refuses an image whose version the device already runs: after a rollback
the result could not be told apart, so commit the change first.

The version comes from the `VERSION` file. A build of the commit that last
changed it, without local changes, reports that version alone (`0.1.11`);
any other build adds the commit (`0.1.11-g72c1705`) and `-dirty` for
uncommitted changes, so every commit uploads as a new version.
```

Zdanie `A plain request works too:` przed blokiem `curl` zostaje jako
osobny akapit po nowym tekście.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
bash cmake/project_version.test.sh &&
  bash tools/flash/ota_upload.test.sh &&
  bash tools/flash/wifi.test.sh &&
  ! grep -q 'version.txt' README.md tools/flash/ota_upload.sh &&
  ! grep -q 'git describe' tools/flash/clean_build.sh
```

Oczekiwany output: `All checks passed` trzy razy, exit 0.

Potem sprawdź wersję w obrazie (build od zera; zmiany tasku nie są
jeszcze zacommitowane, więc oczekiwany sufiks to `-dirty`):

```bash
pio run -t clean && pio run &&
  IMAGE_VERSION="$(dd if=.pio/build/seeed_xiao_esp32s3/firmware.bin bs=1 skip=48 count=32 2>/dev/null | tr -d '\0')" &&
  echo "$IMAGE_VERSION" &&
  [[ "$IMAGE_VERSION" == "$(cat VERSION)-g$(git rev-parse --short=7 HEAD)-dirty" ]]
```

Oczekiwany output: np. `0.1.11-g72c1705-dirty`, exit 0. Inny napis
(np. `v1.0.0-…`) znaczy, że PlatformIO nie przekazał `PROJECT_VER`:
zatrzymaj się i zgłoś.

- [ ] **Krok 5: Commit**

```bash
git add cmake/project_version.cmake cmake/project_version.test.sh CMakeLists.txt .github/workflows/build.yml tools/flash/clean_build.sh tools/flash/ota_upload.sh README.md &&
  git commit -m "tl-9i4: wersja firmware z pliku VERSION zamiast git describe"
```

---

## Task 2: Panel pokazuje wersję z /api/status

**Pliki:**

- Zmodyfikuj: `components/web_server/web/index.html:99`
- Zmodyfikuj: `components/web_server/web/index.html:528-538`

**Interfejsy:**

- Konsumuje: pole `version` (string, np. `0.1.11-g72c1705`) w odpowiedzi
  `/api/status` z Task 1; `updateStatus(d)` dostaje sparsowaną odpowiedź
  przy każdym `poll()` (`index.html:606-622`).
- Produkuje: element `#fw-version` z napisem `v<version>`.

**Wzorce:**

- `components/web_server/web/index.html:528-538` - `updateStatus(d)` ustawia
  stan panelu z odpowiedzi; helper `$` to `document.getElementById`
  (`index.html:371`), id w kebab-case (`wk-hr-low`).

**Reguły stosowalne:**

- `clean-code` — jedna linia przypisania w `updateStatus`, bez osobnej
  funkcji na zapas.

**Tryb wykonania (rekomendacja):** inline-batch — dwie linie w jednym
pliku, zależne od pola z Task 1.

**Wykonawca (rekomendacja):** claude / trivial — plan podaje treść
dosłownie.

**Bez TDD:** panel nie ma testów JS (jeden plik HTML osadzany w
firmware); zmiana to przypisanie tekstu z istniejącego pola odpowiedzi.
Weryfikacja: grep pozycji zmiany i build osadzający panel.

- [ ] **Krok 3: Zaimplementuj minimalnie**

W `components/web_server/web/index.html` zastąp linię 99:

```html
<div class="version" id="fw-version"></div>
```

W `updateStatus(d)` (linie 528-538) dodaj pierwszą linię ciała funkcji:

```javascript
function updateStatus(d) {
  $('fw-version').textContent = 'v' + d.version;
  tmConnected = d.treadmill_connected;
```

Reszta funkcji bez zmian.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
! grep -q 'v1.0.0' components/web_server/web/index.html &&
  grep -q '<div class="version" id="fw-version"></div>' components/web_server/web/index.html &&
  grep -A1 '^function updateStatus(d) {$' components/web_server/web/index.html | grep -q "\$('fw-version').textContent = 'v' + d.version;" &&
  pio run
```

Oczekiwany output: `SUCCESS` z `pio run`, exit 0.

- [ ] **Krok 5: Commit**

```bash
git add components/web_server/web/index.html &&
  git commit -m "tl-9i4: panel pokazuje wersję z /api/status"
```

---

## Po wydaniu

Lokalny tag `v1.0.0` z projektu upstream jest wspólny dla wszystkich
worktree, więc usuwamy go po mergu w głównym repo; origin go nie ma.

```bash
set -o pipefail; git tag -d v1.0.0 2>/dev/null; ! git rev-parse -q --verify refs/tags/v1.0.0
```
