---
name: flash-firmware
description: Use when the TreadLink firmware has to be built and flashed to the device, over Wi-Fi (OTA) or over USB, e.g. "wgraj firmware", "wrzuć na urządzenie", "zaktualizuj urządzenie", "flash", "OTA".
---

# Flash firmware

Both scripts build from scratch first, so the image carries the current version.
Saved settings survive both paths.

## Pick the path

- **Wi-Fi** when the device answers on the network and runs firmware with OTA.
- **USB** for the first flash, after a change in `partitions.csv`, when the
  device does not answer on the network, or when nobody knows the OTA token.

## Wi-Fi

Run `tools/flash_wifi.sh [host]` from the repository root. The host comes from
the argument or `~/.config/treadlink/host`, the token from
`TREADLINK_OTA_TOKEN` or `~/.config/treadlink/ota-token`. A missing or empty
file stops the script with exit 2 before the build and names the file: ask the
user for the address or the token and save it there (`chmod 600` for the
token).

Read the result:

- `Running <version>`, exit 0: done. The device keeps the image once it has run
  30 s with the network up; the log then shows `Firmware confirmed`.
- `Device already runs <version>`: nothing new to flash; commit the change.
- `workout_active`: a workout runs; ask the user to stop it, then run again.
- `invalid_token` or `ota_disabled`: the token is wrong or not set on the
  device; ask the user for it, or flash over USB.
- `flash_failed` right after a previous upload: the previous image is still in
  its 30 s trial; wait for `Firmware confirmed` and run again.
- `invalid_image`, `invalid_size` or `upload_failed`: the image or the transfer
  broke; run again, and flash over USB if it repeats.
- `Device does not run <version>`: the image failed to start and the device
  went back to the previous one; read `http://<host>/api/log`.

## USB

Ask the user to connect the device to this computer with a USB cable, then run
`tools/flash_usb.sh`. With several serial devices pass the port:
`tools/flash_usb.sh --upload-port /dev/ttyACM0`.

## Check

`curl -fsS http://<host>/api/status` reports the running version in `version`.
