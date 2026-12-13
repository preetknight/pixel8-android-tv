# Pixel 8 → Complete 4K 60Hz BT.2020 HDR10 Android TV

Turn a rooted **Google Pixel 8 (`shiba`, Tensor G3)** into a dedicated **4K 60Hz RGB 4:4:4 BT.2020 HDR10 Android TV box**—complete with a **4-lane USB-C to HDMI 4K cable with PD charging**, a **real Google TV Bluetooth remote**, a **4K Android TV launcher**, streaming apps (**Nuvio**, **TizenTube Cobalt**), **true native SDR ↔ BT.2020 HDR10 PQ** automatic switching, and full Magisk boot automation.

---

## Hardware & Peripherals

- **Phone:** Rooted **Google Pixel 8 (`shiba`, Tensor G3)** with Magisk.
- **Cable:** Direct **4-lane USB-C to HDMI (4K 60Hz HDR)** cable supporting DisplayPort 1.4 Alt Mode (e.g. **Anker Nano USB-C to HDMI with 140W PD**, `A87E0`).
  - *Why 4-lane matters:* Standard 2-lane USB-C hubs/dongles (with USB 3.0 data ports) halve DisplayPort lanes and cap bandwidth; a direct 4-lane Type-C to HDMI cable negotiates `4 lanes @ 8100 Mbps (HBR3)`.
  - *HDMI 2.0 (18 Gbps) vs HDMI 2.1 FRL (48 Gbps) — why `dp_bpc=8` matters on 18 Gbps cables:*
    - `4K 60Hz 10-bit RGB` requires **22.28 Gbps**, which exceeds HDMI 2.0's 18 Gbps TMDS ceiling—causing 18 Gbps bridge chips to silently downgrade to `YCbCr 4:2:2 8b` and strip the **BT.2020** colorimetry tag (making HDR10 look faded/washed out).
    - `4K 60Hz 8-bit RGB 4:4:4` is **17.82 Gbps**, fitting natively inside HDMI 2.0 with **full RGB 4:4:4 + true BT.2020 HDR10 (`rgb 8b tm hdr10`)** and rich, accurate colors.
    - If you use a true **48 Gbps HDMI 2.1 FRL (8K@60Hz / 4K@120Hz)** USB-C adapter, change `dp_bpc=8` to `dp_bpc=10` in `scripts/4k_hdr_dp.sh` for 10-bit RGB.
- **Power & PD Charging Note:** Use a **30W–60W+ USB-C PD wall charger** with a quality **USB-C to USB-C cable** into the adapter's PD port (TV USB ports or thin cables sag to `4.6V` and cap input at ~3W via AICL).
- **Remote:** **Real Google TV Bluetooth Remote** paired over Bluetooth for D-Pad navigation, Home/Back, and full couch control without touching the phone.

---

## What This Project Does (A to Z)

### 1. Complete Android TV Shell, Charging & Status Bar Self-Healing (`scripts/03_android_tv.sh`, `scripts/disable_touch.sh`, `scripts/enable_tcpip.sh`)
- **TV Launcher & Clean UI:** Disables Pixel Launcher (`com.google.android.apps.nexuslauncher`), sets **PreetKnight Glass Launcher** (`com.preetknight.glasstv/.MainActivity`) as the home launcher, disables lockscreen/keyguard, hides navigation bars/cutout (`noCutout` overlay + `immersive.status=*` + self-healing `HideStatusBar` watchdog that auto-rebinds after any `system_server`/`SystemUI` restart), and switches the on-screen keyboard to **LeanKeyboard** (`org.liskovsoft.androidtv.rukeyboard`).
- **4K Landscape Lock:** Permanently locks orientation to landscape (`user_rotation 1`, `set-ignore-orientation-request -d 0 true`) and sets `wm size 2160x3840 -d 0` + `wm density 640 -d 0` (native `3840x2160` render buffer at `960x540 dp` TV layout scaling).
- **Self-Healing USB-C PD Charging (`max77759` FRS Bug Fix):** Replugging an HDMI+PD cable on Pixel 8 can trigger a kernel `max77759` Fast Role Swap (`FRS`) quirk where PD negotiates power (`current_max > 0`) but leaves `sink_enabled=N` (`tcpm/online=0`). `03_android_tv.sh` watches for this state and resets `/sys/class/typec/port0/port_type` (`sink`) automatically so charging resumes within seconds.
- **24/7 TV Box Power & Ghost-Touch Prevention:** Caps charging at 80% (`charge_optimization_mode 1`), keeps the device awake (`svc power stayon true`), unbinds the internal touchscreen driver (`goodix_ts.0` / `goodix_brl_touch`), and enables persistent wireless ADB (`service.adb.tcp.port 5555`).

### 2. Universal 4K 59.94 Hz Cinema Lock & Auto Internal OLED Power-Off (`java/Set4KHDR.java`, `java/Keep4KHDR.java`)
- Bypasses Android `DisplayModeDirector`'s `3440x1600` (`PRIORITY_LIMIT_MODE`) cap via `DisplayControl.overrideHdrTypes` and `SurfaceControl.setDesiredDisplayModeSpecs` (`allowGroupSwitching=true`).
- **Exact `59.94 Hz` Cinema Cadence:** Prefers **`3840x2160 @ 59.94 Hz`** (exact `23.976 × 2.5` multiple for movies, eliminating the periodic 41.7-second frame repeat hitch) and falls back cleanly to `60.00 Hz` on displays without `59.94 Hz`.
- **Auto Internal Phone OLED Power-Off:** While an external TV is connected, `Keep4KHDR` sets the built-in Pixel 8 OLED panel to `POWER_MODE_OFF` (`0`)—eliminating redundant 2-pass MouriMap HDR→SDR GPU tone-mapping on the phone screen, cutting heat, boosting charging current, and preventing OLED burn-in. If HDMI is ever unplugged, `Keep4KHDR` automatically wakes the internal OLED back `ON` (`2`).
- Polls lightly every **5 seconds** to avoid `SurfaceFlinger` IPC overhead.

### 3. True Native BT.2020 HDR10 PQ Unlock (`magisk/dp_hdr10/patch_hwc_hdr10.py`)
Stock Pixel 8 `/vendor/lib64/libexynosdisplay.so` hides HDR10 and `ColorMode::BT2100_PQ` on external DisplayPort, forcing Android to tone-map HDR movies down to SDR/Display P3 on the phone. The `dp_hdr10` Magisk module binary-patches `/vendor/lib64/libexynosdisplay.so` (External Display **only**, internal panel untouched):
- **`ExynosDisplay::getHdrCapabilities`:** Exposes `HAL_HDR_HDR10 (2)` (`1000 / 1000 / 0.005` nits) on External Display even when `ExynosDisplayDrmInterface::updateHdrCapabilities()` returns non-zero.
- **`gs101::ExynosExternalDisplayModule::getColorModes` / `getRenderIntents`:** Advertises **`ColorMode::BT2100_PQ (11)`** with `RenderIntent::COLORIMETRIC (0)`.
- **`setColorModeWithRenderIntent` / `setColorMode`:** Maps `BT2100_PQ (11)` → `ColorMode::NATIVE (0)` in `ColorManager` / `libdisplaycolor` so the Exynos DPU performs **100% identity passthrough** (zero `EOTF`/`GM`/`DTM`/`OETF` tone-mapping or gamut compression).
- **`ExynosExternalDisplay::getHDRException`:** Forces GPU `RenderEngine` client composition for HDR layers on External Display so HDR10 video (`BT2020_ITU_PQ`) passes through 1:1 into `BT2020_PQ` while SDR UI/subtitles (`V0_SRGB`) convert cleanly into `BT2020_PQ`.
- Both **Nuvio** and **TizenTube Cobalt** automatically output native `ColorMode::BT2100_PQ` (`BT2020_PQ`) with zero on-phone SDR downgrade.
- Because `vendor.hwcomposer-3` (`early_hal`) starts before Magisk mounts modules, `scripts/4k_hdr_dp.sh` compares the mounted inode of `/vendor/lib64/libexynosdisplay.so` against `/proc/$(pidof android.hardware.composer.hwc3-service.pixel)/maps` and reloads `vendor.hwcomposer-3` + `surfaceflinger` + `HideStatusBar` automatically on boot.

### 4. Hardware DisplayPort InfoFrame, Zero-Poll Auto-HDR10 & Zero-Drop GPU Pacing (`kernel/dp_hdr_*.c`, `scripts/auto_hdr.sh`)
- **KASLR-independent** out-of-tree `.ko` modules map the Tensor G3 DisplayPort MMIO page (`0x110f5000`) via `ioremap_prot`:
  - `dp_hdr_pq.ko`: Sets AVI InfoFrame (`0x5c40`) to **BT.2020 + RGB Full Range (`C=3`, `EC=6`, `Q=2` → `0x6168e812`)** and programs CEA-861 DRM InfoFrame **`0x87`** (`0x5c10` / `0x5c60..0x5c78`) to **`EOTF = 2` (SMPTE ST 2084 PQ)**, DCI-P3 primaries, 1000/0.005 nits, MaxCLL=1000, MaxFALL=400.
  - `dp_hdr_sdr.ko`: Restores standard sRGB/BT.709 colorimetry with **RGB Full Range (`Q=2` → `0x61082812`)** and sends **`0x87` (`EOTF = 0`, Traditional Gamma SDR)** so OLED TVs cleanly exit HDR10 mode (also applied once on boot in `4k_hdr_dp.sh`).
  - `dp_hdr_hlg.ko`: Fallback **`EOTF = 3` (HLG)** + `Q=2` Full Range module for native HLG (`color-transfer = 7`) streams.
- **Zero-Poll Event-Driven `scripts/auto_hdr.sh`:**
  - Uses `logcat` triggers (`CCodec`, `MediaCodec`, `DisplayPowerController`, `MediaSessionStack`, `ActivityTaskManager`) for **<50ms** HDR10 entry & exit with **zero `dumpsys SurfaceFlinger` polling during active HDR playback** (eliminating compositor mutex stalls).
  - Checks `hpd=1` and `link_status=1` before any `insmod` (safe against mid-playback cable unplugs).
  - **Dynamic Mali GPU HDR Floor:** Raises `/sys/devices/platform/1f000000.mali/scaling_min_freq` to **`807 MHz`** only while HDR is active (cutting RenderEngine frame time from ~10.2 ms to **~3.8 ms** with **0 dropped frames**), then drops back to stock **`150 MHz`** on SDR/Home.
- **LG OLED TV Tip:** Keep **`4:4:4 Pass Through = OFF`** (so LG **Real Cinema** & **TruMotion** stay enabled for smooth 24p playback). If your HDMI 2.0 adapter overrides `AVI Q=2` on `Video Range: Auto`, set **Video Range = `Full`** once on the Pixel 8 HDMI port.

---

## Repository Layout

```text
├── build.sh                          # Builds .dex helpers and .ko kernel modules into ./build/
├── java/
│   ├── Set4KHDR.java                 # One-shot 4K 60Hz + HDR capability override
│   └── Keep4KHDR.java                # Universal background 4K 60Hz mode lock for any TV
├── kernel/
│   ├── dp_hdr_pq.c                   # KASLR-independent .ko: sends HDR10 PQ DRM 0x87 (EOTF=2) + BT.2020 AVI
│   ├── dp_hdr_sdr.c                  # KASLR-independent .ko: sends SDR DRM 0x87 (EOTF=0) + standard AVI
│   └── dp_hdr_hlg.c                  # KASLR-independent .ko: sends HLG DRM 0x87 (EOTF=3) fallback
├── magisk/
│   └── dp_hdr10/
│       ├── module.prop               # Magisk module metadata
│       └── patch_hwc_hdr10.py        # Binary patcher for Pixel 8 /vendor/lib64/libexynosdisplay.so
└── scripts/
    ├── 03_android_tv.sh              # TV launcher, landscape lock, 4K UI, power & touch unbind
    ├── 4k_hdr_dp.sh                  # Auto hwc3 dp_hdr10 reload + DP link + Set4KHDR/Keep4KHDR + Auto-HDR10
    ├── auto_hdr.sh                   # Fast SurfaceFlinger BT2100_PQ + MediaCodec SDR ↔ HDR10 switcher
    ├── disable_touch.sh              # Early post-fs-data/service.d goodix_ts unbind
    └── enable_tcpip.sh               # Persistent wireless ADB on port 5555
```

---

## Build & Install

### Prerequisites
- Build tools (macOS/Linux): `clang`, `objdump`, `python3`, `javac`, Android SDK `d8`, `adb`.
- **Version note:**
  - `kernel/dp_hdr_*.c` embed `vermagic`, kCFI hashes, and `__versions` CRCs for `6.1.162-android14-11-gd7a0a08e0e15-ab16261946`. For other kernel builds, extract matching values from your device's `exynos-drm.ko`.
  - `magisk/dp_hdr10/patch_hwc_hdr10.py` targets Pixel 8 (`shiba`) `/vendor/lib64/libexynosdisplay.so` on Android 17 `CP3A.261005.005`.

### 1. Build DEX & Kernel Modules
```bash
chmod +x build.sh
./build.sh
```

### 2. Patch `libexynosdisplay.so` for Magisk Module `dp_hdr10`
```bash
adb shell "su -c 'cp /vendor/lib64/libexynosdisplay.so /data/local/tmp/libexynosdisplay.so && chmod 644 /data/local/tmp/libexynosdisplay.so'"
adb pull /data/local/tmp/libexynosdisplay.so build/libexynosdisplay_stock.so
python3 magisk/dp_hdr10/patch_hwc_hdr10.py build/libexynosdisplay_stock.so build/libexynosdisplay.so
```

### 3. Deploy to Pixel 8
```bash
adb push build/set_4k_hdr.dex build/keep_4k_hdr.dex build/dp_hdr_pq.ko build/dp_hdr_hlg.ko build/dp_hdr_sdr.ko scripts/auto_hdr.sh /data/local/tmp/
adb push scripts/03_android_tv.sh scripts/4k_hdr_dp.sh scripts/disable_touch.sh scripts/enable_tcpip.sh /data/local/tmp/
adb push magisk/dp_hdr10/module.prop build/libexynosdisplay.so /data/local/tmp/
adb shell "su -c '
  chmod +x /data/local/tmp/auto_hdr.sh
  mkdir -p /data/adb/modules/dp_hdr10/system/vendor/lib64 /data/adb/service.d /data/adb/post-fs-data.d
  mv /data/local/tmp/module.prop /data/adb/modules/dp_hdr10/module.prop
  mv /data/local/tmp/libexynosdisplay.so /data/adb/modules/dp_hdr10/system/vendor/lib64/libexynosdisplay.so
  chmod 0644 /data/adb/modules/dp_hdr10/module.prop /data/adb/modules/dp_hdr10/system/vendor/lib64/libexynosdisplay.so
  chcon u:object_r:vendor_file:s0 /data/adb/modules/dp_hdr10/system/vendor/lib64/libexynosdisplay.so
  mv /data/local/tmp/03_android_tv.sh /data/local/tmp/4k_hdr_dp.sh /data/local/tmp/disable_touch.sh /data/local/tmp/enable_tcpip.sh /data/adb/service.d/
  cp /data/adb/service.d/disable_touch.sh /data/adb/post-fs-data.d/disable_touch.sh
  chmod 0755 /data/adb/service.d/*.sh /data/adb/post-fs-data.d/disable_touch.sh
  chown 0:0 /data/adb/service.d/*.sh /data/adb/post-fs-data.d/disable_touch.sh
'"
```

Reboot the Pixel 8 to bring up the complete **4K 60Hz RGB 4:4:4 BT.2020 HDR10 Android TV** automatically.
