#!/bin/sh
# Builds the TrimUI app folder inside the cross-compile container.
#   docker build -t dek8-trimui platform/trimui
#   docker run --rm -v "$PWD":/src dek8-trimui sh platform/trimui/build.sh
# Result: dist/Dek8/  -> copy that folder to /mnt/SDCARD/Apps/ on the SD card.
set -e
cmake -S . -B build-trimui \
  -DCMAKE_TOOLCHAIN_FILE=platform/trimui/toolchain-aarch64.cmake \
  -DDEK8_DEVICE=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-trimui -j"$(nproc)"
aarch64-linux-gnu-strip build-trimui/dek8
rm -rf dist/Dek8
mkdir -p dist/Dek8/presets
cp build-trimui/dek8 dist/Dek8/
cp platform/trimui/app/launch.sh platform/trimui/app/config.json dist/Dek8/
cp platform/trimui/app/controller.ini.example dist/Dek8/
chmod +x dist/Dek8/launch.sh dist/Dek8/dek8
echo "Built dist/Dek8"
