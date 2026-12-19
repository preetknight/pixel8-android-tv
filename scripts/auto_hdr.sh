#!/system/bin/sh
# Prefer ultra-fast native AArch64 daemon (zero forks, direct finit_module, <10ms reaction, symmetric black curtains)
if [ -x /data/local/tmp/auto_hdr ]; then
    exec /data/local/tmp/auto_hdr
fi
STATE_FILE="/data/local/tmp/.hdr_state"
META_FILE="/data/local/tmp/.hdr_meta"
META_SENT_FILE="/data/local/tmp/.hdr_meta_sent"
MUTE_FILE="/data/local/tmp/.hdr_muted"
LOCK_DIR="/data/local/tmp/.hdr_lock"
echo "sdr" > "$STATE_FILE"
rm -f "$META_FILE" "$META_SENT_FILE" "$MUTE_FILE"
rmdir "$LOCK_DIR" 2>/dev/null

is_pq_active() {
    dumpsys SurfaceFlinger 2>/dev/null | grep -q "Current color mode: ColorMode::BT2100_PQ"
}

dp_link_up() {
    [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/hpd 2>/dev/null)" = "1" ] && \
    [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/link_status 2>/dev/null)" = "1" ]
}

acquire_lock() {
    n=0
    while ! mkdir "$LOCK_DIR" 2>/dev/null; do
        n=$((n + 1))
        if [ "$n" -gt 45 ]; then
            rmdir "$LOCK_DIR" 2>/dev/null
            n=0
        fi
        sleep 0.02
    done
}

# Pure-POSIX integer conversion from %7.5f string (e.g. "0.68000", "4000.00000", "0.00010")
# Mode: chroma (x50000), nits (round int), minlum (x10000)
parse_f5() {
    val="${1# }"
    mode="$2"
    case "$val" in
        -*) echo 0; return ;;
    esac
    ip="${val%%.*}"
    if [ "$ip" = "$val" ]; then
        fp="00000"
    else
        fp="${val#*.}"
        while [ "${#fp}" -lt 5 ]; do fp="${fp}0"; done
        while [ "${#fp}" -gt 5 ]; do fp="${fp%?}"; done
    fi
    # Strip leading zeros safely without nested quotes (mksh-safe, avoids octal)
    while [ "${ip#0}" != "$ip" ]; do ip="${ip#0}"; done
    [ -z "$ip" ] && ip=0
    while [ "${fp#0}" != "$fp" ]; do fp="${fp#0}"; done
    [ -z "$fp" ] && fp=0
    case "$mode" in
        chroma)
            res=$(( (ip * 50000) + ((fp + 1) / 2) ))
            ;;
        minlum)
            res=$(( (ip * 10000) + ((fp + 5) / 10) ))
            ;;
        nits)
            if [ "$fp" -ge 50000 ]; then
                res=$(( ip + 1 ))
            else
                res=$ip
            fi
            ;;
    esac
    [ "$res" -lt 0 ] && res=0
    [ "$res" -gt 65535 ] && res=65535
    echo "$res"
}

set_state() {
    TARGET="$1"
    FORCE_META="${2:-0}"
    acquire_lock
    CUR="$(cat "$STATE_FILE" 2>/dev/null)"
    META="$(cat "$META_FILE" 2>/dev/null)"
    SENT="$(cat "$META_SENT_FILE" 2>/dev/null)"
    if [ "$CUR" != "$TARGET" ] || [ -f "$MUTE_FILE" ] || ( [ "$TARGET" = "pq" ] && [ "$FORCE_META" = "1" ] && [ -n "$META" ] && [ "$META" != "$SENT" ] ); then
        if dp_link_up; then
            case "$TARGET" in
                pq)
                    if [ -n "$META" ]; then
                        # shellcheck disable=SC2086
                        insmod /data/local/tmp/dp_hdr_pq.ko $META 2>/dev/null
                        echo "$META" > "$META_SENT_FILE"
                    else
                        insmod /data/local/tmp/dp_hdr_pq.ko 2>/dev/null
                        echo "default" > "$META_SENT_FILE"
                    fi
                    rm -f "$MUTE_FILE"
                    ;;
                hlg)
                    insmod /data/local/tmp/dp_hdr_hlg.ko 2>/dev/null
                    rm -f "$MUTE_FILE"
                    ;;
                sdr)
                    rm -f "$META_FILE" "$META_SENT_FILE"
                    if [ "$CUR" = "pq" ] || [ "$CUR" = "hlg" ] || [ -f "$MUTE_FILE" ]; then
                        # VSYNC-locked pure-OLED-black curtain while TV exits HDR10 -> SDR (zero burned-screen splash!)
                        insmod /data/local/tmp/dp_hdr_sdr.ko mute=1 2>/dev/null
                        sleep 0.28
                        insmod /data/local/tmp/dp_hdr_sdr.ko mute=0 2>/dev/null
                    else
                        insmod /data/local/tmp/dp_hdr_sdr.ko 2>/dev/null
                    fi
                    rm -f "$MUTE_FILE"
                    ;;
            esac
        fi
        # Prevent Mali GPU DVFS from sleeping to 150MHz between 24fps 4K HDR frames (eliminates GPU missed frames!)
        case "$TARGET" in
            pq|hlg) echo 807000 > /sys/devices/platform/1f000000.mali/scaling_min_freq 2>/dev/null ;;
            sdr)    echo 150000 > /sys/devices/platform/1f000000.mali/scaling_min_freq 2>/dev/null ;;
        esac
        echo "$TARGET" > "$STATE_FILE"
    fi
    rmdir "$LOCK_DIR" 2>/dev/null
}

# Per-movie CTA-861.3 metadata accumulators (PerFrameMetadataKey 0..11)
M_RX=0; M_RY=0; M_GX=0; M_GY=0; M_BX=0; M_BY=0; M_WX=0; M_WY=0
M_MAXL=0; M_MINL=0; M_CLL=0; M_FALL=0

emit_hdr_meta() {
    # Validate primaries; fall back to DCI-P3 / D65 if stream reports zeros
    if [ "$M_RX" -gt 0 ] && [ "$M_GY" -gt 0 ] && [ "$M_BX" -gt 0 ] && [ "$M_WX" -gt 0 ]; then
        rx=$M_RX; ry=$M_RY; gx=$M_GX; gy=$M_GY; bx=$M_BX; by=$M_BY; wx=$M_WX; wy=$M_WY
    else
        rx=34000; ry=16000; gx=13250; gy=34500; bx=7500; by=3000; wx=15635; wy=16450
    fi
    # Validate mastering luminance; fall back to 1000 / 0.005 nits if zero
    if [ "$M_MAXL" -gt 0 ]; then
        maxl=$M_MAXL; minl=$M_MINL
    else
        maxl=1000; minl=50
    fi
    cll=$M_CLL
    fall=$M_FALL
    # CTA-861.3 byte order: Gx,Gy | Bx,By | Rx,Ry | Wx,Wy | MaxLum,MinLum | MaxCLL,MaxFALL
    # Format each 16-bit half directly to stay immune to 32-bit signed mksh bit-shift overflow
    printf 'w1=0x%04x%04x w2=0x%04x%04x w3=0x%04x%04x w4=0x%04x%04x w5=0x%04x%04x w6=0x%04x%04x\n' \
        "$gy" "$gx" "$by" "$bx" "$ry" "$rx" "$wy" "$wx" "$minl" "$maxl" "$fall" "$cll" > "$META_FILE"
    CUR="$(cat "$STATE_FILE" 2>/dev/null)"
    if [ "$CUR" = "pq" ]; then
        set_state pq 1 &
    fi
}

# Sync initial state once at startup
if is_pq_active; then
    set_state pq
else
    echo "reset" > "$STATE_FILE"
    set_state sdr
fi

# 1. Idle-only safety & DP hotplug/re-enable self-heal watcher:
#    NEVER calls dumpsys SurfaceFlinger or dmesg during active HDR playback!
#    Automatically re-applies DQE1 + DP 1.4 SDP v1.3 AVI/DRM after TV power off/on,
#    HDMI input switch, cable replug, or Keep4KHDR 1080p->4K mode lock.
(
    PREV_DP="$(dmesg 2>/dev/null | grep 'dp_enable: DP State changed to RUN' | tail -n 1)"
    WAS_DOWN=0
    while true; do
        if ! dp_link_up; then
            WAS_DOWN=1
        else
            CUR="$(cat "$STATE_FILE" 2>/dev/null)"
            REAPPLY=0
            if [ "$WAS_DOWN" = "1" ]; then
                WAS_DOWN=0
                REAPPLY=1
            elif [ "$CUR" != "pq" ]; then
                LAST_DP="$(dmesg 2>/dev/null | grep 'dp_enable: DP State changed to RUN' | tail -n 1)"
                if [ -n "$LAST_DP" ] && [ "$LAST_DP" != "$PREV_DP" ]; then
                    PREV_DP="$LAST_DP"
                    REAPPLY=1
                fi
            fi
            if [ "$REAPPLY" = "1" ]; then
                sleep 1
                if dp_link_up; then
                    echo "reset" > "$STATE_FILE"
                    if is_pq_active; then
                        set_state pq 1
                    else
                        set_state sdr
                    fi
                    PREV_DP="$(dmesg 2>/dev/null | grep 'dp_enable: DP State changed to RUN' | tail -n 1)"
                fi
            elif [ -f "$MUTE_FILE" ] && [ ! -d "$LOCK_DIR" ]; then
                # Safety net: never allow DQE1 black curtain to stay stuck if an event was dropped
                if is_pq_active; then
                    set_state pq
                else
                    set_state sdr
                fi
            elif [ "$CUR" != "pq" ]; then
                if is_pq_active; then
                    set_state pq
                fi
            fi
        fi
        sleep 3
    done
) &
WATCHER_PID=$!
trap 'kill $WATCHER_PID 2>/dev/null; rm -f "$MUTE_FILE"; rmdir "$LOCK_DIR" 2>/dev/null; exit 0' EXIT INT TERM

# 2. Pure event-driven logcat watcher: direct hwc-display ColorMode + PerFrameMetadata hook
# Note: dp_hdr10 remaps BT2100_PQ (11) -> NATIVE (0) inside libexynosdisplay.so before logging!
# So mode(0) = BT2100_PQ (verify via is_pq_active), while mode(7)=SRGB & mode(9)=DISPLAY_P3 = instant SDR.
SDR_PENDING_PID=""
logcat -v brief -T 1 hwc-display:D CCodecBuffers:D CCodec:D starboard_media:I MediaCodec:D DisplayPowerController:V MediaSessionStack:I ActivityTaskManager:I *:S | while IFS= read -r line; do
    case "$line" in
        *"HWC2: setLayerPerFrameMetadata key("*)
            k="${line#*key\(}"; k="${k%%\)*}"
            v="${line#*value\(}"; v="${v%%\)*}"
            case "$k" in
                0)  M_RX="$(parse_f5 "$v" chroma)"; M_CLL=0; M_FALL=0 ;;
                1)  M_RY="$(parse_f5 "$v" chroma)" ;;
                2)  M_GX="$(parse_f5 "$v" chroma)" ;;
                3)  M_GY="$(parse_f5 "$v" chroma)" ;;
                4)  M_BX="$(parse_f5 "$v" chroma)" ;;
                5)  M_BY="$(parse_f5 "$v" chroma)" ;;
                6)  M_WX="$(parse_f5 "$v" chroma)" ;;
                7)  M_WY="$(parse_f5 "$v" chroma)" ;;
                8)  M_MAXL="$(parse_f5 "$v" nits)" ;;
                9)  M_MINL="$(parse_f5 "$v" minlum)"; emit_hdr_meta ;;
                10) M_CLL="$(parse_f5 "$v" nits)" ;;
                11) M_FALL="$(parse_f5 "$v" nits)"; emit_hdr_meta ;;
            esac
            ;;
        *"[ExternalDisplay] setColorModeWithRenderIntent: mode(11)"*)
            if [ -n "$SDR_PENDING_PID" ]; then kill "$SDR_PENDING_PID" 2>/dev/null; SDR_PENDING_PID=""; fi
            set_state pq &
            ;;
        *"[ExternalDisplay] setColorModeWithRenderIntent: mode(12)"*)
            if [ -n "$SDR_PENDING_PID" ]; then kill "$SDR_PENDING_PID" 2>/dev/null; SDR_PENDING_PID=""; fi
            set_state hlg &
            ;;
        *"[ExternalDisplay] setColorModeWithRenderIntent: mode(0)"*)
            if [ -n "$SDR_PENDING_PID" ]; then kill "$SDR_PENDING_PID" 2>/dev/null; SDR_PENDING_PID=""; fi
            (
                if is_pq_active; then
                    set_state pq
                else
                    set_state sdr
                fi
            ) &
            ;;
        *"[ExternalDisplay] setColorModeWithRenderIntent: mode(7)"*|*"[ExternalDisplay] setColorModeWithRenderIntent: mode(9)"*)
            CUR="$(cat "$STATE_FILE" 2>/dev/null)"
            if [ "$CUR" = "pq" ] || [ "$CUR" = "hlg" ]; then
                if [ ! -f "$MUTE_FILE" ] && dp_link_up; then
                    # Drop DQE1 pure-OLED-black curtain IMMEDIATELY (0ms wait!) before SDR UI scans out in HDR10 mode
                    insmod /data/local/tmp/dp_hdr_sdr.ko mute=2 2>/dev/null
                    touch "$MUTE_FILE"
                fi
                if [ -n "$SDR_PENDING_PID" ]; then kill "$SDR_PENDING_PID" 2>/dev/null; fi
                (
                    # Cancelable 25ms check catches brief SurfaceView HDR recreates without breaking PQ InfoFrame
                    sleep 0.025
                    set_state sdr
                ) &
                SDR_PENDING_PID=$!
            fi
            ;;
        *"color-transfer = 6"*|*"changing to: 'manual [ hdr ]'"*)
            (
                PQ_HIT=0
                i=0
                while [ "$i" -lt 60 ]; do
                    if is_pq_active; then
                        set_state pq
                        PQ_HIT=1
                        break
                    fi
                    i=$((i + 1))
                    sleep 0.05
                done
                if [ "$PQ_HIT" = "0" ]; then
                    if dumpsys window 2>/dev/null | grep -q "mCurrentFocus=.*tizentube\.cobalt"; then
                        set_state hlg
                    fi
                fi
            ) &
            ;;
        *"color-transfer = 7"*)
            (
                sleep 0.5
                if is_pq_active; then
                    set_state pq
                else
                    set_state hlg
                fi
            ) &
            ;;
        *"color-transfer = 3"*|*"hold CodecLooper"*|*"MediaCodec.release"*|*"keep callback message for reclaim"*|*"removeSession"*|*"previous reason: 'manual [ hdr ]'"*|*"Displayed com.preetknight.glasstv"*|*"Displayed com.techgenius.tvoslauncher"*)
            CUR="$(cat "$STATE_FILE" 2>/dev/null)"
            if [ "$CUR" != "sdr" ]; then
                (
                    i=0
                    while [ "$i" -lt 25 ]; do
                        if ! is_pq_active; then
                            set_state sdr
                            break
                        fi
                        i=$((i + 1))
                        sleep 0.06
                    done
                ) &
            fi
            ;;
    esac
done
