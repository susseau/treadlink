#!/usr/bin/env bash
# Builds the firmware from scratch and flashes it over USB.
# Usage: tools/flash_usb.sh [pio upload options, e.g. --upload-port /dev/ttyACM0]
set -euo pipefail

cd "$(dirname "$0")/.."
tools/clean_build.sh
pio run -t upload "$@"
