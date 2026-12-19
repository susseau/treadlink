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
- Wersję liczy CMake tylko przy konfiguracji, jak dziś `git describe`:
  build przyrostowy PlatformIO po nowym commicie zachowuje starą wersję.
  Decyzja planu: zostaje udokumentowany czysty build (`clean_build.sh`,
  `wifi.sh`, skill `flash-firmware`) jako jedyna droga wgrania;
  `ota_upload.sh` odrzuca tylko obraz z wersją równą wersji urządzenia,
  więc nie wykrywa nieświeżej wersji w obrazie. Kroki planu sprawdzające
  wersję w obrazie budują od zera.

## File Structure

- `cmake/project_version.cmake` (nowy) — liczy napis wersji firmware
  z pliku `VERSION` i stanu gita; zależy od: brak
- `cmake/project_version.test.sh` (nowy) — dowodzi napisu wersji na
  tymczasowych repozytoriach git; zależy od: `cmake/project_version.cmake`
- `CMakeLists.txt` — konfiguruje projekt ESP-IDF; zależy od:
  `cmake/project_version.cmake`
- `.github/workflows/build.yml` — orkiestruje zadanie CI dla `main`
  (push i PR); zależy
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
- `clean-code` — moduł CMake od publicznej funkcji do szczegółów: odczyt
  `VERSION` z walidacją, odczyt stanu gita, czysta decyzja `_compose_version`;
  błąd gita daje ostrzeżenie z komendą i samą wersję z pliku.
- `documentation` — README opisuje źródło wersji i usuwa odesłanie do
  `version.txt`.
- `languages` — komentarze, komunikaty i README po angielsku jak otoczenie.

**Tryb wykonania (rekomendacja):** subagent-per-task — izolowany moduł
builda z własnym testem.

**Wykonawca (rekomendacja):** claude / cheap — plan podaje kod i testy
w całości.

- [ ] **Krok 1: Napisz failing test**

Utwórz katalog `cmake/` (`mkdir -p cmake`), potem `cmake/project_version.test.sh`:

```bash
#!/usr/bin/env bash
# Tests cmake/project_version.cmake on throwaway git repositories. Run: bash cmake/project_version.test.sh
set -euo pipefail
shopt -s inherit_errexit
trap 'echo "SETUP ERROR: line $LINENO exited with $?" >&2' ERR

MODULE="$(cd "$(dirname "$0")" && pwd)/project_version.cmake"
CMAKE="${CMAKE:-$(command -v cmake || echo "$HOME/.platformio/packages/tool-cmake/bin/cmake")}"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
# Keeps git from finding a repository above the throwaway ones
export GIT_CEILING_DIRECTORIES="$WORK"
# Keeps the user's git settings (e.g. commit signing) out of the throwaway repositories
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1
REAL_GIT="$(command -v git)"
export REAL_GIT
failures=0

cat > "$WORK/print_version.cmake" <<'CMAKE'
include("${MODULE}")
treadlink_project_version(version "${SOURCE_DIR}")
execute_process(COMMAND "${CMAKE_COMMAND}" -E echo "${version}")
CMAKE

# A git found first on PATH that fails any command with the argument in FAIL_ON
mkdir "$WORK/failing-git"
cat > "$WORK/failing-git/git" <<'GIT'
#!/usr/bin/env bash
for arg in "$@"; do
  if [[ "$arg" == "${FAIL_ON:-}" ]]; then
    echo "simulated failure" >&2
    exit 1
  fi
done
exec "$REAL_GIT" "$@"
GIT
chmod +x "$WORK/failing-git/git"

# Prints the version the module computes for a project directory; its stderr goes to $WORK/stderr
project_version() {
  "$CMAKE" -DMODULE="$MODULE" -DSOURCE_DIR="$1" -P "$WORK/print_version.cmake" 2>"$WORK/stderr"
}

# Prints $WORK/stderr on one line, since CMake wraps long messages
stderr_line() {
  tr -s '[:space:]' ' ' < "$WORK/stderr"
}

# Creates a repository whose only commit adds VERSION (0.1.11 unless given) and prints its path
make_repo() {
  local dir="$WORK/$1" version="${2:-0.1.11}"
  git init -q "$dir"
  git -C "$dir" config user.email test@example.com
  git -C "$dir" config user.name test
  echo "$version" > "$dir/VERSION"
  git -C "$dir" add VERSION
  git -C "$dir" commit -q -m "chore: bump patch"
  echo "$dir"
}

# Adds a commit that does not touch VERSION
commit_code() {
  echo "code" > "$1/main.c"
  git -C "$1" add main.c
  git -C "$1" commit -q -m "feat: code"
}

# Prints the first 7 characters of the HEAD commit hash
short_head() {
  local sha
  sha="$(git -C "$1" rev-parse HEAD)"
  echo "${sha:0:7}"
}

pass() {
  echo "PASS $1"
}

fail() {
  echo "FAIL $1"
  failures=$((failures + 1))
}

# Passes when the module exits 0 and prints the expected version for a project directory
check_version() {
  local name="$1" expected="$2" dir="$3" actual=""
  if actual="$(project_version "$dir")" && [[ "$actual" == "$expected" ]]; then
    pass "$name"
  else
    fail "$name: expected '$expected', got '$actual' (stderr: $(stderr_line))"
  fi
}

# Passes when the module stops with an error containing the expected text
check_error() {
  local name="$1" expected="$2" dir="$3"
  if project_version "$dir" > /dev/null; then
    fail "$name: expected an error, got exit 0"
  elif [[ "$(stderr_line)" == *"$expected"* ]]; then
    pass "$name"
  else
    fail "$name: expected an error with '$expected' (stderr: $(stderr_line))"
  fi
}

# Passes when the last module run warned that the git command with the given argument failed
check_git_warning() {
  local name="$1" argument="$2" stderr
  stderr="$(stderr_line)"
  if [[ "$stderr" == *"$argument"* && "$stderr" == *"failed (simulated failure)"* ]]; then
    pass "$name"
  else
    fail "$name: expected a warning about '$argument' (stderr: $stderr)"
  fi
}

test_clean_bump_commit_gives_plain_version() {
  local repo
  repo="$(make_repo bump)"
  check_version "bump commit" "0.1.11" "$repo"
}

test_later_commit_appends_commit() {
  local repo sha
  repo="$(make_repo later)"
  commit_code "$repo"
  sha="$(short_head "$repo")"
  check_version "later commit" "0.1.11-g$sha" "$repo"
}

test_uncommitted_change_appends_dirty() {
  local repo sha
  repo="$(make_repo dirty)"
  echo "code" > "$repo/main.c"
  sha="$(short_head "$repo")"
  check_version "uncommitted change" "0.1.11-g$sha-dirty" "$repo"
}

test_shallow_clone_appends_commit() {
  local origin sha
  origin="$(make_repo shallow-origin)"
  git clone -q --depth 1 "file://$origin" "$WORK/shallow"
  sha="$(short_head "$WORK/shallow")"
  check_version "shallow clone" "0.1.11-g$sha" "$WORK/shallow"
}

test_without_git_gives_plain_version() {
  mkdir "$WORK/no-git"
  echo "0.1.11" > "$WORK/no-git/VERSION"
  check_version "no repository" "0.1.11" "$WORK/no-git"
}

test_longest_version_fits_image() {
  local repo sha
  repo="$(make_repo longest 12345.12345.1234)"
  echo "code" > "$repo/main.c"
  sha="$(short_head "$repo")"
  check_version "longest version (31 characters)" "12345.12345.1234-g$sha-dirty" "$repo"
}

test_malformed_version_stops() {
  mkdir "$WORK/malformed"
  echo "v1.0" > "$WORK/malformed/VERSION"
  check_error "malformed VERSION" "VERSION must hold MAJOR.MINOR.PATCH" "$WORK/malformed"
}

test_too_long_version_stops() {
  mkdir "$WORK/too-long"
  echo "123456.12345.1234" > "$WORK/too-long/VERSION"
  check_error "too long VERSION" "VERSION must hold MAJOR.MINOR.PATCH" "$WORK/too-long"
}

test_extra_line_stops() {
  mkdir "$WORK/extra-line"
  printf '0.1.11\nnotes\n' > "$WORK/extra-line/VERSION"
  check_error "VERSION with an extra line" "VERSION must hold MAJOR.MINOR.PATCH" "$WORK/extra-line"
}

test_git_failure_gives_plain_version() {
  local repo argument
  repo="$(make_repo git-failure)"
  commit_code "$repo"
  for argument in log --is-shallow-repository status; do
    PATH="$WORK/failing-git:$PATH" FAIL_ON="$argument" check_version "failing git $argument" "0.1.11" "$repo"
    check_git_warning "warning for failing git $argument" "$argument"
  done
}

test_clean_bump_commit_gives_plain_version
test_later_commit_appends_commit
test_uncommitted_change_appends_dirty
test_shallow_clone_appends_commit
test_without_git_gives_plain_version
test_longest_version_fits_image
test_malformed_version_stops
test_too_long_version_stops
test_extra_line_stops
test_git_failure_gives_plain_version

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

Oczekiwany output: 15 linii `FAIL …`, każda ze stderr
`include could not find requested file` (moduł nie istnieje),
`15 check(s) failed`, exit 1. Linia `SETUP ERROR` znaczy błąd przygotowania
repozytorium testowego, nie modułu: zatrzymaj się i zgłoś.

- [ ] **Krok 3: Zaimplementuj minimalnie**

Utwórz `cmake/project_version.cmake`:

```cmake
# Firmware version for PROJECT_VER: the VERSION file; when git state can be read, plus the
# commit for any build other than the clean commit that last changed VERSION (the bump)

# Sets out_var to the version string of the project in source_dir
function(treadlink_project_version out_var source_dir)
  _read_version_file(version "${source_dir}")
  _read_git_state(git "${source_dir}")
  if(git_ok)
    _compose_version(version "${version}" git)
  endif()
  set(${out_var} "${version}" PARENT_SCOPE)
endfunction()

# Sets out_var to the version in source_dir/VERSION; stops the configuration unless the
# whole file is one MAJOR.MINOR.PATCH line of at most 16 characters, so with -g<sha7>-dirty
# it fits the 31 characters ESP-IDF stores
function(_read_version_file out_var source_dir)
  file(READ "${source_dir}/VERSION" version)
  string(REGEX REPLACE "\n$" "" version "${version}")
  string(LENGTH "${version}" length)
  if(NOT version MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$" OR length GREATER 16)
    message(FATAL_ERROR
      "VERSION must hold MAJOR.MINOR.PATCH of at most 16 characters, got '${version}'")
  endif()
  set(${out_var} "${version}" PARENT_SCOPE)
endfunction()

# Sets <prefix>_head, <prefix>_last_version_change, <prefix>_shallow and <prefix>_changes
# in the caller from git in source_dir, and <prefix>_ok to whether git was found and every
# query succeeded
function(_read_git_state prefix source_dir)
  set(${prefix}_ok FALSE PARENT_SCOPE)
  find_package(Git QUIET)
  if(NOT GIT_FOUND)
    message(WARNING "git not found; the firmware version is VERSION alone")
    return()
  endif()
  set(git_failed FALSE)
  _run_git(head "${source_dir}" rev-parse HEAD)
  if(git_failed)
    return()
  endif()
  _run_git(last_version_change "${source_dir}" log -1 --format=%H -- VERSION)
  _run_git(shallow "${source_dir}" rev-parse --is-shallow-repository)
  _run_git(changes "${source_dir}" status --porcelain --untracked-files=normal)
  if(git_failed)
    return()
  endif()
  set(${prefix}_head "${head}" PARENT_SCOPE)
  set(${prefix}_last_version_change "${last_version_change}" PARENT_SCOPE)
  set(${prefix}_shallow "${shallow}" PARENT_SCOPE)
  set(${prefix}_changes "${changes}" PARENT_SCOPE)
  set(${prefix}_ok TRUE PARENT_SCOPE)
endfunction()

# Runs git in source_dir with the remaining arguments and sets out_var to its trimmed output;
# on failure warns with the command and its error and sets git_failed in the caller
function(_run_git out_var source_dir)
  execute_process(
    COMMAND "${GIT_EXECUTABLE}" ${ARGN}
    WORKING_DIRECTORY "${source_dir}"
    RESULT_VARIABLE exit_code
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_STRIP_TRAILING_WHITESPACE)
  if(NOT exit_code EQUAL 0)
    string(JOIN " " command ${ARGN})
    message(WARNING "git ${command} failed (${error}); the firmware version is VERSION alone")
    set(git_failed TRUE PARENT_SCOPE)
  endif()
  set(${out_var} "${output}" PARENT_SCOPE)
endfunction()

# Sets out_var to version alone for the clean bump commit, else to version-g<sha7>, with
# -dirty for local changes; git is the prefix of the state set by _read_git_state. A shallow
# clone shows its oldest commit as adding VERSION, so it cannot prove a bump
function(_compose_version out_var version git)
  set(head "${${git}_head}")
  set(changes "${${git}_changes}")
  if("${head}" STREQUAL "${${git}_last_version_change}" AND "${${git}_shallow}" STREQUAL "false"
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
changed it, in a full clone without local changes, reports that version
alone (`0.1.11`); any other build with git history, including a shallow
clone, adds the commit (`0.1.11-g72c1705`) and `-dirty`
for uncommitted changes, so every clean commit uploads as a new version.
Without git, or when a git query fails, the build warns and uses the
`VERSION` file alone.
```

Zdanie `A plain request works too:` przed blokiem `curl` zostaje jako
osobny akapit po nowym tekście.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
bash cmake/project_version.test.sh &&
  bash tools/flash/ota_upload.test.sh &&
  bash tools/flash/wifi.test.sh &&
  ! tr -s '[:space:]' ' ' < README.md | grep -q -e 'version.txt' -e 'git describe' &&
  ! grep -q 'version.txt' tools/flash/ota_upload.sh &&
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
- Produkuje: element `#fw-version` z napisem `<version>` bez prefiksu, ten
  sam co w logu startu i `/api/status`.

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
  $('fw-version').textContent = d.version;
  tmConnected = d.treadmill_connected;
```

Reszta funkcji bez zmian.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
! grep -q 'v1.0.0' components/web_server/web/index.html &&
  grep -q '<div class="version" id="fw-version"></div>' components/web_server/web/index.html &&
  grep -A1 '^function updateStatus(d) {$' components/web_server/web/index.html | grep -q "\$('fw-version').textContent = d.version;" &&
  pio run
```

Oczekiwany output: `SUCCESS` z `pio run`, exit 0.

- [ ] **Krok 5: Commit**

```bash
git add components/web_server/web/index.html &&
  git commit -m "tl-9i4: panel pokazuje wersję z /api/status"
```

---

## Task 3: Usunięcie lokalnego tagu v1.0.0

**Pliki:** brak nowych/zmienionych (zmiana refów gita).

**Interfejsy:**

- Konsumuje: lokalny tag `v1.0.0` z projektu upstream we wspólnym repo
  wszystkich worktree (`git rev-parse --git-common-dir`); origin nie ma tagów.
- Produkuje: brak refa `refs/tags/v1.0.0` i notatka z dowodem w tl-9i4.

**Wzorce:** brak — jednorazowa zmiana refa.

**Reguły stosowalne:**

- `bledy-fail-fast` — inna ścieżka repo, błąd odczytu refa albo
  `git tag -d` zatrzymuje task.

**Tryb wykonania (rekomendacja):** inline-batch — jedna komenda.

**Wykonawca (rekomendacja):** claude / trivial — plan podaje komendę.

**Bez TDD:** zmiana refa, nie kodu; weryfikacja w komendzie.

- [ ] **Krok 3: Zaimplementuj minimalnie**

Z worktree zadania. `REPO` to katalog gita wspólny dla wszystkich worktree;
komenda porównuje go z głównym repo przed usunięciem, a `for-each-ref`
odróżnia brak tagu (pusty wynik) od błędu odczytu (niezerowy exit):

```bash
REPO="$(git rev-parse --path-format=absolute --git-common-dir)" && [[ "$REPO" == /home/michal/projects/treadlink/.git ]] && TAG="$(git -C "$REPO" for-each-ref refs/tags/v1.0.0)" && if [[ -n "$TAG" ]]; then git -C "$REPO" tag -d v1.0.0; else echo "tag v1.0.0 already absent"; fi
```

Oczekiwany output: `Deleted tag 'v1.0.0' (was …)` albo
`tag v1.0.0 already absent`, exit 0. Niezerowy exit (inne repo, błąd
odczytu albo usunięcia): zatrzymaj się i zgłoś.

- [ ] **Krok 4: Uruchom, potwierdź pass**

```bash
REPO="$(git rev-parse --path-format=absolute --git-common-dir)" && [[ "$REPO" == /home/michal/projects/treadlink/.git ]] && TAG="$(git -C "$REPO" for-each-ref refs/tags/v1.0.0)" && [[ -z "$TAG" ]] && bd update tl-9i4 --append-notes "Tag v1.0.0 usunięty lokalnie w $REPO: for-each-ref refs/tags/v1.0.0 pusty."
```

Oczekiwany output: brak błędu `bd`, exit 0. Krok bez commitu: refy nie są
plikami brancha.
