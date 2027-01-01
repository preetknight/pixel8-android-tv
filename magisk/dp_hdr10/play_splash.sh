#!/system/bin/sh
# Unified "Google Pixel TV" 4K 60 FPS splash + subtle HDMI stereo chime + Cinema Fade helper.
# Invoked by Keep4KHDR on Anker USB-C / HDMI reconnect (--hotplug) or manually (--preview).

MODE="${1:---hotplug}"
HPD_PATH="/sys/devices/platform/110f0000.drmdp/drm-displayport/hpd"
LINK_PATH="/sys/devices/platform/110f0000.drmdp/drm-displayport/link_status"
CHIME_WAV="/data/adb/modules/dp_hdr10/boot_chime.wav"

export BOOTCLASSPATH="${BOOTCLASSPATH:-/apex/com.android.art/javalib/core-oj.jar:/apex/com.android.art/javalib/core-libart.jar:/apex/com.android.art/javalib/okhttp.jar:/apex/com.android.art/javalib/bouncycastle.jar:/apex/com.android.art/javalib/apache-xml.jar:/system/framework/framework.jar:/system/framework/framework-graphics.jar:/system/framework/framework-location.jar:/system/framework/ext.jar:/system/framework/telephony-common.jar:/system/framework/voip-common.jar:/system/framework/ims-common.jar:/apex/com.android.i18n/javalib/core-icu4j.jar:/apex/com.android.adservices/javalib/framework-adservices.jar:/apex/com.android.adservices/javalib/framework-sdksandbox.jar:/apex/com.android.appsearch/javalib/framework-appsearch.jar:/apex/com.android.bt/javalib/framework-bluetooth.jar:/apex/com.android.configinfrastructure/javalib/framework-configinfrastructure.jar:/apex/com.android.connectivity/javalib/framework-connectivity.jar:/apex/com.android.connectivity/javalib/framework-connectivity-t.jar:/apex/com.android.healthfitness/javalib/framework-healthfitness.jar:/apex/com.android.media/javalib/updatable-media.jar:/apex/com.android.mediaprovider/javalib/framework-mediaprovider.jar:/apex/com.android.nfcservices/javalib/framework-nfc.jar:/apex/com.android.ondevicepersonalization/javalib/framework-ondevicepersonalization.jar:/apex/com.android.os.statsd/javalib/framework-statsd.jar:/apex/com.android.permission/javalib/framework-permission.jar:/apex/com.android.permission/javalib/framework-permission-s.jar:/apex/com.android.scheduling/javalib/framework-scheduling.jar:/apex/com.android.sdkext/javalib/framework-sdkextensions.jar:/apex/com.android.tethering/javalib/framework-tethering.jar:/apex/com.android.uwb/javalib/framework-uwb.jar:/apex/com.android.virt/javalib/framework-virtualization.jar:/apex/com.android.wifi/javalib/framework-wifi.jar}:/system/framework/services.jar:/data/local/tmp/set_4k_hdr.dex"
export LD_LIBRARY_PATH="/system/lib64:/apex/com.android.adbd/lib64"

dp_up() {
    [ "$(cat "$HPD_PATH" 2>/dev/null)" = "1" ] && [ "$(cat "$LINK_PATH" 2>/dev/null)" = "1" ]
}

# Acquire exclusive lock (mkdir is atomic on tmpfs)
if ! mkdir /dev/boot_splash_lock 2>/dev/null; then
    exit 0
fi

MUTE_PID=""
cleanup() {
    rm -f /dev/boot_splash_mute
    [ -n "$MUTE_PID" ] && wait "$MUTE_PID" 2>/dev/null
    setprop service.bootanim.exit 1 2>/dev/null
    rm -f /dev/boot_splash_active
    rmdir /dev/boot_splash_lock 2>/dev/null
}
trap cleanup EXIT

touch /dev/boot_splash_active /dev/boot_splash_mute
HDCP_CNT="/sys/devices/platform/hdcp/hdcp2_success_count"
HDCP_BEFORE="$(cat "$HDCP_CNT" 2>/dev/null || echo 0)"

# Keep pure 0-nit OLED black curtain (DQE1 mute=2) active during HDMI 4K mode lock
(
    for _i in $(seq 1 80); do
        [ ! -f /dev/boot_splash_mute ] && exit 0
        if dp_up; then
            /system/bin/insmod /data/local/tmp/dp_hdr_sdr.ko mute=2 2>/dev/null
        fi
        sleep 0.2
    done
) &
MUTE_PID=$!

if [ "$MODE" = "--hotplug" ]; then
    # Wake Pixel 8 if it was in Deep Sleep while unplugged
    if dumpsys power 2>/dev/null | grep -qE "mWakefulness=(Asleep|Dozing)"; then
        input keyevent 224 2>/dev/null
        cmd window dismiss-keyguard 2>/dev/null
    fi

    # Pause any active movie/media & return cleanly to Home behind the black curtain so:
    # 1. Zero background movie/video audio bleeds over the Pixel TV startup chime
    # 2. Any active HDR10/HLG video SurfaceView tears down -> SurfaceFlinger exits BT2100_PQ/HLG
    #    to ColorMode::SRGB (7) BEFORE the SDR Pixel TV bootanimation renders!
    input keyevent 127 2>/dev/null
    input keyevent 3 2>/dev/null
    am start -a android.intent.action.MAIN -c android.intent.category.HOME >/dev/null 2>&1

    # Wait up to 6s for Keep4KHDR to finish EDID HDR + HDMI audio + 4K@59.94Hz mode lock
    for _w in $(seq 1 30); do
        dp_up || exit 0
        [ -f /dev/dp_mode_ready ] && break
        sleep 0.2
    done
    dp_up || exit 0

    # Sync TV EDID HDR & dp_bpc (in case real EDID arrived after a transient EDID-less HPD)
    if [ -x /data/local/tmp/auto_hdr ]; then
        /data/local/tmp/auto_hdr --sync-edid >/dev/null 2>&1
    fi

    # Wait up to 1.8s for any torn-down HDR player SurfaceView to release BT2100_PQ/HLG colorMode
    for _c in $(seq 1 12); do
        dp_up || exit 0
        dumpsys SurfaceFlinger 2>/dev/null | awk '/Display [0-9]+ color modes:/{ext=($2 != "4619827078044484352")} ext && /Current color mode:/{print; exit}' | grep -q "BT2100" || break
        sleep 0.15
    done
    dp_up || exit 0

    # Ensure external display is enabled in DisplayManager before reading layerStack
    for ext_id in $(cmd display get-displays -c android.hardware.display.category.ALL_INCLUDING_DISABLED --type external -i 2>/dev/null); do
        [ -n "$ext_id" ] && cmd display enable-display "$ext_id" >/dev/null 2>&1
    done

    # Wait up to 3s for external display layerStack to stabilize, then settle LG OLED 4K handshake (3.2s total)
    SAVED_LS=""
    for _s in $(seq 1 15); do
        dp_up || exit 0
        SAVED_LS="$(dumpsys SurfaceFlinger 2>/dev/null | awk '/toInternalDisplay=false/{match($0,/layerStack=[0-9]+/); print substr($0,RSTART+11,RLENGTH-11); exit}')"
        if [ -n "$SAVED_LS" ] && [ "$SAVED_LS" != "1" ]; then
            break
        fi
        sleep 0.2
    done

    # Pre-send DP 1.4a SDP v1.3 BT.709 AVI + SPD + SDR DRM InfoFrames BEHIND black curtain (mute=1).
    # VIA Labs VL605 can occasionally fall back from HBR3 (8100 Mbps, 0x1e) to HBR2/HBR on warm TV wake;
    # a clean USB-C PD DP Alt Mode Exit/Enter reset behind the black curtain recovers HBR3 (lnk=1e/4)
    # without touching USB PD charging, then unlocks 10-bit FRL (RGB 10B 4L8) cleanly!
    echo sdr > /data/local/tmp/.hdr_state 2>/dev/null
    /system/bin/insmod /data/local/tmp/dp_hdr_sdr.ko mute=1 2>/dev/null
    LAST_SDR="$(dmesg 2>/dev/null | grep "dp_hdr_sdr: 0x5d84" | tail -n 1)"
    # Auto-select HDR10/HLG GPU ClientTarget gamut + 1:1 SDR bypass on every cable/adapter hotplug:
    # - VL605 (Cable Matters) -> mode=13 (10-bit RGBA_1010102 DCI-P3 PQ/HLG + 1:1 NATIVE SDR deg=0)
    # - CS5563 (Hagibis)      -> mode=12 (10-bit RGBA_1010102 Native BT.2020 PQ/HLG + 1:1 NATIVE SDR deg=0)
    # - Other / HDMI 2.0 TMDS -> mode=0  (stock BT.2020)
    PREV_GAMUT="$(getprop vendor.display.dp_hdr_gamut 2>/dev/null)"
    if [ -f /data/local/tmp/.dp_hdr_gamut ]; then
        TARGET_GAMUT="$(cat /data/local/tmp/.dp_hdr_gamut 2>/dev/null)"
    elif echo "$LAST_SDR" | grep -q "Full-VL605"; then
        TARGET_GAMUT="13"
    elif echo "$LAST_SDR" | grep -q "Full-CS5563"; then
        TARGET_GAMUT="12"
    else
        TARGET_GAMUT="0"
    fi
    setprop vendor.display.dp_hdr_gamut "$TARGET_GAMUT" 2>/dev/null
    echo "$TARGET_GAMUT" > /data/local/tmp/.last_dp_hdr_gamut 2>/dev/null
    if [ "$PREV_GAMUT" != "$TARGET_GAMUT" ]; then
        app_process /system/bin Set4KHDR --refresh-cm >/dev/null 2>&1
    fi
    DP_ALT_DEV="port0-partner.0"
    DP_ALT_DRV="/sys/bus/typec/drivers/typec_displayport"
    if [ "$(cat /sys/module/exynos_drm/parameters/dp_bpc 2>/dev/null)" = "10" ] && \
       echo "$LAST_SDR" | grep -q "Full-VL605" && \
       ! echo "$LAST_SDR" | grep -q "lnk=1e/4" && \
       [ -d "$DP_ALT_DRV/$DP_ALT_DEV" ]; then
        for _r in 1 2 3; do
            [ ! -d "/sys/class/typec/port0-partner/$DP_ALT_DEV" ] && exit 0
            HDCP_BEFORE="$(cat "$HDCP_CNT" 2>/dev/null || echo 0)"
            echo 1 > /sys/devices/platform/110f0000.drmdp/drm-displayport/usbc_cable_disconnect 2>/dev/null
            echo "$DP_ALT_DEV" > "$DP_ALT_DRV/unbind" 2>/dev/null
            /system/bin/sleep 0.7
            [ ! -d "/sys/class/typec/port0-partner/$DP_ALT_DEV" ] && exit 0
            echo "$DP_ALT_DEV" > "$DP_ALT_DRV/bind" 2>/dev/null
            for _up in $(seq 1 25); do
                dp_up && break
                /system/bin/sleep 0.15
            done
            dp_up || exit 0
            /system/bin/sleep 0.4
            /system/bin/insmod /data/local/tmp/dp_hdr_sdr.ko mute=1 2>/dev/null
            LAST_SDR="$(dmesg 2>/dev/null | grep "dp_hdr_sdr: 0x5d84" | tail -n 1)"
            if echo "$LAST_SDR" | grep -q "lnk=1e/4"; then
                for _e in $(seq 1 15); do
                    dp_up || exit 0
                    EXT_IDS="$(cmd display get-displays -c android.hardware.display.category.ALL_INCLUDING_DISABLED --type external -i 2>/dev/null)"
                    [ -n "$EXT_IDS" ] && break
                    /system/bin/sleep 0.15
                done
                for ext_id in $EXT_IDS; do
                    cmd display enable-display "$ext_id" >/dev/null 2>&1
                done
                app_process /system/bin Set4KHDR >/dev/null 2>&1
                /system/bin/sleep 0.4
                /system/bin/insmod /data/local/tmp/dp_hdr_sdr.ko mute=1 2>/dev/null
                LAST_SDR="$(dmesg 2>/dev/null | grep "dp_hdr_sdr: 0x5d84" | tail -n 1)"
                break
            fi
        done
        # Refresh external display layerStack after PD Alt Mode re-entry
        for _s2 in $(seq 1 15); do
            dp_up || exit 0
            SAVED_LS="$(dumpsys SurfaceFlinger 2>/dev/null | awk '/toInternalDisplay=false/{match($0,/layerStack=[0-9]+/); print substr($0,RSTART+11,RLENGTH-11); exit}')"
            if [ -n "$SAVED_LS" ] && [ "$SAVED_LS" != "1" ]; then
                break
            fi
            /system/bin/sleep 0.2
        done
    fi

    if [ "$(cat /sys/module/exynos_drm/parameters/dp_bpc 2>/dev/null)" = "10" ] && \
       echo "$LAST_SDR" | grep -q "8b-Full-VL605.*lnk=1e/4"; then
        app_process /system/bin Set4KHDR --bounce-10b >/dev/null 2>&1
        /system/bin/sleep 0.4
        /system/bin/insmod /data/local/tmp/dp_hdr_sdr.ko mute=1 2>/dev/null
    fi

    # Fast zero-overhead wait for HDCP 2.2 completion via sysfs (<1ms/poll instead of scanning full dmesg!).
    # On Home/non-DRM wake where exynos-drm-hdcp reports "CP not requested", settle 1.4s for LG OLED FRL lock
    # and reveal immediately (~3-4s total wake instead of ~13s!).
    HDCP_DONE=0
    for _h in $(seq 1 14); do
        dp_up || exit 0
        HDCP_NOW="$(cat "$HDCP_CNT" 2>/dev/null || echo 0)"
        if [ "$HDCP_NOW" -gt "$HDCP_BEFORE" ] 2>/dev/null; then
            HDCP_DONE=1
            break
        fi
        if [ "$_h" = "6" ] && dmesg 2>/dev/null | grep "exynos-drm-hdcp" | tail -n 1 | grep -q "CP not requested"; then
            break
        fi
        /system/bin/sleep 0.2
    done
    dp_up || exit 0
    /system/bin/insmod /data/local/tmp/dp_hdr_sdr.ko mute=1 2>/dev/null
    if [ "$HDCP_DONE" = "1" ]; then
        for _u in $(seq 1 7); do
            dp_up || exit 0
            /system/bin/sleep 0.2
        done
    fi
else
    dp_up || exit 0
    SAVED_LS="$(dumpsys SurfaceFlinger 2>/dev/null | awk '/toInternalDisplay=false/{match($0,/layerStack=[0-9]+/); print substr($0,RSTART+11,RLENGTH-11); exit}')"
    /system/bin/insmod /data/local/tmp/dp_hdr_sdr.ko mute=2 fade=1 2>/dev/null
    /system/bin/sleep 0.15
fi

if [ -z "$SAVED_LS" ] || [ "$SAVED_LS" = "1" ]; then
    SAVED_LS="2"
fi

dp_up || exit 0

# Release mute guard loop & start synchronized 4K 60 FPS animation + subtle HDMI stereo chime
rm -f /dev/boot_splash_mute
wait "$MUTE_PID" 2>/dev/null
MUTE_PID=""

setprop service.bootanim.exit 0 2>/dev/null
start bootanim 2>/dev/null
# Wait until BootAnimation surface is actually live in SurfaceFlinger + Frame 0 composited
# before lifting the black curtain (eliminates any pre-animation launcher flash!)
for _ba in $(seq 1 18); do
    dp_up || exit 0
    dumpsys SurfaceFlinger --list 2>/dev/null | grep -q "BootAnimation" && break
    /system/bin/sleep 0.1
done
/system/bin/sleep 0.18
dp_up || exit 0
# Launch chime in a detached subshell so SIGCHLD never interrupts sleep
if [ -f "$CHIME_WAV" ]; then
    ( app_process /system/bin Set4KHDR --play-wav "$CHIME_WAV" >/dev/null 2>&1 & )
fi
/system/bin/insmod /data/local/tmp/dp_hdr_sdr.ko mute=0 2>/dev/null

# Play full animation (abort immediately if cable unplugged mid-splash!)
for _p in $(seq 1 10); do
    if ! dp_up; then
        exit 0
    fi
    /system/bin/sleep 0.5
done

# Silky 50ms fade-out -> zero-blink live layerStack restore -> 132ms Cinema Fade directly into launcher
/system/bin/insmod /data/local/tmp/dp_hdr_sdr.ko mute=2 fade=1 2>/dev/null
setprop service.bootanim.exit 1 2>/dev/null
/system/bin/sleep 0.3
if dp_up; then
    # ALWAYS query the LIVE external displayId right at restore time (immune to double-HPD / PD-reset
    # layerStack increments that would otherwise leave the physical display on a dead layerStack!)
    LIVE_LS="$(dumpsys display 2>/dev/null | sed -n 's/.*DisplayViewport{type=EXTERNAL,[^}]*displayId=\([0-9][0-9]*\).*/\1/p' | head -n 1)"
    if [ -n "$LIVE_LS" ] && [ "$LIVE_LS" != "0" ] && [ "$LIVE_LS" != "1" ]; then
        SAVED_LS="$LIVE_LS"
    fi
    app_process /system/bin Set4KHDR --restore-ls "$SAVED_LS" >/dev/null 2>&1
    service call SurfaceFlinger 1008 i32 1 >/dev/null 2>&1
    /system/bin/sleep 0.1
    /system/bin/insmod /data/local/tmp/dp_hdr_sdr.ko mute=0 fade=1 2>/dev/null
fi
