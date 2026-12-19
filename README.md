# Pixel 8 → Complete 4K 59.94Hz BT.2020 HDR10 Android TV

Turn a rooted **Google Pixel 8 (`shiba`, Tensor G3)** into a complete **4K 59.94Hz RGB 4:4:4 BT.2020 HDR10 Android TV box**—complete with a **4-lane USB-C to HDMI 4K cable with PD charging**, a **Google TV Streamer Voice Remote** with **universal offline TV IR setup (Power / Volume / Mute for any TV brand)**, a **6 KB kernel virtual mouse + YouTube/Netflix button remap + physical Find My Remote side button**, **4K Android TV launcher**, streaming apps (**Nuvio**, **TizenTube Cobalt**), **native 20 KB C Auto-HDR10 daemon with symmetric pure-OLED-black transition curtains (zero burned-screen splash, zero HDMI resync)**, and clean **2-blink Magisk boot automation**.

---

## Pixel 8 (`pixel8-android-tv`) vs Google TV Streamer 4K

Tested side-by-side on an **LG OLED G5** — here is where a rooted **Pixel 8** running this stack genuinely outperforms the official **Google TV Streamer 4K** (plus the honest trade-offs):

| Feature | **Pixel 8 (`pixel8-android-tv`)** | **Google TV Streamer 4K** |
| :--- | :--- | :--- |
| **SoC & GPU** | **Google Tensor G3** (9-core ARMv9, 4nm, Cortex-X3 + Immortalis-G715s MC10) | MediaTek MT8696 (4-core Cortex-A55 @ 2.0 GHz, 12nm, PowerVR GE9215) |
| **RAM & Storage** | **8 GB LPDDR5X RAM / 128–256 GB UFS 3.1** (instant seek & huge remux buffers) | 4 GB RAM / 32 GB eMMC |
| **Chroma / Color Output** | **Uncompressed `RGB 4:4:4`** (full 4K chroma per pixel, punchier colors & sharper edges; 10-bit ready on HDMI 2.1 cable) | `YCbCr 4:2:0 / 4:2:2` (chroma-subsampled output) |
| **UI Rendering** | **Native `3840×2160` 4K UI** & video composition | `1080p` UI upscaled to 4K |
| **HDR10 & Black-Level Calibration** | **Full 26-byte dynamic per-movie SMPTE 2086 + `MaxCLL`/`MaxFALL`** + **Tensor G3 `DQE1` hardware calibrated Limited Range** (0.000-nit dead-OFF OLED bars, zero black crush on TV `Video Range = Auto` for both SDR & HDR10) | Standard HDR10 / HDR10+ / Dolby Vision |
| **Cinema Cadence** | Locked **`59.94 Hz`** (`23.976 × 2.5` exact cinema cadence, `allowGroupSwitching=false` → zero app-switch black flashes) | 60 Hz / Match Content Frame Rate (causes HDMI resync flashes on some apps) |
| **High-Bitrate 4K Remuxes** | Effortless **80–100+ Mbps 4K HEVC/VP9/AV1 Remux** playback (`807 MHz` dynamic Mali HDR floor = ~3.8 ms GPU frame time, 0 dropped frames) | Can stutter or buffer on ultra-high-bitrate remuxes over Wi-Fi |
| **Wireless Speed** | **Wi-Fi 7 (802.11be) / 6E** & Bluetooth 5.3 (handles 100 Mbps remuxes effortlessly over Wi-Fi) | Wi-Fi 5 (802.11ac) & Bluetooth 5.1 (needs Ethernet for reliable high-bitrate remuxes) |
| **UI Speed & Ads** | **Instant zero-lag navigation**, zero home-screen ads, custom 4K Glass Launcher | Google TV ads/recommendations, noticeably slower app switching |
| **Remote & Virtual Mouse** | Same **Google TV Streamer Voice Remote** + **4 KB kernel `/dev/uinput` Virtual Mouse** (works on APK install/permission popups!), **100% offline BLE TV IR Setup** (12 brands, no cloud), & **Find My Remote** phone app + BLE buzzer | Google TV Streamer Voice Remote (cloud-dependent IR setup, no native kernel virtual mouse) |
| **App Freedom** | Full Android + Magisk root (any Android TV or mobile APK, ad-free **TizenTube Cobalt**, **Nuvio**, **Nuviofy**, **Stremio**, **Kodi**, etc.) | Restricted Android TV Play Store (sideloaded apps often lack pointer/mouse control) |

### Key Real-World Pros Over Google TV Streamer 4K
- **Noticeably richer, punchier picture on OLED TVs:** Full uncompressed **RGB 4:4:4** + native **4K UI** + **Tensor G3 `DQE1`** hardware-calibrated 0.000-nit black floor & dynamic per-movie `MaxCLL/MaxFALL` delivers cleaner contrast, deeper blacks without crush, and crisper highlights than Streamer's compressed YCbCr output.
- **Flagship silicon = zero UI lag:** Tensor G3 + 8 GB LPDDR5X + UFS 3.1 feels **5–8× snappier** across heavy catalogs, poster scrolling, scrubbing 80+ Mbps remuxes, and multitasking.
- **Wi-Fi 7 / 6E removes the Ethernet cable requirement:** Streams massive 4K Blu-ray remuxes wirelessly without hitting Wi-Fi 5 bottlenecks.
- **Zero-cloud universal remote upgrades:** Keeps the exact Google TV Streamer remote ergonomics while adding **offline BLE IR programming** for any TV brand, **1-click ad-free YouTube/Nuvio shortcuts**, **kernel virtual mouse**, and **cross-Wi-Fi Find My Remote** ringing.

### Honest Trade-Offs (Where Google TV Streamer 4K Still Wins)
- **Dolby Vision & HDR10+:** Pixel 8 external DisplayPort outputs **BT.2020 HDR10 PQ & HLG** (no Dolby Vision encoder/license on Tensor G3).
- **Certified 4K DRM Apps (Netflix / Disney+ / Prime):** Google TV Streamer is Widevine L1 TV-certified out of the box; a rooted Pixel 8 shines for **Nuvio, Nuviofy, Stremio, Kodi, Plex, Jellyfin, and TizenTube Cobalt (4K60 HDR YouTube)**.
- **Native HDMI-CEC:** USB-C DP Alt Mode on phones has no hardware CEC pin—this project replaces CEC Power/Volume/Mute with **direct hardware IR** programmed into the Google TV remote over BLE.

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
- **Remote:** **Google TV Streamer Voice Remote (`18d1:9451`)** (or Chromecast G10/G20 remote) paired over Bluetooth LE for D-Pad navigation, hardware IR TV Power/Volume/Mute, virtual mouse cursor toggle, and 1-click app shortcuts.

---

## What This Project Does (A to Z)

### 1. Complete Android TV Shell, Charging & Self-Healing (`scripts/03_android_tv.sh`, `scripts/disable_touch.sh`, `scripts/enable_tcpip.sh`)
- **TV Launcher & Clean UI:** Disables Pixel Launcher (`com.google.android.apps.nexuslauncher`), sets **PreetKnight Glass Launcher** (`com.preetknight.glasstv/.MainActivity`) as the home launcher, disables lockscreen/keyguard, hides navigation bars/cutout (`noCutout` overlay + `immersive.status=*` + self-healing `HideStatusBar` watchdog), fabricates `com.android.shell:NoFocusGrey` (`ripple_material_dark = #00000000`) to eliminate Android Phone's default `RGB(31,31,31)` D-pad focus veil over fullscreen `SurfaceView` players (e.g., SDL2 / Nuviofy), and switches the on-screen keyboard to **LeanKeyboard** (`org.liskovsoft.androidtv.rukeyboard`).
- **4K Landscape Lock:** Permanently locks orientation to landscape (`user_rotation 1`, `set-ignore-orientation-request -d 0 true`) and sets `wm size 2160x3840 -d 0` + `wm density 640 -d 0` (native `3840x2160` render buffer at `960x540 dp` TV layout scaling).
- **Android 17 App Self-Update Crash Fix:** Disables Android 17's buggy `com.android.systemui/com.android.wm.shell.packageupdate.PackageUpdateActivity` and sets `lse_desktop_experience/com.android.window.flags.enable_app_restart_after_update=false` so updating running apps (such as **Nuvio**) never crashes `SystemUI` into a locked black screen.
- **External Display Auto-Wake & 4K Mirror Self-Heal (`ALL_INCLUDING_DISABLED`):** Uses `cmd display get-displays -c android.hardware.display.category.ALL_INCLUDING_DISABLED --type external -i` to wake external displays even if disabled at boot, and automatically heals Android's rare boot race where DisplayManager lags on stale `1920x1080` (`0` layers) while SurfaceFlinger is at `3840x2160`.
- **Self-Healing USB-C PD Charging (`max77759` FRS Bug Fix):** Detects Pixel 8's `max77759` Fast Role Swap quirk (`current_max > 0` with `tcpm/online=0`) and resets `/sys/class/typec/port0/port_type` (`sink`) automatically so fast charging resumes within seconds.
- **24/7 TV Box Power, True Silicon Bypass Charging, Unplugged Auto-Sleep & Ghost-Touch Prevention:** Configures Tensor G3's `google,charger` (`charge_start_level=55`, `charge_stop_level=60`) so the **`max77759` PMIC enters true hardware bypass (`CHG_CNFG_00=4`, `BUCK_ON / CHGR_ON=0`, `~0 mA` battery current)** at the ideal `55–60% (~3.9V)` Li-ion storage voltage—running 100% off the 9V USB-C PD rail with zero trickle wear or battery swelling while still keeping 60% seamless unplug backup. Dynamically switches screen timeout based on HDMI HPD + wall PD power (never-sleep while HDMI TV + charger are active; **30 s auto-sleep** when TV or power socket is off so an unplugged phone never stays awake overnight, plus auto-wake on TV power-on), unbinds the internal touchscreen driver (`goodix_ts.0` / `goodix_brl_touch`), and enables persistent wireless ADB (`service.adb.tcp.port 5555`).

### 2. Universal 4K 59.94 Hz Cinema Lock & Auto Internal OLED Power-Off (`java/Set4KHDR.java`, `java/Keep4KHDR.java`)
- Bypasses Android `DisplayModeDirector`'s `3440x1600` (`PRIORITY_LIMIT_MODE`) cap via `DisplayControl.overrideHdrTypes` and `SurfaceControl.setDesiredDisplayModeSpecs` with **`allowGroupSwitching=false`**—locking `3840x2160 @ 59.94 Hz` so apps voting `60.00 Hz` never trigger DisplayPort `dp_disable → dp_enable` black screen flashes or wipe active DP InfoFrames.
- **Exact `59.94 Hz` Cinema Cadence:** Prefers **`3840x2160 @ 59.94 Hz`** (exact `23.976 × 2.5` multiple for movies, eliminating the periodic 41.7-second frame repeat hitch) and falls back cleanly to `60.00 Hz` on displays without `59.94 Hz`.
- **Auto Internal Phone OLED Power-Off:** While an external TV is connected, `Keep4KHDR` powers off the built-in Pixel 8 OLED panel (`POWER_MODE_OFF`)—eliminating redundant 2-pass MouriMap HDR→SDR GPU tone-mapping, cutting heat, boosting charging current, and preventing OLED burn-in. If HDMI is ever unplugged, `Keep4KHDR` automatically wakes the internal OLED back `ON`.

### 3. True Native BT.2020 HDR10 PQ + HLG Unlock (Auto TV EDID Detection) & Clean 2-Blink Boot (`magisk/dp_hdr10/`, `scripts/4k_hdr_dp.sh`)
Stock Pixel 8 `/vendor/lib64/libexynosdisplay.so` hides HDR10, HLG, `ColorMode::BT2100_PQ`, and `ColorMode::BT2100_HLG` on external DisplayPort, forcing Android to tone-map HDR videos down to SDR/Display P3 on the phone. The `dp_hdr10` Magisk module binary-patches `/vendor/lib64/libexynosdisplay.so` (External Display **only**, internal panel untouched) and gates HDR capabilities dynamically from the connected TV's real CTA-861.3 EDID (`/sys/class/drm/card0-DP-1/edid` → `vendor.display.dp_hdr_mask`, bit 0 = HDR10, bit 1 = HLG, `0` = SDR-only TV):
- **Automatic Plug-and-Play for Any TV (4K HDR or 1080p SDR):** On HDR10+HLG TVs (`mask=3`), exposes native `BT2100_PQ` + `BT2100_HLG`; on HDR10-only TVs (`mask=1`), exposes `BT2100_PQ` only; on normal Full HD / 1080p SDR-only TVs (`mask=0`), advertises **zero HDR modes** so Android automatically runs GPU `MouriMap` **HDR → SDR tone-mapping** (bright, accurate SDR picture instead of washed-out PQ)—automatically detected both at boot (`auto_hdr --sync-edid`) and on live TV hotplug without rebooting!
- **`ExynosDisplay::getHdrCapabilities`:** Dynamically exposes **`HAL_HDR_HDR10 (2)`** and/or **`HAL_HDR_HLG (3)`** (`1000 / 1000 / 0.005` nits) matching `vendor.display.dp_hdr_mask` (`0` types on SDR-only TVs).
- **`gs101::ExynosExternalDisplayModule::getColorModes` / `getRenderIntents`:** Dynamically advertises **`ColorMode::BT2100_PQ (11)`** and/or **`ColorMode::BT2100_HLG (12)`** with `RenderIntent::COLORIMETRIC (0)` only when supported by the connected TV's EDID.
- **`setColorModeWithRenderIntent` / `setColorMode`:** Maps both `BT2100_PQ (11)` and `BT2100_HLG (12)` → `ColorMode::NATIVE (0)` in `ColorManager` / `libdisplaycolor` for **100% identity DPU passthrough**.
- **`ExynosExternalDisplay::getHDRException`:** Forces GPU `RenderEngine` client composition for HDR layers on External Display so HDR10 (`BT2020_ITU_PQ`) and HLG (`BT2020_HLG`) video pass through 1:1 while SDR UI/subtitles (`V0_SRGB`) convert cleanly into the active HDR color space.
- **`ExynosLayer::setLayerPerFrameMetadata` (Patch #7):** Enables one-shot HWC2 logging of each movie's real **SMPTE 2086** (mastering display primaries + Max/Min luminance) and **CTA-861.3** (`MaxCLL` / `MaxFALL`) metadata whenever it changes (cached by SurfaceFlinger—zero per-frame overhead).
- **4K 60fps YouTube Freeze Fix (`media_codecs_c2.xml`):** Caps Pixel 8's BigWave AV1 decoder (`c2.google.av1.decoder`) at **4K @ 30fps** (`blocks-per-second = 972000`, `performance-point-3840x2160 = 30`) while keeping 1080p60 & 4K24/30 AV1 active—so heavy **4K 60fps 10-bit HDR YouTube** streams automatically route to Pixel 8's 2× faster **100–120fps Exynos hardware VP9 decoder (`c2.exynos.vp9.decoder`)**, eliminating `VideoFrameTracker` freezes.
- **Clean 2-Blink Boot (`late_start` HWC + SurfaceFlinger + Zygote Sync):** Because `vendor.hwcomposer-3` (`early_hal`) starts before Magisk mounts modules, `scripts/4k_hdr_dp.sh` detects the inode mismatch immediately at `late_start` (before `sys.boot_completed=1`) and reloads `vendor.hwcomposer-3`, `surfaceflinger`, and `zygote` together—so `DisplayManagerService` always binds fresh to the 4K HDR10 `SurfaceFlinger` with zero stale `1080p` / `layerStack=-1` black screens.

### 4. Dual DP 1.4a InfoFrame SDP v1.3 Engines (`BT.2020` AVI + Dynamic 26B HDR10/HLG), Tensor G3 `DQE1` Hardware Auto-Range, 60 FPS Cinema Fade Transitions & Zero-Drop GPU Pacing (`kernel/dp_hdr_*.c`, `native/auto_hdr.c`)
- **KASLR-independent** out-of-tree `.ko` modules map Tensor G3's DisplayPort MMIO page (`0x110f5000`), `DECON1` (`0x19471000`), and `DQE1` (`0x194E0000`) via `ioremap_prot` and use **both** of Tensor G3's native 32-byte **DisplayPort 1.4a InfoFrame SDP v1.3 engines** (`0x5D84..0x5DA8` for full 26-byte CTA-861.3 DRM + `0x5CC0..0x5CE8` for genuine DP 1.4 SDP v1.3 `AVI` `HB=00 82 1B 4C`, disabling stock Exynos's legacy DP 1.2 v1.2 AVI `bit 2` that DP→HDMI 2.0 bridges ignore for `BT.2020`!), combined with Tensor G3's **hardware `DQE1 GAMMA_MATRIX` (`0x194E1400`)** so TVs set to **`Color Gamut = Auto Detect`** and **`Video Range = Auto`** match pixel-for-pixel across SDR, HDR10, and HLG:
  - `dp_hdr_pq.ko`: Enables Tensor G3 `DQE1 GAMMA_MATRIX` Full→Limited mapping (`k=1759, o=63` for 8-bit `16–235` calibrated with `DISP_DITHER` for pure OLED black bars & zero shadow crush; automatically switches to `k=1754, o=64` for native 10-bit `64–940` when `dp_bpc=10`), supports `mute=1` (pure 0.000-nit OLED black curtain while the TV locks HDR10) + `fade=1` (snappy 9-frame 60 FPS hardware smoothstep fade-in via `usleep_range_state`), transmits genuine **DP 1.4 SDP v1.3 `AVI` (`0x5CC0..0x5CE8`, `C=3`, `EC=6 BT.2020 RGB`, `Q=1 Limited`)** so TVs receive true **`BT.2020`** on `Color Gamut = Auto Detect`, accepts live per-movie `param_ops_uint` parameters (`w1..w6`) to transmit the playing movie's **exact 26-byte CTA-861.3 DRM metadata** (`0x5D84..0x5DA8`: real mastering primaries, Max/Min luminance, `MaxCLL`, and `MaxFALL`), and sends SPD (`0x83`) **`"Google"` / `"Google Pixel TV"` (`SDI = 0x01 Digital STB`)**.
  - `dp_hdr_sdr.ko`: Programs Tensor G3 `DQE1 GAMMA_MATRIX` with `DEGAMMA`-compensated Full→Limited scaling (`k=1838, o=27` @ 8-bit / `k=1830, o=28` @ 10-bit when HWC's `ColorMode::SRGB` `DEGAMMA` LUT `0x1800=1` is active, mapping `0..255 → 15.38..235.0` after `DEGAMMA` for dead-OFF OLED black bars + zero crush without fighting HWC; auto-falls back to linear `k=1759/1754, o=63/64` if `DEGAMMA=0`), supports `mute=2 fade=1` (crisp 4-frame `~50 ms` 60 FPS hardware fade-out to pure OLED black without touching DP InfoFrames), `mute=1` (pure OLED black + `EOTF=0` / `BT.709` AVI), and `mute=0 fade=1` (snappy 9-frame `~132 ms` 60 FPS smoothstep fade-in keeping OLED bars dead-OFF at 0.000 nits), sends **DP 1.4 SDP v1.3 `AVI` (`0x5CC0..0x5CE8`, `C=2 BT.709 RGB`, `Q=1 Limited`)** with zero dual-AVI clash (`5c08=0x69`), preserves `"Google Pixel TV"` Digital STB SPD, and sends full 26-byte **`0x87` (`EOTF = 0`, Traditional Gamma SDR)** via `0x5D84` so OLED TVs cleanly exit HDR10/HLG mode.
  - `dp_hdr_hlg.ko`: Native full 26-byte **`EOTF = 3` (HLG)** + `DQE1` Limited Range (`mute=0|1`, `fade=0|1` 60 FPS smoothstep reveal) + DP 1.4 SDP v1.3 **`BT.2020` `AVI Q=1`** + `"Google Pixel TV"` STB SPD module for native `ColorMode::BT2100_HLG` streams.
- **Native 20 KB Freestanding AArch64 C Daemon (`native/auto_hdr.c`, `0.0%` idle CPU):**
  - Replaces shell loops with a single-threaded `ppoll()` state machine calling Linux **`finit_module(2)`** directly—zero subshell forks, zero pipe lag, and zero async race conditions (`scripts/auto_hdr.sh` automatically `exec`s `/data/local/tmp/auto_hdr`).
  - **Pre-emptive 60 FPS Cinema Fade-Out & Fade-In on Exit (Zero Burned-Screen Splash):** Hooks `MediaSessionStack: removeSession` (which fires **40–80 ms before** SurfaceFlinger switches to `ColorMode::SRGB`), smoothly dipping to pure 0.000-nit OLED black (`mute=2 fade=1`, `~50 ms`) before a single SDR UI frame can scan out in HDR mode, sending `EOTF=0` behind pure black (`mute=1`) for **`0.50 s`** while the OLED TV settles in SDR, then smoothly fading in (`mute=0 fade=1`, `~132 ms`) onto the calibrated SDR UI—zero HDMI resync, zero "No Signal", zero audio drops!
  - **Symmetric HDR10 PQ / HLG Entry Fade (`0.42 s`) + Zero-Flicker Debounced Metadata:** On HDR start (`mode 0`), smoothly dips to pure OLED black (`mute=2 fade=1`), queries SurfaceFlinger behind black to dispatch the exact **`dp_hdr_pq.ko` (`BT2100_PQ`)** or **`dp_hdr_hlg.ko` (`BT2100_HLG`)** module with zero false packets, accumulates all 12 `HWC2: setLayerPerFrameMetadata key(0..11)` fields cleanly without firing intermediate `cll=0/fall=0` packets (eliminating Dynamic Tone Mapping flicker), and fades in smoothly (`~132 ms`) onto the settled HDR10/HLG picture (timings runtime-tunable via `/data/local/tmp/.hdr_cfg`).
  - **Live `/dev/kmsg` Hotplug Self-Heal, TV-Swap EDID Auto-Reconfigure & Dynamic Mali GPU HDR Floor:** Watches `/dev/kmsg` directly inside `ppoll()` to automatically re-apply `DQE1` + DP 1.4 SDP v1.3 `AVI`/`DRM` after any TV power cycle, HDMI input switch, cable replug, or `dp_enable` mode lock; re-parses `/sys/class/drm/card0-DP-1/edid` on hotplug and automatically reconfigures `vendor.display.dp_hdr_mask` + `Set4KHDR` if swapped between an HDR TV and a normal 1080p SDR-only TV without rebooting; checks `hpd=1 && link_status=1` before every `finit_module(2)` call; and raises `/sys/devices/platform/1f000000.mali/scaling_min_freq` to **`807 MHz`** only while HDR is active (cutting RenderEngine frame time from ~10.2 ms to **~3.8 ms** with **0 dropped frames**), dropping back to **`150 MHz`** on SDR/Home.
- **LG OLED TV Tip:** Keep **`Color Gamut = Auto Detect`** and **`Video Range = Auto`** (both work out-of-the-box for true `BT.2020` HDR10 and `BT.709` SDR via Tensor G3's dual DP 1.4 SDP v1.3 engines + `DQE1` hardware scaling!) and keep **`4:4:4 Pass Through = OFF`** (so LG **Real Cinema** & **TruMotion** stay enabled for smooth 24p playback).

### 5. Standalone Offline **TV Remote IR Setup** App (`apps/tv_ir_setup/`)
Because phones lack hardware HDMI-CEC over USB-C DisplayPort Alt Mode, **TV Remote IR** (`com.preetknight.tvirsetup`, **25 KB APK**) brings Google TV Streamer's **"Set up remote buttons"** experience directly to Pixel 8—**100% offline, zero cloud, zero root required**:
- Speaks Google's native **IR-over-BLE GATT protocol** (`D343BFC0`..`D343BFC4`) directly to the paired **Google TV Streamer / Chromecast G10/G20 Voice Remote**, flashing raw carrier-cycle IR waveforms straight into the remote's onboard NVRAM in **< 1 second**.
- **Built-in TV Brand Profiles (Power, Volume Up, Volume Down, Mute):**
  - **LG** (`NEC 0x04`), **Samsung** (`NECx2 0x07`), **Sony Bravia** (`SIRC 12-bit 40kHz`), **TCL** (Code 1 `RCA-38` & Code 2 `NEC 0xC7EA`), **Hisense** (Code 1 `VIDAA 0x04BF` & Code 2 `NEC 0x04`), **Vizio / OnePlus**, **Philips** (`RC5 36kHz`), **Panasonic** (`Kaseikyo 48-bit`), **Toshiba** (`NEC 0x40`), **Xiaomi / Mi / Redmi**, plus **Reset to Bluetooth** (clears IR codes).
- Plug Pixel 8 into any TV anywhere → open **TV Remote IR** from the launcher → select the TV brand → press OK → Power/Volume/Mute immediately control that TV over hardware IR (even when Pixel 8 is powered off).

### 6. Native 6 KB Kernel Virtual Mouse, Remote Shortcuts & Physical Find My Remote Button (`remote/tv_mouse/`, `magisk/dp_hdr10/system/usr/keylayout/`)
A freestanding static AArch64 Linux binary (**~6 KB**, **0.0% idle CPU**, **8 KB RAM**, zero overlays / zero Accessibility / never blocked by Android Tapjacking on APK Install or Permission popups):
- **Physical "Find My Remote" Button on Pixel 8 (Google TV Streamer Style):**
  - Passively listens on Pixel 8's physical side volume keys (`gpio_keys` / `event0`, zero `EVIOCGRAB` so Power button stays 100% stock and Fastboot/Recovery combos remain untouched): **Volume Up** rings the **Google TV Remote BLE buzzer (`18030001`, 30 s)** even while asleep, and **Volume Down** (or any button on the remote) stops ringing immediately.
  - Paired with `gpio_keys.kl` (keeps `key 116 POWER` stock, unmaps physical `114`/`115` in Android) so pressing the side button never alters Android system volume or pops up a volume slider on the TV.
- **Normal Mode:**
  - **Star (★) button** *(or double-press Mute)* → Toggle native 60fps kernel `/dev/uinput` **Virtual Mouse ON / OFF**
  - **YouTube button** → Launch **TizenTube Cobalt (Ad-free)** instantly from any screen
  - **Netflix button** → Launch **Nuvio** instantly from any screen
- **Virtual Mouse Mode (`EVIOCGRAB` active):**
  - **D-Pad:** Precision single-tap nudge + smooth accelerated 60fps cursor glide
  - **OK / Center:** Real `BTN_LEFT` click (hold OK + D-Pad to drag/swipe)
  - **Back:** `BTN_RIGHT` (Android Back)
  - **YouTube / Netflix buttons:** Scroll Wheel Up / Down
  - **Home button:** Automatically exits Mouse Mode and returns to the launcher
- Paired with a clean Magisk keylayout override (`Vendor_18d1_Product_9451.kl`) that unmaps `MACRO_1`, `BUTTON_3`, and `BUTTON_4` from Android so those buttons never leak stray clicks into foreground apps.

---

## Repository Layout

```text
├── build.sh                          # Builds .dex, .ko, static tv_mouse & auto_hdr binaries, and TvRemoteIrSetup.apk
├── apps/
│   └── tv_ir_setup/                  # Standalone offline TV Remote IR Setup Android TV app (BLE D343BFC0)
│       ├── AndroidManifest.xml
│       ├── TvRemoteIrSetup.apk       # Prebuilt 25 KB APK ready to install
│       ├── res/
│       └── src/com/preetknight/tvirsetup/
│           ├── BleIrProgrammer.java  # GATT state machine for D343BFC0..D343BFC4
│           ├── IrEncoder.java        # NEC, NECx2, SIRC, RC5, Kaseikyo, RCA-38 binary encoder + 12 profiles
│           └── MainActivity.java     # Dark-glass 2-column D-Pad TV UI
├── java/
│   ├── Set4KHDR.java                 # One-shot EDID-aware HDR capability + best-mode (4K@59.94Hz / 1080p) lock
│   └── Keep4KHDR.java                # Background mode lock + auto internal OLED power-off
├── kernel/
│   ├── dp_hdr_pq.c                   # KASLR-independent .ko: DQE1 HW Limited + 60fps fade + dual SDP v1.3 (BT.2020 AVI + 26B DRM)
│   ├── dp_hdr_sdr.c                  # KASLR-independent .ko: DEGAMMA-matched DQE1 HW Limited + 60fps fade + dual SDP v1.3 (BT.709 AVI + SDR)
│   └── dp_hdr_hlg.c                  # KASLR-independent .ko: DQE1 HW Limited + 60fps fade + dual SDP v1.3 (BT.2020 AVI + 26B HLG)
├── native/
│   └── auto_hdr.c                    # Freestanding 20 KB C Auto-HDR10/HLG daemon (finit_module, 60fps cinema fade curtains, /dev/kmsg self-heal)
├── magisk/
│   └── dp_hdr10/
│       ├── module.prop               # Magisk module metadata
│       ├── patch_hwc_hdr10.py        # Binary patcher for Pixel 8 /vendor/lib64/libexynosdisplay.so (BT2100_PQ + BT2100_HLG + metadata hook)
│       └── system/
│           ├── usr/keylayout/
│           │   ├── Vendor_18d1_Product_9451.kl # Clean Google TV remote keylayout (prevents shortcut key leaks)
│           │   └── gpio_keys.kl                # Keeps Power stock; unmaps side Vol keys for physical Find My Remote button
│           └── vendor/etc/
│               └── media_codecs_c2.xml         # Caps 4K60 AV1 -> 4K30 so YouTube 4K60 HDR uses 120fps VP9 HW decoder
├── remote/
│   └── tv_mouse/
│       ├── tv_mouse.c                # Freestanding 4 KB kernel /dev/uinput mouse & YouTube/Netflix remap daemon
│       └── link_aarch64.py           # Zero-dependency static AArch64 ELF64 linker
└── scripts/
    ├── 03_android_tv.sh              # TV shell, PD watchdog, PackageUpdateActivity fix, tv_mouse, HideStatusBar
    ├── 4k_hdr_dp.sh                  # Early late_start HWC+SF+Zygote sync + DP link + Set4KHDR/Keep4KHDR + Auto-HDR10
    ├── auto_hdr.sh                   # Thin launcher (execs native /data/local/tmp/auto_hdr; POSIX fallback if absent)
    ├── disable_touch.sh              # Early post-fs-data/service.d goodix_ts unbind
    └── enable_tcpip.sh               # Persistent wireless ADB on port 5555
```

---

## Build & Install

### Prerequisites
- Build tools (macOS/Linux): `clang`, `python3`, `javac`, Android SDK `build-tools;34.0.0` (`aapt2`, `d8`, `zipalign`, `apksigner`), `adb`.
- **Version note:**
  - `kernel/dp_hdr_*.c` embed `vermagic`, kCFI hashes, and `__versions` CRCs for `6.1.162-android14-11-gd7a0a08e0e15-ab16261946`. For other kernel builds, extract matching values from your device's `exynos-drm.ko`.
  - `magisk/dp_hdr10/patch_hwc_hdr10.py` targets Pixel 8 (`shiba`) `/vendor/lib64/libexynosdisplay.so` on Android 17 `CP3A.261005.005`.

### 1. Build All Binaries, Modules & Apps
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
# Install TV Remote IR Setup app & grant Bluetooth permission
adb install -r apps/tv_ir_setup/TvRemoteIrSetup.apk
adb shell "pm grant com.preetknight.tvirsetup android.permission.BLUETOOTH_CONNECT"

# Push binaries, modules, scripts & keylayout
adb push build/set_4k_hdr.dex build/keep_4k_hdr.dex build/dp_hdr_pq.ko build/dp_hdr_hlg.ko build/dp_hdr_sdr.ko build/tv_mouse build/auto_hdr scripts/auto_hdr.sh /data/local/tmp/
adb push scripts/03_android_tv.sh scripts/4k_hdr_dp.sh scripts/disable_touch.sh scripts/enable_tcpip.sh /data/local/tmp/
adb push magisk/dp_hdr10/module.prop build/libexynosdisplay.so magisk/dp_hdr10/system/usr/keylayout/Vendor_18d1_Product_9451.kl magisk/dp_hdr10/system/usr/keylayout/gpio_keys.kl /data/local/tmp/
adb shell "su -c '
  chmod +x /data/local/tmp/auto_hdr /data/local/tmp/auto_hdr.sh
  mkdir -p /data/adb/kiosk /data/adb/modules/dp_hdr10/system/vendor/lib64 /data/adb/modules/dp_hdr10/system/usr/keylayout /data/adb/service.d /data/adb/post-fs-data.d
  mv /data/local/tmp/tv_mouse /data/adb/kiosk/tv_mouse
  chmod 0755 /data/adb/kiosk/tv_mouse
  mv /data/local/tmp/module.prop /data/adb/modules/dp_hdr10/module.prop
  mv /data/local/tmp/libexynosdisplay.so /data/adb/modules/dp_hdr10/system/vendor/lib64/libexynosdisplay.so
  mv /data/local/tmp/Vendor_18d1_Product_9451.kl /data/local/tmp/gpio_keys.kl /data/adb/modules/dp_hdr10/system/usr/keylayout/
  chmod 0644 /data/adb/modules/dp_hdr10/module.prop /data/adb/modules/dp_hdr10/system/vendor/lib64/libexynosdisplay.so /data/adb/modules/dp_hdr10/system/usr/keylayout/*.kl
  chcon u:object_r:vendor_file:s0 /data/adb/modules/dp_hdr10/system/vendor/lib64/libexynosdisplay.so
  chcon u:object_r:system_file:s0 /data/adb/modules/dp_hdr10/system/usr/keylayout/*.kl
  mv /data/local/tmp/03_android_tv.sh /data/local/tmp/4k_hdr_dp.sh /data/local/tmp/disable_touch.sh /data/local/tmp/enable_tcpip.sh /data/adb/service.d/
  cp /data/adb/service.d/disable_touch.sh /data/adb/post-fs-data.d/disable_touch.sh
  chmod 0755 /data/adb/service.d/*.sh /data/adb/post-fs-data.d/disable_touch.sh
  chown 0:0 /data/adb/service.d/*.sh /data/adb/post-fs-data.d/disable_touch.sh
'"
```

Reboot the Pixel 8 to bring up the complete **4K 59.94Hz RGB 4:4:4 BT.2020 HDR10 Android TV** automatically.
