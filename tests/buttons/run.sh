#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
binary=$(mktemp "${TMPDIR:-/tmp}/buttons-test.XXXXXX")
trap 'rm -f "$binary"' EXIT
cc -std=c11 -Wall -Wextra -Werror -I"$root/tests/buttons/stubs" \
  -I"$root/Application/Inc" "$root/tests/buttons/test_buttons.c" \
  "$root/Application/Src/gpio/gpio_buttons.c" -o "$binary"
"$binary"
