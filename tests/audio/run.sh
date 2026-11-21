#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
decoder="${MINIMP3_SOURCE_DIR:-$root/build/Debug/_deps/minimp3-src}"
test -f "$decoder/minimp3.h"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir "$work/music"
ffmpeg -v error -f lavfi -i 'sine=frequency=997:sample_rate=48000:duration=0.7' -ac 1 -b:a 192k "$work/music/mono.mp3"
ffmpeg -v error -f lavfi -i 'sine=frequency=997:sample_rate=48000:duration=0.01' -ac 1 -b:a 192k "$work/music/short.mp3"
ffmpeg -v error -f lavfi -i 'aevalsrc=0.2*sin(2*PI*997*t)|0.3*sin(2*PI*1733*t):s=48000:d=0.7' -ac 2 -b:a 320k "$work/music/stereo.mp3"
ffmpeg -v error -f lavfi -i 'aevalsrc=0.2*sin(2*PI*997*t)|0.3*sin(2*PI*1733*t):s=48000:d=0.01' -ac 2 -b:a 320k "$work/music/stereo-short.mp3"
ffmpeg -v error -f lavfi -i 'sine=sample_rate=44100:duration=0.7' -ac 1 -b:a 192k "$work/music/44100.mp3"
ffmpeg -v error -f lavfi -i 'aevalsrc=0.2*sin(2*PI*997*t)|0.3*sin(2*PI*1733*t):s=44100:d=0.7' -ac 2 -b:a 320k "$work/music/44100-stereo.mp3"
ffmpeg -v error -f lavfi -i 'aevalsrc=0.2*sin(2*PI*997*t)|0.3*sin(2*PI*1733*t):s=44100:d=0.01' -ac 2 -b:a 320k "$work/music/44100-short.mp3"
ffmpeg -v error -f lavfi -i 'aevalsrc=0.2*sin(2*PI*997*t)|0.3*sin(2*PI*1733*t):s=48000:d=12' -ac 2 -q:a 4 "$work/music/vbr.mp3"
ffmpeg -v error -f lavfi -i 'sine=sample_rate=32000:duration=0.2' -ac 1 "$work/music/32000.mp3"
python3 - "$work/music" <<'PY'
from pathlib import Path
import sys
music = Path(sys.argv[1])
# A large ID3 tag ending near a streaming-window boundary.
size = 21001
header = b'ID3\x04\x00\x00' + bytes((size >> shift) & 127 for shift in (21, 14, 7, 0))
(music / 'tagged.mp3').write_bytes(header + bytes(size) + (music / 'mono.mp3').read_bytes())
(music / 'stereo-tagged.mp3').write_bytes(header + bytes(size) + (music / 'stereo.mp3').read_bytes())
(music / 'mixed-rate.mp3').write_bytes((music / 'stereo.mp3').read_bytes() + (music / '44100-stereo.mp3').read_bytes())
(music / 'invalid.mp3').write_bytes(bytes(9000))
PY
cc -std=c11 -O2 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -I"$root/tests/audio/stubs" -I"$root/Application/Inc" -I"$decoder" \
  "$root/tests/audio/test_stream.c" "$root/Application/Src/audio/minimp3.c" \
  "$root/Application/Src/audio/audio_duration.c" \
  "$root/Application/Src/audio/audio_pcm_pipeline.c" \
  "$root/Application/Src/audio/audio_filter.c" -lm -o "$work/test_stream"
(cd "$work" && ./test_stream)
cc -std=c11 -O2 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -I"$root/tests/audio/stubs" -I"$root/Application/Inc" \
  "$root/tests/audio/test_output.c" -o "$work/test_output"
"$work/test_output"
cc -std=c11 -O2 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -I"$root/Application/Inc" "$root/tests/audio/test_pcm_pipeline.c" \
  "$root/Application/Src/audio/audio_pcm_pipeline.c" \
  "$root/Application/Src/audio/audio_filter.c" -lm -o "$work/test_pcm_pipeline"
"$work/test_pcm_pipeline"
cc -std=c11 -O2 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -I"$root/Application/Inc" "$root/tests/audio/test_filter.c" \
  "$root/Application/Src/audio/audio_filter.c" -lm -o "$work/test_filter"
"$work/test_filter"
