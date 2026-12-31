#!/system/bin/sh
# Auto-start encrypted Tailscale mesh daemon for anywhere-in-the-world ADB access
TS_DIR="/data/adb/tailscale"
SOCK="$TS_DIR/tailscaled.sock"
STATE="$TS_DIR/tailscaled.state"
LOG="$TS_DIR/tailscaled.log"

while [ "$(getprop sys.boot_completed)" != "1" ]; do
    sleep 1
done
sleep 3

export HOME="$TS_DIR"
export XDG_CACHE_HOME="$TS_DIR/cache"
export SSL_CERT_DIR=/apex/com.android.conscrypt/cacerts
export PATH="/system/bin:/system/xbin:$TS_DIR:$PATH"

# Jump Tailscale outbound fwmark (0x80000) past its Linux 5250 unreachable rule into Android netd tables (11000+)
fix_android_rules() {
    ip -4 rule show | grep -q "^5240:" || ip -4 rule add pref 5240 fwmark 0x80000/0xff0000 goto 11000 2>/dev/null
    ip -6 rule show | grep -q "^5240:" || ip -6 rule add pref 5240 fwmark 0x80000/0xff0000 goto 11000 2>/dev/null
}

# Lock ADB port 5555 so only Tailscale (tailscale0), localhost, and home LAN can reach it
lock_adb_fw() {
    iptables -C INPUT -i tailscale0 -p tcp --dport 5555 -j ACCEPT 2>/dev/null || iptables -I INPUT 1 -i tailscale0 -p tcp --dport 5555 -j ACCEPT
    iptables -C INPUT -i lo -p tcp --dport 5555 -j ACCEPT 2>/dev/null || iptables -I INPUT 2 -i lo -p tcp --dport 5555 -j ACCEPT
    iptables -C INPUT -s 192.168.1.0/24 -p tcp --dport 5555 -j ACCEPT 2>/dev/null || iptables -I INPUT 3 -s 192.168.1.0/24 -p tcp --dport 5555 -j ACCEPT
    iptables -C INPUT -p tcp --dport 5555 -j DROP 2>/dev/null || iptables -I INPUT 4 -p tcp --dport 5555 -j DROP
    ip6tables -C INPUT -i tailscale0 -p tcp --dport 5555 -j ACCEPT 2>/dev/null || ip6tables -I INPUT 1 -i tailscale0 -p tcp --dport 5555 -j ACCEPT
    ip6tables -C INPUT -i lo -p tcp --dport 5555 -j ACCEPT 2>/dev/null || ip6tables -I INPUT 2 -i lo -p tcp --dport 5555 -j ACCEPT
    ip6tables -C INPUT -p tcp --dport 5555 -j DROP 2>/dev/null || ip6tables -I INPUT 3 -p tcp --dport 5555 -j DROP
}

fix_android_rules
[ -s "$STATE" ] && lock_adb_fw

(
    while true; do
        fix_android_rules
        if ! pidof tailscaled >/dev/null 2>&1; then
            rm -f "$SOCK"
            "$TS_DIR/tailscaled" \
                --state="$STATE" \
                --socket="$SOCK" \
                --tun=tailscale0 \
                --no-logs-no-support \
                >>"$LOG" 2>&1 &
            sleep 4
            fix_android_rules
            [ -s "$STATE" ] && lock_adb_fw
        fi
        sleep 15
    done
) >/dev/null 2>&1 &
