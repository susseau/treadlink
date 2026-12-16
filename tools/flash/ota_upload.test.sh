#!/usr/bin/env bash
# Tests tools/flash/ota_upload.sh against a fake curl. Run: bash tools/flash/ota_upload.test.sh
set -uo pipefail

SCRIPT="$(cd "$(dirname "$0")" && pwd)/ota_upload.sh"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
failures=0

# The fake curl logs its arguments, answers /api/ota with a fixed success body
# ({"error":"invalid_image"} and exit 22 when FAKE_OTA_FAIL=1) and /api/status
# with FAKE_VERSION_BEFORE until /api/ota was called, FAKE_DEVICE_VERSION after.
mkdir -p "$WORK/bin"
cat > "$WORK/bin/curl" <<'EOF'
#!/usr/bin/env bash
echo "$*" >> "$FAKE_CURL_LOG"
case "$*" in
  */api/ota*)
    if [[ "${FAKE_OTA_FAIL:-0}" == 1 ]]; then echo '{"error":"invalid_image"}'; exit 22; fi
    echo '{"status":"updated","restart":true}' ;;
  */api/status*)
    version="${FAKE_VERSION_BEFORE:-v0-old}"
    if grep -q /api/ota "$FAKE_CURL_LOG"; then version="$FAKE_DEVICE_VERSION"; fi
    echo "{\"speed_kmh\":0.00,\"version\":\"${version}\",\"workout\":{}}" ;;
esac
EOF
chmod +x "$WORK/bin/curl"

# App image stand-in: esp_app_desc_t.version (32 bytes) starts at offset 48
make_firmware() {
  local version="$1"
  head -c 48 /dev/zero > "$WORK/fw.bin"
  printf '%s' "$version" >> "$WORK/fw.bin"
  head -c $((32 - ${#version} + 64)) /dev/zero >> "$WORK/fw.bin"
}

run_upload() {
  : > "$WORK/curl.log"
  PATH="$WORK/bin:$PATH" FAKE_CURL_LOG="$WORK/curl.log" OTA_WAIT_ATTEMPTS=2 OTA_WAIT_INTERVAL_S=0 \
    TREADLINK_OTA_TOKEN="${TOKEN-secret-token}" bash "$SCRIPT" "$@" > "$WORK/out" 2>&1
  echo $? > "$WORK/code"
}

check() {
  local name="$1"
  shift
  if "$@"; then
    echo "PASS $name"
  else
    echo "FAIL $name"
    cat "$WORK/out"
    failures=$((failures + 1))
  fi
}

exit_code_is() { [[ "$(cat "$WORK/code")" == "$1" ]]; }
output_has() { grep -qF -- "$1" "$WORK/out"; }
curl_log_has() { grep -qF -- "$1" "$WORK/curl.log"; }

test_missing_token_fails_without_upload() {
  make_firmware "v1.2.3"
  TOKEN="" FAKE_DEVICE_VERSION="v1.2.3" run_upload treadlink.local "$WORK/fw.bin"
  check "no token: exit 2" exit_code_is 2
  check "no token: message" output_has "TREADLINK_OTA_TOKEN"
  check "no token: nothing sent" bash -c '! [[ -s "$1" ]]' _ "$WORK/curl.log"
}

test_new_version_running_succeeds() {
  make_firmware "v1.2.3-4-gabc"
  FAKE_DEVICE_VERSION="v1.2.3-4-gabc" run_upload treadlink.local "$WORK/fw.bin"
  check "new version: exit 0" exit_code_is 0
  check "new version: reports it" output_has "Running v1.2.3-4-gabc"
  check "new version: sends the file" curl_log_has "--data-binary @$WORK/fw.bin"
  check "new version: posts to /api/ota" curl_log_has "http://treadlink.local/api/ota"
  check "new version: sends the token header" curl_log_has "X-OTA-Token: secret-token"
}

test_other_version_running_fails() {
  make_firmware "v1.2.3-4-gabc"
  FAKE_DEVICE_VERSION="v1.0.0" run_upload treadlink.local "$WORK/fw.bin"
  check "rollback: exit 1" exit_code_is 1
  check "rollback: names both versions" output_has "does not run v1.2.3-4-gabc (reported: v1.0.0)"
}

test_rejected_upload_fails_without_polling() {
  make_firmware "v1.2.3"
  FAKE_OTA_FAIL=1 FAKE_DEVICE_VERSION="v1.2.3" run_upload treadlink.local "$WORK/fw.bin"
  check "rejected: non-zero exit" bash -c '! [[ "$(cat "$1")" == 0 ]]' _ "$WORK/code"
  check "rejected: shows device error" output_has '"error":"invalid_image"'
  check "rejected: no polling after upload" bash -c '[[ "$(tail -n 1 "$1")" == *"/api/ota"* ]]' _ "$WORK/curl.log"
}

test_same_version_fails_without_upload() {
  make_firmware "v1.2.3-4-gabc"
  FAKE_VERSION_BEFORE="v1.2.3-4-gabc" FAKE_DEVICE_VERSION="v1.2.3-4-gabc" run_upload treadlink.local "$WORK/fw.bin"
  check "same version: exit 1" exit_code_is 1
  check "same version: message" output_has "Device already runs v1.2.3-4-gabc"
  check "same version: nothing uploaded" bash -c '! grep -q /api/ota "$1"' _ "$WORK/curl.log"
}

test_missing_firmware_fails() {
  FAKE_DEVICE_VERSION="v1" run_upload treadlink.local "$WORK/missing.bin"
  check "missing file: exit 1" exit_code_is 1
  check "missing file: message" output_has "Firmware not found: $WORK/missing.bin"
}

test_no_host_prints_usage() {
  FAKE_DEVICE_VERSION="v1" run_upload
  check "no host: exit 2" exit_code_is 2
  check "no host: usage" output_has "Usage:"
}

test_new_version_running_succeeds
test_other_version_running_fails
test_rejected_upload_fails_without_polling
test_missing_firmware_fails
test_no_host_prints_usage
test_missing_token_fails_without_upload
test_same_version_fails_without_upload

if [[ "$failures" -gt 0 ]]; then
  echo "$failures check(s) failed"
  exit 1
fi
echo "All checks passed"
