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
extern void *dp_drvdata;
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

/* mute=1: VSYNC-locked pure 0-nit OLED black curtain while TV exits HDR
 * mute=2: DQE1-only pre-emptive black curtain (zero DP/InfoFrame writes)
 * fade=1: smooth 60fps hardware fade-out (mute=2) or fade-in (mute=0)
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

static inline u32 unlock_vl605_10bit(u8 *out_bw, u8 *out_lanes) {
    /* VIA Labs VL605 rewrites Base EDID Byte 20 to 0xA5 (8 bpc), clamping Linux DRM
     * connector.display_info.bpc to 8 even when dp_bpc=10 (HDMI 2.1 FRL TV).
     * CRITICAL SAFETY GUARD: 4K@59.94Hz 10-bit RGB (30 bpp) requires 17.82 Gbps,
     * which EXCEEDS 4-lane HBR2 (5400 Mbps, 17.28 Gbps effective) and causes severe
     * split-screen/solarized corruption if enabled on an HBR2 fallback link!
     * Only unlock display_info.bpc (8->12) when DPCD 0x0100 >= 0x1E (HBR3 8.1 Gbps)
     * AND 4 lanes are trained; if trained below HBR3, actively clamp back to 8-bit!
     */
    u8 lnk[2] = { 0U, 0U };
    int lnk_ok = (dp_dpcd_read_for_hdcp22(0x0100U, 2U, lnk) == 0);
    if (out_bw)    *out_bw    = lnk[0];
    if (out_lanes) *out_lanes = lnk[1] & 0x1FU;

    u8 *dp = (u8 *)dp_drvdata;
    if (!dp) return 0U;
    u32 info_bpc = *(volatile u32 *)(dp + 0x158);
    u8 *state    = *(u8 * volatile *)(dp + 0x7b8);
    if (!state) return 0U;
    u8 req_bpc   = *(volatile u8 *)(state + 0x88);

    if (lnk_ok && lnk[0] >= 0x1EU && (lnk[1] & 0x1FU) == 4U) {
        if (info_bpc == 8U && req_bpc == 10U) {
            *(volatile u32 *)(dp + 0x158) = 12U;
            *(volatile u8 *)(state + 0x89) = 10U;
            return 1U;
        }
    } else if (info_bpc > 8U) {
        *(volatile u32 *)(dp + 0x158) = 8U;
        *(volatile u8 *)(state + 0x89) = 8U;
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

static inline void write_dqe1_degamma_linear(volatile u8 *dqe1) {
    /* Replace HWC's lifted sRGB->2.2 DEGAMMA Y-LUT (0x1848..0x1888) with exact 1:1 linear y = 4*x
     * while keeping DEGAMMA_CON (0x1800=1) and REGAMMA_CON (0x2400=1) enabled -> zero bit-width
     * mismatch / zero rainbow glitch, bit-exact 1:1 reference Rec.709 / BT.1886 SDR shadows!
     */
    if (!(readl_raw(dqe1 + 0x1800) & 1U)) return;
    u32 last_y = 0U;
    for (u32 i = 0; i < 16U; i++) {
        u32 xw = readl_raw(dqe1 + 0x1804U + i * 4U);
        u32 x0 = xw & 0x1fffU;
        u32 x1 = (xw >> 16) & 0x1fffU;
        u32 y0 = (x0 << 2) & 0x1fffU;
        u32 y1 = (x1 << 2) & 0x1fffU;
        if (y0 > 0x0fffU) y0 = 0x0fffU;
        if (y1 > 0x0fffU) y1 = 0x0fffU;
        writel_raw((y1 << 16) | y0, dqe1 + 0x1848U + i * 4U);
        last_y = y1;
    }
    u32 dy = (last_y < 0x0fffU) ? (0x0fffU - last_y) : 0U;
    writel_raw(dy & 0x1fffU, dqe1 + 0x1888U);
}

static inline void write_dqe1_off(volatile u8 *decon1, volatile u8 *dqe1) {
    write_dqe1_degamma_linear(dqe1);
    writel_raw(0U, dqe1 + 0x1400);
    writel_raw(readl_raw(decon1 + 0x050) | 0x81000000U, decon1 + 0x050);
}

static inline void apply_dqe1_sdr(u32 dp_ctrl, u32 full_range) {
    static const u32 fade_in_lut[9] = { 10U, 30U, 66U, 114U, 166U, 210U, 240U, 253U, 256U };
    static const u32 fade_out_lut[4] = { 168U, 84U, 24U, 0U };
    (void)dp_ctrl;

    volatile u8 *decon1 = (volatile u8 *)ioremap_prot(0x19471000UL, 0x1000UL, 0x0068000000000f13UL);
    volatile u8 *dqe1   = (volatile u8 *)ioremap_prot(0x194E0000UL, 0x4000UL, 0x0068000000000f13UL);
    if (decon1 && dqe1 && (readl_raw(decon1 + 0x200) & 0x2000U)) {
        u32 deg_on = readl_raw(dqe1 + 0x1800) & 1U;
        u32 k_full = full_range ? 0x00000800U : (deg_on ? 0x0000072EU : 0x000006DFU);
        u32 o_full = full_range ? 0x00000000U : (deg_on ? 0x0000001BU : 0x0000003FU);
        u32 cur_en = readl_raw(dqe1 + 0x1400);
        u32 cur_k  = readl_raw(dqe1 + 0x1404) & 0xFFFFU;
        u32 cur_o  = readl_raw(dqe1 + 0x1418) & 0xFFFFU;

        if (mute == 2U && fade && (cur_en == 0U || cur_k > 0U)) {
            u32 start_k = (cur_en == 0U) ? 0x800U : cur_k;
            u32 start_o = (cur_en == 0U) ? 0U : cur_o;
            for (u32 i = 0; i < 4U; i++) {
                if (!(readl_raw(decon1 + 0x200) & 0x2000U)) break;
                u32 g = fade_out_lut[i];
                u32 kv = (start_k * g + 128U) >> 8;
                u32 ov = g ? start_o : 0U;
                write_dqe1_gm(decon1, dqe1, kv, ov);
                if (i < 3U) usleep_range_state(16000UL, 16800UL, 2U);
            }
        } else if (mute == 2U || mute == 1U) {
            if (cur_en != 1U || cur_k != 0U || cur_o != 0U)
                write_dqe1_gm(decon1, dqe1, 0U, 0U);
        } else if (fade && cur_en == 1U && cur_k == 0U) {
            if (full_range) write_dqe1_degamma_linear(dqe1);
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
        } else if (full_range) {
            if (cur_en != 0U || (deg_on && readl_raw(dqe1 + 0x184cU) != 0x00100008U)) {
                write_dqe1_off(decon1, dqe1);
            }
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
    if (mute == 2U) {
        apply_dqe1_sdr(0U, 0U);
        _printk("dp_hdr_sdr: DQE1 black curtain armed (mute=2 fade=%u)\n", fade);
        return -1;
    }

    u32 bridge = detect_bridge();
    u32 is_vl605 = (bridge == 1U);
    u32 is_cs5563 = (bridge == 2U);
    u32 full_range = (is_vl605 || is_cs5563);
    u8 lnk_bw = 0U, lnk_lanes = 0U;
    u32 unlocked = is_vl605 ? unlock_vl605_10bit(&lnk_bw, &lnk_lanes) : 0U;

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
    //    - CS5563 ("cHDMIb"): DP 1.4 SDP v1.3 AVI (0x5CC0, bit 5), PB2=0xA8 (BT.709), PB3=0x08 (Q=2 Full)
    //    - VL605: Native AVI (0x5C40, bit 2), PB3=0x08 (Q=2 Full)
    //    - Other / TMDS: Native AVI (0x5C40, bit 2), PB3=0x04 (Q=1 Limited)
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
        writel_raw(0x02U | (0x0dU << 8) | (pb1 << 16) | (0xa8U << 24), base + 0xcc0);
        writel_raw(0x08U | (vic << 8), base + 0xcc4);
        writel_raw(0U, base + 0xcc8);
        writel_raw(0U, base + 0xccc);
        writel_raw(0U, base + 0xcd0);
        writel_raw(0U, base + 0xcd4);
        writel_raw(0U, base + 0xcd8);
        writel_raw(0U, base + 0xcdc);
        writel_raw(0U, base + 0xce0);
    } else {
        u32 pb3 = is_vl605 ? 0x08U : 0x04U;
        writel_raw(pb1 | (0xa8U << 8) | (pb3 << 16) | (vic << 24), base + 0xc40);
        writel_raw(0U, base + 0xc44);
        writel_raw(0U, base + 0xc48);
        writel_raw(0U, base + 0xc4c);
    }

    // 4. Explicit EOTF=0 (SDR) via VESA DP 1.4a 0x5D84 (bit 6 KEPT ON!)
    u32 cur_5c08 = readl_raw(base + 0xc08);
    int hdr_changed = (is_cs5563 ? ((cur_5c08 & 0x10U) != 0U) : ((cur_5c08 & 0x30U) != 0U)) ||
                      (readl_raw(base + 0xd84) != 0x4c1d8700U) || (readl_raw(base + 0xd88) != 0x6ea62d00U) ||
                      (readl_raw(base + 0xd8c) != 0x00001a01U) || (readl_raw(base + 0xd90) != 0U) ||
                      (readl_raw(base + 0xd94) != 0U) || (readl_raw(base + 0xd98) != 0U) ||
                      (readl_raw(base + 0xd9c) != 0U) || (readl_raw(base + 0xda0) != 0U) ||
                      (readl_raw(base + 0xda4) != 0U);
    if (hdr_changed) {
        writel_raw(0x4c1d8700U, base + 0xd84);
        writel_raw(0x6ea62d00U, base + 0xd88);
        writel_raw(0x00001a01U, base + 0xd8c);
        writel_raw(0U, base + 0xd90);
        writel_raw(0U, base + 0xd94);
        writel_raw(0U, base + 0xd98);
        writel_raw(0U, base + 0xd9c);
        writel_raw(0U, base + 0xda0);
        writel_raw(0U, base + 0xda4);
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

    // 5. Program Tensor G3 DQE1 (Full Range OFF on VL605 & CS5563, Limited on TMDS bridges)
    apply_dqe1_sdr(dp_ctrl, full_range);

    const char *tag = is_vl605  ? (is10 ? "10b-Full-VL605"  : "8b-Full-VL605")
                    : is_cs5563 ? (is10 ? "10b-Full-CS5563" : "8b-Full-CS5563")
                                : (is10 ? "10b-Lim"         : "8b-Lim");
    _printk("dp_hdr_sdr: 0x5d84 DP1.4a SDR (%s) mute=%u fade=%u chg=%d bpc_unlock=%u lnk=%02x/%u avi=%08x/%08x 5c08=%08x\n",
            tag, mute, fade, hdr_changed, unlocked, (u32)lnk_bw, (u32)lnk_lanes,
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
    { 0xa0ff7e74UL, "dp_dpcd_read_for_hdcp22" },
    { 0x1283014aUL, "dp_drvdata" },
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
