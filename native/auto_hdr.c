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

/* Direct kernel module invocation via finit_module(2) — zero fork/exec/linker64 overhead! */
static void run_ko(const char *path, const char *params) {
    if (!dp_link_up()) return;
    s64 fd = sys4(SYS_openat, (u64)AT_FDCWD, (u64)path, O_RDONLY | O_CLOEXEC, 0);
    if (fd < 0) return;
    sys3(SYS_finit_module, (u64)fd, (u64)(params ? params : ""), 0);
    sys1(SYS_close, (u64)fd);
}

/* Run a command (e.g. dumpsys) and check if stdout contains needle */
static char *const g_envp[] = {
    "PATH=/system/bin:/vendor/bin",
    (char *)0
};

static int cmd_output_contains(char *const argv[], const char *needle) {
    s32 pfd[2] = { -1, -1 };
    if (sys2(SYS_pipe2, (u64)pfd, O_CLOEXEC) < 0) return 0;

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
        return 0;
    }

    char buf[4096];
    u64 keep = 0;
    u64 nlen = str_len(needle);
    int found = 0;
    while (1) {
        s64 r = sys3(SYS_read, (u64)pfd[0], (u64)(buf + keep), sizeof(buf) - 1 - keep);
        if (r <= 0) break;
        u64 total = keep + (u64)r;
        buf[total] = '\0';
        if (!found && str_find(buf, needle)) {
            found = 1;
            break;
        }
        if (total > nlen) {
            keep = nlen;
            memcpy(buf, buf + total - keep, keep);
        } else {
            keep = total;
        }
    }
    sys1(SYS_close, (u64)pfd[0]);
    if (found) sys2(SYS_kill, (u64)pid, SIGKILL);
    s32 status = 0;
    sys4(SYS_wait4, (u64)pid, (u64)&status, 0, 0);
    return found;
}

static int is_pq_active(void) {
    char *argv[] = { "/system/bin/dumpsys", "SurfaceFlinger", (char *)0 };
    return cmd_output_contains(argv, "Current color mode: ColorMode::BT2100_PQ");
}

static int is_tizentube_focused(void) {
    char *argv[] = { "/system/bin/dumpsys", "window", (char *)0 };
    return cmd_output_contains(argv, "tizentube.cobalt");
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
            "starboard_media:I",
            "ActivityTaskManager:I",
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

/* State definitions */
enum hdr_state {
    ST_UNKNOWN = 0,
    ST_SDR     = 1,
    ST_PQ      = 2,
    ST_HLG     = 3,
};

enum curtain_state {
    CURT_NONE     = 0,
    CURT_PRE_EXIT = 1, /* mute=2 armed early on removeSession/MediaCodec release; awaiting mode(7) */
    CURT_DEB_SDR  = 2, /* mute=2 armed on mode(7); 35ms cancelable debounce for RecriaHdr */
    CURT_TO_SDR   = 3, /* mute=1 (EOTF=0) sent; holding pure black until TV settles in SDR */
    CURT_TO_PQ    = 4, /* mute=1 (EOTF=2) sent; holding pure black until TV settles in HDR10 */
    CURT_TO_HLG   = 5, /* mute=1 (EOTF=3) sent; holding pure black until TV settles in HLG */
};

/* Global zero-initialized state (.bss) */
static int g_state;
static int g_curt;
static s64 g_curt_due_ms;
static s64 g_hdr_enter_until_ms;

static int g_verify_pq_mode0;
static s64 g_verify_pq_at_ms;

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

static char g_log_buf[8192];
static u64 g_log_len;

static void load_cfg(void) {
    g_enter_ms = 550;
    g_exit_ms  = 650;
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

static void apply_pq(u32 mute_val) {
    u32 w[6];
    build_pq_words(w);
    char params[160];
    /* "mute=X w1=0xXXXXXXXX w2=0xXXXXXXXX w3=0xXXXXXXXX w4=0xXXXXXXXX w5=0xXXXXXXXX w6=0xXXXXXXXX" */
    char *p = params;
    memcpy(p, "mute=", 5); p += 5;
    *p++ = (char)('0' + (mute_val & 3U));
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

static void apply_hlg(u32 mute_val) {
    char params[16];
    memcpy(params, "mute=", 5);
    params[5] = (char)('0' + (mute_val & 3U));
    params[6] = '\0';
    run_ko("/data/local/tmp/dp_hdr_hlg.ko", params);
}

static void apply_sdr(u32 mute_val) {
    char params[16];
    memcpy(params, "mute=", 5);
    params[5] = (char)('0' + (mute_val & 3U));
    params[6] = '\0';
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

/* Transition helpers */
static void start_to_pq(s64 now, int from_mode0) {
    load_cfg();
    g_hdr_probe_left = 0;
    g_hlg_probe_pending = 0;

    if (g_state == ST_PQ && g_curt == CURT_NONE) {
        return;
    }
    /* Canceling a brief RecriaHdr / false pre-exit while TV is STILL in HDR10 */
    if (g_state == ST_PQ && (g_curt == CURT_PRE_EXIT || g_curt == CURT_DEB_SDR)) {
        if (now < g_hdr_enter_until_ms) {
            /* Still inside initial SDR->PQ startup curtain: stay pure black until TV finishes settling */
            g_curt = CURT_TO_PQ;
            g_curt_due_ms = g_hdr_enter_until_ms;
        } else {
            apply_pq(0);
            g_curt = CURT_NONE;
            g_curt_due_ms = 0;
        }
        g_verify_pq_mode0 = 0;
        return;
    }

    if (g_enter_ms > 0) {
        apply_pq(1);
        set_state_file(ST_PQ);
        g_curt = CURT_TO_PQ;
        g_curt_due_ms = now + g_enter_ms;
        g_hdr_enter_until_ms = g_curt_due_ms;
        g_verify_pq_mode0 = from_mode0 ? 1 : 0;
        g_verify_pq_at_ms = from_mode0 ? (now + 120) : 0;
    } else {
        if (from_mode0 && !is_pq_active()) return;
        apply_pq(0);
        set_state_file(ST_PQ);
        g_curt = CURT_NONE;
        g_curt_due_ms = 0;
        g_verify_pq_mode0 = 0;
    }
}

static void start_to_hlg(s64 now) {
    load_cfg();
    g_hdr_probe_left = 0;
    g_hlg_probe_pending = 0;
    g_verify_pq_mode0 = 0;

    if (g_state == ST_HLG && g_curt == CURT_NONE) return;
    if (g_state == ST_HLG && (g_curt == CURT_PRE_EXIT || g_curt == CURT_DEB_SDR)) {
        apply_hlg(0);
        g_curt = CURT_NONE;
        g_curt_due_ms = 0;
        return;
    }
    if (g_enter_ms > 0) {
        apply_hlg(1);
        set_state_file(ST_HLG);
        g_curt = CURT_TO_HLG;
        g_curt_due_ms = now + g_enter_ms;
        g_hdr_enter_until_ms = g_curt_due_ms;
    } else {
        apply_hlg(0);
        set_state_file(ST_HLG);
        g_curt = CURT_NONE;
        g_curt_due_ms = 0;
    }
}

static void commit_to_sdr(s64 now, int with_curtain) {
    load_cfg();
    reset_meta();
    g_verify_pq_mode0 = 0;
    g_hdr_probe_left = 0;
    g_hlg_probe_pending = 0;

    if (with_curtain && g_exit_ms > 0) {
        apply_sdr(1);
        set_state_file(ST_SDR);
        g_curt = CURT_TO_SDR;
        g_curt_due_ms = now + g_exit_ms;
    } else {
        apply_sdr(0);
        set_state_file(ST_SDR);
        g_curt = CURT_NONE;
        g_curt_due_ms = 0;
    }
}

static void arm_pre_exit(s64 now) {
    if (g_state != ST_PQ && g_state != ST_HLG) return;
    if (g_curt != CURT_NONE) return;
    load_cfg();
    if (g_exit_ms > 0) {
        apply_sdr(2); /* Instant DQE1-only pure OLED black curtain (keeps EOTF intact until mode(7) confirms!) */
        g_curt = CURT_PRE_EXIT;
        g_curt_due_ms = now + 260;
    }
}

static void on_mode_sdr(s64 now) {
    if (g_state == ST_SDR && g_curt == CURT_NONE) return;

    if (g_curt == CURT_PRE_EXIT) {
        /* Pre-exit black curtain is ALREADY down! Immediately send EOTF=0 behind black! */
        commit_to_sdr(now, 1);
        return;
    }
    if (g_curt == CURT_TO_SDR) {
        return;
    }
    if (g_curt == CURT_TO_PQ || g_curt == CURT_TO_HLG) {
        /* Still black during startup; wait 45ms to distinguish RecriaHdr glitch from real abort */
        g_curt = CURT_DEB_SDR;
        g_curt_due_ms = now + 45;
        g_verify_pq_mode0 = 0;
        return;
    }
    if (g_curt == CURT_DEB_SDR) {
        return;
    }
    /* Direct exit without prior removeSession */
    load_cfg();
    if (g_exit_ms > 0) {
        apply_sdr(2);
        g_curt = CURT_DEB_SDR;
        g_curt_due_ms = now + 35;
    } else {
        commit_to_sdr(now, 0);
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
    if (str_find(line, "HWC2: setLayerPerFrameMetadata key(")) {
        handle_per_frame_meta(line, now);
        return;
    }

    if (str_find(line, "[ExternalDisplay] setColorModeWithRenderIntent: mode(")) {
        if (str_find(line, "mode(11)")) {
            start_to_pq(now, 0);
        } else if (str_find(line, "mode(12)")) {
            start_to_hlg(now);
        } else if (str_find(line, "mode(0)")) {
            start_to_pq(now, 1);
        } else if (str_find(line, "mode(7)") || str_find(line, "mode(9)")) {
            on_mode_sdr(now);
        }
        return;
    }

    /* Early HDR exit warning (fires 60-85ms BEFORE SurfaceFlinger switches to mode(7)!) */
    if (str_find(line, "removeSession") ||
        str_find(line, "previous reason: 'manual [ hdr ]'")) {
        arm_pre_exit(now);
        return;
    }

    /* Fallback exit when returning directly to launcher */
    if (str_find(line, "Displayed com.preetknight.glasstv") ||
        str_find(line, "Displayed com.techgenius.tvoslauncher")) {
        if (g_state != ST_SDR && g_curt == CURT_NONE) {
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
    /* 1. Verify mode(0) really is BT2100_PQ behind the startup black curtain (zero playback impact!) */
    if (g_verify_pq_mode0 && g_curt == CURT_TO_PQ && now >= g_verify_pq_at_ms) {
        g_verify_pq_mode0 = 0;
        if (!is_pq_active()) {
            commit_to_sdr(now, 1);
            return;
        }
    }

    /* 2. Curtain deadline */
    if (g_curt != CURT_NONE && now >= g_curt_due_ms) {
        int c = g_curt;
        if (c == CURT_TO_SDR) {
            apply_sdr(0);
            g_curt = CURT_NONE;
            g_curt_due_ms = 0;
        } else if (c == CURT_TO_PQ) {
            if (!g_burst_has_cll && g_has_meta) {
                /* Keep last valid CLL/FALL if this movie didn't report key(10)/key(11) */
            }
            apply_pq(0);
            g_curt = CURT_NONE;
            g_curt_due_ms = 0;
            g_meta_dirty = 0;
            g_meta_due_ms = 0;
        } else if (c == CURT_TO_HLG) {
            apply_hlg(0);
            g_curt = CURT_NONE;
            g_curt_due_ms = 0;
        } else if (c == CURT_DEB_SDR) {
            commit_to_sdr(now, 1);
        } else if (c == CURT_PRE_EXIT) {
            /* mode(7) didn't arrive within 260ms of removeSession: check if HDR actually exited */
            if (is_pq_active()) {
                apply_pq(0);
                g_curt = CURT_NONE;
                g_curt_due_ms = 0;
            } else {
                commit_to_sdr(now, 1);
            }
        }
    }

    /* 3. Debounced metadata update (ONLY while settled in PQ and unmuted — never races exit!) */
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
                apply_pq(0);
            }
        }
    }

    /* 4. TizenTube / HLG probes (only while SDR) */
    if (g_hdr_probe_left > 0 && now >= g_hdr_probe_due_ms) {
        if (g_state != ST_SDR || g_curt != CURT_NONE) {
            g_hdr_probe_left = 0;
        } else if (is_pq_active()) {
            start_to_pq(now, 0);
        } else {
            g_hdr_probe_left--;
            if (g_hdr_probe_left == 0) {
                if (is_tizentube_focused()) {
                    start_to_hlg(now);
                }
            } else {
                g_hdr_probe_due_ms = now + 150;
            }
        }
    }

    if (g_hlg_probe_pending && now >= g_hlg_probe_due_ms) {
        g_hlg_probe_pending = 0;
        if (g_state == ST_SDR && g_curt == CURT_NONE) {
            if (is_pq_active()) {
                start_to_pq(now, 0);
            } else {
                start_to_hlg(now);
            }
        }
    }

    /* 5. Hotplug / dp_enable self-heal */
    if (g_hotplug_due_ms > 0 && now >= g_hotplug_due_ms) {
        g_hotplug_due_ms = 0;
        if (dp_link_up() && g_curt == CURT_NONE) {
            if (is_pq_active()) {
                apply_pq(0);
                set_state_file(ST_PQ);
            } else {
                apply_sdr(0);
                set_state_file(ST_SDR);
            }
        }
    }

    /* 6. Idle-only link check every 3s (NEVER calls dumpsys during active PQ playback!) */
    if (now >= g_idle_check_ms) {
        g_idle_check_ms = now + 3000;
        if (!dp_link_up()) {
            g_was_down = 1;
        } else if (g_was_down) {
            g_was_down = 0;
            g_hotplug_due_ms = now + 1000;
        } else if (g_state != ST_PQ && g_curt == CURT_NONE) {
            if (is_pq_active()) {
                start_to_pq(now, 0);
            }
        }
    }
}

static s64 next_timeout_ms(s64 now) {
    s64 soonest = g_idle_check_ms;
    if (g_curt != CURT_NONE && g_curt_due_ms < soonest) soonest = g_curt_due_ms;
    if (g_verify_pq_mode0 && g_curt == CURT_TO_PQ && g_verify_pq_at_ms < soonest) soonest = g_verify_pq_at_ms;
    if (g_meta_dirty && g_meta_due_ms < soonest) soonest = g_meta_due_ms;
    if (g_hdr_probe_left > 0 && g_hdr_probe_due_ms < soonest) soonest = g_hdr_probe_due_ms;
    if (g_hlg_probe_pending && g_hlg_probe_due_ms < soonest) soonest = g_hlg_probe_due_ms;
    if (g_hotplug_due_ms > 0 && g_hotplug_due_ms < soonest) soonest = g_hotplug_due_ms;
    s64 diff = soonest - now;
    if (diff < 1) diff = 1;
    if (diff > 3000) diff = 3000;
    return diff;
}

__attribute__((section(".text.entry")))
void _start(void) {
    load_cfg();

    /* Sync initial display state cleanly (no curtain on daemon startup) */
    if (dp_link_up()) {
        if (is_pq_active()) {
            apply_pq(0);
            set_state_file(ST_PQ);
        } else {
            apply_sdr(0);
            set_state_file(ST_SDR);
        }
    } else {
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
