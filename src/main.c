/* main.c: a minimal test for a core hang on ADSP-BF707 (silicon 1.1) that looks like SC58x anomaly 20000018
 * ("Speculative Read Accesses May Lead to System Hang"). See README.md.
 *
 * What runs:
 *   - the data CPLBs set to the layout the boot ROM uses (cplb_setup): L2 and DDR write-back cacheable, and three
 *     device regions left as ordinary memory: SMC bank 0 (0x70000000, 4 KB, not cacheable), the SPI2 memory-mapped
 *     window (0x40000000 and 0x44000000, 64 MB each, write-back cacheable; SPI2_CTL.MMSE = 0) and OTP (0x38000000,
 *     4 KB, not cacheable). Data cache on (block A), as the product's firmware runs it;
 *   - a 1 ms core timer interrupt that writes a 32-byte "breadcrumb" line in DDR, FLUSHes it, and SSYNCs;
 *   - the main loop: sr_kernel (kernel.S) over a table of words, half of them real pointers into DDR, half Q31 values
 *     whose bits are an address in the SPI2 window. The kernel loads only through the pointers; through a Q31 value
 *     only on a wrong path.
 *
 * Liveness: g_ticks (the timer) and g_calls (the main loop) count up; with LED_PORT / LED_PIN set, an LED toggles
 * every 256 ms from the timer. A hang: both counters stop and the LED stops. Halt in the debugger and read g_ticks, g_calls, RETI and the PC.
 *
 * Build switches (-D):
 *   HANG_CURE=1   rewrite the four device CPLBs with CPROPS = 4 (I/O device space) after setup, by the documented
 *                 sequence (ENCPLB cleared, CSYNC, the writes, CSYNC, ENCPLB set, SSYNC).
 *   CSYNC_CURE=1  (kernel.S) one CSYNC behind the kernel's loop, once per call.
 *   TARGET=0|1|2  the region the Q31 values point at: 0 the SPI2 window (default), 1 SMC bank 0, 2 OTP.
 *   WORK_BASE     where the table and the breadcrumb lines live: DDR by default (0x80100000; needs the DDR
 *                 initialised, as the EZ-KIT's debug session does), or L2 (0x08040000).
 *   LED_PORT, LED_PIN   an LED to toggle (0 = PORTA, 1 = PORTB, 2 = PORTC). Unset: no LED.
 *   CORE_HZ       the core clock, for the 1 ms tick (default 400000000).
 */
#include "regs.h"

#ifndef HANG_CURE
#define HANG_CURE 0
#endif
#ifndef CSYNC_CURE
#define CSYNC_CURE 0
#endif
#ifndef TARGET
#define TARGET 0
#endif
#ifndef WORK_BASE
#define WORK_BASE 0x80100000u
#endif
#ifndef CORE_HZ
#define CORE_HZ 400000000u
#endif

#define WORDS   4096u            /* the table of values */
#define STEP    1024u            /* values per kernel call */
#define POOL    64u              /* what the real pointers point at */
#define CRUMBS  64u              /* breadcrumb lines, 32 bytes each */

/* The work area, at a fixed address so no linker file has to place it: table, pool, breadcrumbs. */
#define TABLE   ((int *)(WORK_BASE))
#define POOLP   ((int *)(WORK_BASE + 4u * (WORDS + STEP + 1u) + 64u))
/* the breadcrumb lines are at WORK_BASE + 0x8000 (isr.S) */

#ifdef __cplusplus
extern "C"
#endif
int sr_kernel(const int *x, int n, int coef);

/* Read these in the debugger. */
volatile unsigned int g_ticks;          /* 1 ms timer ticks */
volatile unsigned int g_calls;          /* kernel calls */
volatile unsigned int g_sum;            /* the kernel's result (so the work is not optimised away) */
volatile unsigned int g_q31;            /* how many table words are Q31 values (device addresses) */
volatile unsigned int g_spi2_ctl, g_spi2_stat_start;   /* SPI2_CTL and SPI2_STAT at the start (no MMR is read in
                                                        * the loop: a system MMR read is a hang of its own, 19000058) */
volatile unsigned int g_dcplb_data[16]; /* the DCPLB data words after setup (and after the cure) */
volatile unsigned int g_variant = (HANG_CURE << 8) | (CSYNC_CURE << 4) | TARGET;

/* ------------------------------------------------------------------ toolchain differences */
#if defined(__GNUC__)
#define CSYNC()   __asm__ volatile ("csync;" ::: "memory")
#define SSYNC()   __asm__ volatile ("ssync;" ::: "memory")
static unsigned int irq_off(void) { unsigned int m; __asm__ volatile ("cli %0;" : "=d"(m)); return m; }
static void irq_on(unsigned int m) { __asm__ volatile ("sti %0;" :: "d"(m)); }
#else /* CCES */
#include <builtins.h>
#define CSYNC()   csync()
#define SSYNC()   ssync()
static unsigned int irq_off(void) { return cli(); }
static void irq_on(unsigned int m) { sti(m); }
#endif

/* ------------------------------------------------------------------ the data CPLBs */
/* The boot ROM's layout. Entries 7..10 are the three device regions. */
static const unsigned int dcplb_addr[11] = {
    0x08000000u, 0x04000000u, 0x04040000u,                   /* L2 and the boot ROM's own regions */
    0x80000000u, 0x84000000u, 0x88000000u, 0x8C000000u,      /* DDR, 4 x 64 MB */
    0x70000000u,                                             /* 7: SMC bank 0 */
    0x40000000u, 0x44000000u,                                /* 8, 9: the SPI2 memory-mapped window */
    0x38000000u,                                             /* 10: OTP */
};
static const unsigned int dcplb_data[11] = {
    DCPLB_256K_WB, DCPLB_256K_WB, DCPLB_256K_WB,
    DCPLB_64M_WB, DCPLB_64M_WB, DCPLB_64M_WB, DCPLB_64M_WB,
    DCPLB_4K_NC,
    DCPLB_64M_WB, DCPLB_64M_WB,
    DCPLB_4K_NC,
};

static void cplb_setup(void)
{
    unsigned int m = irq_off(), i;
    SSYNC();
    L1DM_DCTL = 0;                                  /* ENCPLB off, data cache off (invalidates the cache) */
    CSYNC();
    for (i = 0; i < 16; i++) {
        L1DM_DCPLB_DATA(i) = 0;
        L1DM_DCPLB_ADDR(i) = i < 11 ? dcplb_addr[i] : 0;
    }
    for (i = 0; i < 11; i++) L1DM_DCPLB_DATA(i) = dcplb_data[i];
    L1DM_DCPLB_DFLT = 0x00000F00u;                  /* L1: supervisor and user read/write */
    CSYNC();
    L1DM_DCTL = 0x00000206u;                        /* RDCHK, CFG = 1 (block A as cache), ENCPLB */
    CSYNC();
    SSYNC();
    irq_on(m);
}

#if HANG_CURE
/* The four device CPLBs as I/O device space (CPROPS = 4), by the Programming Reference's sequence. */
static void hang_cure(void)
{
    unsigned int m = irq_off(), dctl = L1DM_DCTL;
    SSYNC();
    L1DM_DCTL = dctl & ~2u;                         /* ENCPLB cleared */
    CSYNC();
    L1DM_DCPLB_DATA(7)  = DCPLB_4K_IO;
    L1DM_DCPLB_DATA(8)  = DCPLB_64M_IO;
    L1DM_DCPLB_DATA(9)  = DCPLB_64M_IO;
    L1DM_DCPLB_DATA(10) = DCPLB_4K_IO;
    CSYNC();
    L1DM_DCTL = dctl;                               /* ENCPLB set */
    CSYNC();
    SSYNC();
    irq_on(m);
}
#endif

/* ------------------------------------------------------------------ the 1 ms timer (isr.S) */
#ifdef __cplusplus
extern "C"
#endif
void core_timer_isr(void);

static void timer_start(void)
{
    unsigned int m;
    EVT(6) = (unsigned int)core_timer_isr;
    m = irq_off();
    irq_on(m | (1u << 6));
    TCNTL = 1u;                                     /* power on */
    TSCALE = 0;
    TPERIOD = CORE_HZ / 1000u;
    TCOUNT = CORE_HZ / 1000u;
    TCNTL = 7u;                                     /* power, enable, auto-reload */
}

/* ------------------------------------------------------------------ the table */
static void table_fill(void)
{
    unsigned int r = 0x2545F491u, k, q = 0;
    int *pool = POOLP;
    for (k = 0; k < POOL; k++) pool[k] = (int)(k * 0x01010101u);
    for (k = 0; k < WORDS; k++) {
        unsigned int h;
        r = r * 1664525u + 1013904223u;
        h = r >> 16;
        if (h & 1u) {                                   /* a Q31 value: an address in a device region */
#if TARGET == 1
            TABLE[k] = (int)(0x70000000u | ((h << 2) & 0xFFCu));          /* SMC bank 0 */
#elif TARGET == 2
            TABLE[k] = (int)(0x38000000u | ((h << 2) & 0xFFCu));          /* OTP */
#else
            TABLE[k] = (int)(0x40000000u | ((r << 2) & 0x07FFFFFCu));     /* SPI2 window: Q31 0.5 .. 0.5625 */
#endif
            q++;
        } else {
            TABLE[k] = (int)&pool[(h >> 1) & (POOL - 1u)];                /* a real pointer: DDR, bit 31 set */
        }
    }
    for (k = 0; k <= STEP; k++) TABLE[WORDS + k] = TABLE[k];
    g_q31 = q;
}

int main(void)
{
    unsigned int at = 0, i;

    g_spi2_ctl = SPI2_CTL;
    SPI2_CTL = 0x00000002u;            /* as the product leaves it: SPI2 off, MMSE = 0 (register mode) */
    SMC0_B0CTL = 0x00000001u;          /* as the product leaves it: bank 0 on, no ARDY */
    g_spi2_stat_start = SPI2_STAT;

    cplb_setup();
#if HANG_CURE
    hang_cure();
#endif
    for (i = 0; i < 16u; i++) g_dcplb_data[i] = L1DM_DCPLB_DATA(i);

#if defined(LED_PORT) && defined(LED_PIN)
    PORT_FER_CLR(LED_PORT) = 1u << LED_PIN;
    PORT_DIR_SET(LED_PORT) = 1u << LED_PIN;
#endif
    table_fill();
    timer_start();

    for (;;) {
        g_sum ^= (unsigned int)sr_kernel(TABLE + at, (int)STEP, 0x40000000);
        at += STEP;
        if (at >= WORDS) at = 0;
        g_calls++;
    }
}
