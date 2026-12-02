/* isr.S: the 1 ms core timer interrupt (IVG6), in assembly so both toolchains make the same code.
 *
 *   line = CRUMB_BASE + (g_ticks & 63) * 32       one 32-byte cache line in DDR (write-back cacheable)
 *   line[0..7] = g_ticks + 0..7                   eight stores (a store miss fills the line first)
 *   FLUSH [line]                                  write the line back  <- where the core is found stopped
 *   SSYNC
 *   g_ticks += 1; toggle the LED every 256 ticks (if LED_PORT/LED_PIN are set); clear TINT
 */
#ifndef WORK_BASE
#define WORK_BASE 0x80100000
#endif
#define CRUMB_BASE (WORK_BASE + 0x8000)

/* half-register loads of a symbol or a constant: CCES needs LO()/HI(); GNU as takes the plain name for .L and .H */
#if defined(__GNUC__)
#define LO_(x) ((x) & 0xFFFF)
#define HI_(x) (((x) >> 16) & 0xFFFF)
#define LOSYM(x) x
#define HISYM(x) x
#else
#define LO_(x) LO(x)
#define HI_(x) HI(x)
#define LOSYM(x) LO(x)
#define HISYM(x) HI(x)
#endif

#if defined(__GNUC__)
        .text
        .align 4
        .global _core_timer_isr
        .type _core_timer_isr, STT_FUNC
#else
        .SECTION program;
        .ALIGN 4;
        .GLOBAL _core_timer_isr;
        .EXTERN _g_ticks;
#endif

_core_timer_isr:
        [--SP] = ASTAT;
        [--SP] = (R7:5, P5:4);
        P5.L = LOSYM(_g_ticks); P5.H = HISYM(_g_ticks);
        R7 = [P5];                              /* t */
        R6 = 63;
        R6 = R6 & R7;
        R6 <<= 5;                               /* (t & 63) * 32 */
        R5.L = LO_(CRUMB_BASE); R5.H = HI_(CRUMB_BASE);
        R6 = R6 + R5;
        P4 = R6;                                /* the line */
        R6 = R7;
        [P4 + 0] = R6;  R6 += 1;
        [P4 + 4] = R6;  R6 += 1;
        [P4 + 8] = R6;  R6 += 1;
        [P4 + 12] = R6; R6 += 1;
        [P4 + 16] = R6; R6 += 1;
        [P4 + 20] = R6; R6 += 1;
        [P4 + 24] = R6; R6 += 1;
        [P4 + 28] = R6;
        FLUSH [P4];
        SSYNC;
        R7 += 1;
        [P5] = R7;
#if defined(LED_PORT) && defined(LED_PIN)
        R6 = 255;
        R6 = R6 & R7;
        CC = R6 == 0;
        IF !CC JUMP isr_no_led;
        P4.L = LO_(0x20040034 + 0x80 * LED_PORT); P4.H = 0x2004;
        R6 = 1;
        R6 <<= LED_PIN;
        [P4] = R6;
isr_no_led:
#endif
        P4.L = 0x3000; P4.H = 0x1FC0;           /* TCNTL */
        R6 = 15;                                /* TINT (W1C) and keep power, enable, auto-reload */
        [P4] = R6;
        (R7:5, P5:4) = [SP++];
        ASTAT = [SP++];
        RTI;

#if defined(__GNUC__)
        .size _core_timer_isr, .-_core_timer_isr
#else
._core_timer_isr.end:
#endif
