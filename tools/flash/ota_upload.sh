#!/usr/bin/env bash
# Uploads firmware to TreadLink over Wi-Fi and waits until the device runs it.
# Usage: TREADLINK_OTA_TOKEN=<token> tools/flash/ota_upload.sh <host> [firmware.bin]
set -euo pipefail

readonly DEFAULT_FIRMWARE=".pio/build/seeed_xiao_esp32s3/firmware.bin"
# esp_app_desc_t.version: 32 bytes at offset 48 of an ESP32-S3 app image
readonly VERSION_OFFSET=48
readonly VERSION_LENGTH=32
readonly UPLOAD_TIMEOUT_S=180
readonly STATUS_TIMEOUT_S=3
readonly WAIT_ATTEMPTS="${OTA_WAIT_ATTEMPTS:-30}"
readonly WAIT_INTERVAL_S="${OTA_WAIT_INTERVAL_S:-2}"

usage() {
  echo "Usage: TREADLINK_OTA_TOKEN=<token> $0 <host> [firmware.bin]" >&2
  exit 2
}

image_version() {
  dd if="$1" bs=1 skip="$VERSION_OFFSET" count="$VERSION_LENGTH" 2>/dev/null | tr -d '\0'
}

device_version() {
  curl -fsS --max-time "$STATUS_TIMEOUT_S" "http://$1/api/status" |
    grep -o '"version":"[^"]*"' | cut -d'"' -f4
}

upload() {
  local host="$1" firmware="$2"
  curl --fail-with-body -sS --max-time "$UPLOAD_TIMEOUT_S" \
    -H "Content-Type: application/octet-stream" \
    -H "X-OTA-Token: $TREADLINK_OTA_TOKEN" \
    --data-binary "@$firmware" "http://$host/api/ota"
  echo
}

# The device answers before it restarts, so the old version may still reply at first
wait_for_version() {
  local host="$1" expected="$2" version=""
  for ((attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)); do
    sleep "$WAIT_INTERVAL_S"
    version="$(device_version "$host" || true)"
    if [[ "$version" == "$expected" ]]; then
      echo "Running $version"
      return 0
    fi
  done
  echo "Device does not run $expected (reported: ${version:-no answer}); boot failed or rolled back" >&2
  return 1
}

main() {
  [[ $# -ge 1 && $# -le 2 ]] || usage
  if [[ -z "${TREADLINK_OTA_TOKEN:-}" ]]; then
    echo "Set TREADLINK_OTA_TOKEN to the OTA token from the device settings" >&2
    exit 2
  fi
  local host="$1" firmware="${2:-$DEFAULT_FIRMWARE}"
  if [[ ! -f "$firmware" ]]; then
    echo "Firmware not found: $firmware" >&2
    exit 1
  fi
  local expected
  expected="$(image_version "$firmware")"
  # A rolled-back device would report the same version, so success could not be told apart
  if [[ "$(device_version "$host" || true)" == "$expected" ]]; then
    echo "Device already runs $expected; commit or set version.txt so the result can be verified" >&2
    exit 1
  fi
  echo "Uploading $firmware ($expected) to $host..."
  upload "$host" "$firmware"
  wait_for_version "$host" "$expected"
}

main "$@"
