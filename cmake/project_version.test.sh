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

test_crlf_line_ending_is_accepted() {
  mkdir "$WORK/crlf"
  printf '0.1.11\r\n' > "$WORK/crlf/VERSION"
  check_version "VERSION with a CRLF line ending" "0.1.11" "$WORK/crlf"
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
  for argument in HEAD log --is-shallow-repository status; do
    PATH="$WORK/failing-git:$PATH" FAIL_ON="$argument" check_version "failing git $argument" "0.1.11" "$repo"
    check_git_warning "warning for failing git $argument" "$argument"
  done
}

test_clean_bump_commit_gives_plain_version
test_later_commit_appends_commit
test_uncommitted_change_appends_dirty
test_shallow_clone_appends_commit
test_without_git_gives_plain_version
test_crlf_line_ending_is_accepted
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
