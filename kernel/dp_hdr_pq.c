typedef unsigned char u8;
typedef signed char s8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long u64;

extern int _printk(const char *fmt, ...);
extern void *ioremap_prot(u64 phys_addr, u64 size, u64 prot);
extern void iounmap(void *io_addr);
extern void usleep_range_state(u64 min, u64 max, u32 state);
extern const int param_ops_uint;

struct this_module_stub {
    u8 pad0[0x18];
    char name[56];
    u8 pad1[0x170 - 0x18 - 56];
    int (*init)(void);
    u8 pad2[0x3d8 - 0x170 - 8];
    void (*exit)(void);
    u8 pad3[0x440 - 0x3d8 - 8];
};
extern struct this_module_stub __this_module;

/* Dynamic CTA-861.3 26-byte DRM words (overridable via insmod dp_hdr_pq.ko w1=... w6=... mute=0|1) */
static u32 w1 = 0x86c433c2U; /* Gx=0.265, Gy=0.690 (DCI-P3 default) */
static u32 w2 = 0x0bb81d4cU; /* Bx=0.150, By=0.060 */
static u32 w3 = 0x3e8084d0U; /* Rx=0.680, Ry=0.320 */
static u32 w4 = 0x40423d13U; /* Wx=0.3127, Wy=0.3290 (D65) */
static u32 w5 = 0x003203e8U; /* MaxLum=1000 nits, MinLum=0.005 nits */
static u32 w6 = 0x019003e8U; /* MaxCLL=1000 nits, MaxFALL=400 nits */
static u32 mute = 0;         /* mute=1: VSYNC-locked pure 0-nit OLED black curtain while TV enters HDR10 */
static u32 fade = 0;         /* fade=1: silky 16-frame 60fps smoothstep hardware fade-in from pure black */

struct kernel_param_stub {
    const char *name;
    struct this_module_stub *mod;
    const void *ops;
    u16 perm;
    s8 level;
    u8 flags;
    u32 pad;
    void *arg;
};

#define DEFINE_U32_PARAM(pname, var) \
    static const char __param_str_##pname[] = #pname; \
    __attribute__((section("__param"), used, aligned(8))) \
    static const struct kernel_param_stub __param_##pname = { \
        .name = __param_str_##pname, \
        .mod = &__this_module, \
        .ops = &param_ops_uint, \
        .perm = 0, \
        .level = -1, \
        .flags = 0, \
        .pad = 0, \
        .arg = &(var), \
    }

DEFINE_U32_PARAM(w1, w1);
DEFINE_U32_PARAM(w2, w2);
DEFINE_U32_PARAM(w3, w3);
DEFINE_U32_PARAM(w4, w4);
DEFINE_U32_PARAM(w5, w5);
DEFINE_U32_PARAM(w6, w6);
DEFINE_U32_PARAM(mute, mute);
DEFINE_U32_PARAM(fade, fade);

static inline u32 readl_raw(const volatile void *addr) {
    u32 val;
    __asm__ __volatile__("ldr %w0, [%1]" : "=r"(val) : "r"(addr) : "memory");
    __asm__ __volatile__("dsb ld" ::: "memory");
    return val;
}

static inline void writel_raw(u32 val, volatile void *addr) {
    __asm__ __volatile__("dsb st" ::: "memory");
    __asm__ __volatile__("str %w0, [%1]" :: "r"(val), "r"(addr) : "memory");
}

static inline void write_dqe1_gm(volatile u8 *decon1, volatile u8 *dqe1, u32 kv, u32 ov) {
    u32 ov0 = (ov << 16) | ov;
    writel_raw(kv,  dqe1 + 0x1404);
    writel_raw(0U,  dqe1 + 0x1408);
    writel_raw(kv,  dqe1 + 0x140C);
    writel_raw(0U,  dqe1 + 0x1410);
    writel_raw(kv,  dqe1 + 0x1414);
    writel_raw(ov0, dqe1 + 0x1418);
    writel_raw(ov,  dqe1 + 0x141C);
    writel_raw(1U,  dqe1 + 0x1400);
    writel_raw(readl_raw(decon1 + 0x050) | 0x81000000U, decon1 + 0x050);
}

static inline void apply_dqe1_limited(u32 dp_ctrl) {
    static const u32 fade_in_lut[9] = { 10U, 30U, 66U, 114U, 166U, 210U, 240U, 253U, 256U };
    volatile u8 *decon1 = (volatile u8 *)ioremap_prot(0x19471000UL, 0x1000UL, 0x0068000000000f13UL);
    volatile u8 *dqe1   = (volatile u8 *)ioremap_prot(0x194E0000UL, 0x4000UL, 0x0068000000000f13UL);
    if (decon1 && dqe1 && (readl_raw(decon1 + 0x200) & 0x2000U)) {
        /* Tensor G3 DQE1 GAMMA_MATRIX (+0x800 => 0x1400):
         * 8-bit DP (bpc=1): K=1759 (219/255*2048), O=63 -> exact 16..235 with DISP_DITHER (zero OLED bar glow, zero crush)
         * 10-bit DP (bpc=2): K=1754 (876/1023*2048), O=64 -> exact 64..940 native 10-bit Limited Range
         */
        u32 is10   = (((dp_ctrl >> 4) & 0x7U) == 2U);
        u32 k_full = is10 ? 0x000006DAU : 0x000006DFU;
        u32 o_full = is10 ? 0x00000040U : 0x0000003FU;
        u32 cur_en = readl_raw(dqe1 + 0x1400);
        u32 cur_k  = readl_raw(dqe1 + 0x1404) & 0xFFFFU;

        if (mute == 0U && fade && cur_en == 1U && cur_k == 0U) {
            for (u32 i = 0; i < 9U; i++) {
                if (!(readl_raw(decon1 + 0x200) & 0x2000U)) break;
                u32 kv = (k_full * fade_in_lut[i] + 128U) >> 8;
                write_dqe1_gm(decon1, dqe1, kv, o_full);
                if (i < 8U) usleep_range_state(16000UL, 16800UL, 2U);
            }
        } else {
            u32 kv  = mute ? 0U : k_full;
            u32 ov  = mute ? 0U : o_full;
            u32 ov0 = (ov << 16) | ov;
            if (cur_en != 1U || readl_raw(dqe1 + 0x1404) != kv || readl_raw(dqe1 + 0x1418) != ov0) {
                write_dqe1_gm(decon1, dqe1, kv, ov);
            }
        }
    }
    if (dqe1) iounmap((void *)dqe1);
    if (decon1) iounmap((void *)decon1);
}

__asm__(
    ".section .text.init_fn,\"ax\",@progbits\n"
    ".align 2\n"
    ".word 0x36b1c5a6\n"
);
__attribute__((section(".text.init_fn")))
int init_module(void) {
    volatile u8 *base = (volatile u8 *)ioremap_prot(0x110f5000UL, 0x1000UL, 0x0068000000000f13UL);
    if (!base) return -1;

    // 1. Send genuine SPD InfoFrame (0x83): Vendor="Google", Product="Google Pixel TV", SDI=0x01 (Digital STB)
    u32 pkt = readl_raw(base + 0xc10);
    writel_raw((pkt & ~0xffU) | 0x83U, base + 0xc10);
    writel_raw(0x676f6f47U, base + 0xc60);
    writel_raw(0x0000656cU, base + 0xc64);
    writel_raw(0x676f6f47U, base + 0xc68);
    writel_raw(0x5020656cU, base + 0xc6c);
    writel_raw(0x6c657869U, base + 0xc70);
    writel_raw(0x00565420U, base + 0xc74);
    writel_raw(0x00000001U, base + 0xc78);

    // 2. Send genuine DP 1.4 InfoFrame SDP v1.3 AVI (0x82) via 0x5CC0..0x5CE8 (slot #2, bit 5) — bypasses legacy v1.2 AVI ignored by DP->HDMI 2.0 bridges!
    //    HB = 00 82 1B 4C, RS(4,2) PB = 00 F5 D7 6E; Ver=2, Len=13, PB1=RGB, PB2=0xE8 (C=3 Extended, 16:9), PB3=0x64 (EC=6 BT.2020 RGB + Q=1 Limited), PB4=VIC
    u32 orig_avi = readl_raw(base + 0xc40);
    u32 pb1 = orig_avi & 0x9fU;
    u32 vic = (orig_avi >> 24) & 0xffU;
    if (!pb1) pb1 = 0x12U;
    writel_raw(0U, base + 0xc0c);
    writel_raw(0x4c1b8200U, base + 0xce4);
    writel_raw(0x6ed7f500U, base + 0xce8);
    writel_raw(0x02U | (0x0dU << 8) | (pb1 << 16) | (0xe8U << 24), base + 0xcc0);
    writel_raw(0x64U | (vic << 8), base + 0xcc4);
    writel_raw(0U, base + 0xcc8);
    writel_raw(0U, base + 0xccc);
    writel_raw(0U, base + 0xcd0);
    writel_raw(0U, base + 0xcd4);
    writel_raw(0U, base + 0xcd8);
    writel_raw(0U, base + 0xcdc);

    // 3. Tensor G3 32-byte DP 1.4a InfoFrame SDP v1.3 slot #1 (0x5D84): HB=00,87,1D,4C + RS(4,2) parity 00,2D,A6,6E
    writel_raw(0x4c1d8700U, base + 0xd84);
    writel_raw(0x6ea62d00U, base + 0xd88);

    // 4. Full 26-byte CTA-861.3 DRM (Ver=1, Len=26, EOTF=2 PQ, Type 1, dynamic/default mastering + MaxCLL/MaxFALL)
    writel_raw(0x00021a01U, base + 0xd8c);
    writel_raw(w1, base + 0xd90);
    writel_raw(w2, base + 0xd94);
    writel_raw(w3, base + 0xd98);
    writel_raw(w4, base + 0xd9c);
    writel_raw(w5, base + 0xda0);
    writel_raw(w6, base + 0xda4);
    writel_raw(0x00000000U, base + 0xda8);

    // Update & send SPD (bit 0), SDP v1.3 AVI (bit 5), SDP v1.3 DRM (bit 6); disable legacy v1.2 AVI (bit 2) & legacy HDR (bit 4)
    writel_raw(readl_raw(base + 0xc04) | 0x61U, base + 0xc04);
    writel_raw((readl_raw(base + 0xc08) & ~0x14U) | 0x61U, base + 0xc08);

    // 5. Program Tensor G3 DQE1 GAMMA_MATRIX (after InfoFrames so fade-in reveals already-applied per-movie MaxCLL/MaxFALL!)
    apply_dqe1_limited(readl_raw(base + 0x400));

    _printk("dp_hdr_pq: 26B PQ + v1.3 BT2020 AVI mute=%u fade=%u maxL=%u minL=%u cll=%u fall=%u d0=%08x d1=%08x 5c08=%08x\n",
            mute, fade,
            w5 & 0xffffU, (w5 >> 16) & 0xffffU,
            w6 & 0xffffU, (w6 >> 16) & 0xffffU,
            readl_raw(base + 0xcc0), readl_raw(base + 0xcc4), readl_raw(base + 0xc08));

    iounmap((void *)base);
    return -1;
}

__asm__(
    ".section .text.exit_fn,\"ax\",@progbits\n"
    ".align 2\n"
    ".word 0xa540670c\n"
);
__attribute__((section(".text.exit_fn")))
void cleanup_module(void) {}

__attribute__((section(".modinfo"), used))
static const char modinfo_str[] =
    "license=GPL\0"
    "vermagic=6.1.162-android14-11-gd7a0a08e0e15-ab16261946 SMP preempt mod_unload modversions aarch64\0"
    "name=dp_hdr_pq\0";

struct modversion_info {
    u64 crc;
    char name[56];
};

__attribute__((section("__versions"), used, aligned(8)))
static const struct modversion_info versions[] = {
    { 0xea759d7fUL, "module_layout" },
    { 0x92997ed8UL, "_printk" },
    { 0x40863ba1UL, "ioremap_prot" },
    { 0xedc03953UL, "iounmap" },
    { 0xc3055d20UL, "usleep_range_state" },
    { 0x7d68eebbUL, "param_ops_uint" },
};

__attribute__((section(".gnu.linkonce.this_module"), used, aligned(64)))
struct this_module_stub __this_module = {
    .name = "dp_hdr_pq",
    .init = init_module,
    .exit = cleanup_module,
};

__asm__(
    ".section .plt, \"ax\", @progbits\n"
    ".space 128\n"
    ".section .init.plt, \"ax\", @progbits\n"
    ".space 128\n"
    ".previous\n"
);
