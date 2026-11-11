#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
binary=$(mktemp "${TMPDIR:-/tmp}/ble-event-test.XXXXXX")
trap 'rm -f "$binary"' EXIT
cc -std=c11 -Wall -Wextra -Werror -I"$root/Application/Inc" \
  "$root/tests/ble_event/test_event.c" "$root/Application/Src/ble/ble_event.c" -o "$binary"
"$binary"
