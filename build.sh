#!/usr/bin/env bash
set -euo pipefail

mkdir -p build/classes_set build/classes_keep

# 1. Build Android DEX helpers
javac --release 11 -d build/classes_set java/Set4KHDR.java
d8 --output build/classes_set build/classes_set/Set4KHDR.class
mv build/classes_set/classes.dex build/set_4k_hdr.dex

javac --release 11 -d build/classes_keep java/Keep4KHDR.java
d8 --output build/classes_keep build/classes_keep/Keep4KHDR.class
mv build/classes_keep/classes.dex build/keep_4k_hdr.dex

# 2. Build out-of-tree DisplayPort InfoFrame kernel modules (Tensor G3 / Android 6.1 GKI)
CFLAGS=(
  --target=aarch64-linux-gnu
  -O2
  -mcmodel=large
  -fno-PIC
  -ffreestanding
  -fno-stack-protector
  -fno-asynchronous-unwind-tables
  -mno-outline-atomics
  -mbranch-protection=pac-ret
)

clang "${CFLAGS[@]}" -c kernel/dp_hdr_pq.c  -o build/dp_hdr_pq.ko
clang "${CFLAGS[@]}" -c kernel/dp_hdr_hlg.c -o build/dp_hdr_hlg.ko
clang "${CFLAGS[@]}" -c kernel/dp_hdr_sdr.c -o build/dp_hdr_sdr.ko

# 3. Build freestanding static AArch64 daemons (tv_mouse & auto_hdr)
clang --target=aarch64-linux-gnu -O2 -ffreestanding -fno-builtin -fno-PIC \
  -fno-stack-protector -fno-asynchronous-unwind-tables -fomit-frame-pointer \
  -mno-outline-atomics -c remote/tv_mouse/tv_mouse.c -o build/tv_mouse.o
python3 remote/tv_mouse/link_aarch64.py build/tv_mouse.o build/tv_mouse
chmod +x build/tv_mouse

clang --target=aarch64-linux-gnu -O2 -ffreestanding -fno-builtin -fno-PIC \
  -fno-stack-protector -fno-asynchronous-unwind-tables -fomit-frame-pointer \
  -mno-outline-atomics -c native/auto_hdr.c -o build/auto_hdr.o
python3 remote/tv_mouse/link_aarch64.py build/auto_hdr.o build/auto_hdr
chmod +x build/auto_hdr

# 4. Build standalone offline TV Remote IR Setup APK (optional if Android build-tools 34 are installed)
BUILD_TOOLS="${ANDROID_BUILD_TOOLS:-/opt/homebrew/share/android-commandlinetools/build-tools/34.0.0}"
ANDROID_JAR="${ANDROID_JAR:-/opt/homebrew/share/android-commandlinetools/platforms/android-34/android.jar}"
if [ -x "$BUILD_TOOLS/aapt2" ] && [ -f "$ANDROID_JAR" ]; then
  rm -rf build/ir_app && mkdir -p build/ir_app/classes build/ir_app/dex build/ir_app/res_flat build/ir_app/gen
  "$BUILD_TOOLS/aapt2" compile --dir apps/tv_ir_setup/res -o build/ir_app/res_flat/
  "$BUILD_TOOLS/aapt2" link -I "$ANDROID_JAR" --manifest apps/tv_ir_setup/AndroidManifest.xml \
    --java build/ir_app/gen -o build/ir_app/unaligned.apk build/ir_app/res_flat/*.flat
  javac -source 11 -target 11 -classpath "$ANDROID_JAR" -d build/ir_app/classes \
    build/ir_app/gen/com/preetknight/tvirsetup/R.java apps/tv_ir_setup/src/com/preetknight/tvirsetup/*.java
  "$BUILD_TOOLS/d8" --min-api 31 --lib "$ANDROID_JAR" --output build/ir_app/dex \
    build/ir_app/classes/com/preetknight/tvirsetup/*.class
  (cd build/ir_app/dex && zip -q -u ../unaligned.apk classes.dex)
  "$BUILD_TOOLS/zipalign" -f 4 build/ir_app/unaligned.apk build/ir_app/aligned.apk
  if [ -f "${HOME}/.android/debug.keystore" ]; then
    "$BUILD_TOOLS/apksigner" sign --ks "${HOME}/.android/debug.keystore" \
      --ks-pass pass:android --key-pass pass:android \
      --out build/TvRemoteIrSetup.apk build/ir_app/aligned.apk
  else
    cp build/ir_app/aligned.apk build/TvRemoteIrSetup.apk
  fi

  # 5. Build Pixel TV Apple TV / Google TV Zoom+Fade Framework Transition Overlay (RRO)
  if [ -d apps/tv_anim_overlay/res ]; then
    rm -rf build/tv_anim_overlay && mkdir -p build/tv_anim_overlay/flat
    "$BUILD_TOOLS/aapt2" compile --dir apps/tv_anim_overlay/res -o build/tv_anim_overlay/flat/
    "$BUILD_TOOLS/aapt2" link -I "$ANDROID_JAR" --manifest apps/tv_anim_overlay/AndroidManifest.xml \
      -o build/tv_anim_overlay/unsigned.apk build/tv_anim_overlay/flat/*.flat
    "$BUILD_TOOLS/zipalign" -f 4 build/tv_anim_overlay/unsigned.apk build/tv_anim_overlay/aligned.apk
    if [ -f "${HOME}/.android/debug.keystore" ]; then
      "$BUILD_TOOLS/apksigner" sign --ks "${HOME}/.android/debug.keystore" \
        --ks-pass pass:android --key-pass pass:android \
        --out build/PixelTVAnimationsOverlay.apk build/tv_anim_overlay/aligned.apk
    else
      cp build/tv_anim_overlay/aligned.apk build/PixelTVAnimationsOverlay.apk
    fi
  fi
fi

echo "Build complete in ./build/:"
ls -lh build/*.dex build/*.ko build/tv_mouse build/auto_hdr build/TvRemoteIrSetup.apk build/PixelTVAnimationsOverlay.apk 2>/dev/null || ls -lh build/*.dex build/*.ko build/tv_mouse build/auto_hdr
