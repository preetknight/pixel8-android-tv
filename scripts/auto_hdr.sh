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
        case "$TARGET" in
            pq)  insmod /data/local/tmp/dp_hdr_pq.ko  2>/dev/null ;;
            hlg) insmod /data/local/tmp/dp_hdr_hlg.ko 2>/dev/null ;;
            sdr) insmod /data/local/tmp/dp_hdr_sdr.ko 2>/dev/null ;;
        esac
        echo "$TARGET" > "$STATE_FILE"
    fi
    rmdir "$LOCK_DIR" 2>/dev/null
}

# 1. Authoritative SurfaceFlinger BT2100_PQ <-> SDR watcher
# Fast 0.1s poll in PQ (instant exit), snappy 0.2s poll in SDR (instant entry)
(
    while true; do
        if is_pq_active; then
            set_state pq
            sleep 0.1
        else
            CUR="$(cat "$STATE_FILE" 2>/dev/null)"
            if [ "$CUR" = "pq" ]; then
                set_state sdr
            fi
            sleep 0.2
        fi
    done
) &
WATCHER_PID=$!
trap 'kill $WATCHER_PID 2>/dev/null; rmdir "$LOCK_DIR" 2>/dev/null; exit 0' EXIT INT TERM

# 2. Logcat watcher for ultra-fast (50ms) PQ lock-on + HLG fallback
logcat -v brief -T 1 CCodecBuffers:D CCodec:D starboard_media:I MediaCodec:D *:S | while IFS= read -r line; do
    case "$line" in
        *"color-transfer = 6"*)
            (
                PQ_HIT=0
                i=0
                while [ "$i" -lt 80 ]; do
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
        *"color-transfer = 3"*|*"hold CodecLooper"*|*"MediaCodec.release"*)
            if ! is_pq_active; then
                set_state sdr
            fi
            ;;
    esac
done
