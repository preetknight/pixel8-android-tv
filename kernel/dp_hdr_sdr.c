typedef unsigned char u8;
typedef unsigned int u32;
typedef unsigned long u64;

extern int _printk(const char *fmt, ...);
extern void *ioremap_prot(u64 phys_addr, u64 size, u64 prot);
extern void iounmap(void *io_addr);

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

static inline void disable_dqe1_gamma_matrix(void) {
    volatile u8 *decon1 = (volatile u8 *)ioremap_prot(0x19471000UL, 0x1000UL, 0x0068000000000f13UL);
    volatile u8 *dqe1   = (volatile u8 *)ioremap_prot(0x194E0000UL, 0x4000UL, 0x0068000000000f13UL);
    if (decon1 && dqe1 && (readl_raw(decon1 + 0x200) & 0x2000U)) {
        /* SDR RGB uses native Full Range (0..255); bypass Tensor G3 DQE1 GAMMA_MATRIX on HDR -> SDR exit */
        if (readl_raw(dqe1 + 0x1400) != 0U) {
            writel_raw(0U, dqe1 + 0x1400);
            writel_raw(readl_raw(decon1 + 0x050) | 0x81000000U, decon1 + 0x050);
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

    // 0. Bypass Tensor G3 DQE1 GAMMA_MATRIX so SDR outputs native bit-exact Full Range (0..255)
    disable_dqe1_gamma_matrix();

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

    // 2. Clear BT.2020 colorimetry bits and set RGB Full Range (Q=2 -> 0x08 in PB3) to match Android's 0-255 sRGB output
    u32 avi0 = readl_raw(base + 0xc40);
    avi0 = (avi0 & ~0x00ffc060U) | 0x00080000U;
    writel_raw(avi0, base + 0xc40);

    // 3. Tensor G3 32-byte DP 1.4a InfoFrame SDP v1.3 slot (0x5D84): explicit EOTF=0 (SDR) so OLED TVs cleanly exit HDR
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

    writel_raw(readl_raw(base + 0xc04) | 0x45U, base + 0xc04);
    writel_raw((readl_raw(base + 0xc08) & ~0x10U) | 0x45U, base + 0xc08);

    _printk("dp_hdr_sdr: sent full 26B SDR DRM(0x87, EOTF=0) via 0x5d84 + standard AVI! 5400=%08x 5d84=%08x avi0=%08x\n",
            readl_raw(base + 0x400),
            readl_raw(base + 0xd84),
            readl_raw(base + 0xc40));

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
};

struct this_module_stub {
    u8 pad0[0x18];
    char name[56];
    u8 pad1[0x170 - 0x18 - 56];
    int (*init)(void);
    u8 pad2[0x3d8 - 0x170 - 8];
    void (*exit)(void);
    u8 pad3[0x440 - 0x3d8 - 8];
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
