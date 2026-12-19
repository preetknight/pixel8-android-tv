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
        echo 8 > /sys/module/exynos_drm/parameters/dp_bpc 2>/dev/null
        stop zygote
        stop surfaceflinger
        stop vendor.hwcomposer-3
        sleep 1
        start vendor.hwcomposer-3
        sleep 1
        start surfaceflinger
        start zygote
    fi
fi

# 2. Wait for Android boot to complete cleanly
while [ "$(getprop sys.boot_completed)" != "1" ]; do
    sleep 1
done
sleep 4

# 3. Ensure DP link parameters (4-lane HBR3, 8bpc for 18Gbps HDMI 2.0 / 10 for 48Gbps HDMI 2.1)
echo 3 > /sys/module/exynos_drm/parameters/dp_rate 2>/dev/null
echo 8 > /sys/module/exynos_drm/parameters/dp_bpc 2>/dev/null

# Only bounce HPD if external display does not already expose 3840x2160 modes
if [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/hpd 2>/dev/null)" = "1" ] &&    ! dumpsys SurfaceFlinger --displays 2>/dev/null | grep -q "resolution=3840x2160"; then
    echo 0 > /sys/devices/platform/110f0000.drmdp/drm-displayport/hpd
    sleep 1
    echo 1 > /sys/devices/platform/110f0000.drmdp/drm-displayport/hpd
    sleep 3
fi

# 4. Sync TV EDID HDR mask & lock best resolution (4K@59.94Hz on 4K TV / 1080p on Full HD TV)
if [ -x /data/local/tmp/auto_hdr ]; then
    /data/local/tmp/auto_hdr --sync-edid >/dev/null 2>&1
fi
export BOOTCLASSPATH="$BOOTCLASSPATH:/system/framework/services.jar:/data/local/tmp/set_4k_hdr.dex"
export LD_LIBRARY_PATH="/system/lib64:/apex/com.android.adbd/lib64"
app_process /system/bin Set4KHDR >/data/local/tmp/set4k.log 2>&1

sleep 1
wm size 2160x3840 -d 0
wm density 640 -d 0
cmd window set-ignore-orientation-request -d 0 true 2>/dev/null
cmd window fixed-to-user-rotation -d 0 enabled 2>/dev/null
cmd window user-rotation -d 0 lock 1 2>/dev/null

# 5. Tag initial SDR desktop as RGB Limited Range (Q=1) via Tensor G3 DQE1 hardware matrix
if [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/hpd 2>/dev/null)" = "1" ] &&    [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/link_status 2>/dev/null)" = "1" ]; then
    insmod /data/local/tmp/dp_hdr_sdr.ko 2>/dev/null
fi

# 6. Start Keep4KHDR (maintains 4K@59.94Hz + powers off built-in OLED) and native auto_hdr daemon
for p in $(/system/bin/ps -ef | grep -E "Keep4KHDR|/data/local/tmp/auto_hdr" | grep -v grep | awk '{print $2}'); do
    kill -9 "$p" 2>/dev/null
done
export BOOTCLASSPATH="$(echo "$BOOTCLASSPATH" | sed 's/set_4k_hdr\.dex/keep_4k_hdr.dex/')"
nohup app_process /system/bin Keep4KHDR >/data/local/tmp/keep4k.log 2>&1 </dev/null &
nohup /data/local/tmp/auto_hdr.sh >/dev/null 2>&1 </dev/null &
