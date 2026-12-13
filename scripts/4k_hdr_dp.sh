#!/system/bin/sh
while [ "$(getprop sys.boot_completed)" != "1" ]; do
    sleep 2
done
sleep 6

# Ensure vendor.hwcomposer-3 loaded the Magisk-mounted dp_hdr10 libexynosdisplay.so
# (early_hal starts vendor.hwcomposer-3 before Magisk magic-mounts modules)
if [ -f /data/adb/modules/dp_hdr10/system/vendor/lib64/libexynosdisplay.so ] && [ ! -f /data/adb/modules/dp_hdr10/disable ]; then
    MOD_INO="$(stat -c %i /vendor/lib64/libexynosdisplay.so 2>/dev/null)"
    HWC_PID="$(pidof android.hardware.composer.hwc3-service.pixel 2>/dev/null)"
    MAP_INO=""
    if [ -n "$HWC_PID" ]; then
        MAP_INO="$(awk '/libexynosdisplay\.so/ {print $5; exit}' /proc/$HWC_PID/maps 2>/dev/null)"
    fi
    if [ -n "$MOD_INO" ] && [ "$MOD_INO" != "$MAP_INO" ]; then
        OLD_SS_PID="$(pidof system_server 2>/dev/null)"
        stop surfaceflinger
        stop vendor.hwcomposer-3
        sleep 1
        start vendor.hwcomposer-3
        sleep 1
        start surfaceflinger
        # Wait for system_server + SystemUI to settle (handles both system_server restart and in-place survival)
        for i in $(seq 1 60); do
            NEW_SS_PID="$(pidof system_server 2>/dev/null)"
            if [ -n "$NEW_SS_PID" ] && \
               ( [ "$NEW_SS_PID" != "$OLD_SS_PID" ] || [ "$i" -ge 8 ] ) && \
               [ -n "$(pidof com.android.systemui 2>/dev/null)" ] && \
               service check SurfaceFlinger 2>/dev/null | grep -q ": found" && \
               service check statusbar 2>/dev/null | grep -q ": found" && \
               dumpsys window 2>/dev/null | grep -q "mCurrentFocus="; then
                break
            fi
            sleep 1
        done
        sleep 3
        cmd window dismiss-keyguard 2>/dev/null
        input keyevent 82 2>/dev/null
        input keyevent 3 2>/dev/null
        settings put system screen_brightness 0 2>/dev/null
        for p in $(/system/bin/ps -ef | grep "HideStatusBar" | grep -v grep | awk '{print $2}'); do
            kill "$p" 2>/dev/null
        done
        nohup app_process -Djava.class.path=/data/adb/kiosk/hide_statusbar.dex /system/bin HideStatusBar >/data/local/tmp/hide_sb.log 2>&1 </dev/null &
    fi
fi

# 4-lane HBR3 link; use dp_bpc=8 for HDMI 2.0 18Gbps cables (4K60 RGB 4:4:4 = 17.82Gbps, preserves BT.2020)
# Set dp_bpc=10 if using an HDMI 2.1 FRL (48Gbps / 8K@60Hz) USB-C adapter
echo 3 > /sys/module/exynos_drm/parameters/dp_rate 2>/dev/null
echo 8 > /sys/module/exynos_drm/parameters/dp_bpc 2>/dev/null

if [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/hpd 2>/dev/null)" = "1" ]; then
    echo 0 > /sys/devices/platform/110f0000.drmdp/drm-displayport/hpd
    sleep 1
    echo 1 > /sys/devices/platform/110f0000.drmdp/drm-displayport/hpd
    sleep 3
fi

export BOOTCLASSPATH="$BOOTCLASSPATH:/system/framework/services.jar:/data/local/tmp/set_4k_hdr.dex"
export LD_LIBRARY_PATH="/system/lib64:/apex/com.android.adbd/lib64"
app_process /system/bin Set4KHDR >/data/local/tmp/set4k.log 2>&1

sleep 2
wm size 2160x3840 -d 0
wm density 640 -d 0
cmd window set-ignore-orientation-request -d 0 true 2>/dev/null
cmd window fixed-to-user-rotation -d 0 enabled 2>/dev/null
cmd window user-rotation -d 0 lock 1 2>/dev/null

# Tag initial SDR desktop as RGB Full Range (Q=2) so LG/OLED Video Range: Auto never crushes blacks
if [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/hpd 2>/dev/null)" = "1" ] && \
   [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/link_status 2>/dev/null)" = "1" ]; then
    insmod /data/local/tmp/dp_hdr_sdr.ko 2>/dev/null
fi

for p in $(/system/bin/ps -ef | grep -E "Keep4KHDR|auto_hdr\.sh" | grep -v grep | awk '{print $2}'); do
    kill "$p" 2>/dev/null
done
export BOOTCLASSPATH="$(echo "$BOOTCLASSPATH" | sed 's/set_4k_hdr\.dex/keep_4k_hdr.dex/')"
nohup app_process /system/bin Keep4KHDR >/data/local/tmp/keep4k.log 2>&1 </dev/null &
nohup /data/local/tmp/auto_hdr.sh >/dev/null 2>&1 </dev/null &
