#!/usr/bin/env bash
# Build (and optionally flash) the receiver box firmware for an ESP32-C3 Super Mini (see receiver.ino).
#
#   ./build.sh                         compile only; output in build/
#   ./build.sh /dev/cu.usbmodemXXXX    compile and upload over USB
#   ./build.sh phosphor-receiver.local compile and upload over Wi-Fi (needs OTA_PASSWORD in secrets.h, flashed once
#                                      over USB first)
#
# Needs arduino-cli with the esp32:esp32 core and the WiFiManager library (the gadget's build.sh installs it).
set -euo pipefail
cd "$(cd "$(dirname "$0")" && pwd)"

FQBN="esp32:esp32:esp32c3:CDCOnBoot=cdc"
arduino-cli compile --fqbn "$FQBN" --output-dir build .
if [[ "${1:-}" == /dev/* ]]; then
  arduino-cli upload --fqbn "$FQBN" -p "$1" --input-dir build .
elif [[ -n "${1:-}" ]]; then
  PASSWORD="$(sed -n 's/^#define OTA_PASSWORD "\(.*\)"/\1/p' secrets.h 2>/dev/null || true)"
  [[ -z "$PASSWORD" ]] && { echo "Wi-Fi upload needs OTA_PASSWORD in secrets.h"; exit 1; }
  ESPOTA="$(ls "$HOME"/Library/Arduino15/packages/esp32/hardware/esp32/*/tools/espota.py 2>/dev/null | tail -1)"
  [[ -z "$ESPOTA" ]] && ESPOTA="$(ls "$HOME"/.arduino15/packages/esp32/hardware/esp32/*/tools/espota.py 2>/dev/null | tail -1)"
  python3 "$ESPOTA" -i "$1" -p 3232 -a "$PASSWORD" -f build/receiver.ino.bin
fi
