/*
 * auto_hdr.c - Ultra-fast freestanding AArch64 Auto-HDR10/HLG/SDR Daemon
 * for Rooted Pixel 8 Android TV Box (Tensor G3 / Android 6.1 GKI)
 *
 * Zero shell forks, zero pipe lag, direct Linux finit_module(2) syscalls,
 * single-threaded ppoll() state machine with symmetric VSYNC-locked pure-OLED-black
 * curtains (DQE1 GAMMA_MATRIX k=0, o=0) on both HDR10 entry and exit:
 *   - Pre-emptive exit curtain on MediaSession/MediaCodec teardown (40-80ms BEFORE mode(7)!)
 *   - Symmetric 550ms entry / 650ms exit black curtains (tunable via /data/local/tmp/.hdr_cfg)
 *   - Debounced per-movie CTA-861.3 PerFrameMetadata (zero cll=0/fall=0 DTM flicker!)
 *   - Live /dev/kmsg dp_enable hotplug self-heal + Mali GPU min-freq boost in HDR
 */

typedef unsigned char      u8;
typedef unsigned short     u16;
typedef unsigned int       u32;
typedef unsigned long      u64;
typedef signed short       s16;
typedef signed int         s32;
typedef signed long        s64;

/* Linux AArch64 syscall numbers */
#define SYS_dup3            24
#define SYS_fcntl           25
#define SYS_unlinkat        35
#define SYS_openat          56
#define SYS_close           57
#define SYS_pipe2           59
#define SYS_lseek           62
#define SYS_read            63
#define SYS_write           64
#define SYS_ppoll           73
#define SYS_exit            93
#define SYS_nanosleep       101
#define SYS_clock_gettime   113
#define SYS_kill            129
#define SYS_clone           220
#define SYS_execve          221
#define SYS_wait4           260
#define SYS_finit_module    273

#define AT_FDCWD            (-100)
#define O_RDONLY            0
#define O_WRONLY            1
#define O_CREAT             0100
#define O_TRUNC             01000
#define O_NONBLOCK          04000
#define O_CLOEXEC           02000000
#define F_SETFL             4

#define SEEK_END            2
#define POLLIN              0x0001
#define POLLERR             0x0008
#define POLLHUP             0x0010
#define POLLNVAL            0x0020
#define CLOCK_MONOTONIC     1

#define SIGKILL             9
#define SIGTERM             15
#define SIGCHLD             17
#define WNOHANG             1

struct timespec {
    s64 tv_sec;
    s64 tv_nsec;
};

struct pollfd {
    s32 fd;
    s16 events;
    s16 revents;
};

/* Direct AArch64 syscalls */
static inline s64 sys1(u64 n, u64 a0) {
    register u64 x8 __asm__("x8") = n;
    register u64 x0 __asm__("x0") = a0;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8) : "memory", "cc");
    return (s64)x0;
}

static inline s64 sys2(u64 n, u64 a0, u64 a1) {
    register u64 x8 __asm__("x8") = n;
    register u64 x0 __asm__("x0") = a0;
    register u64 x1 __asm__("x1") = a1;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1) : "memory", "cc");
    return (s64)x0;
}

static inline s64 sys3(u64 n, u64 a0, u64 a1, u64 a2) {
    register u64 x8 __asm__("x8") = n;
    register u64 x0 __asm__("x0") = a0;
    register u64 x1 __asm__("x1") = a1;
    register u64 x2 __asm__("x2") = a2;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2) : "memory", "cc");
    return (s64)x0;
}

static inline s64 sys4(u64 n, u64 a0, u64 a1, u64 a2, u64 a3) {
    register u64 x8 __asm__("x8") = n;
    register u64 x0 __asm__("x0") = a0;
    register u64 x1 __asm__("x1") = a1;
    register u64 x2 __asm__("x2") = a2;
    register u64 x3 __asm__("x3") = a3;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3) : "memory", "cc");
    return (s64)x0;
}

static inline s64 sys5(u64 n, u64 a0, u64 a1, u64 a2, u64 a3, u64 a4) {
    register u64 x8 __asm__("x8") = n;
    register u64 x0 __asm__("x0") = a0;
    register u64 x1 __asm__("x1") = a1;
    register u64 x2 __asm__("x2") = a2;
    register u64 x3 __asm__("x3") = a3;
    register u64 x4 __asm__("x4") = a4;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4) : "memory", "cc");
    return (s64)x0;
}

/* Freestanding memory/string helpers (also satisfies any compiler-generated calls) */
void *memset(void *dst, int c, u64 n) {
    u8 *p = (u8 *)dst;
    while (n--) *p++ = (u8)c;
    return dst;
}

void *memcpy(void *dst, const void *src, u64 n) {
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    while (n--) *d++ = *s++;
    return dst;
}

static u64 str_len(const char *s) {
    u64 n = 0;
    while (s[n]) n++;
    return n;
}

static const char *str_find(const char *hay, const char *needle) {
    if (!needle[0]) return hay;
    for (u64 i = 0; hay[i]; i++) {
        u64 j = 0;
        while (needle[j] && hay[i + j] == needle[j]) j++;
        if (!needle[j]) return hay + i;
    }
    return (const char *)0;
}

static s64 now_ms(void) {
    struct timespec ts;
    ts.tv_sec = 0;
    ts.tv_nsec = 0;
    sys2(SYS_clock_gettime, CLOCK_MONOTONIC, (u64)&ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

static void sleep_ms(s64 ms) {
    if (ms <= 0) return;
    struct timespec ts;
    ts.tv_sec = ms / 1000L;
    ts.tv_nsec = (ms % 1000L) * 1000000L;
    sys2(SYS_nanosleep, (u64)&ts, 0);
}

static s32 read_small_file(const char *path, char *buf, u64 bufsz) {
    s64 fd = sys4(SYS_openat, (u64)AT_FDCWD, (u64)path, O_RDONLY | O_CLOEXEC, 0);
    if (fd < 0) return -1;
    s64 r = sys3(SYS_read, (u64)fd, (u64)buf, bufsz - 1);
    sys1(SYS_close, (u64)fd);
    if (r < 0) return -1;
    buf[r] = '\0';
    return (s32)r;
}

static void write_small_file(const char *path, const char *data) {
    s64 fd = sys4(SYS_openat, (u64)AT_FDCWD, (u64)path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) return;
    u64 len = str_len(data);
    if (len > 0) sys3(SYS_write, (u64)fd, (u64)data, len);
    sys1(SYS_close, (u64)fd);
}

static void write_sysfs(const char *path, const char *data) {
    s64 fd = sys4(SYS_openat, (u64)AT_FDCWD, (u64)path, O_WRONLY | O_CLOEXEC, 0);
    if (fd < 0) return;
    u64 len = str_len(data);
    if (len > 0) sys3(SYS_write, (u64)fd, (u64)data, len);
    sys1(SYS_close, (u64)fd);
}

static int dp_link_up(void) {
    char b1[16], b2[16];
    if (read_small_file("/sys/devices/platform/110f0000.drmdp/drm-displayport/hpd", b1, sizeof(b1)) <= 0)
        return 0;
    if (b1[0] != '1') return 0;
    if (read_small_file("/sys/devices/platform/110f0000.drmdp/drm-displayport/link_status", b2, sizeof(b2)) <= 0)
        return 0;
    return b2[0] == '1';
}

static int boot_splash_active(void) {
    s64 fd = sys4(SYS_openat, (u64)AT_FDCWD, (u64)"/dev/boot_splash_active", O_RDONLY | O_CLOEXEC, 0);
    if (fd >= 0) {
        sys1(SYS_close, (u64)fd);
        return 1;
    }
    return 0;
}

/* Direct kernel module invocation via finit_module(2) — zero fork/exec/linker64 overhead! */
static void run_ko(const char *path, const char *params) {
    if (!dp_link_up() || boot_splash_active()) return;
    s64 fd = sys4(SYS_openat, (u64)AT_FDCWD, (u64)path, O_RDONLY | O_CLOEXEC, 0);
    if (fd < 0) return;
    sys3(SYS_finit_module, (u64)fd, (u64)(params ? params : ""), 0);
    sys1(SYS_close, (u64)fd);
}

/* Environment for execve(2) */
static char *const g_envp[] = {
    "PATH=/system/bin:/vendor/bin",
    (char *)0
};

/* State definitions */
enum hdr_state {
    ST_UNKNOWN = 0,
    ST_SDR     = 1,
    ST_PQ      = 2,
    ST_HLG     = 3,
};

static int get_sf_hdr_mode(void) {
    char *argv[] = { "/system/bin/dumpsys", "SurfaceFlinger", (char *)0 };
    s32 pfd[2] = { -1, -1 };
    if (sys2(SYS_pipe2, (u64)pfd, O_CLOEXEC) < 0) return ST_SDR;

    s64 pid = sys5(SYS_clone, SIGCHLD, 0, 0, 0, 0);
    if (pid == 0) {
        sys3(SYS_dup3, (u64)pfd[1], 1, 0);
        sys1(SYS_close, (u64)pfd[0]);
        sys1(SYS_close, (u64)pfd[1]);
        s64 dn = sys4(SYS_openat, (u64)AT_FDCWD, (u64)"/dev/null", O_WRONLY, 0);
        if (dn >= 0) {
            sys3(SYS_dup3, (u64)dn, 2, 0);
            sys1(SYS_close, (u64)dn);
        }
        sys3(SYS_execve, (u64)argv[0], (u64)argv, (u64)g_envp);
        sys1(SYS_exit, 127);
    }

    sys1(SYS_close, (u64)pfd[1]);
    if (pid < 0) {
        sys1(SYS_close, (u64)pfd[0]);
        return ST_SDR;
    }

    char buf[4096];
    u64 keep = 0;
    const u64 overlap = 64;
    int mode = ST_SDR;
    while (1) {
        s64 r = sys3(SYS_read, (u64)pfd[0], (u64)(buf + keep), sizeof(buf) - 1 - keep);
        if (r <= 0) break;
        u64 total = keep + (u64)r;
        buf[total] = '\0';
        if (str_find(buf, "Current color mode: ColorMode::BT2100_PQ")) {
            mode = ST_PQ;
            break;
        }
        if (str_find(buf, "Current color mode: ColorMode::BT2100_HLG")) {
            mode = ST_HLG;
            break;
        }
        if (total > overlap) {
            keep = overlap;
            memcpy(buf, buf + total - keep, keep);
        } else {
            keep = total;
        }
    }
    sys1(SYS_close, (u64)pfd[0]);
    if (mode != ST_SDR) sys2(SYS_kill, (u64)pid, SIGKILL);
    s32 status = 0;
    sys4(SYS_wait4, (u64)pid, (u64)&status, 0, 0);
    return mode;
}

/* Spawn logcat child returning non-blocking stdout fd (child write end stays blocking!) */
static s32 spawn_logcat(s64 *out_pid) {
    s32 pfd[2] = { -1, -1 };
    if (sys2(SYS_pipe2, (u64)pfd, O_CLOEXEC) < 0) return -1;

    s64 pid = sys5(SYS_clone, SIGCHLD, 0, 0, 0, 0);
    if (pid == 0) {
        sys3(SYS_dup3, (u64)pfd[1], 1, 0);
        sys1(SYS_close, (u64)pfd[0]);
        sys1(SYS_close, (u64)pfd[1]);
        s64 dn = sys4(SYS_openat, (u64)AT_FDCWD, (u64)"/dev/null", O_WRONLY, 0);
        if (dn >= 0) {
            sys3(SYS_dup3, (u64)dn, 2, 0);
            sys1(SYS_close, (u64)dn);
        }
        char *argv[] = {
            "/system/bin/logcat",
            "-v", "brief",
            "-T", "1",
            "hwc-display:D",
            "MediaSessionStack:I",
            "MediaCodec:D",
            "CCodec:D",
            "CCodecBuffers:D",
            "starboard_media:I",
            "ActivityTaskManager:I",
            "SpaLogMetricsProvider:D",
            "*:S",
            (char *)0
        };
        sys3(SYS_execve, (u64)argv[0], (u64)argv, (u64)g_envp);
        sys1(SYS_exit, 127);
    }

    sys1(SYS_close, (u64)pfd[1]);
    if (pid < 0) {
        sys1(SYS_close, (u64)pfd[0]);
        return -1;
    }
    sys3(SYS_fcntl, (u64)pfd[0], F_SETFL, O_NONBLOCK);
    *out_pid = pid;
    return pfd[0];
}

/* Parse decimal uint from string */
static u32 parse_u32(const char *s) {
    u32 v = 0;
    while (*s == ' ' || *s == '\t') s++;
    while (*s >= '0' && *s <= '9') {
        v = v * 10U + (u32)(*s - '0');
        s++;
    }
    return v;
}

/* Parse "%7.5f" PerFrameMetadata float string into CTA-861.3 16-bit integer
 * mode: 0=chroma (x50000), 1=nits (round), 2=minlum (x10000)
 */
static u32 parse_f5(const char *s, int mode) {
    while (*s == ' ') s++;
    if (*s == '-') return 0;
    u64 ip = 0;
    while (*s >= '0' && *s <= '9') {
        ip = ip * 10UL + (u64)(*s - '0');
        s++;
    }
    u64 fp = 0;
    if (*s == '.') {
        s++;
        int digits = 0;
        while (*s >= '0' && *s <= '9') {
            if (digits < 5) {
                fp = fp * 10UL + (u64)(*s - '0');
                digits++;
            }
            s++;
        }
        while (digits < 5) {
            fp *= 10UL;
            digits++;
        }
    }
    u64 res = 0;
    if (mode == 0) {
        res = ip * 50000UL + (fp + 1UL) / 2UL;
    } else if (mode == 2) {
        res = ip * 10000UL + (fp + 5UL) / 10UL;
    } else {
        res = ip + (fp >= 50000UL ? 1UL : 0UL);
    }
    if (res > 65535UL) res = 65535UL;
    return (u32)res;
}

static void fmt_hex8(char *dst, u32 val) {
    static const char hex[] = "0123456789abcdef";
    for (int i = 7; i >= 0; i--) {
        dst[i] = hex[val & 0xFU];
        val >>= 4;
    }
}

enum curtain_state {
    CURT_NONE     = 0,
    CURT_PRE_EXIT = 1, /* mute=2 armed early on removeSession/MediaCodec release; awaiting mode(7) */
    CURT_DEB_SDR  = 2, /* mute=2 armed on mode(7); 35ms cancelable debounce for RecriaHdr */
    CURT_TO_SDR   = 3, /* mute=1 (EOTF=0) sent; holding pure black until TV settles in SDR */
    CURT_TO_PQ    = 4, /* mute=1 (EOTF=2) sent; holding pure black until TV settles in HDR10 */
    CURT_TO_HLG   = 5, /* mute=1 (EOTF=3) sent; holding pure black until TV settles in HLG */
    CURT_PRE_PQ   = 6, /* dp_hdr_pq mute=1 ALREADY sent at CCodecBuffers; TV switches in parallel while awaiting mode(11) */
    CURT_PRE_HLG  = 7, /* dp_hdr_hlg mute=1 ALREADY sent at CCodecBuffers; TV switches in parallel while awaiting mode(12) */
};

/* Global zero-initialized state (.bss) */
static int g_state;
static int g_curt;
static s64 g_curt_due_ms;
static s64 g_hdr_enter_until_ms;
static int g_edid_hdr_mask; /* bit 0 = HDR10 PQ, bit 1 = HLG, 0 = SDR-only TV */
static int g_edid_frl_rate; /* CTA-861 HF-VSDB Max_FRL_Rate (0 = HDMI 2.0 TMDS, >0 = HDMI 2.1 FRL) */
static int g_cable_frl;     /* 1 = DP 1.4a FEC/DSC cable (HDMI 2.1 FRL), 0 = HDMI 2.0 TMDS cable */
static u32 g_last_fec_sup;
static u32 g_last_fec_nosup;

static s64 g_enter_ms;
static s64 g_exit_ms;

/* Accumulated PerFrameMetadata */
static u32 g_m_rx, g_m_ry, g_m_gx, g_m_gy, g_m_bx, g_m_by, g_m_wx, g_m_wy;
static u32 g_m_maxl, g_m_minl, g_m_cll, g_m_fall;
static u32 g_s_cll, g_s_fall;
static int g_burst_has_cll;
static int g_has_meta;
static int g_meta_dirty;
static s64 g_meta_due_ms;

static u32 g_last_w[6];
static int g_last_w_valid;

/* Probes & hotplug recovery */
static int g_hdr_probe_left;
static s64 g_hdr_probe_due_ms;
static int g_hlg_probe_pending;
static s64 g_hlg_probe_due_ms;
static int g_was_down;
static s64 g_hotplug_due_ms;
static s64 g_idle_check_ms;
static s64 g_spa_focus_due_ms;
static int g_in_ccodec_out_fmt;

static char g_log_buf[8192];
static u64 g_log_len;

static void load_cfg(void) {
    g_enter_ms = 350;
    g_exit_ms  = 500;
    char buf[256];
    if (read_small_file("/data/local/tmp/.hdr_cfg", buf, sizeof(buf)) <= 0) return;
    const char *p = str_find(buf, "enter_ms=");
    if (p) {
        u32 v = parse_u32(p + 9);
        if (v <= 2000U) g_enter_ms = (s64)v;
    }
    p = str_find(buf, "exit_ms=");
    if (p) {
        u32 v = parse_u32(p + 8);
        if (v <= 2000U) g_exit_ms = (s64)v;
    }
}

static void set_mali_min_freq(int hdr) {
    write_sysfs("/sys/devices/platform/1f000000.mali/scaling_min_freq", hdr ? "807000" : "150000");
}

static void set_state_file(int st) {
    g_state = st;
    if (st == ST_PQ) {
        write_small_file("/data/local/tmp/.hdr_state", "pq\n");
        set_mali_min_freq(1);
    } else if (st == ST_HLG) {
        write_small_file("/data/local/tmp/.hdr_state", "hlg\n");
        set_mali_min_freq(1);
    } else {
        write_small_file("/data/local/tmp/.hdr_state", "sdr\n");
        set_mali_min_freq(0);
    }
}

static void build_pq_words(u32 w[6]) {
    u32 rx, ry, gx, gy, bx, by, wx, wy, maxl, minl, cll, fall;
    if (g_has_meta && g_m_rx > 0 && g_m_gy > 0 && g_m_bx > 0 && g_m_wx > 0) {
        rx = g_m_rx; ry = g_m_ry; gx = g_m_gx; gy = g_m_gy;
        bx = g_m_bx; by = g_m_by; wx = g_m_wx; wy = g_m_wy;
    } else {
        rx = 34000; ry = 16000; gx = 13250; gy = 34500;
        bx = 7500;  by = 3000;  wx = 15635; wy = 16450;
    }
    if (g_has_meta && g_m_maxl > 0) {
        maxl = g_m_maxl; minl = g_m_minl;
    } else {
        maxl = 1000; minl = 50;
    }
    cll  = g_has_meta ? g_m_cll  : 1000;
    fall = g_has_meta ? g_m_fall : 400;

    w[0] = (gy << 16) | gx;
    w[1] = (by << 16) | bx;
    w[2] = (ry << 16) | rx;
    w[3] = (wy << 16) | wx;
    w[4] = (minl << 16) | maxl;
    w[5] = (fall << 16) | cll;
}

static void apply_pq(u32 mute_val, u32 fade_val) {
    u32 w[6];
    build_pq_words(w);
    char params[176];
    /* "mute=X fade=Y w1=0xXXXXXXXX ... w6=0xXXXXXXXX" */
    char *p = params;
    memcpy(p, "mute=", 5); p += 5;
    *p++ = (char)('0' + (mute_val & 3U));
    memcpy(p, " fade=", 6); p += 6;
    *p++ = (char)('0' + (fade_val & 1U));
    for (int i = 0; i < 6; i++) {
        *p++ = ' ';
        *p++ = 'w';
        *p++ = (char)('1' + i);
        *p++ = '=';
        *p++ = '0';
        *p++ = 'x';
        fmt_hex8(p, w[i]);
        p += 8;
    }
    *p = '\0';
    run_ko("/data/local/tmp/dp_hdr_pq.ko", params);
    for (int i = 0; i < 6; i++) g_last_w[i] = w[i];
    g_last_w_valid = 1;
}

static void apply_hlg(u32 mute_val, u32 fade_val) {
    char params[24];
    memcpy(params, "mute=", 5);
    params[5] = (char)('0' + (mute_val & 3U));
    memcpy(params + 6, " fade=", 6);
    params[12] = (char)('0' + (fade_val & 1U));
    params[13] = '\0';
    run_ko("/data/local/tmp/dp_hdr_hlg.ko", params);
}

static void apply_sdr(u32 mute_val, u32 fade_val) {
    char params[24];
    memcpy(params, "mute=", 5);
    params[5] = (char)('0' + (mute_val & 3U));
    memcpy(params + 6, " fade=", 6);
    params[12] = (char)('0' + (fade_val & 1U));
    params[13] = '\0';
    run_ko("/data/local/tmp/dp_hdr_sdr.ko", params);
}

static void reset_meta(void) {
    g_m_rx = g_m_ry = g_m_gx = g_m_gy = g_m_bx = g_m_by = g_m_wx = g_m_wy = 0;
    g_m_maxl = g_m_minl = g_m_cll = g_m_fall = 0;
    g_s_cll = g_s_fall = 0;
    g_burst_has_cll = 0;
    g_has_meta = 0;
    g_meta_dirty = 0;
    g_meta_due_ms = 0;
    g_last_w_valid = 0;
}

/* Parse connected TV's real CTA-861.3 HDR Static Metadata + HDMI Forum VSDB (C4-5D-D8) Max_FRL_Rate.
 * Returns -1 if EDID unreadable (<128 bytes), else HDR bitmask:
 *   bit 0 (1) = HDR10 PQ (EOTF bit 2)
 *   bit 1 (2) = HLG      (EOTF bit 3)
 *   0         = SDR-only TV (e.g. normal 1080p Full HD TV -> automatic HDR->SDR tone-mapping!)
 * Sets *out_frl_rate to Max_FRL_Rate (0..6; >0 = HDMI 2.1 FRL TV like LG OLED G5).
 */
static int read_edid_caps(int *out_frl_rate) {
    if (out_frl_rate) *out_frl_rate = 0;
    u8 edid[512];
    s64 fd = sys4(SYS_openat, (u64)AT_FDCWD, (u64)"/sys/class/drm/card0-DP-1/edid", O_RDONLY | O_CLOEXEC, 0);
    if (fd < 0) return -1;
    s64 n = sys3(SYS_read, (u64)fd, (u64)edid, sizeof(edid));
    sys1(SYS_close, (u64)fd);
    if (n < 128) return -1;

    int mask = 0;
    int frl = 0;
    s64 blocks = n / 128;
    for (s64 blk = 1; blk < blocks; blk++) {
        const u8 *b = edid + blk * 128;
        if (b[0] != 0x02U) continue; /* CTA-861 Extension Block */
        u32 dtd_off = b[2];
        if (dtd_off < 4U || dtd_off > 127U) dtd_off = 127U;
        u32 pos = 4U;
        while (pos < dtd_off) {
            u32 hdr = b[pos];
            u32 tag = (hdr >> 5) & 7U;
            u32 len = hdr & 0x1FU;
            if (pos + 1U + len > dtd_off) break;
            if (tag == 7U && len >= 3U && b[pos + 1U] == 0x06U) {
                u32 eotf = b[pos + 2U];
                if (eotf & 0x04U) mask |= 1; /* SMPTE ST 2084 (HDR10 PQ) */
                if (eotf & 0x08U) mask |= 2; /* Hybrid Log-Gamma (HLG) */
            } else if (tag == 3U && len >= 7U &&
                       b[pos + 1U] == 0xD8U && b[pos + 2U] == 0x5DU && b[pos + 3U] == 0xC4U) {
                int r = (int)((b[pos + 7U] >> 4) & 0x0FU);
                if (r > frl) frl = r;
            }
            pos += 1U + len;
        }
    }
    if (out_frl_rate) *out_frl_rate = frl;
    return mask;
}

static u32 read_sysfs_u32(const char *path) {
    char buf[32];
    if (read_small_file(path, buf, sizeof(buf)) <= 0) return 0;
    return parse_u32(buf);
}

/* Decide optimal DP bit depth: 10 for HDMI 2.1 FRL (EDID Max_FRL_Rate >= 3 => 24+ Gbps), 8 for HDMI 2.0 TMDS.
 * HDMI 2.0 bridges (e.g. Anker A87E0) always strip HF-VSDB Max_FRL_Rate to 0; HDMI 2.1 bridges (CS5563/VMM7100)
 * pass through Max_FRL_Rate >= 3 (e.g. 6 on LG G5). Never rely on fec_dsc_supported because CS5563 reports DSC(0)
 * to non-Apple hosts. Honors explicit user override in /data/local/tmp/.dp_bpc ("8" or "10").
 */
static int compute_target_bpc(int frl_rate, int is_boot_probe) {
    (void)is_boot_probe;
    char ov[16];
    if (read_small_file("/data/local/tmp/.dp_bpc", ov, sizeof(ov)) > 0) {
        u32 v = parse_u32(ov);
        if (v == 8U || v == 10U) return (int)v;
    }
    return (frl_rate >= 3) ? 10 : 8;
}

static int apply_dp_bpc(int target_bpc) {
    u32 cur = read_sysfs_u32("/sys/module/exynos_drm/parameters/dp_bpc");
    const char *s = (target_bpc == 10) ? "10" : "8";
    write_sysfs("/sys/module/exynos_drm/parameters/dp_bpc", s);
    write_small_file("/data/local/tmp/.last_dp_bpc", (target_bpc == 10) ? "10\n" : "8\n");
    return (cur != (u32)target_bpc);
}

static void run_cmd_wait(char *const argv[], char *const envp[]) {
    s64 pid = sys5(SYS_clone, SIGCHLD, 0, 0, 0, 0);
    if (pid == 0) {
        s64 dn = sys4(SYS_openat, (u64)AT_FDCWD, (u64)"/dev/null", O_WRONLY, 0);
        if (dn >= 0) {
            sys3(SYS_dup3, (u64)dn, 1, 0);
            sys3(SYS_dup3, (u64)dn, 2, 0);
            sys1(SYS_close, (u64)dn);
        }
        sys3(SYS_execve, (u64)argv[0], (u64)argv, (u64)envp);
        sys1(SYS_exit, 127);
    }
    if (pid > 0) {
        s32 st = 0;
        sys4(SYS_wait4, (u64)pid, (u64)&st, 0, 0);
    }
}

static void set_dp_hdr_mask_prop(int mask) {
    char val[2];
    val[0] = (char)('0' + (mask & 3));
    val[1] = '\0';
    char *argv[] = { "/system/bin/setprop", "vendor.display.dp_hdr_mask", val, (char *)0 };
    run_cmd_wait(argv, g_envp);
}

static void run_set4k_reconfig(void) {
    char *argv[] = { "/system/bin/app_process", "/system/bin", "Set4KHDR", (char *)0 };
    char *envp[] = {
        "PATH=/system/bin:/vendor/bin",
        "BOOTCLASSPATH=/apex/com.android.art/javalib/core-oj.jar:/apex/com.android.art/javalib/core-libart.jar:/apex/com.android.art/javalib/okhttp.jar:/apex/com.android.art/javalib/bouncycastle.jar:/apex/com.android.art/javalib/apache-xml.jar:/system/framework/framework.jar:/system/framework/framework-graphics.jar:/system/framework/framework-location.jar:/system/framework/ext.jar:/system/framework/telephony-common.jar:/system/framework/voip-common.jar:/system/framework/ims-common.jar:/system/framework/services.jar:/data/local/tmp/set_4k_hdr.dex",
        "LD_LIBRARY_PATH=/system/lib64:/apex/com.android.adbd/lib64",
        (char *)0
    };
    run_cmd_wait(argv, envp);
}

static int is_typec_dp_alt(void) {
    s64 fd = sys4(SYS_openat, (u64)AT_FDCWD,
                  (u64)"/sys/bus/typec/drivers/typec_displayport/port0-partner.0/uevent",
                  O_RDONLY | O_CLOEXEC, 0);
    if (fd >= 0) {
        sys1(SYS_close, (u64)fd);
        return 1;
    }
    return 0;
}

static void sync_edid_hdr_mask(int allow_hotplug_bounce) {
    int frl = 0;
    int m = read_edid_caps(&frl);
    if (m < 0) return;
    int prev = g_edid_hdr_mask;
    g_edid_hdr_mask = m;
    g_edid_frl_rate = frl;
    set_dp_hdr_mask_prop(m);

    int target_bpc = compute_target_bpc(frl, !allow_hotplug_bounce);
    int bpc_changed = apply_dp_bpc(target_bpc);
    int mask_changed = (prev >= 0 && m != prev);

    /* Skip raw soft HPD bounce on VIA VL605 (port0-partner.0 + 10-bit) when only bpc changed:
     * play_splash.sh / 4k_hdr_dp.sh handle VL605 10-bit lock via clean PD Alt Mode reset + --bounce-10b,
     * whereas an unmuted soft HPD toggle can trigger an EQ-fallback cascade on VL605.
     */
    if (allow_hotplug_bounce && (mask_changed || (bpc_changed && !(target_bpc == 10 && is_typec_dp_alt())))) {
        apply_sdr(2, 0);
        write_sysfs("/sys/devices/platform/110f0000.drmdp/drm-displayport/hpd", "0");
        sleep_ms(700);
        write_sysfs("/sys/devices/platform/110f0000.drmdp/drm-displayport/hpd", "1");
        sleep_ms(2200);
        run_set4k_reconfig();
        apply_sdr(0, 0);
        set_state_file(ST_SDR);
        g_curt = CURT_NONE;
        g_curt_due_ms = 0;
    }
}

/* Transition helpers */
static void start_to_pq(s64 now) {
    if (!(g_edid_hdr_mask & 1)) return;
    load_cfg();
    g_hdr_probe_left = 0;
    g_hlg_probe_pending = 0;

    if (g_state == ST_PQ && g_curt == CURT_NONE) {
        return;
    }
    /* Canceling a brief RecriaHdr / false pre-exit, OR completing parallel pre-enter PQ while TV is ALREADY in HDR10 */
    if (g_state == ST_PQ && (g_curt == CURT_PRE_EXIT || g_curt == CURT_DEB_SDR || g_curt == CURT_PRE_PQ)) {
        if (now < g_hdr_enter_until_ms) {
            /* Still inside initial SDR->PQ startup curtain: wait ONLY remaining ms until TV finishes settling */
            g_curt = CURT_TO_PQ;
            g_curt_due_ms = g_hdr_enter_until_ms;
        } else {
            /* TV ALREADY finished HDR10 switch during ExoPlayer buffering -> reveal IMMEDIATELY (0ms extra wait!) */
            apply_pq(0, 1);
            g_curt = CURT_NONE;
            g_curt_due_ms = 0;
        }
        return;
    }

    if (g_enter_ms > 0) {
        apply_pq(1, 0);
        set_state_file(ST_PQ);
        g_curt = CURT_TO_PQ;
        g_curt_due_ms = now + g_enter_ms;
        g_hdr_enter_until_ms = g_curt_due_ms;
    } else {
        apply_pq(0, 0);
        set_state_file(ST_PQ);
        g_curt = CURT_NONE;
        g_curt_due_ms = 0;
    }
}

static void start_to_hlg(s64 now) {
    if (!(g_edid_hdr_mask & 2)) return;
    load_cfg();
    g_hdr_probe_left = 0;
    g_hlg_probe_pending = 0;

    if (g_state == ST_HLG && g_curt == CURT_NONE) return;
    if (g_state == ST_HLG && (g_curt == CURT_PRE_EXIT || g_curt == CURT_DEB_SDR || g_curt == CURT_PRE_HLG)) {
        if (now < g_hdr_enter_until_ms) {
            g_curt = CURT_TO_HLG;
            g_curt_due_ms = g_hdr_enter_until_ms;
        } else {
            apply_hlg(0, 1);
            g_curt = CURT_NONE;
            g_curt_due_ms = 0;
        }
        return;
    }
    if (g_enter_ms > 0) {
        apply_hlg(1, 0);
        set_state_file(ST_HLG);
        g_curt = CURT_TO_HLG;
        g_curt_due_ms = now + g_enter_ms;
        g_hdr_enter_until_ms = g_curt_due_ms;
    } else {
        apply_hlg(0, 0);
        set_state_file(ST_HLG);
        g_curt = CURT_NONE;
        g_curt_due_ms = 0;
    }
}

static void commit_to_sdr(s64 now, int with_curtain) {
    load_cfg();
    reset_meta();
    g_hdr_probe_left = 0;
    g_hlg_probe_pending = 0;

    if (with_curtain && g_exit_ms > 0) {
        apply_sdr(1, 0);
        set_state_file(ST_SDR);
        g_curt = CURT_TO_SDR;
        g_curt_due_ms = now + g_exit_ms;
    } else {
        apply_sdr(0, 0);
        set_state_file(ST_SDR);
        g_curt = CURT_NONE;
        g_curt_due_ms = 0;
    }
}

/* mode(0) is logged for BOTH BT2100_PQ (11) and BT2100_HLG (12) because libexynosdisplay remaps both -> NATIVE (0).
 * Smoothly fade out to pure OLED black when entering from SDR, query SurfaceFlinger once behind black,
 * and dispatch the exact matching HDR10 PQ (EOTF=2) or HLG (EOTF=3) module with zero false packets!
 */
static void on_mode_native(s64 now) {
    if (g_edid_hdr_mask == 0) {
        /* SDR-only TV connected: never enter HDR InfoFrame mode */
        if (g_state != ST_SDR || g_curt != CURT_NONE) commit_to_sdr(now_ms(), 0);
        return;
    }
    load_cfg();
    int pre_muted = (g_curt == CURT_PRE_PQ || g_curt == CURT_PRE_HLG);
    if (!pre_muted && (g_state == ST_SDR || g_curt == CURT_TO_SDR) && g_enter_ms > 0) {
        apply_sdr(2, 1);
        pre_muted = 1;
    }
    int sf = get_sf_hdr_mode();
    if (sf == ST_SDR && pre_muted) {
        sleep_ms(35);
        sf = get_sf_hdr_mode();
    }
    s64 t = now_ms();
    if (sf == ST_PQ) {
        start_to_pq(t);
    } else if (sf == ST_HLG) {
        start_to_hlg(t);
    } else {
        if (pre_muted || g_state != ST_SDR || g_curt != CURT_NONE) {
            if (g_state == ST_SDR && pre_muted) {
                apply_sdr(0, 1);
                g_curt = CURT_NONE;
                g_curt_due_ms = 0;
            } else {
                commit_to_sdr(t, g_state != ST_SDR);
            }
        }
    }
    (void)now;
}

static void arm_pre_enter(s64 now, int target_st) {
    (void)now;
    if (g_state != ST_SDR || g_curt != CURT_NONE) return;
    load_cfg();
    if (g_enter_ms <= 0) return;
    if (target_st == ST_PQ && (g_edid_hdr_mask & 1)) {
        /* 1. Latch 0-nit pure black FIRST while still in SDR (zero 1-frame PQ-clipped splash!)
         * 2. Wait 1 VSYNC (20ms), then send HDR10 PQ InfoFrame IN PARALLEL with buffering -> 0ms extra wait! */
        apply_sdr(2, 0);
        sleep_ms(20);
        apply_pq(1, 0);
        set_state_file(ST_PQ);
        s64 t = now_ms();
        g_hdr_enter_until_ms = t + g_enter_ms;
        g_curt = CURT_PRE_PQ;
        g_curt_due_ms = t + 1800;
    } else if (target_st == ST_HLG && (g_edid_hdr_mask & 2)) {
        apply_sdr(2, 0);
        sleep_ms(20);
        apply_hlg(1, 0);
        set_state_file(ST_HLG);
        s64 t = now_ms();
        g_hdr_enter_until_ms = t + g_enter_ms;
        g_curt = CURT_PRE_HLG;
        g_curt_due_ms = t + 1800;
    }
}

static void arm_pre_exit(s64 now) {
    (void)now;
    if (g_state != ST_PQ && g_state != ST_HLG) return;
    if (g_curt != CURT_NONE) return;
    load_cfg();
    if (g_exit_ms > 0) {
        apply_sdr(2, 1); /* Crisp 4-frame (~50ms) 60fps fade-out to pure OLED black before mode(7) arrives! */
        g_curt = CURT_PRE_EXIT;
        /* Heavy 4K remux teardowns can take 300-450ms between removeSession and mode(7); wait 650ms after fade-out! */
        g_curt_due_ms = now_ms() + 650;
    }
}

static void on_mode_sdr(s64 now) {
    (void)now;
    if (g_state == ST_SDR && g_curt == CURT_NONE) return;

    if (g_curt == CURT_PRE_PQ || g_curt == CURT_PRE_HLG) {
        commit_to_sdr(now_ms(), 1);
        return;
    }

    if (g_curt == CURT_PRE_EXIT) {
        /* Pre-exit black curtain is ALREADY down! Immediately send EOTF=0 behind black! */
        commit_to_sdr(now_ms(), 1);
        return;
    }
    if (g_curt == CURT_TO_SDR) {
        return;
    }
    if (g_curt == CURT_TO_PQ || g_curt == CURT_TO_HLG) {
        /* Still black during startup; wait 45ms to distinguish RecriaHdr glitch from real abort */
        g_curt = CURT_DEB_SDR;
        g_curt_due_ms = now_ms() + 45;
        return;
    }
    if (g_curt == CURT_DEB_SDR) {
        return;
    }
    /* Direct exit without prior removeSession: instant mute=2 (no fade-out delay so burned SDR UI never flashes!) */
    load_cfg();
    if (g_exit_ms > 0) {
        apply_sdr(2, 0);
        g_curt = CURT_DEB_SDR;
        g_curt_due_ms = now_ms() + 35;
    } else {
        commit_to_sdr(now_ms(), 0);
    }
}

static void handle_per_frame_meta(const char *line, s64 now) {
    const char *kp = str_find(line, "key(");
    const char *vp = str_find(line, "value(");
    if (!kp || !vp) return;
    u32 k = parse_u32(kp + 4);
    const char *v = vp + 6;

    switch (k) {
        case 0:
            g_m_rx = parse_f5(v, 0);
            g_s_cll = 0;
            g_s_fall = 0;
            g_burst_has_cll = 0;
            break;
        case 1: g_m_ry = parse_f5(v, 0); break;
        case 2: g_m_gx = parse_f5(v, 0); break;
        case 3: g_m_gy = parse_f5(v, 0); break;
        case 4: g_m_bx = parse_f5(v, 0); break;
        case 5: g_m_by = parse_f5(v, 0); break;
        case 6: g_m_wx = parse_f5(v, 0); break;
        case 7: g_m_wy = parse_f5(v, 0); break;
        case 8: g_m_maxl = parse_f5(v, 1); break;
        case 9:
            g_m_minl = parse_f5(v, 2);
            g_has_meta = 1;
            /* Never fire immediately on key(9)! Wait 120ms so key(10)/key(11) arrive in the same burst! */
            g_meta_dirty = 1;
            g_meta_due_ms = now + 120;
            break;
        case 10:
            g_s_cll = parse_f5(v, 1);
            g_burst_has_cll = 1;
            break;
        case 11:
            g_s_fall = parse_f5(v, 1);
            g_burst_has_cll = 1;
            g_m_cll = g_s_cll;
            g_m_fall = g_s_fall;
            g_has_meta = 1;
            g_meta_dirty = 1;
            g_meta_due_ms = now + 120;
            break;
        default:
            break;
    }
}

static void process_log_line(const char *line, s64 now) {
    if (str_find(line, "CCodecBuffers")) {
        if (str_find(line, "output format changed")) {
            g_in_ccodec_out_fmt = 1;
        } else if (g_in_ccodec_out_fmt) {
            if (str_find(line, "color-transfer = 6")) {
                g_in_ccodec_out_fmt = 0;
                if (g_edid_hdr_mask & 1) arm_pre_enter(now, ST_PQ);
            } else if (str_find(line, "color-transfer = 7")) {
                g_in_ccodec_out_fmt = 0;
                if (g_edid_hdr_mask & 2) arm_pre_enter(now, ST_HLG);
            } else if (str_find(line, "): }")) {
                g_in_ccodec_out_fmt = 0;
            }
        }
        return;
    }

    if (str_find(line, "HWC2: setLayerPerFrameMetadata key(")) {
        handle_per_frame_meta(line, now);
        return;
    }

    if (str_find(line, "[ExternalDisplay] setColorModeWithRenderIntent: mode(")) {
        if (str_find(line, "mode(11)")) {
            start_to_pq(now);
        } else if (str_find(line, "mode(12)")) {
            start_to_hlg(now);
        } else if (str_find(line, "mode(0)")) {
            on_mode_native(now);
        } else if (str_find(line, "mode(7)") || str_find(line, "mode(9)")) {
            on_mode_sdr(now);
        }
        return;
    }

    /* Early HDR exit warning (fires 60-85ms BEFORE SurfaceFlinger switches to mode(7)!) */
    if (str_find(line, "removeSession") ||
        str_find(line, "previous reason: 'manual [ hdr ]'")) {
        if (g_curt == CURT_PRE_PQ || g_curt == CURT_PRE_HLG) {
            commit_to_sdr(now_ms(), 1);
        } else {
            arm_pre_exit(now);
        }
        return;
    }

    /* Jetpack Compose Settings (SpaActivity: App Info, All Apps, Special App Access) traps initial
     * D-Pad focus in TopAppBar (DPAD_DOWN cannot escape). Mark /dev/in_spa_settings so tv_mouse maps
     * D-Pad Up/Down to Shift+Tab/Tab while on SpaActivity, and send 3 spaced TABs after layout settles. */
    if (str_find(line, "SpaLogMetricsProvider")) {
        if (str_find(line, "PAGE_ENTER")) {
            write_small_file("/dev/in_spa_settings", "1\n");
            g_spa_focus_due_ms = now + 380;
        } else if (str_find(line, "PAGE_LEAVE")) {
            g_spa_focus_due_ms = 0;
            sys3(SYS_unlinkat, (u64)AT_FDCWD, (u64)"/dev/in_spa_settings", 0);
        }
        return;
    }

    /* Safety cleanup: clear /dev/in_spa_settings whenever any non-SpaActivity screen displays */
    if (str_find(line, "Displayed ") && !str_find(line, "SpaActivity")) {
        sys3(SYS_unlinkat, (u64)AT_FDCWD, (u64)"/dev/in_spa_settings", 0);
    }

    /* Fallback exit when returning directly to launcher */
    if (str_find(line, "Displayed com.preetknight.glasstv") ||
        str_find(line, "Displayed com.techgenius.tvoslauncher")) {
        if (g_curt == CURT_PRE_PQ || g_curt == CURT_PRE_HLG) {
            commit_to_sdr(now_ms(), 1);
        } else if (g_state != ST_SDR && g_curt == CURT_NONE) {
            arm_pre_exit(now);
        }
        return;
    }

    /* TizenTube / HLG / codec fallback triggers */
    if (str_find(line, "color-transfer = 6") ||
        str_find(line, "changing to: 'manual [ hdr ]'")) {
        if (g_state == ST_SDR && g_curt == CURT_NONE) {
            g_hdr_probe_left = 10;
            g_hdr_probe_due_ms = now + 150;
        }
        return;
    }

    if (str_find(line, "color-transfer = 7")) {
        if (g_state == ST_SDR && g_curt == CURT_NONE) {
            g_hlg_probe_pending = 1;
            g_hlg_probe_due_ms = now + 450;
        }
        return;
    }
}

static void escape_spa_topappbar(void) {
    /* Double-fork so grandchild sends 3 spaced KEYCODE_TABs (90ms apart so Compose never drops them) */
    s64 pid = sys5(SYS_clone, SIGCHLD, 0, 0, 0, 0);
    if (pid < 0) return;
    if (pid == 0) {
        s64 pid2 = sys5(SYS_clone, SIGCHLD, 0, 0, 0, 0);
        if (pid2 == 0) {
            s64 dn = sys4(SYS_openat, (u64)AT_FDCWD, (u64)"/dev/null", O_WRONLY, 0);
            if (dn >= 0) {
                sys3(SYS_dup3, (u64)dn, 1, 0);
                sys3(SYS_dup3, (u64)dn, 2, 0);
                sys1(SYS_close, (u64)dn);
            }
            char *argv[] = {
                "/system/bin/sh", "-c",
                "/system/bin/input keyevent 61; /system/bin/sleep 0.09; /system/bin/input keyevent 61; /system/bin/sleep 0.09; /system/bin/input keyevent 61",
                (char *)0
            };
            sys3(SYS_execve, (u64)argv[0], (u64)argv, (u64)g_envp);
            sys1(SYS_exit, 127);
        }
        sys1(SYS_exit, 0);
    }
    s32 st = 0;
    sys4(SYS_wait4, (u64)pid, (u64)&st, 0, 0);
}

static void drain_kmsg(s32 kmsg_fd, s64 now) {
    char buf[1024];
    for (int i = 0; i < 32; i++) {
        s64 r = sys3(SYS_read, (u64)kmsg_fd, (u64)buf, sizeof(buf) - 1);
        if (r == -32) continue; /* -EPIPE: kmsg ring wrapped, keep advancing */
        if (r <= 0) break;
        buf[r] = '\0';
        if (str_find(buf, "dp_enable: DP State changed to RUN")) {
            g_hotplug_due_ms = now + 1000;
        }
    }
}

static void tick_timers(s64 now) {
    /* 1. Curtain deadline (silky 16-frame 60fps fade-in reveal!) */
    if (g_curt != CURT_NONE && now >= g_curt_due_ms) {
        int c = g_curt;
        if (c == CURT_TO_SDR) {
            apply_sdr(0, 1);
            g_curt = CURT_NONE;
            g_curt_due_ms = 0;
        } else if (c == CURT_TO_PQ) {
            apply_pq(0, 1);
            g_curt = CURT_NONE;
            g_curt_due_ms = 0;
            g_meta_dirty = 0;
            g_meta_due_ms = 0;
        } else if (c == CURT_TO_HLG) {
            apply_hlg(0, 1);
            g_curt = CURT_NONE;
            g_curt_due_ms = 0;
        } else if (c == CURT_DEB_SDR) {
            commit_to_sdr(now, 1);
        } else if (c == CURT_PRE_PQ || c == CURT_PRE_HLG) {
            /* Safety watchdog: if mode(11)/mode(12) never arrived within 1.8s of CCodecBuffers HDR frame */
            int sf = get_sf_hdr_mode();
            if (sf == ST_PQ && (g_edid_hdr_mask & 1)) {
                start_to_pq(now);
            } else if (sf == ST_HLG && (g_edid_hdr_mask & 2)) {
                start_to_hlg(now);
            } else {
                commit_to_sdr(now, 1);
            }
        } else if (c == CURT_PRE_EXIT) {
            /* mode(7) didn't arrive within 260ms of removeSession: check if HDR actually exited */
            int sf = get_sf_hdr_mode();
            if (sf == ST_PQ) {
                apply_pq(0, 1);
                set_state_file(ST_PQ);
                g_curt = CURT_NONE;
                g_curt_due_ms = 0;
            } else if (sf == ST_HLG) {
                apply_hlg(0, 1);
                set_state_file(ST_HLG);
                g_curt = CURT_NONE;
                g_curt_due_ms = 0;
            } else {
                commit_to_sdr(now, 1);
            }
        }
    }

    /* 2. Debounced metadata update (ONLY while settled in PQ and unmuted — never races exit!) */
    if (g_meta_dirty && now >= g_meta_due_ms) {
        g_meta_dirty = 0;
        g_meta_due_ms = 0;
        if (g_state == ST_PQ && g_curt == CURT_NONE) {
            if (!g_burst_has_cll) {
                g_m_cll = 0;
                g_m_fall = 0;
            }
            u32 w[6];
            build_pq_words(w);
            int same = g_last_w_valid;
            for (int i = 0; i < 6 && same; i++) {
                if (w[i] != g_last_w[i]) same = 0;
            }
            if (!same) {
                apply_pq(0, 0);
            }
        }
    }

    /* 3. TizenTube / HLG probes (only while SDR; strictly follows true SurfaceFlinger BT2100_PQ / BT2100_HLG state) */
    if (g_hdr_probe_left > 0 && now >= g_hdr_probe_due_ms) {
        if (g_state != ST_SDR || g_curt != CURT_NONE) {
            g_hdr_probe_left = 0;
        } else {
            int sf = get_sf_hdr_mode();
            if (sf == ST_PQ) {
                start_to_pq(now);
            } else if (sf == ST_HLG) {
                start_to_hlg(now);
            } else {
                g_hdr_probe_left--;
                if (g_hdr_probe_left > 0) {
                    g_hdr_probe_due_ms = now + 150;
                }
            }
        }
    }

    if (g_hlg_probe_pending && now >= g_hlg_probe_due_ms) {
        g_hlg_probe_pending = 0;
        if (g_state == ST_SDR && g_curt == CURT_NONE) {
            int sf = get_sf_hdr_mode();
            if (sf == ST_PQ) {
                start_to_pq(now);
            } else if (sf == ST_HLG) {
                start_to_hlg(now);
            }
        }
    }

    /* 4. Hotplug / dp_enable self-heal (includes live TV-swap EDID HDR auto-detection!) */
    if (g_hotplug_due_ms > 0 && now >= g_hotplug_due_ms) {
        if (boot_splash_active()) {
            /* Defer hotplug InfoFrame sync until Google Pixel TV boot/reconnect splash finishes! */
            g_hotplug_due_ms = now + 500;
        } else {
            g_hotplug_due_ms = 0;
            if (dp_link_up() && g_curt == CURT_NONE) {
                sync_edid_hdr_mask(1);
                int sf = get_sf_hdr_mode();
                if (sf == ST_PQ && (g_edid_hdr_mask & 1)) {
                    apply_pq(0, 0);
                    set_state_file(ST_PQ);
                } else if (sf == ST_HLG && (g_edid_hdr_mask & 2)) {
                    apply_hlg(0, 0);
                    set_state_file(ST_HLG);
                } else {
                    apply_sdr(0, 0);
                    set_state_file(ST_SDR);
                }
            }
        }
    }

    /* 5. Idle-only link check every 3s (NEVER calls dumpsys during active HDR10/HLG playback or splash!) */
    if (now >= g_idle_check_ms) {
        g_idle_check_ms = now + 3000;
        if (boot_splash_active()) {
            /* Pause idle SF probes while boot/reconnect splash owns DQE1 */
        } else if (!dp_link_up()) {
            g_was_down = 1;
        } else if (g_was_down) {
            g_was_down = 0;
            g_hotplug_due_ms = now + 1000;
        } else if (g_state == ST_SDR && g_curt == CURT_NONE && g_edid_hdr_mask != 0) {
            int sf = get_sf_hdr_mode();
            if (sf == ST_PQ && (g_edid_hdr_mask & 1)) {
                start_to_pq(now);
            } else if (sf == ST_HLG && (g_edid_hdr_mask & 2)) {
                start_to_hlg(now);
            }
        }
    }
    /* 6. Auto-escape Jetpack Compose Settings (SpaActivity) TopAppBar D-Pad focus trap */
    if (g_spa_focus_due_ms > 0 && now >= g_spa_focus_due_ms) {
        g_spa_focus_due_ms = 0;
        escape_spa_topappbar();
    }
}

static s64 next_timeout_ms(s64 now) {
    s64 soonest = g_idle_check_ms;
    if (g_curt != CURT_NONE && g_curt_due_ms < soonest) soonest = g_curt_due_ms;
    if (g_meta_dirty && g_meta_due_ms < soonest) soonest = g_meta_due_ms;
    if (g_hdr_probe_left > 0 && g_hdr_probe_due_ms < soonest) soonest = g_hdr_probe_due_ms;
    if (g_hlg_probe_pending && g_hlg_probe_due_ms < soonest) soonest = g_hlg_probe_due_ms;
    if (g_hotplug_due_ms > 0 && g_hotplug_due_ms < soonest) soonest = g_hotplug_due_ms;
    if (g_spa_focus_due_ms > 0 && g_spa_focus_due_ms < soonest) soonest = g_spa_focus_due_ms;
    s64 diff = soonest - now;
    if (diff < 1) diff = 1;
    if (diff > 3000) diff = 3000;
    return diff;
}

__attribute__((used))
static void c_main(u64 *sp) {
    u64 argc = sp[0];
    char **argv = (char **)(sp + 1);

    /* Fast one-shot boot helper: `auto_hdr --sync-edid` parses TV EDID, sets vendor.display.dp_hdr_mask,
     * and auto-configures dp_bpc (10 for HDMI 2.1 FRL TV, 8 for HDMI 2.0 TMDS). When called early at boot
     * before DP HPD (EDID unreadable), preserve post-fs-data's seeded dp_bpc instead of clobbering it to 8! */
    if (argc >= 2 && argv[1] && str_find(argv[1], "--sync-edid")) {
        int frl = 0;
        int m = read_edid_caps(&frl);
        int edid_ok = (m >= 0);
        if (!edid_ok) m = 3;
        set_dp_hdr_mask_prop(m);
        int bpc;
        int chg = 0;
        if (edid_ok) {
            bpc = compute_target_bpc(frl, 1);
            chg = apply_dp_bpc(bpc);
        } else {
            u32 cur = read_sysfs_u32("/sys/module/exynos_drm/parameters/dp_bpc");
            bpc = (cur == 10U) ? 10 : 8;
        }
        char out[40] = "edid_hdr_mask=0 frl=0 bpc=08 chg=0\n";
        out[14] = (char)('0' + (m & 3));
        out[20] = (char)('0' + (frl & 7));
        if (bpc == 10) { out[26] = '1'; out[27] = '0'; } else { out[26] = '0'; out[27] = '8'; }
        out[33] = (char)('0' + (chg ? 1 : 0));
        sys3(SYS_write, 1, (u64)out, 35);
        sys1(SYS_exit, 0);
    }

    load_cfg();
    g_edid_hdr_mask = -1;
    sys3(SYS_unlinkat, (u64)AT_FDCWD, (u64)"/dev/in_spa_settings", 0);

    /* Sync initial display state & TV EDID HDR capability cleanly (no curtain on daemon startup) */
    if (dp_link_up()) {
        sync_edid_hdr_mask(0);
        if (g_edid_hdr_mask < 0) g_edid_hdr_mask = 3;
        int sf = get_sf_hdr_mode();
        if (sf == ST_PQ && (g_edid_hdr_mask & 1)) {
            apply_pq(0, 0);
            set_state_file(ST_PQ);
        } else if (sf == ST_HLG && (g_edid_hdr_mask & 2)) {
            apply_hlg(0, 0);
            set_state_file(ST_HLG);
        } else {
            apply_sdr(0, 0);
            set_state_file(ST_SDR);
        }
    } else {
        g_edid_hdr_mask = 3;
        g_was_down = 1;
        set_state_file(ST_SDR);
    }

    /* Open /dev/kmsg non-blocking and seek to end to catch future dp_enable hotplugs */
    s32 kmsg_fd = (s32)sys4(SYS_openat, (u64)AT_FDCWD, (u64)"/dev/kmsg", O_RDONLY | O_NONBLOCK | O_CLOEXEC, 0);
    if (kmsg_fd >= 0) {
        sys3(SYS_lseek, (u64)kmsg_fd, 0, SEEK_END);
    }

    s64 logcat_pid = -1;
    s32 logcat_fd = spawn_logcat(&logcat_pid);
    g_idle_check_ms = now_ms() + 3000;

    while (1) {
        if (logcat_fd < 0) {
            sleep_ms(500);
            logcat_fd = spawn_logcat(&logcat_pid);
            continue;
        }

        s64 now = now_ms();
        tick_timers(now);
        now = now_ms();
        s64 to_ms = next_timeout_ms(now);

        struct pollfd pfds[2];
        u64 nfds = 1;
        pfds[0].fd = logcat_fd;
        pfds[0].events = POLLIN;
        pfds[0].revents = 0;
        if (kmsg_fd >= 0) {
            pfds[1].fd = kmsg_fd;
            pfds[1].events = POLLIN;
            pfds[1].revents = 0;
            nfds = 2;
        }

        struct timespec ts;
        ts.tv_sec = to_ms / 1000L;
        ts.tv_nsec = (to_ms % 1000L) * 1000000L;
        s64 ret = sys5(SYS_ppoll, (u64)pfds, nfds, (u64)&ts, 0, 8);
        now = now_ms();

        if (ret > 0) {
            if (nfds == 2 && (pfds[1].revents & (POLLIN | POLLERR))) {
                drain_kmsg(kmsg_fd, now);
            }
            if (pfds[0].revents & (POLLIN | POLLHUP | POLLERR)) {
                int eof = 0;
                while (1) {
                    if (g_log_len >= sizeof(g_log_buf) - 1) g_log_len = 0;
                    s64 r = sys3(SYS_read, (u64)logcat_fd, (u64)(g_log_buf + g_log_len), sizeof(g_log_buf) - 1 - g_log_len);
                    if (r > 0) {
                        g_log_len += (u64)r;
                        g_log_buf[g_log_len] = '\0';
                        u64 start = 0;
                        for (u64 i = 0; i < g_log_len; i++) {
                            if (g_log_buf[i] == '\n') {
                                g_log_buf[i] = '\0';
                                process_log_line(g_log_buf + start, now_ms());
                                start = i + 1;
                            }
                        }
                        if (start > 0) {
                            u64 rem = g_log_len - start;
                            if (rem > 0) memcpy(g_log_buf, g_log_buf + start, rem);
                            g_log_len = rem;
                        }
                    } else if (r == 0) {
                        eof = 1;
                        break;
                    } else {
                        /* EAGAIN (-11) or EINTR (-4) */
                        if (r != -11 && r != -4) eof = 1;
                        break;
                    }
                }
                if (eof) {
                    sys1(SYS_close, (u64)logcat_fd);
                    logcat_fd = -1;
                    g_log_len = 0;
                    if (logcat_pid > 0) {
                        sys2(SYS_kill, (u64)logcat_pid, SIGKILL);
                        s32 st = 0;
                        sys4(SYS_wait4, (u64)logcat_pid, (u64)&st, 0, 0);
                        logcat_pid = -1;
                    }
                }
            }
        }
    }
}

__attribute__((section(".text.entry"), naked))
void _start(void) {
    __asm__ volatile("mov x0, sp\nb c_main\n");
}
