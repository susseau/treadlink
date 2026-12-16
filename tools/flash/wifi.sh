#!/usr/bin/env bash
# Builds the firmware from scratch and uploads it over Wi-Fi (OTA).
# Usage: tools/flash/wifi.sh [host]
# Host defaults to the first line of ~/.config/treadlink/host, the token to
# TREADLINK_OTA_TOKEN or the first line of ~/.config/treadlink/ota-token.
set -euo pipefail

readonly CONFIG_DIR="$HOME/.config/treadlink"
readonly SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"

main() {
  [[ $# -le 1 ]] || { echo "Usage: $0 [host]" >&2; exit 2; }
  local host="${1:-}"
  if [[ -z "$host" ]]; then
    host="$(read_config host "give the device address as an argument or save it there")"
  fi
  if [[ -z "${TREADLINK_OTA_TOKEN:-}" ]]; then
    TREADLINK_OTA_TOKEN="$(read_config ota-token "save the OTA token from the device settings there")"
  fi
  export TREADLINK_OTA_TOKEN

  cd "$SCRIPT_DIR/../.."
  "$SCRIPT_DIR/clean_build.sh"
  "$SCRIPT_DIR/ota_upload.sh" "$host"
}

# Prints the first line of a config file without surrounding whitespace (CRLF files included)
read_config() {
  local file="$CONFIG_DIR/$1" value
  if [[ ! -f "$file" ]]; then
    echo "Missing $file: $2" >&2
    exit 2
  fi
  value="$(head -n 1 "$file" | tr -d '[:space:]')"
  if [[ -z "$value" ]]; then
    echo "Empty $file: $2" >&2
    exit 2
  fi
  echo "$value"
}

main "$@"
