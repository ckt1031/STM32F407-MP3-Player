#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
lvgl="${LVGL_SOURCE_DIR:-$root/build/Debug/_deps/lvgl-src}"
test -f "$lvgl/lvgl.h"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
case $(uname -s) in
  Darwin) linker_flag=-Wl,-dead_strip ;;
  *) linker_flag=-Wl,--gc-sections ;;
esac
cc -std=c11 -DLV_CONF_SKIP -ffunction-sections -fdata-sections \
  -I"$root/tests/music_navigation/stubs" -I"$root/tests/buttons/stubs" \
  -I"$root/Application/Inc" -I"$lvgl" \
  "$root/tests/music_navigation/test_navigation.c" "$linker_flag" -o "$work/test"
"$work/test"
