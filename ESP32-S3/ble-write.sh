#!/usr/bin/env bash
set -euo pipefail

# Local write-callback demo. Upload current firmware and reset ESP32 first.
# Chrome: https://googlechrome.github.io/samples/web-bluetooth/link-loss.html
port="${1:-/dev/cu.usbserial-130}"

printf '%s\n' \
  'BLE_INIT Write Demo' \
  'BLE_SERVICE_ADD 1803' \
  'BLE_CHAR_ADD 1803 2A06 READ,WRITE' \
  'BLE_CHAR_SET 1803 2A06 00' \
  'BLE_START' \
  | picocom -b 115200 "$port" --exit-after 3000

printf '\nCheck all five replies are OK, then monitor UART:\n'
printf '  pio device monitor --port %s --baud 115200\n' "$port"
