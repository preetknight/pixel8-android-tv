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
