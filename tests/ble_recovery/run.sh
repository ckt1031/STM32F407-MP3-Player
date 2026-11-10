#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
case $(uname -s) in
  Darwin) linker_flag=-Wl,-dead_strip ;;
  *) linker_flag=-Wl,--gc-sections ;;
esac
cc -std=c11 -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
  -I"$root/tests/ble_recovery/stubs" -I"$root/Application/Inc" \
  "$root/tests/ble_recovery/test_link.c" "$linker_flag" -o "$work/test_link"
cc -std=c11 -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
  -I"$root/tests/ble_recovery/stubs" -I"$root/Application/Inc" \
  "$root/tests/ble_recovery/test_uart.c" "$linker_flag" -o "$work/test_uart"
"$work/test_uart"
"$work/test_link"
