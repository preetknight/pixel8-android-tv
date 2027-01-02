# Pixel 8 → Complete 4K 59.94Hz RGB 4:4:4 HDR10 + Native HLG Android TV Box (`pixel8-android-tv`)

<p align="center">
  <img src="assets/pixel_tv_preview.png" alt="Google Pixel TV 60 FPS Boot & HDMI Hotplug Animation" width="800" />
</p>

Turn a rooted **Google Pixel 8 (`shiba`, Tensor G3, Android 17 `CP4A.261205.008.B2` / Kernel `6.1.172`)** into a flagship **4K 59.94Hz RGB 4:4:4 BT.2020 HDR10 + Native HLG Android TV box**—complete with:
- **Native 4K 60 FPS "Google Pixel TV" boot & HDMI hotplug animation** + **48 kHz stereo cinema whoosh & deep sub-bass boom startup chime**
- **System-wide Apple TV / Google TV Pure Crossfade app transitions** (zero sideways phone slides, zero Tensor G3 4K AFBC scaling line glitches)
- **Universal DP 1.4a InfoFrame kernel modules + Tensor G3 `DQE1` 60 FPS Cinema Fade curtains** (auto-detects **Capstone `CS5563` — UGREEN 8K 140W PD / Hagibis** & **VIA Labs `VL605`** for native **10-bit RGB Full Range `0–1023`** + 1:1 linear SDR `DEGAMMA` LUT, and HDMI 2.0 TMDS bridges for calibrated Limited Range, with automatic 4K HDR / Full HD SDR TV EDID detection)
- **Google TV Streamer Voice Remote** with **100% offline BLE TV IR setup**, **14 KB self-calibrating kernel virtual mouse + YouTube/Netflix shortcuts + physical Find My Remote side button**, and **automatic Android 17 Settings Compose D-Pad scroll fix**
- **True 55–60% `max77759` hardware bypass charging**, **USB-C sink-only Deep Sleep overnight fix**, and a **3-layer permanent A/B OS OTA blocker**

---

## Pixel 8 (`pixel8-android-tv`) vs Google TV Streamer 4K

Tested side-by-side on an **LG OLED G5** — where a rooted **Pixel 8** running this stack genuinely outperforms the official **Google TV Streamer 4K** (plus honest trade-offs):

| Feature | **Pixel 8 (`pixel8-android-tv`)** | **Google TV Streamer 4K** |
| :--- | :--- | :--- |
| **SoC & GPU** | **Google Tensor G3** (9-core ARMv9, 4nm, Cortex-X3 + Immortalis-G715s MC10) | MediaTek MT8696 (4-core Cortex-A55 @ 2.0 GHz, 12nm, PowerVR GE9215) |
| **RAM & Storage** | **8 GB LPDDR5X RAM / 128–256 GB UFS 3.1** (instant seek & huge remux buffers) | 4 GB RAM / 32 GB eMMC |
| **Chroma / Color Output** | **Uncompressed `RGB 4:4:4` (8-bit TMDS / True 10-bit HDMI 2.1 FRL `4L8` 32 Gbps)** — full 4K chroma per pixel, punchier colors & sharper edges with zero banding | `YCbCr 4:2:0 / 4:2:2` (chroma-subsampled output) |
| **UI Rendering** | **Native `3840×2160` 4K UI** & video composition | `1080p` UI upscaled to 4K |
| **HDR & Black-Level Calibration** | **Native HDR10 PQ + Native HLG**, full 26-byte dynamic per-movie SMPTE 2086 + `MaxCLL`/`MaxFALL`, **Tensor G3 `DQE1` calibrated Limited Range** (0.000-nit dead-OFF OLED bars, zero crush on TV `Video Range = Auto`), **60 FPS Cinema Fade** transitions | Standard HDR10 / HDR10+ / Dolby Vision |
| **Cinema Cadence** | Locked **`59.94 Hz`** (`23.976 × 2.5` exact cinema cadence, `allowGroupSwitching=false` → zero app-switch HDMI resyncs) | 60 Hz / Match Content Frame Rate (causes HDMI resync black flashes on some apps) |
| **High-Bitrate 4K Remuxes** | Effortless **80–100+ Mbps 4K HEVC/VP9/AV1 Remux** playback (`807 MHz` dynamic Mali HDR floor ≈ 3.8 ms GPU frame time, 0 dropped frames) | Can stutter/buffer on ultra-high-bitrate remuxes over Wi-Fi |
| **Wireless Speed** | **Wi-Fi 7 (802.11be) / 6E** & Bluetooth 5.3 | Wi-Fi 5 (802.11ac) & Bluetooth 5.1 |
| **Boot & App Animations** | Custom **4K 60 FPS "Google Pixel TV"** boot + hotplug splash with cinema bass chime & **Apple TV / Google TV Zoom + Fade** app switching | Stock Google TV boot + home-screen ads |
| **Remote, Mouse & Focus** | **Google TV Streamer Voice Remote** + **8 KB kernel `/dev/uinput` Virtual Mouse** (works on APK install/permission popups!), **100% offline BLE TV IR Setup** (12 brands), **Find My Remote** physical side button + LAN app, & **Android 17 Settings Compose D-Pad scroll fix** | Cloud-dependent IR setup, no native kernel virtual mouse |
| **App Freedom** | Full Android + Magisk root (ad-free **TizenTube Cobalt**, **Nuvio**, **Nuviofy**, **Stremio**, **Kodi**, **Plex**, **Jellyfin**, etc.) | Restricted Android TV Play Store |

### Honest Trade-Offs
- **Dolby Vision & HDR10+:** Tensor G3 DisplayPort outputs **BT.2020 HDR10 PQ & Native HLG** (no Dolby Vision encoder/license on Pixel 8; honest `[2, 3]` reporting ensures players like Nuvio cleanly strip/fallback DV instead of black-screening).
- **Certified 4K DRM Apps (Netflix / Disney+ / Prime):** Google TV Streamer is Widevine L1 TV-certified out of the box; this build shines for **Nuvio, Nuviofy, Stremio, Kodi, Plex, Jellyfin, and TizenTube Cobalt (4K60 HDR YouTube)**.
- **Native HDMI-CEC:** USB-C DP Alt Mode on phones has no CEC pin—replaced by **direct hardware IR** programmed into the Google TV remote over BLE.

---

## Complete System Changelog (Day 1 → Today)

Everything added, modified, enabled, and disabled across Display, Kernel, Animations, Sound, Focus/Input, Power, and System:

---

### 1. Display & 4K HDR10 / Native HLG Pipeline

Built from scratch to bypass stock Pixel 8 external DisplayPort limits (`1080p` / `3440×1600` cap, forced SDR tone-mapping, missing `BT.2020` AVI, and jarring HDR/SDR flashes):

- **4K @ 59.94 Hz RGB 4:4:4 Cinema Lock (`java/Set4KHDR.java`, `java/Keep4KHDR.java`):**
  - Bypasses Android `DisplayModeDirector`'s `3440×1600` cap via `DisplayControl.overrideHdrTypes` + `SurfaceControl.setDesiredDisplayModeSpecs` with **`allowGroupSwitching=false`** (prevents apps voting `60.00 Hz` from causing `dp_disable → dp_enable` HDMI flashes).
  - Prefers **`3840×2160 @ 59.94 Hz`** (exact `23.976 × 2.5` cinema cadence, eliminating 41.7-second frame-repeat judder) with automatic fallback to `60.00 Hz` or `1080p` on Full HD TVs.
  - Configures 4-lane HBR3 DisplayPort (`dp_rate=3`) with **automatic HDMI 2.1 FRL (`dp_bpc=10` → `RGB 10B 4L8`) vs HDMI 2.0 TMDS (`dp_bpc=8` → `RGB 8B TM`) detection** directly from the connected sink's CTA-861 HF-VSDB (`C4-5D-D8` `Max_FRL_Rate >= 3`), cached early in `post-fs-data.sh` for zero-bounce boot (optional manual override via `/data/local/tmp/.dp_bpc`).
  - Crash-proof `Keep4KHDR` reconnect loop (`try/catch` around transient `overrideHdrTypes` / hotplug races) so rapid TV/cable reconnects never stop the daemon.
- **Dual-Build HWC3 Binary Patch (`magisk/dp_hdr10/patch_hwc_hdr10.py` → `/vendor/lib64/libexynosdisplay.so`):**
  - Auto-detects both **Android 17 `CP3A.261005.005`** and **Android 17 `CP4A.261205.008.B2`** (`V24` Pixel Display HAL). Patches **External Display only** (built-in OLED untouched).
  - Unlocks **`HAL_HDR_HDR10 (2)`** + **`HAL_HDR_HLG (3)`**, **`ColorMode::BT2100_PQ (11)`** + **`ColorMode::BT2100_HLG (12)`** with `RenderIntent::COLORIMETRIC (0)`.
  - Maps `BT2100_PQ` & `BT2100_HLG` → `ColorMode::NATIVE (0)` in `libdisplaycolor` for 100% identity DPU passthrough.
  - Forces GPU `RenderEngine` client composition for HDR layers (`getHDRException`) so HDR10/HLG video passes through 1:1 while SDR UI/subtitles convert cleanly into the active HDR color space.
  - Enables one-shot HWC2 logging of each movie's real **SMPTE 2086** & **CTA-861.3** (`MaxCLL`/`MaxFALL`) metadata (`ExynosLayer::setLayerPerFrameMetadata`).
- **Automatic TV EDID HDR Detection & Honest Capabilities (`native/auto_hdr.c`, `java/Set4KHDR.java`, `java/Keep4KHDR.java`):**
  - Parses `/sys/class/drm/card0-DP-1/edid` CTA-861.3 HDR Static Metadata block (`vendor.display.dp_hdr_mask`: `3`=HDR10+HLG, `1`=HDR10-only, `2`=HLG-only, `0`=SDR-only TV) both at boot (`auto_hdr --sync-edid`) and on live TV hotplug without rebooting.
  - Reports **only honest `mSupportedHdrTypes`** (`[2, 3]` on HDR10+HLG TVs, `[]` on normal Full HD SDR TVs — never fake Dolby Vision `1` or HDR10+ `4`), so non-HDR TVs automatically get bright GPU `MouriMap` HDR→SDR tone-mapping and players like Nuvio properly handle DV fallback.
- **4K 60fps HDR YouTube Freeze Fix (`magisk/dp_hdr10/system/vendor/etc/media_codecs_c2.xml`):**
  - Caps BigWave AV1 (`c2.google.av1.decoder`) at `4K@30fps` while keeping 1080p60/4K24/30 AV1 active, automatically routing heavy **4K 60fps 10-bit HDR YouTube** streams to Tensor G3's 2× faster **120fps Exynos hardware VP9 decoder (`c2.exynos.vp9.decoder`)**.
- **Native 4K Landscape Render Buffer:**
  - `wm size 2160x3840 -d 0`, `wm density 640 -d 0` (`960×540 dp` crisp TV UI layout), permanently locked to landscape (`user_rotation 1`, `fixed-to-user-rotation enabled`, `set-ignore-orientation-request true`).
- **Automatic Internal Phone OLED Power-Off (`java/Keep4KHDR.java`):**
  - Powers off Pixel 8's built-in OLED (`POWER_MODE_OFF`) whenever an external TV is active (zero dual-panel MouriMap GPU waste, lower thermals, zero phone burn-in), and immediately powers it back `ON` if HDMI is unplugged.
- **LG OLED TV Recommended Settings:** `Color Gamut = Auto Detect`, `Video Range = Auto`, `4:4:4 Pass Through = OFF` (keeps LG Real Cinema 24p & TruMotion active).

---

### 2. Kernel Modules & Hardware Calibration (`kernel/dp_hdr_*.c`, `native/auto_hdr.c`)

Three KASLR-independent out-of-tree Android 6.1 GKI AArch64 kernel modules (matching Tensor G3 `6.1.172-android14-11-g685790ab5382-ab16614533`, kCFI hashes, and `__versions` CRCs) directly drive DisplayPort MMIO (`0x110f5000`), `DECON1` (`0x19471000`), and `DQE1` (`0x194E0000`):

- **Universal DP 1.4a InfoFrame Engine (8-bit TMDS & 10-bit HDMI 2.1 FRL — `Capstone CS5563` & `VIA Labs VL605`):**
  - Auto-detects **Capstone `CS5563`** (`DPCD 0x0503 == "cHDMIb"`, e.g. **UGREEN 8K USB-C to HDMI 2.1 Cable `CM875` 140W PD** / Hagibis `SWC10`), **VIA Labs `VL605`** (`DPCD 0x0500 OUI == 00:1F:F2`), and standard **HDMI 2.0 TMDS** bridges in `<1 ms` via `dp_dpcd_read_for_hdcp22`:
    - On **`CS5563`** (**Recommended: UGREEN CM875 8K USB-C to HDMI 2.1 Cable 140W PD** with custom `V20.00.39.27` firmware): outputs **native 10-bit RGB Full Range `0–1023`** (`DQE1 GAMMA_MATRIX OFF`, 1:1 linear `DEGAMMA` LUT `y = 4x`, DP 1.4 SDP v1.3 AVI `Q=2 Full` with **True Native `BT.2020`** on LG OLED `Color Gamut = Auto Detect`), trains **`4K 59.94Hz RGB 10B 4L8` (32 Gbps)** with `Pre_Emphasis=00` in both USB-C orientations, and runs our **standalone closed-loop FRL Dynamic ACR CTS Servo** inside the adapter MCU for **0.0 ppm drift / zero 5-minute audio dropouts**.
    - On **`VL605`** (e.g. **Cable Matters 48Gbps 140W USB-C to HDMI 2.1 Adapter**): automatically unlocks **hardware 10-bit RGB + HDMI 2.1 FRL (`RGB 10B 4L8`)** by overriding VL605's 8-bit Base EDID Byte 20 (`dp_drvdata->connector.display_info.bpc` `8 → 12`, `max_bpc = 10`, with automatic `--bounce-10b`), outputs **native Full Range `0–1023`** + 1:1 linear `DEGAMMA` LUT (note: VL605 drops DP Extended Colorimetry `BT.2020` on LG `Auto Detect`).
    - On **HDMI 2.0 TMDS** bridges (e.g. Anker Nano `A87E0`): drives universal `PB1-first` `BT.2020 RGB Q=1 Limited` (HDR10/HLG) & `BT.709 RGB Q=1 Limited` (SDR) paired with Tensor G3 `DQE1 GAMMA_MATRIX` Limited Range calibration.
  - Uses Tensor G3's VESA DP 1.4a standard General InfoFrame (`0x5D84..0x5DA8`, `HB=0x4c1d8700`, `PB=0x6ea62d00`, `bit 6`) for full **26-byte CTA-861.3 DRM** (`EOTF=2` HDR10 PQ with live per-movie `w1..w6` primaries/nits/`MaxCLL`/`MaxFALL`, `EOTF=3` HLG, and explicit `EOTF=0` SDR exit).
  - Transmits genuine **SPD InfoFrame (`0x83`)**: Vendor `"Google"`, Product `"Google Pixel TV"`, `SDI = 0x01` (Digital STB).
- **Tensor G3 `DQE1 GAMMA_MATRIX` Hardware Limited-Range & 60 FPS Cinema Fade:**
  - Unified 10-bit internal `DQE1` SMPTE Limited calibration across **both** 8-bit (`16–235`) and 10-bit (`64–940`): `k=0x6DF, o=0x3F` (8b) / `k=0x6DA, o=0x40` (10b, zero PQ near-black crush) in HDR10/HLG (`DEGAMMA=0`) and `k=0x72E, o=0x1B` in SDR (`DEGAMMA=1`), matching LG OLED `Video Range = Auto` (`Q=1 Limited`) with dead-OFF `0.000-nit` OLED letterbox bars, zero grey shade, and accurate reds.
  - Hardware curtains & smoothstep fades via `usleep_range_state`:
    - `mute=2` (optional `fade=1`, `~50 ms`): Pure `0.000-nit` OLED black curtain without touching DP InfoFrames.
    - `mute=1`: Pure OLED black curtain **plus** full InfoFrame transmission behind black (eliminates TV re-blanking during mode/HDR/boot handshakes).
    - `mute=0 fade=1` (`~132 ms`): Snappy 9-frame 60 FPS smoothstep hardware fade-in reveal.
- **Native 24 KB Freestanding C `auto_hdr` Daemon (`native/auto_hdr.c`, `0.0%` idle CPU):**
  - Single-threaded `ppoll()` state machine using direct Linux **`finit_module(2)`** syscalls (zero shell forks, zero race conditions, always checks `hpd=1 && link_status=1` and pauses cleanly while `/dev/boot_splash_active` exists).
  - **Pre-emptive Exit Curtain:** Hooks `MediaSessionStack: removeSession` (`40–80 ms` before `ColorMode::SRGB`), dipping smoothly to pure OLED black (`mute=2 fade=1`) before any SDR UI frame can flash in HDR mode (`650 ms` pre-exit window for heavy 4K remuxes), then sending `EOTF=0` behind black and Cinema-Fading cleanly onto SDR.
  - **Debounced Per-Movie Metadata (`120 ms` burst coalesce):** Accumulates all 12 `key(0..11)` fields so intermediate `cll=0/fall=0` packets never trigger OLED Dynamic Tone Mapping flicker.
  - **Dynamic Mali GPU HDR Floor:** Raises `/sys/devices/platform/1f000000.mali/scaling_min_freq` to **`807 MHz`** only during active HDR10/HLG playback (RenderEngine ~3.8 ms, 0 dropped frames) and drops back to **`150 MHz`** on SDR/Home.
  - **Live `/dev/kmsg` Hotplug Self-Heal:** Automatically re-syncs TV EDID and re-applies `DQE1` + InfoFrames after any HDMI input switch or TV power cycle.

---

### 3. Boot Animation, HDMI Hotplug Splash & Cinema Sound

<p align="center">
  <img src="assets/pixel_tv_boot.gif" alt="Google Pixel TV 60 FPS Boot Animation Live Preview" width="720" />
</p>

<p align="center">
  <img src="assets/pixel_tv_boot_stages.png" alt="Google Pixel TV Boot Sequence: Dual-Arc Specular Sculpt -> Squircle Focus -> Google Pixel TV Lockup" width="800" />
</p>

- **Multi-Display HDMI Boot Animation Unlock (`magisk/dp_hdr10/patch_bootanim_hdmi.py` → `/system/lib64/libbootanimation_preapex.so`):**
  - 4-byte binary patch (`0x12cd0`: `b.eq` → `b`) removes Android's `ids.resize(1)` cap so native `/system/bin/bootanimation` renders via EGL at 60 FPS onto the external 4K HDMI display.
- **Custom 60 FPS "Google Pixel TV" Animation (`magisk/dp_hdr10/make_bootanim.py` → `/product/media/bootanimation*.zip`):**
  - Renders 300 supersampled 1920×1080 60 FPS pure `#000000` OLED-black frames using authentic **Google Sans Flex** typography in an Apple TV+ / VisionOS minimalist style (zero loading dots, zero bounce): dual mirrored specular light arcs sculpt a continuous-curvature satin-titanium glass squircle → camera rack-focus Play mark → collision-free quintic glide & depth-of-field `"Google Pixel TV"` reveal with angled liquid-glass sheen (`part0`, 2.50 s) → serene ambient chamfer rim-light loop (`part1`, 2.50 s).
- **Custom 48 kHz Stereo Cinema Startup Chime (`make_bootanim.py --wav-only`, `Set4KHDR --play-wav`):**
  - Synthesizes a clean, scooped-mid Hollywood-style startup sonic logo (`boot_chime.wav`, 48 kHz 16-bit stereo PCM): silky bandpass-filtered stereo air whoosh riser + 2 delicate FM crystal sparks → **one tight, deep `118 Hz → 52 Hz` cinema sub-bass boom** synced directly to the `"Google Pixel TV"` reveal + shimmering C-major-9 stereo hall tail.
  - Played natively over `USAGE_MEDIA` (`Devices: hdmi(400)`) via `Set4KHDR --play-wav` with a 300 ms silent HDMI pre-roll so the TV audio receiver wakes cleanly without clipping Note 1.
- **Zero-Blink Real-Boot & Anker Hotplug Splash (`scripts/4k_hdr_dp.sh`, `magisk/dp_hdr10/play_splash.sh`, `java/Keep4KHDR.java`):**
  - Early `late_start` HWC3 + SurfaceFlinger + Zygote reload ensures Magisk's patched `libexynosdisplay.so` is loaded before boot completes.
  - Holds pure OLED black (`mute=2`), locks `4K@59.94Hz`, **pre-commits DP 1.4a SDP v1.3 AVI + SDR InfoFrames behind black (`mute=1`)** so LG OLED locks `4K@59.94Hz + SDP v1.3 AVI + HDCP 2.2` in **one single handshake** (zero mid-animation black blink when `mute=0` lifts!).
  - Event-driven wait for `dp_hdcp_update_cp to 2` + 1.8 s settle → detached chime launch (immune to `busybox ash` `SIGCHLD` sleep interruption) → full 5.6 s 60 FPS animation → zero-blink `Set4KHDR --restore-ls` (`SurfaceControl.Transaction.setDisplayLayerStack`) → silky 132 ms Cinema Fade straight into Glass Launcher.
  - **Automatic Hotplug Reconnect Splash:** Disconnecting & reconnecting the Anker USB-C cable, unplugging HDMI, or toggling wall power OFF → ON automatically wakes Pixel 8, locks 4K + HDMI audio, and plays the exact same **"Google Pixel TV"** animation + cinema bass chime (`Keep4KHDR` → `play_splash.sh --hotplug`).

---

### 4. App Switching & UI Animations (`apps/tv_anim_overlay/`)

- **System-Wide Apple TV / Google TV Pure Crossfade RRO (`/product/overlay/PixelTVAnimationsOverlay.apk`):**
  - Static high-priority (`priority=9999`, `targetPackage="android"`) Runtime Resource Overlay mapping all **16/16** `framework-res.apk` window transitions (`task_*`, `activity_*`, `task_fragment_*`, `wallpaper_*`) via `idmap2`:
    - Replaces phone's sideways slides and fractional `<scale>` zooms with pure silky-smooth **1:1 native 4K `<alpha>` crossfades** (`190 ms` enter / `170 ms` exit), keeping every 4K AFBC layer on exact `3840×2160` scanout and eliminating Tensor G3 Exynos `DPP` fractional AFBC scaler line glitches during app/screensaver transitions.

---

### 5. Audio & HDMI Routing

- **Android 17 HDMI Audio Auto-Heal (`java/Keep4KHDR.java` → `ensureHdmiAudioEnabled()`):**
  - Clears Android 17's `AudioDeviceBroker` `DEVICE_ROLE_DISABLED` (non-default) flag for `TYPE_HDMI` on `STRATEGY_MEDIA (0)` at boot and on every hotplug reconnect—fixing silent TV output routed to the muted phone speaker while preserving normal Bluetooth headphone/speaker priority.
- **Direct HDMI PCM Startup Chime:** `Set4KHDR --play-wav` streams `48 kHz` stereo 16-bit PCM directly via `AudioTrack` (`USAGE_MEDIA`, `CONTENT_TYPE_SONIFICATION`) with 300 ms pre-roll and 200 ms tail drain.

---

### 6. Remote, Virtual Mouse & Focus Navigation

- **Google TV Streamer Voice Remote (`18d1:9451`) + Clean Keylayouts (`magisk/dp_hdr10/system/usr/keylayout/`):**
  - `Vendor_18d1_Product_9451.kl`: Unmaps `Star (MACRO_1)`, `YouTube`, and `Netflix` from Android so shortcut keys never leak into foreground apps while keeping `WAKE` on navigation keys.
  - `gpio_keys.kl`: Keeps Pixel 8 Power button stock while unmapping physical side Volume Up/Down so pressing the side button never alters Android system volume or shows an on-screen slider.
- **Freestanding 14 KB Self-Calibrating Kernel Virtual Mouse & Shortcuts (`remote/tv_mouse/tv_mouse.c` → `/data/adb/kiosk/tv_mouse`):**
  - **Star (`★`)** *(or double-press Mute)*: Toggle native 60 FPS `/dev/uinput` Virtual Mouse ON/OFF (zero overlays / zero Accessibility / never blocked by Android Tapjacking on APK Install or Permission dialogs).
  - **Permanent Live Self-Calibrating Pointer Rotation (`detect_cursor_inv_rot`):** On every Mouse Mode entry, inspects live `/system/bin/dumpsys input` via freestanding `pipe2`/`clone`/`execve`/`ppoll`, reads both `CursorInputMapper` `Orientation` (`m`) and `PointerController` `DisplayViewport` `Transform` (`c`), and computes the exact inverse `inv = (m - c) & 3` (verified against both boot-stale `ROT_0` and synced `ROT_270` Display 0 states) so D-Pad Up/Down/Left/Right **always** move the 4K TV cursor in exact 1:1 directions across reboots, rotations, and hotplugs.
  - **Normal Mode Shortcuts:** YouTube button → **TizenTube Cobalt**; Netflix button → **Nuvio**.
  - **Mouse Mode:** D-Pad = precision tap + accelerated 60 FPS glide, OK = Left Click / hold-drag, Back = Right Click (Back), YouTube/Netflix = Scroll Wheel Up/Down, Home = auto-exit mouse & return Home.
  - **Physical Find My Remote Button:** Pixel 8 physical **Volume Up** rings the Google TV Remote BLE buzzer (`18030001`, 30 s) even while asleep; **Volume Down** (or any remote button) stops ringing immediately. Also supported via LAN web trigger (`:8765`) & `apps/find_tv_remote/`.
- **Offline TV Remote IR Setup App (`apps/tv_ir_setup/TvRemoteIrSetup.apk`, 25 KB):**
  - 100% offline BLE GATT (`D343BFC0`..`D343BFC4`) IR programmer for **12 TV brand profiles** (LG, Samsung, Sony, TCL, Hisense, Vizio/OnePlus, Philips, Panasonic, Toshiba, Xiaomi/Mi, plus Reset to Bluetooth) controlling Power / Volume / Mute over real hardware IR.
- **Focus & Scroll Fixes (`scripts/03_android_tv.sh`, `native/auto_hdr.c`, `remote/tv_mouse/tv_mouse.c`):**
  - **`NoFocusGrey` Fabricated Overlay:** Eliminates Android Phone's default `#1FFFFFFF` grey D-pad focus veil over fullscreen `SurfaceView` players.
  - **Android 17 Settings Compose (`SpaActivity`) Auto-Scroll Fix:** Android 17's Jetpack Compose Settings pages (**App info**, **See all apps**, **Install unknown apps**, **Special app access**) trap D-pad focus inside `TopAppBar` so `D-Pad Down` cannot scroll. `auto_hdr` watches `SpaLogMetricsProvider: PAGE_ENTER / PAGE_LEAVE`, escapes `TopAppBar` automatically with 3 spaced `KEYCODE_TAB`s, and activates `tv_mouse`'s **`TV Settings Assist`** relay (maps **Down → `TAB`** and **Up → `Shift+TAB`** *exclusively* while on `SpaActivity`, releasing immediately on Back/Home)—guaranteeing smooth top-to-bottom D-Pad scrolling on every Settings page with zero focus traps.

---

### 7. System Features: Disabled, Enabled & Modified (`scripts/03_android_tv.sh`, `magisk/dp_hdr10/post-fs-data.sh`)

#### Disabled / Removed / Blocked
| Component | What Was Disabled / Removed | Why |
| :--- | :--- | :--- |
| **Pixel Launcher** | `pm disable-user --user 0 com.google.android.apps.nexuslauncher` | Removes phone taskbar & bottom navigation bar completely |
| **Touchscreen Driver** | `rmmod goodix_brl_touch` + unbind `goodix_ts.0` (early `post-fs-data` + watcher) | Prevents ghost touches & saves power while phone sits behind TV |
| **Auto A/B OS OTAs (3-Layer Blocker)** | `stop update_engine` (boot + 3 s watcher), `ota_disable_automatic_update=1`, `pm disable com.google.android.factoryota` + 6 GMS `SystemUpdate*` components | Prevents silent background OS OTAs from wiping Magisk root, HWC3 patch, and kernel module `vermagic` (Play Store app updates continue normally) |
| **Desktop Mode & External Display Prompts** | `force_desktop_mode_on_external_displays=0`, `lse_desktop_experience` desktop-mode & `enable_compose_external_display_dialog=false` + auto-confirm fallback | Forces seamless TV mirroring on any TV without desktop-mode popups |
| **Android 17 Self-Update Crash Bug** | `pm disable com.android.systemui/.wm.shell.packageupdate.PackageUpdateActivity` + `enable_app_restart_after_update=false` | Prevents `SystemUI` lockup when updating running apps (e.g., Nuvio) |
| **Phone Lockscreen & Keyguard** | `locksettings set-disabled true` + `cmd window dismiss-keyguard` | Instant TV boot & wake straight to launcher |
| **Status Bar, Nav Bar, Cutout & Focus Veil** | `HideStatusBar` self-healing daemon, `immersive.status=*`, 3-button navbar disabled, `navigation_bar_gesture_hint=0`, `noCutout` overlay, `NoFocusGrey` fabricated overlay | Pure full-screen 4K TV presentation with zero phone chrome |
| **USB-C OTG Back-Powering (`port0`)** | `chmod 644 /sys/class/typec/port0/port_type` + `echo sink > port_type` (`post-fs-data.sh` + `03_android_tv.sh`) | Stops Pixel 8 from swapping to 5V OTG source & holding `xhci-hcd-exynos` wakelock when wall power turns off (fixes ~235 mA overnight drain → true Deep Sleep, auto-wakes cleanly when wall power returns!) |
| **Built-in OLED Backlight** | `screen_brightness=0` + `Keep4KHDR` `POWER_MODE_OFF` when TV connected | Zero phone heat, zero burn-in, zero wasted dual-display GPU pass |

#### Enabled / Configured
| Component | Configuration | Purpose |
| :--- | :--- | :--- |
| **Home Launcher & Keyboard** | `PreetKnight Glass Launcher` (`com.preetknight.glasstv`) + **LeanKeyboard** (`org.liskovsoft.androidtv.rukeyboard`) | Native 4K remote-friendly TV home screen & on-screen keyboard |
| **True Silicon Bypass Charging** | `charge_optimization_mode=0`, `charge_start_level=55`, `charge_stop_level=60` (`max77759` `CHG_CNFG_00=4`) | Holds ideal ~3.9V storage voltage (`~0 mA` battery current, 100% direct 9V PD wall power, zero battery swelling) |
| **Dynamic TV Power Sleep/Wake** | `stayon=true` + infinite timeout ONLY when `hpd=1 && tcpm/online=1`; drops to **30 s auto-sleep** when TV or wall plug is off + auto-wake (`KEYCODE_WAKEUP`) on reconnect | 24/7 awake while watching TV, true hardware Deep Sleep overnight when turned off |
| **Self-Healing PD & Display Watchdog** | Auto-enables external display (`ALL_INCLUDING_DISABLED`), heals stale `1920×1080` DisplayManager race, recovers `max77759` FRS `online=0` state, re-binds `HideStatusBar` | Zero-maintenance appliance reliability |
| **Persistent Wireless ADB** | `service.adb.tcp.port 5555` (`scripts/enable_tcpip.sh`) | Wireless updates, debugging & APK sideloading over Wi-Fi |
| **Find My Remote Services** | `fmr_beacon` + BusyBox `httpd` on `:8765` + physical side Volume keys | Ring remote from phone browser/app or directly from Pixel 8 |

---

## Hardware & Cable Notes

- **Phone:** Rooted **Google Pixel 8 (`shiba`, Tensor G3)** with Magisk (`31.1+`).
- **Recommended Cable for This Project (Best Overall — True 10-bit Full Range + True `BT.2020` + Zero Audio Dropouts):**
  - **UGREEN 8K USB-C to HDMI 2.1 Cable with 140W PD (`CM875`, `Capstone/ASL CS5563/CS556E`)** — **strongly recommended** for this build:
    - All-in-one heavy-duty braided 8K cable (no separate HDMI cable needed) with **140W PD 3.1** pass-through and clean HBR3 8.1 Gbps training (`Pre_Emphasis = 00` in **both** USB-C orientations).
    - Outputs true **`4K 59.94Hz RGB 10B 4L8`** (32 Gbps HDMI 2.1 FRL, **10-bit RGB 4:4:4 Full Range `0–1023`**) with **True Native `BT.2020`** on LG OLED `Color Gamut = Auto Detect` and `Video Range = Auto`.
    - **Custom `UGREEN CM875` Firmware `V20.00.39.27` (`tools/cs5563_frl_fix/`):** Dump your own cable's stock flash over USB (`dump_ugreen_flash.py`), build **`V20.00.39.27`** (`patch_ugreen_cm875.py` + `frl_cts_servo.c`, preserving 100% of UGREEN's 140W PD and braided-cable PHY EQ calibration table `0x3B9B6..0x3B9BF`), and flash safely on macOS/Linux (`flash_ugreen.py`, never touches the `VID 1F29` Stage-1 recovery bootloader):
      1. **Standalone Closed-Loop FRL Dynamic ACR CTS Servo (`frl_cts_servo.c`):** Stock `CS5563` sends static FRL `CTS = 437500` on its own 40 MHz crystal, causing a ~40 ppm clock drift that triggers a `<1 s` audio dropout every ~4.5–5 minutes on HDMI 2.1 TVs. Our MCU servo reads the live VPLL divider (`0x46:a4..b0`) + hardware CTS (`0x40:0x3278..7a`), auto-locks the exact pipeline gear ratio, and applies Q8 sigma-delta dithering to `0x31:0x65..67` for **0.0 ppm drift / zero audio blips** across all FRL rates & sample rates.
      2. **Unlimited Atomic FRL HDR10 / HLG / SDR Switching:** Fixes stock AXI slot overflow, adds steady-state `state 23` HDR/AVI/SPD polling, atomic AXI pause/update, universal DP 1.2/1.3+ `BT.2020` + `Q=2 Full` AVI forwarding (FRL + TMDS), FRL SPD (`"Google Pixel TV"`) forwarding, and `4L6 → 4L8` (32 Gbps) link margin.
- **Other Supported Adapters / Cables:**
  - *48 Gbps HDMI 2.1 FRL Alternatives (`dp_bpc=10`, auto-detected):*
    - **Hagibis SWC10 8K60Hz 100W PD (`Capstone/ASL CS5563`)** — supported via `patch_cs5563.py` + `flash_cs5563.py` (`V20.00.41.05`).
    - **Cable Matters 48Gbps USB-C to HDMI 2.1 Adapter 140W PD (`VIA Labs VL605`)** + Ultra High Speed HDMI 2.1 cable — works with 100% stock adapter firmware (`4K 59.94Hz RGB 10B 4L8` Full Range, 0 audio dropouts), though `VL605` strips DP Extended Colorimetry `BT.2020` on LG `Auto Detect` (falls back to P3/Native).
  - *18 Gbps HDMI 2.0 (`dp_bpc=8`, auto-detected):* e.g. **Anker Nano USB-C to HDMI 140W PD (`A87E0`)** → `4K 59.94Hz RGB 8B TM` (17.82 Gbps full RGB 4:4:4 Limited Range + dynamic BT.2020 HDR10/HLG).
  - Manual bit-depth override anytime: `echo 8 > /data/local/tmp/.dp_bpc` or `echo 10 > /data/local/tmp/.dp_bpc` (remove file for automatic detection).
- **Tensor G3 4K60 10-bit AFBC Note:** Keep **Disable HW Overlays ON** (`service call SurfaceFlinger 1008 i32 1`, GPU `CLIENT` composition) to eliminate Tensor G3 Exynos HWC DPP 4K60 10-bit static-line glitches during HDR/SDR UI transitions across all HDMI 2.1 adapters.
- **Power:** Use a **30W–60W+ USB-C PD wall charger** with a quality USB-C cable into the UGREEN 8K cable's PD port.

---

## Repository Layout

```text
├── build.sh                                  # Builds .dex, .ko, static tv_mouse & auto_hdr, TvRemoteIrSetup.apk & PixelTVAnimationsOverlay.apk
├── assets/
│   ├── pixel_tv_preview.png                  # 1080p OLED-black Google Pixel TV hero banner
│   ├── pixel_tv_boot.gif                     # Animated Google Pixel TV boot sequence preview
│   └── pixel_tv_boot_stages.png              # 3-stage boot sequence storyboard (Specular Sculpt -> Squircle -> Lockup)
├── apps/
│   ├── tv_anim_overlay/                      # System-wide Apple TV / Google TV Zoom + Fade RRO (16 framework-res transitions)
│   ├── tv_ir_setup/                          # Offline BLE TV Remote IR Setup app (12 TV brands, D343BFC0..D343BFC4)
│   └── find_tv_remote/                       # Companion phone app to ring the Google TV remote over LAN
├── java/
│   ├── Set4KHDR.java                         # EDID-aware HDR lock, best-mode 4K@59.94Hz lock, --restore-ls, --play-wav HDMI chime
│   └── Keep4KHDR.java                        # Mode lock, HDMI audio auto-heal, internal OLED auto-off/on, hotplug splash trigger
├── kernel/
│   ├── dp_hdr_pq.c                           # Tensor G3 6.1.172 .ko: DQE1 HW Limited + 60fps fade + dual SDP v1.3 (BT.2020 AVI + 26B HDR10)
│   ├── dp_hdr_hlg.c                          # Tensor G3 6.1.172 .ko: DQE1 HW Limited + 60fps fade + dual SDP v1.3 (BT.2020 AVI + 26B HLG)
│   └── dp_hdr_sdr.c                          # Tensor G3 6.1.172 .ko: DEGAMMA-matched DQE1 HW Limited + 60fps fade + dual SDP v1.3 (BT.709 AVI + SDR)
├── native/
│   └── auto_hdr.c                            # Freestanding 24 KB C daemon (finit_module, Cinema Fade, EDID sync, splash guard, Settings SpaActivity focus fix)
├── magisk/
│   └── dp_hdr10/
│       ├── module.prop                       # Magisk module metadata
│       ├── post-fs-data.sh                   # Early USB-C port0 sink-only lock (chmod 644) & early DP link setup
│       ├── play_splash.sh                    # Unified hotplug/preview 4K 60fps splash + mute=1 pre-InfoFrame + HDCP sync + chime + Cinema Fade
│       ├── patch_hwc_hdr10.py                # Dual-build (CP3A & CP4A) /vendor/lib64/libexynosdisplay.so HDR10+HLG patcher
│       ├── patch_bootanim_hdmi.py            # 4-byte multi-display HDMI patcher for /system/lib64/libbootanimation_preapex.so
│       ├── make_bootanim.py                  # 300-frame 60fps Apple-minimalist "Google Pixel TV" bootanimation.zip + 48kHz cinema bass boot_chime.wav generator
│       └── system/
│           ├── usr/keylayout/
│           │   ├── Vendor_18d1_Product_9451.kl # Clean Google TV remote keylayout
│           │   └── gpio_keys.kl                # Keeps Power stock; unmaps physical side Vol keys for Find My Remote
│           └── vendor/etc/
│               └── media_codecs_c2.xml         # Caps 4K60 AV1 -> 4K30 so YouTube 4K60 HDR uses 120fps VP9 HW decoder
├── remote/
│   ├── find_remote/                          # LAN web trigger UI + CGI scripts for Find My Remote (:8765)
│   └── tv_mouse/
│       ├── tv_mouse.c                        # Freestanding 8 KB kernel /dev/uinput mouse (CP4A 90° fix), shortcuts, Find My Remote, & TV Settings Assist
│       ├── fmr_beacon.c                      # LAN discovery beacon for FindTvRemote phone app
│       └── link_aarch64.py                   # Zero-dependency static AArch64 ELF64 linker
└── scripts/
    ├── 03_android_tv.sh                      # TV shell, 3-layer OTA block, 55-60% bypass, sink-only sleep, NoFocusGrey, HideStatusBar, tv_mouse
    ├── 4k_hdr_dp.sh                          # Early HWC+SF+Zygote sync, auto FRL/TMDS dp_bpc, boot splash + chime + Set4KHDR/Keep4KHDR + auto_hdr
    ├── auto_hdr.sh                           # Thin launcher (execs native /data/local/tmp/auto_hdr)
    ├── disable_touch.sh                      # Early goodix_ts unbind
    └── enable_tcpip.sh                       # Persistent wireless ADB on port 5555
└── tools/
    └── cs5563_frl_fix/
        ├── dump_ugreen_flash.py              # Read-only 256 KB SPI flash dumper for UGREEN CM875 8K cable (verifies all 4 CRCs)
        ├── patch_ugreen_cm875.py             # RV32IMC + C patcher for UGREEN CM875 8K (V20.00.39.24 -> V20.00.39.27: FRL 4L8, BT.2020 Full AVI, SPD, & closed-loop FRL CTS audio servo)
        ├── frl_cts_servo.c                   # Standalone closed-loop HDMI 2.1 FRL Dynamic ACR CTS Servo (0.0 ppm drift, eliminates 5-min audio blips)
        ├── flash_ugreen.py                   # Safe macOS/Linux libusb flasher for UGREEN CM875 8K (128 KB app partition only; preserves 140W PD & PHY EQ)
        ├── patch_cs5563.py                   # RV32IMC patcher for Hagibis SWC10 (stock V20.00.41.01 -> V20.00.41.05)
        └── flash_cs5563.py                   # Safe macOS/Linux libusb flasher for Hagibis SWC10
```

---

## Build & Install

### Prerequisites
- Build tools (macOS/Linux): `clang`, `python3` (+ `Pillow` for `make_bootanim.py`), `javac`, Android SDK `build-tools;34.0.0` (`aapt2`, `d8`, `zipalign`, `apksigner`), `adb`.
- **Target Firmware:**
  - `kernel/dp_hdr_*.c` target Android 17 `CP4A.261205.008.B2` (`6.1.172-android14-11-g685790ab5382-ab16614533`). For other kernel builds, update `vermagic` / kCFI hashes / `__versions` CRCs from your device's `exynos-drm.ko`.
  - `magisk/dp_hdr10/patch_hwc_hdr10.py` auto-detects Pixel 8 (`shiba`) `/vendor/lib64/libexynosdisplay.so` on both **`CP3A.261005.005`** and **`CP4A.261205.008.B2`**.

### 1. Build All Binaries, Modules, Overlay & APKs
```bash
chmod +x build.sh
./build.sh
```

### 2. Patch `libexynosdisplay.so` & `libbootanimation_preapex.so`, and Generate Boot Animation + Cinema Chime
```bash
# Patch HWC3 for HDR10 + Native HLG
adb shell "su -c 'cp /vendor/lib64/libexynosdisplay.so /data/local/tmp/libexynosdisplay.so && chmod 644 /data/local/tmp/libexynosdisplay.so'"
adb pull /data/local/tmp/libexynosdisplay.so build/libexynosdisplay_stock.so
python3 magisk/dp_hdr10/patch_hwc_hdr10.py build/libexynosdisplay_stock.so build/libexynosdisplay.so

# Patch BootAnimation for multi-display HDMI output
adb shell "su -c 'cp /system/lib64/libbootanimation_preapex.so /data/local/tmp/libbootanim.so && chmod 644 /data/local/tmp/libbootanim.so'"
adb pull /data/local/tmp/libbootanim.so build/libbootanim_stock.so
python3 magisk/dp_hdr10/patch_bootanim_hdmi.py build/libbootanim_stock.so build/libbootanimation_preapex.so

# Generate 4K 60 FPS "Google Pixel TV" boot animation & cinema bass startup chime
adb pull /product/fonts/GoogleSans-Regular.ttf build/GoogleSans-Regular.ttf
python3 magisk/dp_hdr10/make_bootanim.py build/bootanimation.zip build/GoogleSansFlex-Regular.ttf
python3 magisk/dp_hdr10/make_bootanim.py --wav-only build/boot_chime.wav
```

### 3. Deploy to Pixel 8
```bash
# Install TV Remote IR Setup app & grant Bluetooth permission
adb install -r apps/tv_ir_setup/TvRemoteIrSetup.apk
adb shell "pm grant com.preetknight.tvirsetup android.permission.BLUETOOTH_CONNECT"

# Push binaries, modules, scripts, boot animation, chime & TV animation overlay
adb push build/set_4k_hdr.dex build/keep_4k_hdr.dex build/dp_hdr_pq.ko build/dp_hdr_hlg.ko build/dp_hdr_sdr.ko build/tv_mouse build/auto_hdr scripts/auto_hdr.sh /data/local/tmp/
adb push scripts/03_android_tv.sh scripts/4k_hdr_dp.sh scripts/disable_touch.sh scripts/enable_tcpip.sh /data/local/tmp/
adb push magisk/dp_hdr10/module.prop magisk/dp_hdr10/post-fs-data.sh magisk/dp_hdr10/play_splash.sh \
         build/libexynosdisplay.so build/libbootanimation_preapex.so build/bootanimation.zip build/boot_chime.wav \
         build/PixelTVAnimationsOverlay.apk \
         magisk/dp_hdr10/system/usr/keylayout/Vendor_18d1_Product_9451.kl \
         magisk/dp_hdr10/system/usr/keylayout/gpio_keys.kl \
         magisk/dp_hdr10/system/vendor/etc/media_codecs_c2.xml /data/local/tmp/

adb shell "su -c '
  chmod +x /data/local/tmp/auto_hdr /data/local/tmp/auto_hdr.sh
  mkdir -p /data/adb/kiosk /data/adb/service.d /data/adb/post-fs-data.d \
           /data/adb/modules/dp_hdr10/system/vendor/lib64 \
           /data/adb/modules/dp_hdr10/system/vendor/etc \
           /data/adb/modules/dp_hdr10/system/lib64 \
           /data/adb/modules/dp_hdr10/system/product/media \
           /data/adb/modules/dp_hdr10/system/product/overlay \
           /data/adb/modules/dp_hdr10/system/usr/keylayout
  mv /data/local/tmp/tv_mouse /data/adb/kiosk/tv_mouse && chmod 0755 /data/adb/kiosk/tv_mouse
  mv /data/local/tmp/module.prop /data/adb/modules/dp_hdr10/module.prop
  mv /data/local/tmp/post-fs-data.sh /data/adb/modules/dp_hdr10/post-fs-data.sh
  mv /data/local/tmp/play_splash.sh /data/adb/modules/dp_hdr10/play_splash.sh
  mv /data/local/tmp/boot_chime.wav /data/adb/modules/dp_hdr10/boot_chime.wav
  mv /data/local/tmp/libexynosdisplay.so /data/adb/modules/dp_hdr10/system/vendor/lib64/libexynosdisplay.so
  mv /data/local/tmp/media_codecs_c2.xml /data/adb/modules/dp_hdr10/system/vendor/etc/media_codecs_c2.xml
  mv /data/local/tmp/libbootanimation_preapex.so /data/adb/modules/dp_hdr10/system/lib64/libbootanimation_preapex.so
  mv /data/local/tmp/bootanimation.zip /data/adb/modules/dp_hdr10/system/product/media/bootanimation.zip
  ln -f /data/adb/modules/dp_hdr10/system/product/media/bootanimation.zip /data/adb/modules/dp_hdr10/system/product/media/bootanimation-dark.zip
  mv /data/local/tmp/PixelTVAnimationsOverlay.apk /data/adb/modules/dp_hdr10/system/product/overlay/PixelTVAnimationsOverlay.apk
  mv /data/local/tmp/Vendor_18d1_Product_9451.kl /data/local/tmp/gpio_keys.kl /data/adb/modules/dp_hdr10/system/usr/keylayout/
  chmod 0755 /data/adb/modules/dp_hdr10/post-fs-data.sh /data/adb/modules/dp_hdr10/play_splash.sh
  chmod 0644 /data/adb/modules/dp_hdr10/module.prop /data/adb/modules/dp_hdr10/boot_chime.wav \
             /data/adb/modules/dp_hdr10/system/vendor/lib64/libexynosdisplay.so \
             /data/adb/modules/dp_hdr10/system/vendor/etc/media_codecs_c2.xml \
             /data/adb/modules/dp_hdr10/system/lib64/libbootanimation_preapex.so \
             /data/adb/modules/dp_hdr10/system/product/media/bootanimation.zip \
             /data/adb/modules/dp_hdr10/system/product/overlay/PixelTVAnimationsOverlay.apk \
             /data/adb/modules/dp_hdr10/system/usr/keylayout/*.kl
  chcon u:object_r:vendor_file:s0 /data/adb/modules/dp_hdr10/system/vendor/lib64/libexynosdisplay.so
  chcon u:object_r:vendor_configs_file:s0 /data/adb/modules/dp_hdr10/system/vendor/etc/media_codecs_c2.xml
  chcon u:object_r:system_lib_file:s0 /data/adb/modules/dp_hdr10/system/lib64/libbootanimation_preapex.so
  chcon u:object_r:system_file:s0 /data/adb/modules/dp_hdr10/system/product/media/bootanimation.zip \
                                  /data/adb/modules/dp_hdr10/system/product/overlay/PixelTVAnimationsOverlay.apk \
                                  /data/adb/modules/dp_hdr10/system/usr/keylayout/*.kl
  mv /data/local/tmp/03_android_tv.sh /data/local/tmp/4k_hdr_dp.sh /data/local/tmp/disable_touch.sh /data/local/tmp/enable_tcpip.sh /data/adb/service.d/
  cp /data/adb/service.d/disable_touch.sh /data/adb/post-fs-data.d/disable_touch.sh
  chmod 0755 /data/adb/service.d/*.sh /data/adb/post-fs-data.d/disable_touch.sh
  chown 0:0 /data/adb/service.d/*.sh /data/adb/post-fs-data.d/disable_touch.sh
'"
```

Reboot the Pixel 8 to boot directly into the complete **4K 59.94Hz RGB 4:4:4 HDR10 + Native HLG Google Pixel TV** experience.
