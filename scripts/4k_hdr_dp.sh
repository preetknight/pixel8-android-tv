#!/system/bin/sh
# 0. Auto-detect connected TV's real EDID HDR capabilities (0=SDR-only, 1=HDR10, 2=HLG, 3=HDR10+HLG)
#    BEFORE HWC/SurfaceFlinger sync so non-HDR 1080p TVs automatically get HDR->SDR tone-mapping!
if [ -x /data/local/tmp/auto_hdr ]; then
    /data/local/tmp/auto_hdr --sync-edid >/dev/null 2>&1
fi

# 1. Immediately at late_start (after Magisk magic-mount), ensure vendor.hwcomposer-3
#    is running the Magisk-mounted dp_hdr10 libexynosdisplay.so BEFORE zygote/system_server
#    finishes booting — prevents stale 1080p DisplayManager / layerStack=-1 black screens!
if [ -f /data/adb/modules/dp_hdr10/system/vendor/lib64/libexynosdisplay.so ] && [ ! -f /data/adb/modules/dp_hdr10/disable ]; then
    MOD_INO="$(stat -c %i /vendor/lib64/libexynosdisplay.so 2>/dev/null)"
    HWC_PID="$(pidof android.hardware.composer.hwc3-service.pixel 2>/dev/null)"
    MAP_INO=""
    if [ -n "$HWC_PID" ]; then
        MAP_INO="$(awk '/libexynosdisplay\.so/ {print $5; exit}' /proc/$HWC_PID/maps 2>/dev/null)"
    fi
    if [ -n "$MOD_INO" ] && [ "$MOD_INO" != "$MAP_INO" ]; then
        echo 3 > /sys/module/exynos_drm/parameters/dp_rate 2>/dev/null
        if [ -x /data/local/tmp/auto_hdr ]; then
            /data/local/tmp/auto_hdr --sync-edid >/dev/null 2>&1
        fi
        stop zygote
        stop surfaceflinger
        stop vendor.hwcomposer-3
        for _s in 1 2 3 4 5 6 7 8; do
            [ -z "$(pidof android.hardware.composer.hwc3-service.pixel 2>/dev/null)" ] && break
            /system/bin/sleep 0.1
        done
        start vendor.hwcomposer-3
        for _s in 1 2 3 4 5 6 7 8; do
            [ -n "$(pidof android.hardware.composer.hwc3-service.pixel 2>/dev/null)" ] && break
            /system/bin/sleep 0.1
        done
        /system/bin/sleep 0.2
        start surfaceflinger
        start zygote
    fi
fi

# 2. Hold pure 0-nit OLED black curtain (DQE1 mute=2) from the instant HDMI comes up until 4K@59.94Hz
#    and the native "Google Pixel TV" boot animation are ready — prevents any pre-animation 1080p/launcher flash!
touch /dev/boot_splash_active /dev/boot_splash_mute
(
    for _m in $(seq 1 120); do
        [ ! -f /dev/boot_splash_mute ] && exit 0
        if [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/hpd 2>/dev/null)" = "1" ] && \
           [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/link_status 2>/dev/null)" = "1" ]; then
            /system/bin/insmod /data/local/tmp/dp_hdr_sdr.ko mute=2 2>/dev/null
        fi
        sleep 0.25
    done
) &
MUTE_GUARD_PID=$!

# Wait for Android boot to complete cleanly (fast 0.25s poll minimizes pre-animation black time)
while [ "$(getprop sys.boot_completed)" != "1" ]; do
    /system/bin/sleep 0.25
done

# 3. Ensure DP link parameters (4-lane HBR3; auto dp_bpc=10 for HDMI 2.1 FRL + FEC/DSC cables, 8 for HDMI 2.0 TMDS)
echo 3 > /sys/module/exynos_drm/parameters/dp_rate 2>/dev/null
EDID_SYNC=""
if [ -x /data/local/tmp/auto_hdr ]; then
    EDID_SYNC="$(/data/local/tmp/auto_hdr --sync-edid 2>/dev/null)"
fi

# Bounce HPD only if external display lacks 3840x2160 OR dp_bpc changed (e.g., 8 <-> 10 cable/TV swap).
# Skip soft HPD bounce on VIA Labs VL605 (port0-partner.0 + dp_bpc=10): soft HPD without a PD Alt-Mode reset
# can trigger an 8s EQ-fallback cascade on VL605; Section 4 handles VL605 HBR3 + 10-bit lock cleanly in ~1.4s!
IS_VL605_10B=0
if [ "$(cat /sys/module/exynos_drm/parameters/dp_bpc 2>/dev/null)" = "10" ] && \
   [ -d /sys/bus/typec/drivers/typec_displayport/port0-partner.0 ]; then
    IS_VL605_10B=1
fi
if [ "$IS_VL605_10B" = "0" ] && \
   [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/hpd 2>/dev/null)" = "1" ] && \
   ( echo "$EDID_SYNC" | grep -q "chg=1" || ! dumpsys SurfaceFlinger --displays 2>/dev/null | grep -q "resolution=3840x2160" ); then
    echo 0 > /sys/devices/platform/110f0000.drmdp/drm-displayport/hpd
    /system/bin/sleep 0.3
    echo 1 > /sys/devices/platform/110f0000.drmdp/drm-displayport/hpd
    for _hp in $(seq 1 20); do
        if [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/hpd 2>/dev/null)" = "1" ] && \
           [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/link_status 2>/dev/null)" = "1" ] && \
           dumpsys SurfaceFlinger --displays 2>/dev/null | grep -q "toInternalDisplay=false"; then
            break
        fi
        /system/bin/sleep 0.15
    done
    /system/bin/sleep 0.3
fi

# 4. Sync TV EDID HDR mask & lock best resolution (4K@59.94Hz on 4K TV / 1080p on Full HD TV)
if [ -x /data/local/tmp/auto_hdr ]; then
    /data/local/tmp/auto_hdr --sync-edid >/dev/null 2>&1
fi
# Pre-unlock 10-bit BPC on VIA Labs VL605 (EDID Byte 20=8bpc) BEFORE Set4KHDR switches 1080p -> 4K@59.94Hz;
# if HPD is up while SurfaceFlinger is mid-modeset (dp_disable briefly sets link_status=0 for ~20ms),
# wait briefly for link_status=1 so we never miss the VL605 HBR3 PD recovery or gamut detection!
if [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/hpd 2>/dev/null)" = "1" ]; then
    for _ls in $(seq 1 20); do
        [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/link_status 2>/dev/null)" = "1" ] && break
        /system/bin/sleep 0.1
    done
fi
if [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/hpd 2>/dev/null)" = "1" ] && \
   [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/link_status 2>/dev/null)" = "1" ]; then
    /system/bin/insmod /data/local/tmp/dp_hdr_sdr.ko mute=1 2>/dev/null
    BOOT_SDR="$(dmesg 2>/dev/null | grep "dp_hdr_sdr: 0x5d84" | tail -n 1)"
    # Auto-select HDR10/HLG GPU ClientTarget gamut + 1:1 SDR bypass:
    # - VL605 (Cable Matters) -> mode=13 (10-bit RGBA_1010102 DCI-P3 PQ/HLG + 1:1 NATIVE SDR deg=0)
    # - CS5563 (Hagibis)      -> mode=12 (10-bit RGBA_1010102 Native BT.2020 PQ/HLG + 1:1 NATIVE SDR deg=0)
    # - Other / HDMI 2.0 TMDS -> mode=0  (stock BT.2020)
    PREV_GAMUT="$(getprop vendor.display.dp_hdr_gamut 2>/dev/null)"
    if [ -f /data/local/tmp/.dp_hdr_gamut ]; then
        TARGET_GAMUT="$(cat /data/local/tmp/.dp_hdr_gamut 2>/dev/null)"
    elif echo "$BOOT_SDR" | grep -q "Full-VL605"; then
        TARGET_GAMUT="13"
    elif echo "$BOOT_SDR" | grep -q "Full-CS5563"; then
        TARGET_GAMUT="12"
    else
        TARGET_GAMUT="0"
    fi
    setprop vendor.display.dp_hdr_gamut "$TARGET_GAMUT" 2>/dev/null
    echo "$TARGET_GAMUT" > /data/local/tmp/.last_dp_hdr_gamut 2>/dev/null
    if [ "$PREV_GAMUT" != "$TARGET_GAMUT" ]; then
        BOOTCLASSPATH="$BOOTCLASSPATH:/system/framework/services.jar:/data/local/tmp/set_4k_hdr.dex" \
        LD_LIBRARY_PATH="/system/lib64:/apex/com.android.adbd/lib64" \
        app_process /system/bin Set4KHDR --refresh-cm >/dev/null 2>&1
    fi
    if [ "$(cat /sys/module/exynos_drm/parameters/dp_bpc 2>/dev/null)" = "10" ] && \
       echo "$BOOT_SDR" | grep -q "Full-VL605" && \
       ! echo "$BOOT_SDR" | grep -q "lnk=1e/4" && \
       [ -d /sys/bus/typec/drivers/typec_displayport/port0-partner.0 ]; then
        for _r in 1 2 3; do
            echo 1 > /sys/devices/platform/110f0000.drmdp/drm-displayport/usbc_cable_disconnect 2>/dev/null
            echo port0-partner.0 > /sys/bus/typec/drivers/typec_displayport/unbind 2>/dev/null
            /system/bin/sleep 0.7
            echo port0-partner.0 > /sys/bus/typec/drivers/typec_displayport/bind 2>/dev/null
            for _up in $(seq 1 25); do
                [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/hpd 2>/dev/null)" = "1" ] && \
                [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/link_status 2>/dev/null)" = "1" ] && break
                /system/bin/sleep 0.15
            done
            /system/bin/sleep 0.4
            /system/bin/insmod /data/local/tmp/dp_hdr_sdr.ko mute=1 2>/dev/null
            if dmesg 2>/dev/null | grep "dp_hdr_sdr: 0x5d84" | tail -n 1 | grep -q "lnk=1e/4"; then
                for _e in $(seq 1 15); do
                    EXT_IDS="$(cmd display get-displays -c android.hardware.display.category.ALL_INCLUDING_DISABLED --type external -i 2>/dev/null)"
                    [ -n "$EXT_IDS" ] && break
                    /system/bin/sleep 0.15
                done
                for ext_id in $EXT_IDS; do
                    cmd display enable-display "$ext_id" >/dev/null 2>&1
                done
                break
            fi
        done
    fi
fi
HDCP_CNT="/sys/devices/platform/hdcp/hdcp2_success_count"
HDCP_BEFORE="$(cat "$HDCP_CNT" 2>/dev/null || echo 0)"
export BOOTCLASSPATH="$BOOTCLASSPATH:/system/framework/services.jar:/data/local/tmp/set_4k_hdr.dex"
export LD_LIBRARY_PATH="/system/lib64:/apex/com.android.adbd/lib64"
app_process /system/bin Set4KHDR >/data/local/tmp/set4k.log 2>&1

# Force Vulkan GPU (CLIENT) composition on SurfaceFlinger to eliminate Tensor G3 Exynos HWC
# 4K AFBC hardware-overlay (DEVICE/DPP) horizontal static-band corruption during UI crossfades
service call SurfaceFlinger 1008 i32 1 >/dev/null 2>&1

# If VL605 booted directly into 4K 8-bit without a mode change, trigger a 1-time 10-bit mode bounce behind mute=1
if [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/hpd 2>/dev/null)" = "1" ] && \
   [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/link_status 2>/dev/null)" = "1" ] && \
   [ "$(cat /sys/module/exynos_drm/parameters/dp_bpc 2>/dev/null)" = "10" ]; then
    /system/bin/insmod /data/local/tmp/dp_hdr_sdr.ko mute=1 2>/dev/null
    if dmesg 2>/dev/null | grep "dp_hdr_sdr: 0x5d84" | tail -n 1 | grep -q "8b-Full-VL605.*lnk=1e/4"; then
        app_process /system/bin Set4KHDR --bounce-10b >>/data/local/tmp/set4k.log 2>&1
        sleep 0.4
    fi
fi

(
    wm size 2160x3840 -d 0
    wm density 640 -d 0
    cmd window set-ignore-orientation-request -d 0 true 2>/dev/null
    cmd window fixed-to-user-rotation -d 0 enabled 2>/dev/null
    cmd window user-rotation -d 0 lock 1 2>/dev/null
) >/dev/null 2>&1 &

# 5. Start Keep4KHDR (--skip-first-hdr avoids a redundant 4K->1080p->4K mode bounce right after Set4KHDR!)
kill -9 $(pidof auto_hdr) 2>/dev/null
for p in $(/system/bin/ps -ef | grep -E "Keep4KHDR|auto_hdr" | grep -v grep | awk '{print $2}'); do
    kill -9 "$p" 2>/dev/null
done
KEEP_CP="$(echo "$BOOTCLASSPATH" | sed 's/set_4k_hdr\.dex/keep_4k_hdr.dex/')"
BOOTCLASSPATH="$KEEP_CP" nohup app_process /system/bin Keep4KHDR --skip-first-hdr >/data/local/tmp/keep4k.log 2>&1 </dev/null &

# 6. Pre-send DP 1.4a SDP v1.3 BT.709 AVI + SPD + SDR DRM InfoFrames BEHIND the pure-black curtain (mute=1)
#    so LG OLED locks 4K@59.94Hz + SDP v1.3 AVI + HDCP 2.2 in ONE single handshake (zero mid-animation re-blank when mute=0 lifts!).
if [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/hpd 2>/dev/null)" = "1" ] && \
   [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/link_status 2>/dev/null)" = "1" ]; then
    /system/bin/insmod /data/local/tmp/dp_hdr_sdr.ko mute=1 2>/dev/null
    SAVED_LS="$(dumpsys SurfaceFlinger 2>/dev/null | awk '/toInternalDisplay=false/{match($0,/layerStack=[0-9]+/); print substr($0,RSTART+11,RLENGTH-11); exit}')"
    if [ -z "$SAVED_LS" ] || [ "$SAVED_LS" = "1" ]; then SAVED_LS="2"; fi
    # Fast event-driven wait for NEW HDCP 2.2 completion via sysfs (<1ms/poll), breaking cleanly at 1.4s
    # when no DRM surface requests HDCP ("CP not requested"), capped at 4.0s.
    HDCP_DONE=0
    if grep -q "SUCCESS_MODES_CHANGED" /data/local/tmp/set4k.log 2>/dev/null; then
        for _w in $(seq 1 20); do
            HDCP_NOW="$(cat "$HDCP_CNT" 2>/dev/null || echo 0)"
            if [ "$HDCP_NOW" -gt "$HDCP_BEFORE" ] 2>/dev/null; then
                HDCP_DONE=1
                break
            fi
            if [ "$_w" = "6" ] && dmesg 2>/dev/null | grep "exynos-drm-hdcp" | tail -n 1 | grep -q "CP not requested"; then
                break
            fi
            /system/bin/sleep 0.2
        done
        /system/bin/insmod /data/local/tmp/dp_hdr_sdr.ko mute=1 2>/dev/null
        if [ "$HDCP_DONE" = "1" ]; then
            /system/bin/sleep 0.7
        fi
    else
        /system/bin/sleep 0.6
    fi
    rm -f /dev/boot_splash_mute
    wait "$MUTE_GUARD_PID" 2>/dev/null
    setprop service.bootanim.exit 0 2>/dev/null
    start bootanim 2>/dev/null
    # Wait until BootAnimation surface is actually live in SurfaceFlinger + Frame 0 composited
    # before lifting the black curtain (eliminates any pre-animation launcher flash under cold-boot CPU load!)
    for _ba in $(seq 1 18); do
        dumpsys SurfaceFlinger --list 2>/dev/null | grep -q "BootAnimation" && break
        /system/bin/sleep 0.1
    done
    /system/bin/sleep 0.18
    # Launch chime in a detached subshell so its SIGCHLD never interrupts busybox ash sleep!
    if [ -f /data/adb/modules/dp_hdr10/boot_chime.wav ]; then
        ( app_process /system/bin Set4KHDR --play-wav /data/adb/modules/dp_hdr10/boot_chime.wav >/dev/null 2>&1 & )
    fi
    /system/bin/insmod /data/local/tmp/dp_hdr_sdr.ko mute=0 2>/dev/null
    /system/bin/sleep 5.4
    /system/bin/insmod /data/local/tmp/dp_hdr_sdr.ko mute=2 fade=1 2>/dev/null
    setprop service.bootanim.exit 1 2>/dev/null
    /system/bin/sleep 0.3
    LIVE_LS="$(dumpsys display 2>/dev/null | sed -n 's/.*DisplayViewport{type=EXTERNAL,[^}]*displayId=\([0-9][0-9]*\).*/\1/p' | head -n 1)"
    if [ -n "$LIVE_LS" ] && [ "$LIVE_LS" != "0" ] && [ "$LIVE_LS" != "1" ]; then
        SAVED_LS="$LIVE_LS"
    fi
    app_process /system/bin Set4KHDR --restore-ls "$SAVED_LS" >/dev/null 2>&1
    /system/bin/sleep 0.1
    /system/bin/insmod /data/local/tmp/dp_hdr_sdr.ko mute=0 fade=1 2>/dev/null
else
    rm -f /dev/boot_splash_mute
fi
rm -f /dev/boot_splash_active

# 7. Start native auto_hdr daemon (HDR10 PQ / HLG / SDR InfoFrames + Cinema Fade)
nohup /data/local/tmp/auto_hdr.sh >/dev/null 2>&1 </dev/null &
