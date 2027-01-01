#!/system/bin/sh

if [ "$1" != "--watch" ]; then
# 0. Lock USB-C port0 to sink-only early at boot:
#    Prevents Pixel 8 from entering 5V OTG source mode & holding xhci-hcd-exynos wakelock when the wall
#    power socket (TV + PD charger) is turned off -> allows true hardware Deep Sleep instead of ~235 mA drain.
#    chmod 644 stops android.hardware.usb-service from resetting port_type back to dual; wall power ON auto-wakes cleanly.
if [ -e /sys/class/typec/port0/port_type ]; then
    chmod 644 /sys/class/typec/port0/port_type 2>/dev/null
    if [ "$(cat /sys/class/typec/port0/port_type 2>/dev/null)" != "dual source [sink]" ]; then
        echo sink > /sys/class/typec/port0/port_type 2>/dev/null
    fi
fi

# 1. Wait for system boot completed
while [ "$(getprop sys.boot_completed)" != "1" ]; do
    sleep 1
done
sleep 3

# 2. Disable lock screen; wait up to 20s for Google Pixel TV boot splash to finish before keyevents / wm calls
locksettings set-disabled true
for _bs in $(seq 1 40); do
    [ ! -f /dev/boot_splash_active ] && break
    sleep 0.5
done
cmd window dismiss-keyguard
input keyevent 82
input keyevent 3

# 3. Disable Pixel Launcher permanently (removes Taskbar and bottom navigation bar completely)
pm disable-user --user 0 com.google.android.apps.nexuslauncher

# 4. 16:9 Aspect Ratio & 4K Render Buffer (960x540dp TV layout)
wm size 2160x3840 -d 0
wm density 640 -d 0

# 5. Permanent Landscape Lock
settings put system accelerometer_rotation 0
settings put system user_rotation 1
cmd window set-ignore-orientation-request -d 0 true
cmd window fixed-to-user-rotation -d 0 enabled
cmd window user-rotation -d 0 lock 1

# 6. Disable navigation bar & gesture hints, enable cutout removal
cmd overlay disable com.android.internal.systemui.navbar.threebutton
cmd overlay enable com.android.internal.systemui.navbar.gestural
settings put secure navigation_bar_gesture_hint 0
cmd overlay enable com.android.internal.display.cutout.emulation.noCutout
# Disable Android Phone's default #1FFFFFFF white/grey D-pad focus veil on fullscreen SurfaceViews (e.g. SDL2/Nuviofy)
if ! cmd overlay list android 2>/dev/null | grep -q "\[x\] com.android.shell:NoFocusGrey"; then
    cmd overlay fabricate --target android --name NoFocusGrey android:color/ripple_material_dark 0x1c 0x00000000 >/dev/null 2>&1
    cmd overlay enable com.android.shell:NoFocusGrey >/dev/null 2>&1
fi
settings put global policy_control immersive.status=*

# 7. Android TV Keyboard (LeanKeyboard)
ime enable org.liskovsoft.androidtv.rukeyboard/com.liskovsoft.leankeyboard.ime.LeanbackImeService
ime set org.liskovsoft.androidtv.rukeyboard/com.liskovsoft.leankeyboard.ime.LeanbackImeService

# 8. Launch HideStatusBar daemon ONLY if not already running (cleanly disables clock, status icons, notifications)
if ! ps -A | grep -v grep | grep -qi "hide_statusbar"; then
    nohup app_process -Djava.class.path=/data/adb/kiosk/hide_statusbar.dex /system/bin HideStatusBar >/data/local/tmp/hide_sb.log 2>&1 </dev/null &
fi

# 8b. Launch native kernel virtual mouse toggle daemon (Star button / double-Mute)
if ! pidof tv_mouse >/dev/null 2>&1; then
    nohup /data/adb/kiosk/tv_mouse >/dev/null 2>&1 </dev/null &
fi

# 8c. Launch Find My Remote LAN web trigger (http://<pixel-ip>:8765)
if ! pidof httpd >/dev/null 2>&1; then
    /data/adb/magisk/busybox httpd -p 8765 -h /data/adb/kiosk/find_remote
fi

if ! pidof fmr_beacon >/dev/null 2>&1; then
    nohup /data/adb/kiosk/fmr_beacon >/dev/null 2>&1 </dev/null &
fi

# 9. Force Screen Mirroring globally & prevent desktop mode prompt
settings put secure mirror_built_in_display 1
settings put global force_desktop_mode_on_external_displays 0
device_config override lse_desktop_experience com.android.server.display.feature.flags.enable_display_content_mode_management false 2>/dev/null
device_config override lse_desktop_experience com.android.window.flags.enable_projected_display_desktop_mode false 2>/dev/null
device_config override systemui com.android.systemui.enable_compose_external_display_dialog false 2>/dev/null
device_config override lse_desktop_experience com.android.window.flags.enable_app_restart_after_update false 2>/dev/null
pm disable com.android.systemui/com.android.wm.shell.packageupdate.PackageUpdateActivity >/dev/null 2>&1

if [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/hpd 2>/dev/null)" = "1" ] && \
   [ "$(cat /sys/class/power_supply/tcpm-source-psy-i2c-max77759tcpc/online 2>/dev/null)" = "1" ]; then
    svc power stayon true
    settings put system screen_off_timeout 2147483647
else
    svc power stayon false
    settings put system screen_off_timeout 30000
fi

# 10. TV Box Power & True Hardware Bypass Charging (max77759 CHG_CNFG_00=4)
# - Hold battery at 55-60% (~3.9V ideal Li-ion storage voltage): above 60% safely drains to 60%,
#   at 60% switches max77759 to BUCK_ON / CHGR_ON=0 (0 mA battery idle, 100% direct USB-C PD power)
settings put secure charge_optimization_mode 0
echo 55 > /sys/devices/platform/google,charger/charge_start_level 2>/dev/null
echo 60 > /sys/devices/platform/google,charger/charge_stop_level 2>/dev/null
# - Re-verify USB-C port0 sink-only lock in case port0 initialized after late_start
if [ -e /sys/class/typec/port0/port_type ]; then
    chmod 644 /sys/class/typec/port0/port_type 2>/dev/null
    if [ "$(cat /sys/class/typec/port0/port_type 2>/dev/null)" != "dual source [sink]" ]; then
        echo sink > /sys/class/typec/port0/port_type 2>/dev/null
    fi
fi
# - Zero internal screen brightness to reduce heat & power draw
settings put system screen_brightness_mode 0
settings put system screen_brightness 0

# 11. Set PreetKnight Glass Launcher as home launcher
cmd package set-home-activity com.preetknight.glasstv/.MainActivity

# 12. Ensure Touchscreen Kernel Module is completely unloaded
rmmod goodix_brl_touch 2>/dev/null
if [ -e /sys/bus/platform/drivers/goodix_ts/goodix_ts.0 ]; then
    echo -n goodix_ts.0 > /sys/bus/platform/drivers/goodix_ts/unbind 2>/dev/null
fi

# 12b. Permanently block background Android A/B OS OTAs (prevents silent slot switch from wiping Magisk root & HWC/kernel patches;
#      Play Store app updates continue working normally)
stop update_engine 2>/dev/null
settings put global ota_disable_automatic_update 1 2>/dev/null
pm disable com.google.android.factoryota >/dev/null 2>&1
for comp in \
    com.google.android.gms/.update.SystemUpdateService \
    com.google.android.gms/.update.SystemUpdateGcmTaskService \
    com.google.android.gms/.update.SystemUpdatePersistentListenerService \
    com.google.android.gms/.update.SystemUpdateActivity \
    com.google.android.gms/.update.OtaSuggestionActivity \
    com.google.android.gms/.update.phone.PopupDialog; do
    pm disable "$comp" >/dev/null 2>&1
done
fi

# 13. Background watcher daemon:
# - Auto-enables connected external display
# - Auto-confirms Mirroring if External Display dialog appears on any new TV
# - Auto-heals HideStatusBar if system_server or SystemUI ever restarts
# - Auto-heals USB-C PD charging if Pixel 8 max77759 FRS hotplug bug leaves sink_enabled=N
# - Permanently ensures touchscreen remains dead and unloaded
# - Auto-switches screen timeout: never-sleep while HDMI TV + wall PD active, 30s auto-sleep when TV or power socket is off; auto-wakes on TV power-on
LAST_TV_AWAKE=""
while true; do
    # Dynamic screen timeout: keep TV awake 24/7 only when BOTH HDMI TV (hpd=1) AND wall PD charger (tcpm/online=1) are active;
    # if TV turns off (hpd=0) OR wall power socket is switched off (tcpm/online=0), drop to 30s auto-sleep so Pixel 8 never stays awake overnight!
    CUR_TV_AWAKE="0"
    if [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/hpd 2>/dev/null)" = "1" ] && \
       [ "$(cat /sys/class/power_supply/tcpm-source-psy-i2c-max77759tcpc/online 2>/dev/null)" = "1" ]; then
        CUR_TV_AWAKE="1"
    fi
    if [ "$CUR_TV_AWAKE" != "$LAST_TV_AWAKE" ]; then
        PREV_TV_AWAKE="$LAST_TV_AWAKE"
        LAST_TV_AWAKE="$CUR_TV_AWAKE"
        if [ "$CUR_TV_AWAKE" = "1" ]; then
            svc power stayon true 2>/dev/null
            settings put system screen_off_timeout 2147483647 2>/dev/null
            # Auto-wake Pixel 8 when TV turns back ON (hpd 0 -> 1) even if wall charger stayed plugged in
            if [ "$PREV_TV_AWAKE" = "0" ]; then
                input keyevent 224 2>/dev/null
            fi
        else
            svc power stayon false 2>/dev/null
            settings put system screen_off_timeout 30000 2>/dev/null
        fi
    fi

    # Keep touchscreen completely unloaded
    rmmod goodix_brl_touch 2>/dev/null
    if [ -e /sys/bus/platform/drivers/goodix_ts/goodix_ts.0 ]; then
        echo -n goodix_ts.0 > /sys/bus/platform/drivers/goodix_ts/unbind 2>/dev/null
    fi

    # Keep A/B OTA update_engine stopped so no silent OS update can overwrite Magisk root / kernel / HWC
    if [ "$(getprop init.svc.update_engine 2>/dev/null)" = "running" ]; then
        stop update_engine 2>/dev/null
    fi

    # Explicitly ensure any connected external displays are enabled and synced to 4K mirroring
    # (Skip display bounce while 4k_hdr_dp.sh's boot splash is active to avoid redundant 4K->1080p->4K resync)
    if [ ! -f /dev/boot_splash_active ]; then
        ext_ids=$(cmd display get-displays -c android.hardware.display.category.ALL_INCLUDING_DISABLED --type external -i 2>/dev/null)
        for id in $ext_ids; do
            if [ -n "$id" ]; then
                cmd display enable-display "$id" >/dev/null 2>&1
                # Self-heal boot race where DisplayManager stays on stale 1920x1080 (0 HWC layers / black screen)
                if cmd display get-displays --type external 2>/dev/null | grep -q "real 1920 x 1080" && \
                   dumpsys SurfaceFlinger --displays 2>/dev/null | grep -q "activeMode=.*resolution=3840x2160"; then
                    cmd display disable-display "$id" >/dev/null 2>&1
                    sleep 0.5
                    cmd display enable-display "$id" >/dev/null 2>&1
                fi
            fi
        done
    fi

    # Self-healing HideStatusBar: re-bind automatically after any system_server / SystemUI restart
    if [ -n "$(pidof com.android.systemui 2>/dev/null)" ] && \
       dumpsys statusbar 2>/dev/null | grep -q "mDisableRecords.size=0"; then
        for p in $(/system/bin/ps -ef | grep "HideStatusBar" | grep -v grep | awk '{print $2}'); do
            kill "$p" 2>/dev/null
        done
        nohup app_process -Djava.class.path=/data/adb/kiosk/hide_statusbar.dex /system/bin HideStatusBar >/data/local/tmp/hide_sb.log 2>&1 </dev/null &
    fi

    # Self-healing 55-60% true hardware bypass charging (in case Device Health Services resets charge_stop_level)
    if [ "$(cat /sys/devices/platform/google,charger/charge_stop_level 2>/dev/null)" != "60" ]; then
        echo 55 > /sys/devices/platform/google,charger/charge_start_level 2>/dev/null
        echo 60 > /sys/devices/platform/google,charger/charge_stop_level 2>/dev/null
    fi

    # Self-healing USB-C PD charging: fixes Pixel 8 max77759 FRS bug where replugging HDMI+PD leaves online=0
    PD_CUR="$(cat /sys/class/power_supply/tcpm-source-psy-i2c-max77759tcpc/current_max 2>/dev/null)"
    if [ "$(cat /sys/class/typec/port0/power_role 2>/dev/null)" = "source [sink]" ] && \
       [ "$(cat /sys/class/power_supply/tcpm-source-psy-i2c-max77759tcpc/online 2>/dev/null)" = "0" ] && \
       [ -n "$PD_CUR" ] && [ "$PD_CUR" -gt 0 ] 2>/dev/null; then
        echo sink > /sys/class/typec/port0/port_type 2>/dev/null
        sleep 4
        if [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/hpd 2>/dev/null)" = "1" ] && \
           [ ! -d /sys/bus/typec/drivers/typec_displayport/port0-partner.0 ] && \
           ! dumpsys SurfaceFlinger --displays 2>/dev/null | grep -q "activeMode=.*resolution=3840x2160"; then
            echo 0 > /sys/devices/platform/110f0000.drmdp/drm-displayport/hpd 2>/dev/null
            sleep 1
            echo 1 > /sys/devices/platform/110f0000.drmdp/drm-displayport/hpd 2>/dev/null
            sleep 2
        fi
    fi

    # If External Display Connection Dialog pops up on ANY new TV:
    # Auto-check "Don't ask again" and auto-click "Mirror display"
    if dumpsys window 2>/dev/null | grep -q "mCurrentFocus=Window{.*SystemUIDialog.*}"; then
        # Tap "Remember choice" checkbox then "Mirror display" button
        input tap 500 668 2>/dev/null
        sleep 0.2
        input tap 912 884 2>/dev/null
    fi

    sleep 3
done &
