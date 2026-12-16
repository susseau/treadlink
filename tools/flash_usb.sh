#!/usr/bin/env bash
# Builds the firmware from scratch and flashes it over USB.
# Usage: tools/flash_usb.sh [pio upload options, e.g. --upload-port /dev/ttyACM0]
set -euo pipefail

cd "$(dirname "$0")/.."
# A clean build refreshes the version stored in the image (git describe is cached by CMake)
pio run -t clean
pio run -t upload "$@"
