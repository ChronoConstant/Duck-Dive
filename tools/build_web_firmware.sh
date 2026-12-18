#!/usr/bin/env bash
# Builds both firmware variants and writes single-file images + ESP Web Tools manifests to site/firmware/.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="${1:-0.1.0}"
cd "$ROOT/firmware"
# Stamp the version into the firmware so the screen shows which build is running.
export PLATFORMIO_BUILD_FLAGS="-DFW_VERSION=\\\"$VERSION\\\""
BOOT_APP0="$(find ~/.platformio/packages -path '*tools/partitions/boot_app0.bin' | head -1)"
for env in e1002 e1001; do
  pio run -e "$env"
  B=".pio/build/$env"
  python3 -m esptool --chip esp32s3 merge-bin -o "$ROOT/site/firmware/duck-dive-$env.bin" \
    --flash-mode dio --flash-size 8MB \
    0x0 "$B/bootloader.bin" 0x8000 "$B/partitions.bin" 0xe000 "$BOOT_APP0" 0x10000 "$B/firmware.bin"
  label=$([ "$env" = e1002 ] && echo "color" || echo "black & white")
  cat > "$ROOT/site/firmware/manifest-$env.json" <<JSON
{
  "name": "Duck-Dive ($label)",
  "version": "$VERSION",
  "new_install_prompt_erase": true,
  "builds": [{ "chipFamily": "ESP32-S3", "parts": [{ "path": "duck-dive-$env.bin?v=$VERSION", "offset": 0 }] }]
}
JSON
done
ls -la "$ROOT/site/firmware"
