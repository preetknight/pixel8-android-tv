typedef unsigned char u8;
typedef signed char s8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long u64;

extern int _printk(const char *fmt, ...);
extern void *ioremap_prot(u64 phys_addr, u64 size, u64 prot);
extern void iounmap(void *io_addr);
extern void usleep_range_state(u64 min, u64 max, u32 state);
extern int dp_dpcd_read_for_hdcp22(u32 address, u32 length, u8 *data);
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
static u32 fade = 0;         /* fade=1: silky 9-frame 60fps smoothstep hardware fade-in from pure black */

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

/* Returns: 1 = VIA Labs VL605 (Cable Matters), 2 = Capstone CS5563 "cHDMIb" (Hagibis), 0 = other/TMDS */
static inline u32 detect_bridge(void) {
    u8 id[9] = { 0U };
    if (dp_dpcd_read_for_hdcp22(0x0500U, 9U, id) == 0) {
        if (id[0] == 0x00U && id[1] == 0x1FU && id[2] == 0xF2U)
            return 1U;
        if (id[3] == 'c' && id[4] == 'H' && id[5] == 'D' &&
            id[6] == 'M' && id[7] == 'I' && id[8] == 'b')
            return 2U;
    }
    return 0U;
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

static inline void write_dqe1_off(volatile u8 *decon1, volatile u8 *dqe1) {
    writel_raw(0U, dqe1 + 0x1400);
    writel_raw(readl_raw(decon1 + 0x050) | 0x81000000U, decon1 + 0x050);
}

static inline void apply_dqe1_hdr(u32 dp_ctrl, u32 full_range) {
    static const u32 fade_in_lut[9] = { 10U, 30U, 66U, 114U, 166U, 210U, 240U, 253U, 256U };
    volatile u8 *decon1 = (volatile u8 *)ioremap_prot(0x19471000UL, 0x1000UL, 0x0068000000000f13UL);
    volatile u8 *dqe1   = (volatile u8 *)ioremap_prot(0x194E0000UL, 0x4000UL, 0x0068000000000f13UL);
    if (decon1 && dqe1 && (readl_raw(decon1 + 0x200) & 0x2000U)) {
        u32 is10   = (((dp_ctrl >> 4) & 0x7U) == 2U);
        u32 cur_en = readl_raw(dqe1 + 0x1400);
        u32 cur_k  = readl_raw(dqe1 + 0x1404) & 0xFFFFU;
        u32 k_full = full_range ? 0x00000800U : (is10 ? 0x000006DAU : 0x000006DFU);
        u32 o_full = full_range ? 0x00000000U : (is10 ? 0x00000040U : 0x0000003FU);

        if (mute == 0U && fade && cur_en == 1U && cur_k == 0U) {
            for (u32 i = 0; i < 9U; i++) {
                if (!(readl_raw(decon1 + 0x200) & 0x2000U)) break;
                if (full_range && i == 8U) {
                    write_dqe1_off(decon1, dqe1);
                } else {
                    u32 kv = (k_full * fade_in_lut[i] + 128U) >> 8;
                    write_dqe1_gm(decon1, dqe1, kv, o_full);
                }
                if (i < 8U) usleep_range_state(16000UL, 16800UL, 2U);
            }
        } else if (mute) {
            if (cur_en != 1U || cur_k != 0U || readl_raw(dqe1 + 0x1418) != 0U)
                write_dqe1_gm(decon1, dqe1, 0U, 0U);
        } else if (full_range) {
            if (cur_en != 0U) write_dqe1_off(decon1, dqe1);
        } else {
            u32 ov0 = (o_full << 16) | o_full;
            if (cur_en != 1U || readl_raw(dqe1 + 0x1404) != k_full || readl_raw(dqe1 + 0x1418) != ov0) {
                write_dqe1_gm(decon1, dqe1, k_full, o_full);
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
    u32 bridge = detect_bridge();
    u32 is_vl605 = (bridge == 1U);
    u32 is_cs5563 = (bridge == 2U);
    u32 full_range = (is_vl605 || is_cs5563);
    volatile u8 *base = (volatile u8 *)ioremap_prot(0x110f5000UL, 0x1000UL, 0x0068000000000f13UL);
    if (!base) return -1;

    u32 dp_ctrl = readl_raw(base + 0x400);
    u32 is10    = (((dp_ctrl >> 4) & 0x7U) == 2U);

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

    // 2. Enable Tensor G3 native HDR/PPS gate (0x5104=1) + SDP Splitting (0x5C00=1)
    writel_raw(1U, base + 0x104);
    writel_raw(1U, base + 0xc00);
    writel_raw(0U, base + 0xc0c);

    // 3. AVI InfoFrame:
    //    - CS5563 ("cHDMIb"): DP 1.4 SDP v1.3 AVI (0x5CC0, bit 5), PB2=0xE8 (Extended), PB3=0x68 (BT.2020 + Q=2 Full!)
    //    - VL605: Native AVI (0x5C40, bit 2), PB3=0x68 (Q=2 Full)
    //    - Other / TMDS: Native AVI (0x5C40, bit 2), PB3=0x64 (BT.2020 + Q=1 Limited)
    u32 orig_avi  = readl_raw(base + 0xc40);
    u32 orig_avi4 = readl_raw(base + 0xc44);
    u32 pb1, vic;
    if ((orig_avi & 0xffffU) == 0x0d02U) {
        pb1 = (orig_avi >> 16) & 0x9fU;
        vic = (orig_avi4 >> 8) & 0xffU;
    } else {
        pb1 = orig_avi & 0x9fU;
        vic = (orig_avi >> 24) & 0xffU;
    }
    if (pb1 != 0x12U) pb1 = 0x12U;
    if (!vic || vic > 127U) vic = 0x61U;
    if (is_cs5563) {
        writel_raw(0x4c1b8200U, base + 0xce4);
        writel_raw(0x6ed7f500U, base + 0xce8);
        writel_raw(0x02U | (0x0dU << 8) | (pb1 << 16) | (0xe8U << 24), base + 0xcc0);
        writel_raw(0x68U | (vic << 8), base + 0xcc4);
        writel_raw(0U, base + 0xcc8);
        writel_raw(0U, base + 0xccc);
        writel_raw(0U, base + 0xcd0);
        writel_raw(0U, base + 0xcd4);
        writel_raw(0U, base + 0xcd8);
        writel_raw(0U, base + 0xcdc);
        writel_raw(0U, base + 0xce0);
    } else {
        u32 pb3 = is_vl605 ? 0x68U : 0x64U;
        writel_raw(pb1 | (0xe8U << 8) | (pb3 << 16) | (vic << 24), base + 0xc40);
        writel_raw(0U, base + 0xc44);
        writel_raw(0U, base + 0xc48);
        writel_raw(0U, base + 0xc4c);
    }

    // 4. VESA DP 1.4a standard CTA-861.3 Static HDR10 InfoFrame via General InfoFrame 0x5D84..0x5DA8 (bit 6)
    u32 cur_5c08 = readl_raw(base + 0xc08);
    int hdr_changed = ((cur_5c08 & 0x40U) == 0U) ||
                      (is_cs5563 ? ((cur_5c08 & 0x10U) != 0U) : ((cur_5c08 & 0x30U) != 0U)) ||
                      (readl_raw(base + 0xd84) != 0x4c1d8700U) || (readl_raw(base + 0xd88) != 0x6ea62d00U) ||
                      (readl_raw(base + 0xd8c) != 0x00021a01U) || (readl_raw(base + 0xd90) != w1) ||
                      (readl_raw(base + 0xd94) != w2) || (readl_raw(base + 0xd98) != w3) ||
                      (readl_raw(base + 0xd9c) != w4) || (readl_raw(base + 0xda0) != w5) ||
                      (readl_raw(base + 0xda4) != w6);
    if (hdr_changed) {
        writel_raw(0x4c1d8700U, base + 0xd84);
        writel_raw(0x6ea62d00U, base + 0xd88);
        writel_raw(0x00021a01U, base + 0xd8c);
        writel_raw(w1, base + 0xd90);
        writel_raw(w2, base + 0xd94);
        writel_raw(w3, base + 0xd98);
        writel_raw(w4, base + 0xd9c);
        writel_raw(w5, base + 0xda0);
        writel_raw(w6, base + 0xda4);
        writel_raw(0U, base + 0xda8);
    }

    if (is_cs5563) {
        u32 upd = hdr_changed ? 0x61U : 0x21U;
        writel_raw(readl_raw(base + 0xc04) | upd, base + 0xc04);
        writel_raw((cur_5c08 & ~0x14U) | 0x61U, base + 0xc08);
    } else {
        u32 upd = hdr_changed ? 0x45U : 0x05U;
        writel_raw(readl_raw(base + 0xc04) | upd, base + 0xc04);
        writel_raw((cur_5c08 & ~0x30U) | 0x45U, base + 0xc08);
    }

    // 5. Program Tensor G3 DQE1 GAMMA_MATRIX (Full Range OFF on VL605 & CS5563, Limited ON on TMDS bridges)
    apply_dqe1_hdr(dp_ctrl, full_range);

    const char *tag = is_vl605  ? (is10 ? "10b-Full-VL605"  : "8b-Full-VL605")
                    : is_cs5563 ? (is10 ? "10b-Full-CS5563" : "8b-Full-CS5563")
                                : (is10 ? "10b-Lim"         : "8b-Lim");
    _printk("dp_hdr_pq: 0x5d84 DP1.4a PQ (%s) mute=%u fade=%u chg=%d maxL=%u minL=%u cll=%u fall=%u avi=%08x/%08x 5c08=%08x\n",
            tag, mute, fade, hdr_changed,
            w5 & 0xffffU, (w5 >> 16) & 0xffffU,
            w6 & 0xffffU, (w6 >> 16) & 0xffffU,
            is_cs5563 ? readl_raw(base + 0xcc0) : readl_raw(base + 0xc40),
            is_cs5563 ? readl_raw(base + 0xcc4) : readl_raw(base + 0xc44),
            readl_raw(base + 0xc08));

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
    "vermagic=6.1.172-android14-11-g685790ab5382-ab16614533 SMP preempt mod_unload modversions aarch64\0"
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
    { 0xa0ff7e74UL, "dp_dpcd_read_for_hdcp22" },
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
