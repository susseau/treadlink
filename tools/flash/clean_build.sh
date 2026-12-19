#!/usr/bin/env bash
# Builds the firmware from scratch. Used by usb.sh and wifi.sh.
set -euo pipefail

cd "$(dirname "$0")/../.."
# A clean build refreshes the version stored in the image (CMake computes it only when it configures)
pio run -t clean
pio run
