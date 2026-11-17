#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
binary=$(mktemp "${TMPDIR:-/tmp}/native-ui-test.XXXXXX")
trap 'rm -f "$binary"' EXIT
cc -std=c11 -Wall -Wextra -Werror \
  -I"$root/tests/native_ui/stubs" -I"$root/Application/Inc" \
  "$root/tests/native_ui/test_music.c" -o "$binary"
"$binary"
