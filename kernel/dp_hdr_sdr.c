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

/* mute=0: calibrated SDR Limited + EOTF=0/BT.709
 * mute=1: VSYNC-locked pure 0-nit OLED black curtain (DQE1 k=0, o=0) + EOTF=0/BT.709
 * mute=2: DQE1-only black curtain (does not touch DP InfoFrames; safe during brief HDR glitch debounce)
 * fade=1: 60fps hardware DQE1 smoothstep fade-in (mute=0) or fast 5-frame fade-out (mute=2)
 */
static u32 mute = 0;
static u32 fade = 0;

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

static inline void apply_dqe1_sdr_limited(u32 dp_ctrl) {
    static const u32 fade_in_lut[9] = { 10U, 30U, 66U, 114U, 166U, 210U, 240U, 253U, 256U };
    static const u32 fade_out_lut[4] = { 168U, 84U, 24U, 0U };

    volatile u8 *decon1 = (volatile u8 *)ioremap_prot(0x19471000UL, 0x1000UL, 0x0068000000000f13UL);
    volatile u8 *dqe1   = (volatile u8 *)ioremap_prot(0x194E0000UL, 0x4000UL, 0x0068000000000f13UL);
    if (decon1 && dqe1 && (readl_raw(decon1 + 0x200) & 0x2000U)) {
        /* Tensor G3 DQE1 pipeline order: GAMMA_MATRIX (0x1400) -> DEGAMMA (0x1800) -> REGAMMA0 (0x2400) -> DISP_DITHER.
         * In ColorMode::SRGB (7), HWC enables DEGAMMA (0x1800=1) with an sRGB_EOTF^(1/2.2) LUT:
         *   8-bit (bpc=1):  k=1838 (0x72E), o=27 (0x1B) -> DX=27 => 15.38/255 (dead OLED OFF + dither margin), step 1 => 16.32/255, 255 => 235.0
         *   10-bit (bpc=2): k=1830 (0x726), o=28 (0x1C) -> DX=28 => 63.45/1023 (dead OLED OFF + dither margin), step 1 => 64.20/1023, 1023 => 940.0
         * Pre-compensating GAMMA_MATRIX before DEGAMMA gives exact 16..235 / 64..940 without fighting HWC!
         * If DEGAMMA is off (0), fall back to direct linear Limited Range (k=1759/1754, o=63/64).
         */
        u32 is10   = (((dp_ctrl >> 4) & 0x7U) == 2U);
        u32 deg_on = readl_raw(dqe1 + 0x1800) & 1U;
        u32 k_full = deg_on ? (is10 ? 0x00000726U : 0x0000072EU)
                            : (is10 ? 0x000006DAU : 0x000006DFU);
        u32 o_full = deg_on ? (is10 ? 0x0000001CU : 0x0000001BU)
                            : (is10 ? 0x00000040U : 0x0000003FU);
        u32 cur_en = readl_raw(dqe1 + 0x1400);
        u32 cur_k  = readl_raw(dqe1 + 0x1404) & 0xFFFFU;
        u32 cur_o  = readl_raw(dqe1 + 0x1418) & 0xFFFFU;

        if (mute == 2U && fade && cur_en == 1U && cur_k > 0U) {
            /* Crisp 4-frame (~50ms) 60fps fade-out from active gain -> pure 0-nit OLED black */
            for (u32 i = 0; i < 4U; i++) {
                if (!(readl_raw(decon1 + 0x200) & 0x2000U)) break;
                u32 g = fade_out_lut[i];
                u32 kv = (cur_k * g + 128U) >> 8;
                u32 ov = g ? cur_o : 0U;
                write_dqe1_gm(decon1, dqe1, kv, ov);
                if (i < 3U) usleep_range_state(16000UL, 16800UL, 2U);
            }
        } else if (mute == 0U && fade && cur_en == 1U && cur_k == 0U) {
            /* Snappy 9-frame (~132ms) 60fps smoothstep fade-in from pure OLED black -> calibrated SDR */
            for (u32 i = 0; i < 9U; i++) {
                if (!(readl_raw(decon1 + 0x200) & 0x2000U)) break;
                u32 g = fade_in_lut[i];
                u32 kv = (k_full * g + 128U) >> 8;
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
    if (mute == 2U) {
        apply_dqe1_sdr_limited(0U);
        _printk("dp_hdr_sdr: DQE1 black curtain armed (mute=2 fade=%u)\n", fade);
        return -1;
    }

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

    // 2. Send genuine DP 1.4 InfoFrame SDP v1.3 AVI (0x82) via 0x5CC0..0x5CE8 (BT.709 RGB + Q=1 Limited, matching DQE1 Limited output)
    u32 orig_avi = readl_raw(base + 0xc40);
    u32 pb1 = orig_avi & 0x9fU;
    u32 vic = (orig_avi >> 24) & 0xffU;
    if (!pb1) pb1 = 0x12U;
    writel_raw(0U, base + 0xc0c);
    writel_raw(0x4c1b8200U, base + 0xce4);
    writel_raw(0x6ed7f500U, base + 0xce8);
    writel_raw(0x02U | (0x0dU << 8) | (pb1 << 16) | (0xa8U << 24), base + 0xcc0); /* PB2=0xA8: C=2 (BT.709), M=2 (16:9), R=8 */
    writel_raw(0x04U | (vic << 8), base + 0xcc4);                               /* PB3=0x04: EC=0, Q=1 (Limited); PB4=VIC */
    writel_raw(0U, base + 0xcc8);
    writel_raw(0U, base + 0xccc);
    writel_raw(0U, base + 0xcd0);
    writel_raw(0U, base + 0xcd4);
    writel_raw(0U, base + 0xcd8);
    writel_raw(0U, base + 0xcdc);

    // 3. Tensor G3 32-byte DP 1.4a InfoFrame SDP v1.3 slot #1 (0x5D84): explicit EOTF=0 (SDR) so OLED TVs cleanly exit HDR
    writel_raw(0x4c1d8700U, base + 0xd84);
    writel_raw(0x6ea62d00U, base + 0xd88);
    writel_raw(0x00001a01U, base + 0xd8c);
    writel_raw(0x00000000U, base + 0xd90);
    writel_raw(0x00000000U, base + 0xd94);
    writel_raw(0x00000000U, base + 0xd98);
    writel_raw(0x00000000U, base + 0xd9c);
    writel_raw(0x00000000U, base + 0xda0);
    writel_raw(0x00000000U, base + 0xda4);
    writel_raw(0x00000000U, base + 0xda8);

    // Update & send SPD (bit 0), SDP v1.3 AVI (bit 5), SDP v1.3 DRM (bit 6); disable legacy v1.2 AVI (bit 2) & legacy HDR (bit 4)
    writel_raw(readl_raw(base + 0xc04) | 0x61U, base + 0xc04);
    writel_raw((readl_raw(base + 0xc08) & ~0x14U) | 0x61U, base + 0xc08);

    // 4. Program Tensor G3 DQE1 GAMMA_MATRIX (after InfoFrames so fade-in starts on already-settled SDR InfoFrames!)
    apply_dqe1_sdr_limited(readl_raw(base + 0x400));

    _printk("dp_hdr_sdr: 26B SDR + v1.3 BT709 AVI mute=%u fade=%u d0=%08x d1=%08x 5c08=%08x\n",
            mute, fade, readl_raw(base + 0xcc0), readl_raw(base + 0xcc4), readl_raw(base + 0xc08));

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
    "name=dp_hdr_sdr\0";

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
    .name = "dp_hdr_sdr",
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
