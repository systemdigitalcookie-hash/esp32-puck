#!/usr/bin/env bash
# One-command firmware release: ./release.sh        -> bump version by 1, build, publish GitHub release
#                               ./release.sh 5      -> use version 5 explicitly
# Needs: gh (authed), arduino-cli with esp32:esp32@3.2.0, git. Puck then picks it up via "Check update".
set -euo pipefail
cd "$(dirname "$0")"
export PATH="$PWD/bin:$PATH"
REPO_SLUG=$(git remote get-url origin | sed -E 's#.*github.com[:/]##; s#\.git$##')
SK=sketch-ota/puck_ota
WS_COMMIT=5a98b8da1948340c07032a408ac0d93c47ca558f
# Partition layout comes from $SK/partitions.csv (6 MB + 6 MB apps, 3.9 MB ffat). v46: size guard raised from 3 MB to the real
# 6 MB app slot (upload.maximum_size below + the assert). Old-layout (<=v23 table, 3 MB slot) pucks refuse a bigger image over OTA
# ("Too big for this flash layout") and need one USB flash of merged.bin.
FQBN="esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi,PartitionScheme=app3M_fat9M_16MB,CDCOnBoot=cdc,FlashMode=qio,USBMode=hwcdc"

# Waveshare's bundled libraries (lvgl etc.), pinned
if [ ! -d repo/examples/Arduino-V3.2.0/libraries ]; then
  git clone https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.85B repo
  git -C repo checkout "$WS_COMMIT"
fi
arduino-cli lib list 2>/dev/null | grep -q WiFiManager || arduino-cli lib install WiFiManager

CUR=$(grep -oE '[0-9]+' $SK/version.h | head -1)
NEW=${1:-$((CUR+1))}
echo "#define FW_VERSION $NEW" > $SK/version.h
echo "Building v$NEW"
rm -rf build-ota
arduino-cli compile --fqbn "$FQBN" --build-property "compiler.optimization_flags=-O2" --build-property "upload.maximum_size=6291456" --libraries repo/examples/Arduino-V3.2.0/libraries --output-dir build-ota $SK

mkdir -p dist; rm -f dist/*
cp build-ota/puck_ota.ino.bin dist/firmware.bin          # app-only, used by OTA
cp build-ota/puck_ota.ino.merged.bin dist/merged.bin     # full image, USB flash at 0x0
cp build-ota/puck_ota.ino.merged.bin build-ota/merged.bin
printf '%s' "$NEW" > dist/version.txt
# sanity: merged.bin must carry the v24 partition table at 0x8000 and the app at 0x10000
python3 - <<'PY'
import subprocess, os, sys
d = open('dist/merged.bin', 'rb').read(); a = open('dist/firmware.bin', 'rb').read()
open('build-ota/pt_check.bin', 'wb').write(d[0x8000:0x8C00])
gen = os.path.expanduser('~/.arduino15/packages/esp32/hardware/esp32/3.2.0/tools/gen_esp32part.py')
t = subprocess.run([sys.executable, gen, 'build-ota/pt_check.bin'], capture_output=True, text=True).stdout
print(t)
assert 'app0,app,ota_0,0x10000,6M' in t and 'ffat,data,fat,0xc10000' in t, 'wrong partition table in merged.bin'
assert d[0x10000:0x10000 + len(a)] == a, 'app not at 0x10000'
assert len(a) <= 0x600000, 'firmware over the 6 MB app slot'
PY

git add -A && git commit -m "Release v$NEW" || true
git push origin HEAD
gh release create "v$NEW" dist/version.txt dist/firmware.bin dist/merged.bin \
  --repo "$REPO_SLUG" --title "v$NEW" --notes "Puck firmware v$NEW. USB first flash: merged.bin at 0x0. OTA: firmware.bin."
echo "Published: https://github.com/$REPO_SLUG/releases/tag/v$NEW"
