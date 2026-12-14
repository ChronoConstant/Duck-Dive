#!/bin/sh
# Render the firmware's pages on this computer, no device needed.
#   tools/host_render/run.sh OUTDIR [e1002|e1001] [PAIRCODE]
# Needs g++ and a PlatformIO build first (for the Adafruit GFX sources).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
FW="$HERE/../../firmware"
OUT=${1:-/tmp/host_render}; MODEL=${2:-e1002}; PAIR=${3:-}
GFX="$FW/.pio/libdeps/e1002/Adafruit GFX Library/src"
mkdir -p "$OUT"
python3 "$HERE/gen_bundle.py" "$HERE/../sample_bundle.json" "$OUT/bundle_data.cpp"
DEF=-DMODEL_E1002; [ "$MODEL" = e1001 ] && DEF=-DMODEL_E1001
g++ -std=c++17 -O1 -w -DARDUINO=10800 $DEF -I"$HERE/stubs" -I"$FW/include" -I"$GFX" \
  "$HERE/main.cpp" "$OUT/bundle_data.cpp" "$FW/src/render.cpp" "$GFX/Adafruit_GFX.cpp" -o "$OUT/render"
"$OUT/render" "$OUT" "$PAIR"
python3 -c "
import glob
from PIL import Image
for p in sorted(glob.glob('$OUT/page*.ppm')): Image.open(p).save(p[:-4] + '.png')
"
ls "$OUT"/page*.png
