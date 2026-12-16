#!/system/bin/sh
STATE_FILE="/data/local/tmp/.hdr_state"
LOCK_DIR="/data/local/tmp/.hdr_lock"
echo "sdr" > "$STATE_FILE"
rmdir "$LOCK_DIR" 2>/dev/null

is_pq_active() {
    dumpsys SurfaceFlinger 2>/dev/null | grep -q "Current color mode: ColorMode::BT2100_PQ"
}

set_state() {
    TARGET="$1"
    n=0
    while ! mkdir "$LOCK_DIR" 2>/dev/null; do
        n=$((n + 1))
        if [ "$n" -gt 20 ]; then
            rmdir "$LOCK_DIR" 2>/dev/null
            n=0
        fi
        sleep 0.02
    done
    CUR="$(cat "$STATE_FILE" 2>/dev/null)"
    if [ "$CUR" != "$TARGET" ]; then
        if [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/hpd 2>/dev/null)" = "1" ] &&            [ "$(cat /sys/devices/platform/110f0000.drmdp/drm-displayport/link_status 2>/dev/null)" = "1" ]; then
            case "$TARGET" in
                pq)  insmod /data/local/tmp/dp_hdr_pq.ko  2>/dev/null ;;
                hlg) insmod /data/local/tmp/dp_hdr_hlg.ko 2>/dev/null ;;
                sdr) insmod /data/local/tmp/dp_hdr_sdr.ko 2>/dev/null ;;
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

# Sync initial state once at startup
if is_pq_active; then
    set_state pq
fi

# 1. Idle-only safety watcher: NEVER calls dumpsys SurfaceFlinger during active HDR playback
(
    while true; do
        CUR="$(cat "$STATE_FILE" 2>/dev/null)"
        if [ "$CUR" != "pq" ]; then
            if is_pq_active; then
                set_state pq
            fi
        fi
        sleep 3
    done
) &
WATCHER_PID=$!
trap 'kill $WATCHER_PID 2>/dev/null; rmdir "$LOCK_DIR" 2>/dev/null; exit 0' EXIT INT TERM

# 2. Pure event-driven logcat watcher: direct hwc-display ColorMode hook
# Note: dp_hdr10 remaps BT2100_PQ (11) -> NATIVE (0) inside libexynosdisplay.so before logging!
# So mode(0) = BT2100_PQ (verify via is_pq_active), while mode(7)=SRGB & mode(9)=DISPLAY_P3 = instant SDR.
logcat -v brief -T 1 hwc-display:D CCodecBuffers:D CCodec:D starboard_media:I MediaCodec:D DisplayPowerController:V MediaSessionStack:I ActivityTaskManager:I *:S | while IFS= read -r line; do
    case "$line" in
        *"[ExternalDisplay] setColorModeWithRenderIntent: mode(11)"*)
            set_state pq &
            ;;
        *"[ExternalDisplay] setColorModeWithRenderIntent: mode(12)"*)
            set_state hlg &
            ;;
        *"[ExternalDisplay] setColorModeWithRenderIntent: mode(0)"*)
            (
                if is_pq_active; then
                    set_state pq
                else
                    set_state sdr
                fi
            ) &
            ;;
        *"[ExternalDisplay] setColorModeWithRenderIntent: mode(7)"*|*"[ExternalDisplay] setColorModeWithRenderIntent: mode(9)"*)
            set_state sdr &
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
