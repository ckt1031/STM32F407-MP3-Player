#!/bin/sh
set -eu
work=$1
ffmpeg=$2
python=$3
mkdir -p "$work/music"
"$ffmpeg" -y -v error -f lavfi -i 'sine=frequency=997:sample_rate=48000:duration=0.7' -ac 1 -b:a 192k "$work/music/mono.mp3"
"$ffmpeg" -y -v error -f lavfi -i 'sine=frequency=997:sample_rate=48000:duration=0.01' -ac 1 -b:a 192k "$work/music/short.mp3"
"$ffmpeg" -y -v error -f lavfi -i 'aevalsrc=0.2*sin(2*PI*997*t)|0.3*sin(2*PI*1733*t):s=48000:d=0.7' -ac 2 -b:a 320k "$work/music/stereo.mp3"
"$ffmpeg" -y -v error -f lavfi -i 'aevalsrc=0.2*sin(2*PI*997*t)|0.3*sin(2*PI*1733*t):s=48000:d=0.01' -ac 2 -b:a 320k "$work/music/stereo-short.mp3"
"$ffmpeg" -y -v error -f lavfi -i 'sine=sample_rate=44100:duration=0.7' -ac 1 -b:a 192k "$work/music/44100.mp3"
"$ffmpeg" -y -v error -f lavfi -i 'aevalsrc=0.2*sin(2*PI*997*t)|0.3*sin(2*PI*1733*t):s=44100:d=0.7' -ac 2 -b:a 320k "$work/music/44100-stereo.mp3"
"$ffmpeg" -y -v error -f lavfi -i 'aevalsrc=0.2*sin(2*PI*997*t)|0.3*sin(2*PI*1733*t):s=44100:d=0.01' -ac 2 -b:a 320k "$work/music/44100-short.mp3"
"$ffmpeg" -y -v error -f lavfi -i 'aevalsrc=0.2*sin(2*PI*997*t)|0.3*sin(2*PI*1733*t):s=48000:d=12' -ac 2 -q:a 4 "$work/music/vbr.mp3"
"$ffmpeg" -y -v error -f lavfi -i 'sine=sample_rate=32000:duration=0.2' -ac 1 "$work/music/32000.mp3"
"$python" - "$work/music" <<'PY'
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
