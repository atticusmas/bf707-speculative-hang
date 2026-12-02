/* kernel.S: the kernel that makes wrong-path (speculative) loads through a pointer register holding a Q31 value.
 *
 *   int sr_kernel(const int *x, int n, int coef);     n >= 1; x must hold n + 1 words (the loop reads one ahead)
 *
 * For each word v of x:
 *   A0 += v.H * coef.H                         (a Q31 multiply-accumulate: the DSP work)
 *   if bit 31 of v is set   -> v is a real pointer (into a table in DDR): sum += *(int *)v
 *   if bit 31 of v is clear -> v is a Q31 value in 0.5 .. 0.5625 (0x40000000..0x47FFFFFF): no load.
 * Returns sum + A0 (so nothing is optimised away).
 *
 * v is moved into P1 before the test, as compiled DSP code does with a data value when it runs out of data
 * registers. The branch depends on random data (half and half), so the branch predictor is wrong about half the
 * time. When it predicts the fall-through for a Q31 value, the load R7 = [P1] directly behind the branch is on the
 * wrong path with P1 = 0x40000000..0x47FFFFFF: the SPI2 memory-mapped window. On the real path that load is never
 * executed for such a value.
 *
 * CSYNC_CURE = 1 puts one CSYNC behind the loop, once per call.
 *
 * Builds with the CCES assembler (easm) and with GNU as (bfin-elf), through the C preprocessor.
 */
#ifndef CSYNC_CURE
#define CSYNC_CURE 0
#endif

#if defined(__GNUC__)
        .text
        .align 4
        .global _sr_kernel
        .type _sr_kernel, STT_FUNC
#else
        .SECTION program;
        .ALIGN 4;
        .GLOBAL _sr_kernel;
#endif

_sr_kernel:
        [--SP] = (R7:6);
        P0 = R0;                        /* x */
        P2 = R1;                        /* n */
        R6 = 0;                         /* the sum of the real loads */
        A0 = 0;
        R0 = [P0++];                    /* the first value */
        LSETUP (sr_top, sr_bottom) LC0 = P2;
sr_top:
        P1 = R0;                        /* the value, kept in a pointer register */
        A0 += R0.H * R2.H;              /* the DSP step on it */
        CC = BITTST (R0, 31);           /* set: a real pointer; clear: a Q31 value */
        IF !CC JUMP sr_skip;            /* taken for a Q31 value */
        R7 = [P1];                      /* real through a pointer; wrong-path through a Q31 value */
        R6 = R6 + R7;
sr_skip:
        R6 = R6 + R1;                   /* R1 = n: keeps the branch target off the loop's last instruction */
sr_bottom:
        R0 = [P0++];                    /* the next value */
#if CSYNC_CURE
        CSYNC;                          /* the cure: one CSYNC per call, behind the loop */
#endif
        R0 = A0;
        R0 = R0 + R6;
        (R7:6) = [SP++];
        RTS;

#if defined(__GNUC__)
        .size _sr_kernel, .-_sr_kernel
#else
._sr_kernel.end:
#endif
