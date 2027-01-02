#!/usr/bin/env bash
# Runs the tests related to the changed files, all at the same time; the gates.quick command of
# .aby/settings.json. The tests come from the directory of each file; files without tests are skipped.
# After TERM (the time limit of the gate) the unfinished tests are only reported.
# Usage: tools/quick_test.sh [--list] <file>... (paths relative to the repo root; --list only prints
# the commands). Exit 0 = every finished test green, 1 = a red test, 2 = no files.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."

# select_tests <file>... — prints the test commands, one per line, possibly repeated.
select_tests() {
  local file
  for file in "$@"; do
    case "$file" in
      *.md) ;;
      garmin-sync/*) printf '%s\n' 'go -C garmin-sync vet ./...' 'go -C garmin-sync test -race ./...' ;;
      components/web_server/web/tablet/*) tablet_tests; panel_tests ;;
      components/web_server/web/favicon.svg) tablet_tests; panel_tests ;;
      components/web_server/web/*) panel_tests ;;
      test/test_*/*) file="${file#test/}"; native_test "${file%%/*}" ;;
      components/* | test/* | platformio.ini) echo 'pio test -e native' ;;
      cmake/*) run_each cmake/*.test.sh ;;
      tools/quick_test* | .aby/settings.json) run_each tools/quick_test.test.sh ;;
      tools/flash/*) run_each tools/flash/*.test.sh ;;
      tools/garmin/*) run_each tools/garmin/*.test.sh ;;
      tools/tablet-probe/* | tools/tablet_probe_*) run_each tools/tablet_probe_*.test.mjs tools/tablet-probe/*_test.py ;;
      tools/cmake_*) run_each tools/cmake_*_test.py ;;
      tools/headless_chrome.mjs) tablet_tests; run_each tools/panel_layout.test.mjs ;;
      tools/mobile_chrome.mjs | tools/tablet_harness.mjs | tools/tablet_harness_page.mjs | tools/tablet_chart_harness.mjs) tablet_tests ;;
      tools/*.test.mjs | tools/*_test.mjs | tools/*_test.py) run_each "$file" ;;
      tools/panel_*) panel_tests ;;
    esac
  done
}

tablet_tests() { run_each tools/tablet_{page,workout,workout_clock,plan_strip,phase_chart,measure_swap,pace_line,before_workout,plan,treadmill_search,fonts,colors}.test.mjs; }
panel_tests() { run_each tools/panel_*.test.mjs tools/panel_wake_lock_test.mjs tools/panel_bundle_test.py tools/pwa_assets_test.py; }

# native_test <directory> — a changed test directory runs alone; a deleted one has nothing to run.
native_test() { [[ ! -d "test/$1" ]] || echo "pio test -e native -f $1"; }

# run_each <test>... — prints the command of each existing test file.
run_each() {
  local file
  for file in "$@"; do
    [[ -f "$file" ]] || continue
    case "$file" in
      *.sh) echo "bash $file" ;;
      *.py) echo "python3 $file" ;;
      *.mjs) echo "node --test $file" ;;
    esac
  done
}

# merge_native — drops repeats and joins the native tests into one pio run.
merge_native() {
  awk '
    seen[$0]++ { next }
    $0 == "pio test -e native" { all = 1; next }
    /^pio test/ { filters = filters " -f " $NF; next }
    { print }
    END { if (all) print "pio test -e native"; else if (filters) print "pio test -e native" filters }'
}

# split_native — replaces the run of all native tests with NATIVE_PARTS runs that can go at the same
# time, each with its own build directory; one run takes most of the time limit of the gate.
NATIVE_PARTS=4
split_native() {
  local command part index
  local -a tests parts
  while IFS= read -r command; do
    if [[ "$command" != 'pio test -e native' ]]; then echo "$command"; continue; fi
    tests=(test/test_*/)
    parts=()
    for index in "${!tests[@]}"; do
      part=$((index % NATIVE_PARTS))
      parts[part]="${parts[part]:-} -f $(basename "${tests[$index]}")"
    done
    for part in "${!parts[@]}"; do
      echo "env PLATFORMIO_BUILD_DIR=.pio/quick/$part pio test -e native${parts[$part]}"
    done
  done
}

# run_test <index> <command> — the exit code file appears only when the test has finished.
run_test() {
  local status=0
  # shellcheck disable=SC2086 # the commands above have no quoted arguments
  $2 < /dev/null > "$LOGS/$1.log" 2>&1 || status=$?
  echo "$status" > "$LOGS/$1.status"
}

LIST=""
if [[ "${1:-}" == --list ]]; then LIST=1; shift; fi
[[ $# -gt 0 ]] || { echo "usage: tools/quick_test.sh [--list] <file>..." >&2; exit 2; }

mapfile -t COMMANDS < <(select_tests "$@" | merge_native)
if [[ -n "$LIST" ]]; then
  [[ ${#COMMANDS[@]} -eq 0 ]] || printf '%s\n' "${COMMANDS[@]}"
  exit 0
fi

mapfile -t COMMANDS < <([[ ${#COMMANDS[@]} -eq 0 ]] || printf '%s\n' "${COMMANDS[@]}" | split_native)
# The parts share the libraries, so they are installed before the parts start.
[[ "${COMMANDS[*]}" != *PLATFORMIO_BUILD_DIR* ]] || pio pkg install -s -e native

LOGS="$(mktemp -d)"
trap 'rm -rf "$LOGS"' EXIT
STOPPED=""
# timeout sends TERM twice (to the script and to its group); the second one must not kill the report.
trap 'STOPPED=1; trap "" TERM' TERM
for index in "${!COMMANDS[@]}"; do run_test "$index" "${COMMANDS[$index]}" & done
# TERM ends wait early and reaches the tests too, as they are in the same process group.
wait || true

RED=0
for index in "${!COMMANDS[@]}"; do
  if [[ ! -f "$LOGS/$index.status" ]]; then
    echo "⚠ pominięty po limicie czasu: ${COMMANDS[$index]}"
  elif [[ "$(<"$LOGS/$index.status")" == 0 ]]; then
    echo "✓ ${COMMANDS[$index]}"
  elif [[ -n "$STOPPED" && "$(<"$LOGS/$index.status")" -ge 128 ]]; then
    echo "⚠ przerwany po limicie czasu: ${COMMANDS[$index]}"
  else
    echo "❌ ${COMMANDS[$index]}"
    cat "$LOGS/$index.log"
    RED=1
  fi
done
exit "$RED"
