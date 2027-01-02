/*
 * frl_cts_servo.c — Ultra-Compact Closed-Loop HDMI 2.1 FRL Dynamic ACR CTS Servo for CS5563
 *
 * Measures exact source-to-CS5563 crystal offset via:
 *   - 0x46:a4,a8,ac,b0 (24-bit VPLL divider raw24 -> 0.5 ppm resolution in CS5563 XTAL domain)
 *   - 0x40:3278..7a    (HW_CTS with N_hw=6144 -> audio-to-video ratio)
 * Auto-locks exact hardware pipeline rational (p/q) within +-0.2% against Capstone's stock CTS_nom,
 * filters with pause/seek glitch rejection + 102.4s HW_CTS EMA, and updates 0x31:65..67 via Q8 sigma-delta.
 */

typedef unsigned char      uint8_t;
typedef signed char        int8_t;
typedef unsigned short     uint16_t;
typedef unsigned int       uint32_t;
typedef signed int         int32_t;
typedef unsigned long long uint64_t;

extern uint32_t reg_read(uint32_t page, uint32_t off); /* Hardware-guaranteed 0..255 */
extern uint32_t rd47(uint32_t off);
extern void     reg_write(uint32_t page, uint32_t off, uint32_t val);
extern void     wr31(uint32_t off, uint32_t val);
extern uint32_t read_hw_cts_rom(void);

#define SERVO_MAGIC 0xA5U
#define SERVO_SRAM  ((struct frl_servo_state *)0x04003000U)

struct frl_servo_state {
    uint32_t cts_nom;
    uint32_t base_raw;   /* (gbps * 1600 * n_frl) / 27 */
    uint32_t k_raw24;    /* Exact base_raw * p / q (4,587,520 for 4L8 10-bit) */
    uint32_t ema_raw24;  /* Smoothed 24-bit VPLL divider */
    uint32_t ema_hw_q10; /* Smoothed HW_CTS << 10 */
    int32_t  sd_err_q8;  /* Q8 sigma-delta fractional accumulator */
    uint32_t last_cts;   /* Last integer CTS written to 0x31:65..67 */
    uint32_t ticks;      /* 100ms tick counter (wraps after 13.6 years) */
    uint8_t  magic;
    uint8_t  locked;     /* 0=calibrating, 1=locked, 2=bypassed */
    uint8_t  acr_ctl;    /* Stock 0x31:63 value (0x18 or 0x90) */
    uint8_t  pad;
};

static __attribute__((noinline)) uint32_t muldiv64(uint32_t a, uint32_t b, uint32_t c) {
    return (uint32_t)(((uint64_t)a * (uint64_t)b) / (uint64_t)c);
}

static const uint8_t init_40_tbl[7][2] = {
    { 0x89, 0x7B },
    { 0x87, 0x0F },
    { 0x88, 0x05 },
    { 0x72, 0x00 },
    { 0x73, 0x18 },
    { 0x74, 0x00 },
    { 0x74, 0x10 }, /* Latch N_hw = 6144 into HW_CTS counter */
};

/* Rational gear ratios (p, q) covering 8/10/12-bit FRL RGB/YCbCr AND div2=1 or 2 */
static const uint8_t gear_pq[6][2] = {
    { 8, 5 },  /* 1.600: 10-bit RGB FRL (div2=1) */
    { 2, 1 },  /* 2.000: 8-bit RGB FRL (div2=1) */
    { 4, 3 },  /* 1.333: 12-bit RGB FRL (div2=1) */
    { 1, 1 },  /* 1.000 */
    { 16, 5 }, /* 3.200: 10-bit (div2=2) */
    { 4, 1 },  /* 4.000: 8-bit (div2=2) */
};

/* Hook A: called via frl_audio_init_tramp(acr_ctl, n_frl, cts_nom) at 0x0E970 */
__attribute__((section(".text.tramp")))
void frl_audio_init_hook(uint32_t acr_ctl, uint32_t n_frl, uint32_t cts_nom) {
    wr31(0x63, acr_ctl);

    for (uint32_t i = 0; i < 7U; i++) {
        reg_write(0x40, 0x3200U + init_40_tbl[i][0], init_40_tbl[i][1]);
    }

    uint32_t idx  = (*(volatile uint16_t *)0x04001DBCU) >> 12;
    uint32_t gbps = (idx - 1U < 6U) ? ((const uint32_t *)0x1001A854U)[idx] : 0U;

    struct frl_servo_state *st = SERVO_SRAM;
    st->cts_nom  = cts_nom;
    st->base_raw = muldiv64(gbps * 1600U, n_frl, 27U);
    st->last_cts = cts_nom;
    st->ticks    = 0U;
    st->magic    = SERVO_MAGIC;
    st->locked   = (cts_nom < 10000U) ? 2U : 0U;
    st->acr_ctl  = (uint8_t)acr_ctl;
}

/* Hook B: called from FRL steady-state Audio State 7 at 0x0EB8E */
__attribute__((section(".text.tramp")))
void frl_audio_state7_tick(uint8_t *s0) {
    volatile uint16_t *tmr = (volatile uint16_t *)(s0 + 0x22);
    if (*tmr) return;
    *tmr = 100U; /* 100ms (10 Hz) */

    struct frl_servo_state *st = SERVO_SRAM;
    if (st->magic != SERVO_MAGIC || st->locked == 2U) return;
    uint32_t tk = ++st->ticks;

    if ((rd47(0x44) & 0x10U) || !(reg_read(0x40, 0x3285) & 0x04U)) return;

    /* Read 24-bit VPLL divider (0x46:a4, a8, ac, b0) -> 0.5 ppm resolution */
    uint32_t b[4];
    for (uint32_t i = 0; i < 4U; i++) {
        b[i] = reg_read(0x46, 0xA4U + (i << 2));
    }
    int32_t top = (int32_t)b[0] + ((int32_t)(b[1] << 29) >> 29);
    if (top <= 0) return;
    uint32_t raw24 = ((uint32_t)top << 16) | (b[2] << 8) | b[3];

    uint32_t hw_cts = read_hw_cts_rom();
    if (read_hw_cts_rom() != hw_cts || hw_cts < 5000U) return;

    uint32_t cts_nom = st->cts_nom;

    if (!st->locked) {
        if (tk < 5U) return;
        uint32_t tol = cts_nom / 500U; /* +-0.2% */
        for (uint32_t i = 0; i < 6U; i++) {
            uint32_t kr  = muldiv64(st->base_raw, gear_pq[i][0], gear_pq[i][1]);
            uint32_t est = muldiv64(kr, hw_cts, raw24);
            if ((uint32_t)(est - cts_nom + tol) <= (tol << 1)) {
                st->k_raw24    = kr;
                st->ema_raw24  = raw24;
                st->ema_hw_q10 = hw_cts << 10;
                st->sd_err_q8  = 0;
                st->locked     = 1U;
                return;
            }
        }
        if (tk >= 30U) st->locked = 2U;
        return;
    }

    /* Pause/seek glitch guard (>0.78% jump -> freeze cleanly) */
    uint32_t cur_r  = st->ema_raw24;
    uint32_t cur_hw = st->ema_hw_q10 >> 10;
    int32_t  dr     = (int32_t)(raw24 - cur_r);
    int32_t  dhw    = (int32_t)(hw_cts - cur_hw);
    uint32_t lr     = cur_r  >> 7;
    uint32_t lh     = cur_hw >> 7;
    if ((uint32_t)(dr + (int32_t)lr) > (lr << 1) ||
        (uint32_t)(dhw + (int32_t)lh) > (lh << 1)) {
        return;
    }

    /* Zero-bias integer IIR EMA (raw24: tau=1.6s; hw_cts: 3.2s fast-start 15s -> 51.2s steady) */
    st->ema_raw24 = (uint32_t)((int32_t)cur_r + ((dr + 8) >> 4));

    uint32_t sh = (tk < 150U) ? 5U : 9U;
    int32_t err_hw = (int32_t)((hw_cts << 10) - st->ema_hw_q10);
    st->ema_hw_q10 = (uint32_t)((int32_t)st->ema_hw_q10 + ((err_hw + (1 << (sh - 1U))) >> sh));

    /* Update ACR CTS every 400ms (2.5 Hz) via Q8 first-order sigma-delta */
    if (tk & 3U) return;

    uint32_t cts_q8   = muldiv64(st->k_raw24, st->ema_hw_q10 >> 2, st->ema_raw24);
    int32_t  delta_q8 = (int32_t)(cts_q8 - (cts_nom << 8));
    if (delta_q8 >  64000) delta_q8 =  64000; /* +-250 CTS (+-570 ppm) safety clamp */
    if (delta_q8 < -64000) delta_q8 = -64000;

    int32_t acc  = delta_q8 + st->sd_err_q8;
    int32_t step = (acc + 128) >> 8;
    st->sd_err_q8 = acc - (step << 8);

    uint32_t cts_out = (uint32_t)((int32_t)cts_nom + step);
    if (cts_out != st->last_cts) {
        st->last_cts = cts_out;
        for (uint32_t i = 0; i < 3U; i++) {
            wr31(0x67U - i, cts_out & 0xFFU);
            cts_out >>= 8;
        }
        wr31(0x63, st->acr_ctl);
    }
}
