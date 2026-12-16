#!/usr/bin/env bash
# Tests tools/flash/wifi.sh with fake build and upload scripts. Run: bash tools/flash/wifi.test.sh
set -uo pipefail
# Cases expect the token from the file unless they set the variable themselves
unset TREADLINK_OTA_TOKEN

SOURCE_DIR="$(cd "$(dirname "$0")" && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
failures=0

# wifi.sh runs its sibling scripts, so a copy next to fake build and upload
# scripts never touches the real build or device.
mkdir -p "$WORK/repo/tools/flash" "$WORK/home/.config/treadlink"
cp "$SOURCE_DIR/wifi.sh" "$WORK/repo/tools/flash/"
cat > "$WORK/repo/tools/flash/clean_build.sh" <<'FAKE'
#!/usr/bin/env bash
echo "build" >> "$FAKE_LOG"
FAKE
cat > "$WORK/repo/tools/flash/ota_upload.sh" <<'FAKE'
#!/usr/bin/env bash
echo "upload host=$* token=$TREADLINK_OTA_TOKEN" >> "$FAKE_LOG"
FAKE
chmod +x "$WORK/repo/tools/flash/"*.sh
CONFIG="$WORK/home/.config/treadlink"

reset_config() {
  rm -f "$CONFIG"/*
  printf '192.168.0.10\n' > "$CONFIG/host"
  printf 'file-token\r\n' > "$CONFIG/ota-token"
}

run_flash() {
  : > "$WORK/log"
  HOME="$WORK/home" FAKE_LOG="$WORK/log" bash "$WORK/repo/tools/flash/wifi.sh" "$@" > "$WORK/out" 2>&1
  status=$?
}

check() {
  local name="$1" expected_status="$2" expected_log="$3" expected_out="$4"
  if [[ "$status" != "$expected_status" ]] || [[ "$(cat "$WORK/log")" != "$expected_log" ]] || [[ "$(cat "$WORK/out")" != *"$expected_out"* ]]; then
    echo "FAIL $name: status $status, log: $(cat "$WORK/log"), out: $(cat "$WORK/out")"
    failures=$((failures + 1))
    return
  fi
  echo "PASS $name"
}

reset_config
run_flash
check "host and token from files, build before upload" 0 $'build\nupload host=192.168.0.10 token=file-token' ""

run_flash 10.0.0.1
check "host argument wins over file" 0 $'build\nupload host=10.0.0.1 token=file-token' ""

TREADLINK_OTA_TOKEN=env-token run_flash
check "token variable wins over file" 0 $'build\nupload host=192.168.0.10 token=env-token' ""

rm "$CONFIG/host"
run_flash
check "missing host file stops before build" 2 "" "Missing $CONFIG/host"

reset_config
rm "$CONFIG/ota-token"
run_flash
check "missing token file stops before build" 2 "" "Missing $CONFIG/ota-token"

reset_config
: > "$CONFIG/ota-token"
run_flash
check "empty token file stops before build" 2 "" "Empty $CONFIG/ota-token"

reset_config
run_flash a b
check "two arguments print usage" 2 "" "Usage:"

if (( failures > 0 )); then
  echo "$failures check(s) failed"
  exit 1
fi
echo "All checks passed"
