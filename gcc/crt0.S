/* crt0.S (GNU build only): reset entry. Sets the stack, clears .bss, and enters main() at IVG15 (supervisor mode,
 * interrupts enabled), the usual Blackfin start. CCES builds use CCES's own start code instead. */
        .section .text.start
        .global __start
        .type __start, STT_FUNC
__start:
        SP.L = __stack_top; SP.H = __stack_top;
        FP = SP;
        /* clear .bss */
        P0.L = __bss_start; P0.H = __bss_start;
        P1.L = __bss_end;   P1.H = __bss_end;
        R0 = 0;
1:      CC = P0 < P1 (IU);
        IF !CC JUMP 2f;
        [P0++] = R0;
        JUMP 1b;
2:      /* EVT15 = supervisor entry; allow IVG15; raise it and leave the reset level */
        P0.L = 0x2000 + 15 * 4; P0.H = 0x1FC0;
        R0.L = __ivg15; R0.H = __ivg15;
        [P0] = R0;
        CSYNC;
        R0 = 0x8000 (Z);
        STI R0;
        RAISE 15;
        P0.L = 3f; P0.H = 3f;
        RETI = P0;
        RTI;
3:      JUMP 3b;

__ivg15:
        [--SP] = RETI;                  /* lets higher-priority interrupts nest */
        SP += -12;
        CALL _main;
4:      IDLE;
        JUMP 4b;
        .size __start, .-__start
