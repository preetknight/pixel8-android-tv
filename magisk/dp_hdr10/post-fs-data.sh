#!/system/bin/sh
# Runs early in Magisk post-fs-data (~2s into boot, before SurfaceFlinger & bootanim start):
# Lock USB-C port0 to sink-only early so:
# 1. HDMI DisplayPort finishes negotiating BEFORE bootanim starts -> full "Google Pixel TV" boot animation on TV!
# 2. When the wall power socket is switched off, Pixel 8 never enters 5V OTG source mode or holds xhci wakelock.
if [ -e /sys/class/typec/port0/port_type ]; then
    chmod 644 /sys/class/typec/port0/port_type 2>/dev/null
    if [ "$(cat /sys/class/typec/port0/port_type 2>/dev/null)" != "dual source [sink]" ]; then
        echo sink > /sys/class/typec/port0/port_type 2>/dev/null
    fi
fi

# 3. Pre-seed dp_rate=3 (HBR3) and last known/overridden dp_bpc (10 for HDMI 2.1 FRL / 8 for HDMI 2.0 TMDS)
#    early before DisplayPort brings up its first link so boot starts directly at the right bit depth with zero HPD bounce!
echo 3 > /sys/module/exynos_drm/parameters/dp_rate 2>/dev/null
BPC_SEED=""
if [ -f /data/local/tmp/.dp_bpc ]; then
    BPC_SEED="$(cat /data/local/tmp/.dp_bpc 2>/dev/null)"
elif [ -f /data/local/tmp/.last_dp_bpc ]; then
    BPC_SEED="$(cat /data/local/tmp/.last_dp_bpc 2>/dev/null)"
fi
if [ "$BPC_SEED" = "10" ] || [ "$BPC_SEED" = "8" ]; then
    echo "$BPC_SEED" > /sys/module/exynos_drm/parameters/dp_bpc 2>/dev/null
fi

# 4. Pre-seed vendor.display.dp_hdr_gamut early before hwc3/SurfaceFlinger start so ExternalDisplay boots
#    directly into 1:1 NATIVE SDR (deg=0, zero grey lift) + 10-bit DCI-P3 HDR on VL605 from Frame 1!
GAMUT_SEED=""
if [ -f /data/local/tmp/.dp_hdr_gamut ]; then
    GAMUT_SEED="$(cat /data/local/tmp/.dp_hdr_gamut 2>/dev/null)"
elif [ -f /data/local/tmp/.last_dp_hdr_gamut ]; then
    GAMUT_SEED="$(cat /data/local/tmp/.last_dp_hdr_gamut 2>/dev/null)"
fi
if [ -n "$GAMUT_SEED" ]; then
    setprop vendor.display.dp_hdr_gamut "$GAMUT_SEED" 2>/dev/null
fi
