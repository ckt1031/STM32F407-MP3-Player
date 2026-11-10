#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cc -std=c11 -Wall -Wextra -Werror -I"$root/tests/ble_player/stubs" -I"$root/Application/Inc" \
  "$root/tests/ble_player/test_player.c" "$root/Application/Src/ble/ble_player.c" -o "$work/test_player"
"$work/test_player"
