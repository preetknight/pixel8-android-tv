/*
 * tv_mouse.c - Ultra-lightweight freestanding Linux AArch64 Virtual Mouse Daemon
 * for Rooted Pixel 8 Android TV Box + Google TV Streamer Remote (Vendor 18d1:9451)
 *
 * Uses direct kernel /dev/input/eventX + /dev/uinput (zero overlays, zero Accessibility,
 * zero tapjacking blocks — works on Settings, Compose All Apps, APK Install popups, everything!)
 *
 * Controls:
 *   Star (★) button (keycode 423 / MSC 0x000c0186) : Toggle Mouse Mode ON / OFF
 *   Double-press Mute (keycode 113, <450ms)        : Backup Toggle ON / OFF
 *   Pixel 8 side Volume Up / Volume Down (gpio_keys): Volume Up = Ring Remote (30s), Volume Down = Stop Ring
 *   While Mouse Mode is ON:
 *     D-Pad Up/Down/Left/Right : Smooth 60fps cursor movement with acceleration
 *     OK / Center (353)        : Left Mouse Click (hold OK + D-Pad to drag/scroll!)
 *     Back (158)               : Right Mouse Click (Android Back)
 *     YouTube (MSC 0x000c0077) : Scroll Wheel Up
 *     Netflix (MSC 0x000c0078) : Scroll Wheel Down
 *     Home (172)               : Auto-exit Mouse Mode & return Home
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
#define SYS_ioctl           29
#define SYS_openat          56
#define SYS_close           57
#define SYS_pipe2           59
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

#define SIGKILL             9
#define SIGCHLD             17

#define AT_FDCWD            (-100)
#define O_RDONLY            0
#define O_WRONLY            1
#define O_RDWR              2
#define O_CREAT             0100
#define O_TRUNC             01000
#define O_NONBLOCK          04000
#define O_CLOEXEC           02000000

#define POLLIN              0x0001
#define POLLERR             0x0008
#define POLLHUP             0x0010
#define POLLNVAL            0x0020
#define CLOCK_MONOTONIC     1

/* Linux input constants */
#define EV_SYN              0x00
#define EV_KEY              0x01
#define EV_REL              0x02
#define EV_MSC              0x04

#define SYN_REPORT          0
#define MSC_SCAN            4

#define REL_X               0x00
#define REL_Y               0x01
#define REL_WHEEL           0x08

#define KEY_TAB             15
#define KEY_LEFTSHIFT       42
#define KEY_UP              103
#define KEY_LEFT            105
#define KEY_RIGHT           106
#define KEY_DOWN            108
#define KEY_MUTE            113
#define KEY_VOLUMEDOWN      114
#define KEY_VOLUMEUP        115
#define KEY_POWER           116
#define KEY_BACK            158
#define KEY_HOMEPAGE        172
#define KEY_UNKNOWN         240
#define BTN_LEFT            0x110
#define BTN_RIGHT           0x111
#define KEY_SELECT          353
#define KEY_STAR_MACRO1     423   /* 0x1a7: Google TV Streamer Remote Star (★) button */

#define MSC_STAR            0x000c0186
#define MSC_YOUTUBE         0x000c0077
#define MSC_NETFLIX         0x000c0078

/* ioctl numbers for evdev & uinput (aarch64) */
#define EVIOCGNAME_128      0x80804506UL /* _IOC(_IOC_READ, 'E', 0x06, 128) */
#define EVIOCGRAB           0x40044590UL /* _IOW('E', 0x90, int) */

#define UI_DEV_CREATE       0x00005501UL
#define UI_DEV_DESTROY      0x00005502UL
#define UI_DEV_SETUP        0x405c5503UL /* _IOW('U', 3, struct uinput_setup) (92 bytes) */
#define UI_SET_EVBIT        0x40045564UL
#define UI_SET_KEYBIT       0x40045565UL
#define UI_SET_RELBIT       0x40045566UL

#define BUS_VIRTUAL         0x06

struct timespec {
    s64 tv_sec;
    s64 tv_nsec;
};

struct pollfd {
    s32 fd;
    s16 events;
    s16 revents;
};

struct input_event {
    s64 tv_sec;
    s64 tv_usec;
    u16 type;
    u16 code;
    s32 value;
};

struct input_id {
    u16 bustype;
    u16 vendor;
    u16 product;
    u16 version;
};

struct uinput_setup {
    struct input_id id;
    char name[80];
    u32 ff_effects_max;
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

static void zero_mem(void *p, u64 n) {
    volatile u8 *b = (volatile u8 *)p;
    for (u64 i = 0; i < n; i++) b[i] = 0;
}

static void copy_str(char *dst, const char *src, u64 maxn) {
    u64 i = 0;
    for (; i + 1 < maxn && src[i]; i++) dst[i] = src[i];
    dst[i] = 0;
}

static const char *str_find(const char *hay, const char *needle) {
    for (int i = 0; hay[i]; i++) {
        int j = 0;
        while (needle[j] && hay[i + j] == needle[j]) j++;
        if (!needle[j]) return &hay[i];
    }
    return 0;
}

static int str_contains(const char *hay, const char *needle) {
    return str_find(hay, needle) != 0;
}

static int str_starts_with(const char *s, const char *prefix) {
    int i = 0;
    while (prefix[i]) {
        if (s[i] != prefix[i]) return 0;
        i++;
    }
    return 1;
}

static int parse_int(const char *p, int *out) {
    while (*p == ' ' || *p == '\t') p++;
    int neg = 0;
    if (*p == '-') { neg = 1; p++; }
    if (*p < '0' || *p > '9') return 0;
    int v = 0;
    while (*p >= '0' && *p <= '9') {
        v = v * 10 + (*p - '0');
        p++;
    }
    *out = neg ? -v : v;
    return 1;
}

static s64 now_ms(void) {
    struct timespec ts;
    sys2(SYS_clock_gettime, CLOCK_MONOTONIC, (u64)&ts);
    return ts.tv_sec * 1000LL + ts.tv_nsec / 1000000LL;
}

static void sleep_ms(s64 ms) {
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (ms % 1000) * 1000000LL;
    sys2(SYS_nanosleep, (u64)&ts, 0);
}

static void emit_ev(int ufd, u16 type, u16 code, s32 value) {
    struct input_event ev;
    ev.tv_sec = 0;
    ev.tv_usec = 0;
    ev.type = type;
    ev.code = code;
    ev.value = value;
    sys3(SYS_write, (u64)ufd, (u64)&ev, sizeof(ev));
}

static void emit_syn(int ufd) {
    emit_ev(ufd, EV_SYN, SYN_REPORT, 0);
}

/* Dynamically compensate for Android's live two-stage mouse rotation pipeline:
 *   Stage 1 (CursorInputMapper::sync): calls rotateDelta(m) = R_cw((-m) mod 4), where m in {0..3}
 *     is the mapper's Orientation (Rotation0/90/180/270).
 *   Stage 2 (PointerController::move): applies DisplayInfo.transform(ROT_c) = R_cw(c), where c in {0..3}
 *     is the active Pointer Display's Transform (ROT_0/90/180/270).
 * Net Android transform = R_cw((c - m) mod 4).
 * On Pixel 8 TV mirroring, Display 0's SurfaceFlinger DisplayInfo.transform can be stale ROT_0 right after
 * boot (while internal OLED is powered off) and later sync to ROT_270 after hotplug/rotation events.
 * Querying both live from `dumpsys input` on Mouse Mode entry guarantees exact inverse R_cw((m - c) mod 4)
 * across every boot, hotplug, rotation change, external display ID, and Android update. */
static void emit_move(int ufd, int dx, int dy, int inv_rot) {
    int rel_x, rel_y;
    switch (inv_rot & 3) {
        case 1:  rel_x = -dy; rel_y =  dx; break;
        case 2:  rel_x = -dx; rel_y = -dy; break;
        case 3:  rel_x =  dy; rel_y = -dx; break;
        default: rel_x =  dx; rel_y =  dy; break;
    }
    if (rel_x != 0) emit_ev(ufd, EV_REL, REL_X, rel_x);
    if (rel_y != 0) emit_ev(ufd, EV_REL, REL_Y, rel_y);
    if (rel_x != 0 || rel_y != 0) emit_syn(ufd);
}

static void write_mouse_state(int mapper_rot, int ctrl_rot, int disp_id, int inv_rot) {
    const char path[] = "/data/local/tmp/.tv_mouse_state";
    int fd = (int)sys4(SYS_openat, (u64)AT_FDCWD, (u64)path,
                       O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) return;
    char buf[64];
    int k = 0;
    const char p1[] = "m="; for (int i = 0; p1[i]; i++) buf[k++] = p1[i];
    buf[k++] = (mapper_rot >= 0) ? (char)('0' + mapper_rot) : '?';
    const char p2[] = " c="; for (int i = 0; p2[i]; i++) buf[k++] = p2[i];
    buf[k++] = (ctrl_rot >= 0) ? (char)('0' + ctrl_rot) : '?';
    const char p3[] = " d="; for (int i = 0; p3[i]; i++) buf[k++] = p3[i];
    if (disp_id < 0) {
        buf[k++] = '?';
    } else if (disp_id >= 10) {
        buf[k++] = (char)('0' + (disp_id / 10) % 10);
        buf[k++] = (char)('0' + (disp_id % 10));
    } else {
        buf[k++] = (char)('0' + disp_id);
    }
    const char p4[] = " inv="; for (int i = 0; p4[i]; i++) buf[k++] = p4[i];
    buf[k++] = (char)('0' + (inv_rot & 3));
    buf[k++] = '\n';
    sys3(SYS_write, (u64)fd, (u64)buf, (u64)k);
    sys1(SYS_close, (u64)fd);
}

static int query_cursor_inv_rot(int *out_mapper, int *out_ctrl, int *out_disp) {
    int pfd[2];
    if (sys2(SYS_pipe2, (u64)pfd, O_CLOEXEC) < 0) return -1;

    s64 pid = sys5(SYS_clone, SIGCHLD, 0, 0, 0, 0);
    if (pid < 0) {
        sys1(SYS_close, (u64)pfd[0]);
        sys1(SYS_close, (u64)pfd[1]);
        return -1;
    }
    if (pid == 0) {
        if (pfd[1] != 1) {
            sys3(SYS_dup3, (u64)pfd[1], 1, 0);
            sys1(SYS_close, (u64)pfd[1]);
        }
        if (pfd[0] != 1) sys1(SYS_close, (u64)pfd[0]);
        const char devnull[] = "/dev/null";
        int dn = (int)sys4(SYS_openat, (u64)AT_FDCWD, (u64)devnull, O_WRONLY, 0);
        if (dn >= 0) {
            if (dn != 2) {
                sys3(SYS_dup3, (u64)dn, 2, 0);
                sys1(SYS_close, (u64)dn);
            }
        }
        const char *argv[3];
        argv[0] = "/system/bin/dumpsys";
        argv[1] = "input";
        argv[2] = 0;
        const char *envp[1];
        envp[0] = 0;
        sys3(SYS_execve, (u64)argv[0], (u64)argv, (u64)envp);
        sys1(SYS_exit, 127);
    }

    sys1(SYS_close, (u64)pfd[1]);

    int mapper_rot = -1;
    int ctrl_rot = -1;
    int ptr_disp = -1;
    int in_tv_mouse = 0;
    int in_cursor_mapper = 0;
    int in_mouse_ctrls = 0;
    int in_target_vp = 0;

    char chunk[2048];
    char line[512];
    int llen = 0;
    s64 deadline = now_ms() + 600;
    int timed_out = 0;

    for (;;) {
        s64 rem = deadline - now_ms();
        if (rem <= 0) {
            timed_out = 1;
            break;
        }
        struct pollfd pp;
        pp.fd = pfd[0];
        pp.events = POLLIN;
        pp.revents = 0;
        struct timespec ts;
        ts.tv_sec = rem / 1000;
        ts.tv_nsec = (rem % 1000) * 1000000LL;
        s64 pr = sys5(SYS_ppoll, (u64)&pp, 1, (u64)&ts, 0, 8);
        if (pr == -4) continue; /* EINTR */
        if (pr <= 0) {
            if (pr == 0) timed_out = 1;
            break;
        }
        s64 n = sys3(SYS_read, (u64)pfd[0], (u64)chunk, sizeof(chunk));
        if (n <= 0) break;

        for (s64 i = 0; i < n; i++) {
            char ch = chunk[i];
            if (ch == '\r') continue;
            if (ch != '\n') {
                if (llen < (int)sizeof(line) - 1) line[llen++] = ch;
                continue;
            }
            line[llen] = 0;
            llen = 0;

            /* Once both values are captured, just finish draining the pipe cleanly */
            if (mapper_rot >= 0 && ctrl_rot >= 0) continue;

            if (str_starts_with(line, "  Device ")) {
                in_tv_mouse = str_contains(line, ": TV Virtual Mouse");
                in_cursor_mapper = 0;
            } else if (in_tv_mouse) {
                if (str_contains(line, "Cursor Input Mapper:")) {
                    in_cursor_mapper = 1;
                } else if (str_contains(line, "Input Mapper:")) {
                    in_cursor_mapper = 0;
                } else if (in_cursor_mapper && mapper_rot < 0) {
                    const char *op = str_find(line, "Orientation: Rotation");
                    if (op) {
                        if (str_contains(op, "Rotation270"))      mapper_rot = 3;
                        else if (str_contains(op, "Rotation180")) mapper_rot = 2;
                        else if (str_contains(op, "Rotation90"))  mapper_rot = 1;
                        else if (str_contains(op, "Rotation0"))   mapper_rot = 0;
                    }
                }
            }

            if (str_contains(line, "MousePointerControllers:")) {
                in_mouse_ctrls = 1;
                in_tv_mouse = 0;
                in_cursor_mapper = 0;
                in_target_vp = 0;
            } else if (in_mouse_ctrls) {
                if (str_contains(line, "TouchPointerControllers:") ||
                    str_contains(line, "Input Processor State:")) {
                    in_mouse_ctrls = 0;
                    in_target_vp = 0;
                } else if (ptr_disp < 0) {
                    const char *dp = str_find(line, "Pointer Display ID:");
                    if (dp) parse_int(dp + 19, &ptr_disp);
                } else if (ctrl_rot < 0) {
                    const char *vp = str_find(line, "DisplayViewport[id=");
                    if (vp) {
                        int vpid = -1;
                        in_target_vp = (parse_int(vp + 19, &vpid) && vpid == ptr_disp);
                    } else if (in_target_vp) {
                        const char *tp = str_find(line, "Transform (");
                        if (tp) {
                            if (str_contains(tp, "ROT_270"))      ctrl_rot = 3;
                            else if (str_contains(tp, "ROT_180")) ctrl_rot = 2;
                            else if (str_contains(tp, "ROT_90"))  ctrl_rot = 1;
                            else if (str_contains(tp, "ROT_0"))   ctrl_rot = 0;
                        } else if (str_contains(line, "Spot Controllers:") ||
                                   str_contains(line, "Cursor Controller:")) {
                            in_target_vp = 0;
                        }
                    }
                }
            }
        }
    }

    sys1(SYS_close, (u64)pfd[0]);
    if (timed_out) sys2(SYS_kill, (u64)pid, SIGKILL);
    sys4(SYS_wait4, (u64)pid, 0, 0, 0);

    *out_mapper = mapper_rot;
    *out_ctrl = ctrl_rot;
    *out_disp = ptr_disp;
    if (mapper_rot >= 0 && ctrl_rot >= 0) {
        return (mapper_rot - ctrl_rot) & 3;
    }
    return -1;
}

static int detect_cursor_inv_rot(void) {
    int m = -1, c = -1, d = -1;
    for (int attempt = 0; attempt < 3; attempt++) {
        int inv = query_cursor_inv_rot(&m, &c, &d);
        if (inv >= 0) {
            write_mouse_state(m, c, d, inv);
            return inv;
        }
        sleep_ms(80);
    }
    write_mouse_state(m, c, d, 0);
    return 0;
}

static int create_uinput_mouse(void) {
    const char path[] = "/dev/uinput";
    int fd = (int)sys4(SYS_openat, (u64)AT_FDCWD, (u64)path, O_WRONLY | O_NONBLOCK | O_CLOEXEC, 0);
    if (fd < 0) return -1;

    sys3(SYS_ioctl, (u64)fd, UI_SET_EVBIT, EV_KEY);
    sys3(SYS_ioctl, (u64)fd, UI_SET_KEYBIT, BTN_LEFT);
    sys3(SYS_ioctl, (u64)fd, UI_SET_KEYBIT, BTN_RIGHT);
    sys3(SYS_ioctl, (u64)fd, UI_SET_KEYBIT, KEY_HOMEPAGE);

    sys3(SYS_ioctl, (u64)fd, UI_SET_EVBIT, EV_REL);
    sys3(SYS_ioctl, (u64)fd, UI_SET_RELBIT, REL_X);
    sys3(SYS_ioctl, (u64)fd, UI_SET_RELBIT, REL_Y);
    sys3(SYS_ioctl, (u64)fd, UI_SET_RELBIT, REL_WHEEL);

    struct uinput_setup usetup;
    zero_mem(&usetup, sizeof(usetup));
    usetup.id.bustype = BUS_VIRTUAL;
    usetup.id.vendor  = 0x18d1;
    usetup.id.product = 0x9999;
    usetup.id.version = 1;
    const char mname[] = "TV Virtual Mouse";
    copy_str(usetup.name, mname, sizeof(usetup.name));

    if (sys3(SYS_ioctl, (u64)fd, UI_DEV_SETUP, (u64)&usetup) < 0) {
        sys1(SYS_close, (u64)fd);
        return -1;
    }
    if (sys2(SYS_ioctl, (u64)fd, UI_DEV_CREATE) < 0) {
        sys1(SYS_close, (u64)fd);
        return -1;
    }
    /* Wait briefly for Android InputReader to register the pointer device, then nudge 1px so cursor appears immediately */
    sleep_ms(120);
    emit_ev(fd, EV_REL, REL_X, 1);
    emit_syn(fd);
    emit_ev(fd, EV_REL, REL_X, -1);
    emit_syn(fd);
    return fd;
}

static void destroy_uinput_mouse(int *ufd) {
    if (*ufd >= 0) {
        sys2(SYS_ioctl, (u64)(*ufd), UI_DEV_DESTROY);
        sys1(SYS_close, (u64)(*ufd));
        *ufd = -1;
    }
}

static int find_evdev_by_name(const char *target) {
    char path[32];
    char name[128];
    const char prefix[] = "/dev/input/event";

    for (int i = 0; i < 20; i++) {
        int k = 0;
        while (prefix[k]) { path[k] = prefix[k]; k++; }
        if (i >= 10) path[k++] = (char)('0' + (i / 10));
        path[k++] = (char)('0' + (i % 10));
        path[k] = 0;

        int fd = (int)sys4(SYS_openat, (u64)AT_FDCWD, (u64)path, O_RDONLY | O_CLOEXEC, 0);
        if (fd < 0) continue;
        zero_mem(name, sizeof(name));
        if (sys3(SYS_ioctl, (u64)fd, EVIOCGNAME_128, (u64)name) >= 0) {
            if (str_contains(name, target)) {
                return fd;
            }
        }
        sys1(SYS_close, (u64)fd);
    }
    return -1;
}

static int find_remote_evdev(void) {
    int fd = find_evdev_by_name("Google TV Remote");
    if (fd >= 0) return fd;
    return find_evdev_by_name("Remote");
}

static int find_gpio_keys_evdev(void) {
    return find_evdev_by_name("gpio_keys");
}

static int spa_flag_present(void) {
    const char path[] = "/dev/in_spa_settings";
    int fd = (int)sys4(SYS_openat, (u64)AT_FDCWD, (u64)path, O_RDONLY | O_CLOEXEC, 0);
    if (fd >= 0) {
        sys1(SYS_close, (u64)fd);
        return 1;
    }
    return 0;
}

static int create_uinput_spa_kbd(void) {
    const char path[] = "/dev/uinput";
    int fd = (int)sys4(SYS_openat, (u64)AT_FDCWD, (u64)path, O_WRONLY | O_NONBLOCK | O_CLOEXEC, 0);
    if (fd < 0) return -1;

    sys3(SYS_ioctl, (u64)fd, UI_SET_EVBIT, EV_KEY);
    sys3(SYS_ioctl, (u64)fd, UI_SET_KEYBIT, KEY_TAB);
    sys3(SYS_ioctl, (u64)fd, UI_SET_KEYBIT, KEY_LEFTSHIFT);
    sys3(SYS_ioctl, (u64)fd, UI_SET_KEYBIT, KEY_UP);
    sys3(SYS_ioctl, (u64)fd, UI_SET_KEYBIT, KEY_DOWN);
    sys3(SYS_ioctl, (u64)fd, UI_SET_KEYBIT, KEY_LEFT);
    sys3(SYS_ioctl, (u64)fd, UI_SET_KEYBIT, KEY_RIGHT);
    sys3(SYS_ioctl, (u64)fd, UI_SET_KEYBIT, KEY_SELECT);
    sys3(SYS_ioctl, (u64)fd, UI_SET_KEYBIT, KEY_BACK);
    sys3(SYS_ioctl, (u64)fd, UI_SET_KEYBIT, KEY_HOMEPAGE);
    sys3(SYS_ioctl, (u64)fd, UI_SET_KEYBIT, KEY_MUTE);
    sys3(SYS_ioctl, (u64)fd, UI_SET_KEYBIT, KEY_VOLUMEDOWN);
    sys3(SYS_ioctl, (u64)fd, UI_SET_KEYBIT, KEY_VOLUMEUP);
    sys3(SYS_ioctl, (u64)fd, UI_SET_KEYBIT, KEY_POWER);

    struct uinput_setup usetup;
    zero_mem(&usetup, sizeof(usetup));
    usetup.id.bustype = BUS_VIRTUAL;
    usetup.id.vendor  = 0x18d1;
    usetup.id.product = 0x9998;
    usetup.id.version = 1;
    const char kname[] = "TV Settings Assist";
    copy_str(usetup.name, kname, sizeof(usetup.name));

    if (sys3(SYS_ioctl, (u64)fd, UI_DEV_SETUP, (u64)&usetup) < 0) {
        sys1(SYS_close, (u64)fd);
        return -1;
    }
    if (sys2(SYS_ioctl, (u64)fd, UI_DEV_CREATE) < 0) {
        sys1(SYS_close, (u64)fd);
        return -1;
    }
    sleep_ms(60);
    return fd;
}

static void enter_spa_mode(int rfd, int *sfd, int *spa_on) {
    if (*spa_on) return;
    int fd = create_uinput_spa_kbd();
    if (fd < 0) return;
    sys3(SYS_ioctl, (u64)rfd, EVIOCGRAB, 1);
    *sfd = fd;
    *spa_on = 1;
}

static void exit_spa_mode(int rfd, int *sfd, int *spa_on) {
    if (!*spa_on) return;
    sys3(SYS_ioctl, (u64)rfd, EVIOCGRAB, 0);
    destroy_uinput_mouse(sfd);
    *spa_on = 0;
}

static void enter_mouse_mode(int rfd, int *ufd, int *mouse_on, int *inv_rot) {
    if (*mouse_on) return;
    int fd = create_uinput_mouse();
    if (fd < 0) return;
    sys3(SYS_ioctl, (u64)rfd, EVIOCGRAB, 1);
    sleep_ms(30);
    *inv_rot = detect_cursor_inv_rot();
    *ufd = fd;
    *mouse_on = 1;
}

static void exit_mouse_mode(int rfd, int *ufd, int *mouse_on, int send_home) {
    if (!*mouse_on) return;
    if (send_home && *ufd >= 0) {
        emit_ev(*ufd, EV_KEY, KEY_HOMEPAGE, 1);
        emit_syn(*ufd);
        emit_ev(*ufd, EV_KEY, KEY_HOMEPAGE, 0);
        emit_syn(*ufd);
        sleep_ms(30);
    }
    sys3(SYS_ioctl, (u64)rfd, EVIOCGRAB, 0);
    destroy_uinput_mouse(ufd);
    *mouse_on = 0;
}

static void launch_app(const char *component) {
    /* Double-fork so grandchild is reaped by init (zero zombies, zero blocking) */
    s64 pid = sys5(SYS_clone, SIGCHLD, 0, 0, 0, 0);
    if (pid < 0) return;
    if (pid == 0) {
        s64 pid2 = sys5(SYS_clone, SIGCHLD, 0, 0, 0, 0);
        if (pid2 == 0) {
            const char *argv[12];
            argv[0]  = "/system/bin/cmd";
            argv[1]  = "activity";
            argv[2]  = "start-activity";
            argv[3]  = "-a";
            argv[4]  = "android.intent.action.MAIN";
            argv[5]  = "-c";
            argv[6]  = "android.intent.category.LEANBACK_LAUNCHER";
            argv[7]  = "-f";
            argv[8]  = "0x10200000";
            argv[9]  = "-n";
            argv[10] = component;
            argv[11] = 0;
            const char *envp[1];
            envp[0] = 0;
            sys3(SYS_execve, (u64)argv[0], (u64)argv, (u64)envp);
            sys1(SYS_exit, 127);
        }
        sys1(SYS_exit, 0);
    }
    sys4(SYS_wait4, (u64)pid, 0, 0, 0);
}

static void ring_remote(int stop) {
    /* Double-fork /system/bin/cmd activity broadcast (zero zombies, zero blocking) */
    s64 pid = sys5(SYS_clone, SIGCHLD, 0, 0, 0, 0);
    if (pid < 0) return;
    if (pid == 0) {
        s64 pid2 = sys5(SYS_clone, SIGCHLD, 0, 0, 0, 0);
        if (pid2 == 0) {
            const char *argv[12];
            argv[0] = "/system/bin/cmd";
            argv[1] = "activity";
            argv[2] = "broadcast";
            argv[3] = "-n";
            argv[4] = "com.preetknight.tvirsetup/.FindRemoteReceiver";
            argv[5] = "-a";
            if (stop) {
                argv[6] = "com.preetknight.tvirsetup.STOP_RING";
                argv[7] = 0;
            } else {
                argv[6] = "com.preetknight.tvirsetup.RING";
                argv[7] = "--ei";
                argv[8] = "seconds";
                argv[9] = "30";
                argv[10] = 0;
            }
            const char *envp[1];
            envp[0] = 0;
            sys3(SYS_execve, (u64)argv[0], (u64)argv, (u64)envp);
            sys1(SYS_exit, 127);
        }
        sys1(SYS_exit, 0);
    }
    sys4(SYS_wait4, (u64)pid, 0, 0, 0);
}

static void handle_gpio_key(int gfd, s64 *last_vol_ms, s64 *ring_until_ms) {
    struct input_event ev;
    s64 n = sys3(SYS_read, (u64)gfd, (u64)&ev, sizeof(ev));
    if (n != (s64)sizeof(ev)) return;
    if (ev.type == EV_KEY && ev.value == 1) {
        s64 t = now_ms();
        if (ev.code == KEY_VOLUMEUP && (t - *last_vol_ms >= 800)) {
            *last_vol_ms = t;
            ring_remote(0);
            *ring_until_ms = t + 31000LL;
        } else if (ev.code == KEY_VOLUMEDOWN && (t - *last_vol_ms >= 400)) {
            *last_vol_ms = t;
            ring_remote(1);
            *ring_until_ms = 0;
        }
    }
}

/* Entry point (_start) — no libc required */
__attribute__((noreturn, section(".text.entry")))
void _start(void) {
    int gfd = find_gpio_keys_evdev();
    s64 last_vol_ms = 0;
    s64 ring_until_ms = 0;

    for (;;) {
        if (gfd < 0) gfd = find_gpio_keys_evdev();
        int rfd = find_remote_evdev();
        if (rfd < 0) {
            if (gfd >= 0) {
                /* Even while remote is asleep/disconnected, listen passively on Pixel 8 Volume buttons to ring it! */
                struct pollfd gpfd;
                gpfd.fd = gfd;
                gpfd.events = POLLIN;
                gpfd.revents = 0;
                struct timespec ts;
                ts.tv_sec = 2;
                ts.tv_nsec = 0;
                s64 pr = sys5(SYS_ppoll, (u64)&gpfd, 1, (u64)&ts, 0, 8);
                if (pr > 0 && (gpfd.revents & POLLIN)) {
                    handle_gpio_key(gfd, &last_vol_ms, &ring_until_ms);
                } else if (pr > 0 && (gpfd.revents & (POLLERR | POLLHUP | POLLNVAL))) {
                    sys1(SYS_close, (u64)gfd);
                    gfd = -1;
                }
            } else {
                sleep_ms(2000);
            }
            continue;
        }

        int ufd = -1;
        int mouse_on = 0;
        int inv_rot = 0;
        int sfd = -1;
        int spa_on = 0;

        int dir_up = 0, dir_down = 0, dir_left = 0, dir_right = 0;
        int scroll_up = 0, scroll_down = 0;
        s64 hold_start_ms = 0;
        s64 last_tick_ms = 0;
        s64 last_scroll_ms = 0;
        s64 last_mute_ms = 0;
        s64 last_launch_ms = 0;
        u32 last_msc = 0;

        for (;;) {
            /* Sync Settings Compose (SpaActivity) TAB-navigation assist cleanly */
            if (!mouse_on) {
                int want_spa = spa_flag_present();
                if (want_spa && !spa_on) {
                    enter_spa_mode(rfd, &sfd, &spa_on);
                } else if (!want_spa && spa_on) {
                    exit_spa_mode(rfd, &sfd, &spa_on);
                }
            }

            struct pollfd pfds[2];
            u64 nfds = 1;
            pfds[0].fd = rfd;
            pfds[0].events = POLLIN;
            pfds[0].revents = 0;
            if (gfd >= 0) {
                pfds[1].fd = gfd;
                pfds[1].events = POLLIN;
                pfds[1].revents = 0;
                nfds = 2;
            }

            int moving = mouse_on && (dir_up || dir_down || dir_left || dir_right || scroll_up || scroll_down);
            struct timespec ts;
            struct timespec *pts = 0;
            if (moving) {
                ts.tv_sec = 0;
                ts.tv_nsec = 16000000LL; /* 16ms = ~60fps smooth motion */
                pts = &ts;
            } else if (!mouse_on) {
                /* Lightweight check while remote is awake so /dev/in_spa_settings engages/disengages in <=200ms */
                ts.tv_sec = 0;
                ts.tv_nsec = 200000000LL;
                pts = &ts;
            }

            s64 pr = sys5(SYS_ppoll, (u64)pfds, nfds, (u64)pts, 0, 8);
            if (pr < 0) {
                /* Interrupted or error */
                sleep_ms(50);
                continue;
            }
            if (pr > 0 && nfds == 2) {
                if (pfds[1].revents & POLLIN) {
                    handle_gpio_key(gfd, &last_vol_ms, &ring_until_ms);
                } else if (pfds[1].revents & (POLLERR | POLLHUP | POLLNVAL)) {
                    sys1(SYS_close, (u64)gfd);
                    gfd = -1;
                }
            }
            if (pr > 0 && (pfds[0].revents & (POLLERR | POLLHUP | POLLNVAL))) {
                /* Remote disconnected / slept — break out so we close fd and wait cleanly */
                break;
            }

            if (pr > 0 && (pfds[0].revents & POLLIN)) {
                struct input_event ev;
                s64 n = sys3(SYS_read, (u64)rfd, (u64)&ev, sizeof(ev));
                if (n != (s64)sizeof(ev)) {
                    /* Remote disconnected / went to sleep */
                    break;
                }

                if (ev.type == EV_MSC && ev.code == MSC_SCAN) {
                    last_msc = (u32)ev.value;
                    continue;
                }

                if (ev.type == EV_KEY) {
                    /* Any button pressed on the remote itself stops ringing — clear local ring timer */
                    if (ev.value == 1 && ring_until_ms != 0) {
                        ring_until_ms = 0;
                    }
                    /* Primary Toggle: Star (★) button (keycode 423 or MSC 0x000c0186) */
                    if ((ev.code == KEY_STAR_MACRO1 || last_msc == MSC_STAR) && ev.value == 1) {
                        last_msc = 0;
                        if (mouse_on) {
                            dir_up = dir_down = dir_left = dir_right = 0;
                            scroll_up = scroll_down = 0;
                            exit_mouse_mode(rfd, &ufd, &mouse_on, 0);
                        } else {
                            if (spa_on) exit_spa_mode(rfd, &sfd, &spa_on);
                            enter_mouse_mode(rfd, &ufd, &mouse_on, &inv_rot);
                        }
                        continue;
                    }

                    /* Backup Toggle: Double-press Mute within 450ms */
                    if (ev.code == KEY_MUTE && ev.value == 1) {
                        s64 t = now_ms();
                        if (t - last_mute_ms > 50 && t - last_mute_ms < 450) {
                            last_mute_ms = 0;
                            if (mouse_on) {
                                dir_up = dir_down = dir_left = dir_right = 0;
                                scroll_up = scroll_down = 0;
                                exit_mouse_mode(rfd, &ufd, &mouse_on, 0);
                            } else {
                                if (spa_on) exit_spa_mode(rfd, &sfd, &spa_on);
                                enter_mouse_mode(rfd, &ufd, &mouse_on, &inv_rot);
                            }
                            continue;
                        }
                        last_mute_ms = t;
                    }

                    if (!mouse_on) {
                        /* Normal Mode shortcuts: YouTube -> TizenTube, Netflix -> Nuvio */
                        if (ev.code == KEY_UNKNOWN && ev.value == 1) {
                            s64 t = now_ms();
                            if (t - last_launch_ms >= 600) {
                                if (last_msc == MSC_YOUTUBE) {
                                    last_launch_ms = t;
                                    launch_app("io.gh.reisxd.tizentube.cobalt/dev.cobalt.app.MainActivity");
                                } else if (last_msc == MSC_NETFLIX) {
                                    last_launch_ms = t;
                                    launch_app("com.nuvio.tv/.launcher.AppIconDefault");
                                }
                            }
                        } else if (spa_on && sfd >= 0) {
                            /* On Android Settings Compose SpaActivity: map Down -> TAB and Up -> Shift+TAB
                             * so D-Pad scrolls smoothly through every row and NEVER gets trapped in TopAppBar! */
                            if (ev.code == KEY_DOWN) {
                                if (ev.value == 1 || ev.value == 2) {
                                    emit_ev(sfd, EV_KEY, KEY_TAB, 1);
                                    emit_syn(sfd);
                                    emit_ev(sfd, EV_KEY, KEY_TAB, 0);
                                    emit_syn(sfd);
                                }
                            } else if (ev.code == KEY_UP) {
                                if (ev.value == 1 || ev.value == 2) {
                                    emit_ev(sfd, EV_KEY, KEY_LEFTSHIFT, 1);
                                    emit_syn(sfd);
                                    emit_ev(sfd, EV_KEY, KEY_TAB, 1);
                                    emit_syn(sfd);
                                    emit_ev(sfd, EV_KEY, KEY_TAB, 0);
                                    emit_syn(sfd);
                                    emit_ev(sfd, EV_KEY, KEY_LEFTSHIFT, 0);
                                    emit_syn(sfd);
                                }
                            } else if (ev.code == KEY_HOMEPAGE && ev.value == 1) {
                                emit_ev(sfd, EV_KEY, KEY_HOMEPAGE, 1);
                                emit_syn(sfd);
                                emit_ev(sfd, EV_KEY, KEY_HOMEPAGE, 0);
                                emit_syn(sfd);
                                sleep_ms(20);
                                exit_spa_mode(rfd, &sfd, &spa_on);
                            } else if (ev.code == KEY_LEFT || ev.code == KEY_RIGHT ||
                                       ev.code == KEY_SELECT || ev.code == KEY_BACK ||
                                       ev.code == KEY_MUTE || ev.code == KEY_VOLUMEUP ||
                                       ev.code == KEY_VOLUMEDOWN || ev.code == KEY_POWER) {
                                emit_ev(sfd, EV_KEY, ev.code, ev.value);
                                emit_syn(sfd);
                            }
                        }
                        last_msc = 0;
                        continue;
                    }

                    /* Mouse Mode is ACTIVE — handle remote keys */
                    int pressed = (ev.value != 0) ? 1 : 0;

                    if (ev.code == KEY_UP || ev.code == KEY_DOWN || ev.code == KEY_LEFT || ev.code == KEY_RIGHT) {
                        int was_moving = (dir_up || dir_down || dir_left || dir_right);
                        if (ev.code == KEY_UP)    dir_up    = pressed;
                        if (ev.code == KEY_DOWN)  dir_down  = pressed;
                        if (ev.code == KEY_LEFT)  dir_left  = pressed;
                        if (ev.code == KEY_RIGHT) dir_right = pressed;

                        if (ev.value == 1) {
                            /* Gentle precision nudge on initial tap (Android scales REL units on 4K 640dpi) */
                            int dx = (dir_right - dir_left) * 3;
                            int dy = (dir_down - dir_up) * 3;
                            emit_move(ufd, dx, dy, inv_rot);
                            s64 t = now_ms();
                            if (!was_moving) hold_start_ms = t;
                            last_tick_ms = t + 110; /* short pause after tap before continuous glide starts */
                        }
                    } else if (ev.code == KEY_SELECT) {
                        /* OK button = Left Click (supports hold+drag!) */
                        if (ev.value == 1 || ev.value == 0) {
                            emit_ev(ufd, EV_KEY, BTN_LEFT, ev.value);
                            emit_syn(ufd);
                        }
                    } else if (ev.code == KEY_BACK) {
                        /* Back button = Right Click (Android Back) */
                        if (ev.value == 1 || ev.value == 0) {
                            emit_ev(ufd, EV_KEY, BTN_RIGHT, ev.value);
                            emit_syn(ufd);
                        }
                    } else if (ev.code == KEY_HOMEPAGE && ev.value == 1) {
                        /* Home button = Auto-exit Mouse Mode & go Home */
                        dir_up = dir_down = dir_left = dir_right = 0;
                        scroll_up = scroll_down = 0;
                        exit_mouse_mode(rfd, &ufd, &mouse_on, 1);
                    } else if (ev.code == KEY_UNKNOWN) {
                        /* YouTube = Scroll Up, Netflix = Scroll Down (only while Mouse Mode ON) */
                        if (ev.value == 0) {
                            scroll_up = 0;
                            scroll_down = 0;
                        } else if (last_msc == MSC_YOUTUBE) {
                            scroll_up = 1;
                            if (ev.value == 1) {
                                emit_ev(ufd, EV_REL, REL_WHEEL, 3);
                                emit_syn(ufd);
                                last_scroll_ms = now_ms();
                            }
                        } else if (last_msc == MSC_NETFLIX) {
                            scroll_down = 1;
                            if (ev.value == 1) {
                                emit_ev(ufd, EV_REL, REL_WHEEL, -3);
                                emit_syn(ufd);
                                last_scroll_ms = now_ms();
                            }
                        }
                    }
                    last_msc = 0;
                }
            }

            /* Continuous smooth 60fps cursor movement & wheel scroll while held */
            if (mouse_on) {
                s64 t = now_ms();
                if ((dir_up || dir_down || dir_left || dir_right) && (t - last_tick_ms >= 16)) {
                    s64 held = t - hold_start_ms;
                    /* Smooth speed curve: 2 units/frame -> ramps gently up to 11 units/frame over 700ms */
                    int speed = 2;
                    if (held > 200) {
                        s64 extra = (held - 200) * 9 / 700;
                        if (extra > 9) extra = 9;
                        speed += (int)extra;
                    }
                    int dx = (dir_right - dir_left) * speed;
                    int dy = (dir_down - dir_up) * speed;
                    emit_move(ufd, dx, dy, inv_rot);
                    last_tick_ms = t;
                }
                if ((scroll_up || scroll_down) && (t - last_scroll_ms >= 90)) {
                    int dw = (scroll_up - scroll_down) * 2;
                    if (dw != 0) {
                        emit_ev(ufd, EV_REL, REL_WHEEL, dw);
                        emit_syn(ufd);
                    }
                    last_scroll_ms = t;
                }
            }
        }

        /* Clean up on remote disconnect */
        if (mouse_on) {
            exit_mouse_mode(rfd, &ufd, &mouse_on, 0);
        }
        if (spa_on) {
            exit_spa_mode(rfd, &sfd, &spa_on);
        }
        sys1(SYS_close, (u64)rfd);
        sleep_ms(1000);
    }
}
