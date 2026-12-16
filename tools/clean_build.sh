#!/usr/bin/env bash
# Builds the firmware from scratch. Used by flash_usb.sh and flash_wifi.sh.
set -euo pipefail

cd "$(dirname "$0")/.."
# A clean build refreshes the version stored in the image (git describe is cached by CMake)
pio run -t clean
pio run
