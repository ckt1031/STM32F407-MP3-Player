#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
binary=$(mktemp "${TMPDIR:-/tmp}/native-ui-test.XXXXXX")
trap 'rm -f "$binary"' EXIT
cc -std=c11 -Wall -Wextra -Werror \
  -I"$root/tests/native_ui/stubs" -I"$root/Application/Inc" \
  "$root/tests/native_ui/test_music.c" "$root/Application/Src/ui/button.c" \
  -o "$binary"
"$binary"
cc -std=c11 -Wall -Wextra -Werror -I"$root/Application/Inc" \
  "$root/tests/native_ui/test_gfx.c" "$root/Application/Src/ui/gfx.c" \
  "$root/Application/Src/ui/font8x16.c" -o "$binary"
"$binary"
