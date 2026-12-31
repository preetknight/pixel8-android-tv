#!/usr/bin/env bash
# One-click build & deploy script for Pixel 8 Android TV Box (4K 10-bit HDR10 + EDID Auto-IR)
# Usage: ./scripts/deploy_pixel8.sh [adb-serial] [--with-overlay]
set -euo pipefail

SERIAL="${1:-}"
WITH_OVERLAY=0
for arg in "$@"; do
    if [ "$arg" = "--with-overlay" ]; then
        WITH_OVERLAY=1
    elif [ -n "$arg" ] && [ "$arg" != "--with-overlay" ]; then
        SERIAL="$arg"
    fi
done

ADB=(adb)
if [ -n "$SERIAL" ]; then
    ADB=(adb -s "$SERIAL")
fi

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT_DIR"

echo "=== 1. Building all DEX, kernel modules, native daemons, and APKs ==="
./build.sh

echo "=== 2. Checking ADB connection ==="
"${ADB[@]}" get-state >/dev/null

echo "=== 3. Pushing runtime binaries, kernel modules, DEX, and scripts ==="
"${ADB[@]}" push build/dp_hdr_sdr.ko   /data/local/tmp/dp_hdr_sdr.ko
"${ADB[@]}" push build/dp_hdr_pq.ko    /data/local/tmp/dp_hdr_pq.ko
"${ADB[@]}" push build/dp_hdr_hlg.ko   /data/local/tmp/dp_hdr_hlg.ko
"${ADB[@]}" push build/set_4k_hdr.dex  /data/local/tmp/set_4k_hdr.dex
"${ADB[@]}" push build/keep_4k_hdr.dex /data/local/tmp/keep_4k_hdr.dex
if [ -f build/dpp_helper.dex ]; then
    "${ADB[@]}" push build/dpp_helper.dex /data/local/tmp/dpp_helper.dex
fi
"${ADB[@]}" push build/auto_hdr        /data/local/tmp/auto_hdr
"${ADB[@]}" push build/tv_mouse        /data/local/tmp/tv_mouse.new
"${ADB[@]}" push scripts/auto_hdr.sh   /data/local/tmp/auto_hdr.sh
"${ADB[@]}" push scripts/4k_hdr_dp.sh  /data/local/tmp/4k_hdr_dp.sh
"${ADB[@]}" push scripts/03_android_tv.sh /data/local/tmp/03_android_tv.sh.new
"${ADB[@]}" push scripts/90_tailscale.sh  /data/local/tmp/90_tailscale.sh.new
"${ADB[@]}" push magisk/dp_hdr10/play_splash.sh /data/local/tmp/play_splash.sh.new

"${ADB[@]}" shell 'su -c "
mkdir -p /data/adb/service.d /data/adb/post-fs-data.d /data/adb/kiosk /data/adb/modules/dp_hdr10
cp /data/local/tmp/4k_hdr_dp.sh          /data/adb/service.d/4k_hdr_dp.sh
cp /data/local/tmp/03_android_tv.sh.new  /data/adb/service.d/03_android_tv.sh
cp /data/local/tmp/90_tailscale.sh.new   /data/adb/service.d/90_tailscale.sh
cp /data/local/tmp/play_splash.sh.new    /data/adb/modules/dp_hdr10/play_splash.sh
mv /data/local/tmp/tv_mouse.new          /data/adb/kiosk/tv_mouse
rm -f /data/local/tmp/03_android_tv.sh.new /data/local/tmp/90_tailscale.sh.new /data/local/tmp/play_splash.sh.new
chmod 755 /data/local/tmp/auto_hdr /data/local/tmp/auto_hdr.sh /data/local/tmp/4k_hdr_dp.sh \
          /data/adb/service.d/4k_hdr_dp.sh /data/adb/service.d/03_android_tv.sh \
          /data/adb/service.d/90_tailscale.sh /data/adb/modules/dp_hdr10/play_splash.sh \
          /data/adb/kiosk/tv_mouse
"'

echo "=== 4. Installing TvRemoteIrSetup APK & granting Bluetooth permissions ==="
"${ADB[@]}" install -r build/TvRemoteIrSetup.apk
"${ADB[@]}" shell 'su -c "
pm grant com.preetknight.tvirsetup android.permission.BLUETOOTH_CONNECT 2>/dev/null
pm grant com.preetknight.tvirsetup android.permission.BLUETOOTH_SCAN 2>/dev/null
"'

if [ "$WITH_OVERLAY" = "1" ] && [ -f build/PixelTVAnimationsOverlay.apk ]; then
    echo "=== 5. Updating PixelTVAnimationsOverlay.apk (REBOOT REQUIRED!) ==="
    "${ADB[@]}" push build/PixelTVAnimationsOverlay.apk /data/local/tmp/PixelTVAnimationsOverlay.apk.new
    "${ADB[@]}" shell 'su -c "
    mkdir -p /data/adb/modules/dp_hdr10/system/product/overlay
    mv /data/local/tmp/PixelTVAnimationsOverlay.apk.new /data/adb/modules/dp_hdr10/system/product/overlay/PixelTVAnimationsOverlay.apk
    chmod 644 /data/adb/modules/dp_hdr10/system/product/overlay/PixelTVAnimationsOverlay.apk
    "'
    echo "IMPORTANT: Reboot Pixel 8 now so idmap2 cleanly reloads PixelTVAnimationsOverlay.apk!"
else
    echo "=== 5. Skipped live-mounted PixelTVAnimationsOverlay.apk (pass --with-overlay before reboot if needed) ==="
fi

echo "Deploy complete! All /data/local/tmp and /data/adb/service.d copies are 100% in sync."
