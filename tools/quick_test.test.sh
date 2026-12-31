#!/usr/bin/env bash
# Tests which tests tools/quick_test.sh selects and how it reports them. Run: bash tools/quick_test.test.sh
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
FAILED=0

# expect <name> <expected> <actual>
expect() {
  if [[ "$2" == "$3" ]]; then echo "ok: $1"; else printf 'FAIL: %s\nexpected: %s\nactual:   %s\n' "$1" "$2" "$3"; FAILED=1; fi
}
list() { bash tools/quick_test.sh --list "$@"; }

expect "documents and unknown files select nothing" "" "$(list README.md garmin-sync/README.md LICENSE)"
expect "a native test directory runs alone" "pio test -e native -f test_cmd_queue -f test_settings" \
  "$(list test/test_cmd_queue/test_main.c test/test_settings/test_main.c)"
expect "a component runs all native tests once" "pio test -e native" \
  "$(list test/test_cmd_queue/test_main.c components/cmd_queue/cmd_queue.c components/workout/workout.c)"
expect "a deleted test selects nothing" "" "$(list test/test_gone/test_main.c tools/gone.test.mjs)"

# Every test of the full gate must be reachable from some tracked file.
git ls-files -z | xargs -0 bash tools/quick_test.sh --list | sort > "$WORK/selected"
jq -r '.gates.check' .aby/settings.json | sed 's/ && /\n/g' | grep -vx 'pio run' | sort > "$WORK/gate"
expect "the selection covers gates.check" "" "$(comm -13 "$WORK/selected" "$WORK/gate")"

# A copy of the script with fake tests: green, red and one longer than the time limit.
mkdir -p "$WORK/repo/tools/flash"
cp tools/quick_test.sh "$WORK/repo/tools/"
echo 'exit 0' > "$WORK/repo/tools/flash/green.test.sh"
expect "green tests give 0" 0 "$(bash "$WORK/repo/tools/quick_test.sh" tools/flash/x.sh > /dev/null && echo 0 || echo $?)"
echo 'sleep 30' > "$WORK/repo/tools/flash/slow.test.sh"
expect "a test over the limit only warns" "0 1" \
  "$(timeout --preserve-status 1 bash "$WORK/repo/tools/quick_test.sh" tools/flash/x.sh > "$WORK/out" 2>&1 && echo "0 $(grep -c '^⚠.*slow' "$WORK/out")" || echo $?)"
echo 'echo broken; exit 1' > "$WORK/repo/tools/flash/red.test.sh"
expect "a red test gives 1 despite the limit" "1 1" \
  "$(timeout --preserve-status 1 bash "$WORK/repo/tools/quick_test.sh" tools/flash/x.sh > "$WORK/out" 2>&1 || echo "$? $(grep -c '^broken' "$WORK/out")")"

exit "$FAILED"
