#!/usr/bin/env bash
# Builds the firmware from scratch and flashes it over USB.
# Usage: tools/flash/usb.sh [pio upload options, e.g. --upload-port /dev/ttyACM0]
set -euo pipefail

readonly SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$SCRIPT_DIR/../.."
"$SCRIPT_DIR/clean_build.sh"
pio run -t upload "$@"
