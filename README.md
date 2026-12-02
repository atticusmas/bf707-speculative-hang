# bf707-speculative-hang

A minimal bare-metal test for a core hang on **ADSP-BF707, silicon 1.1**. The hang looks like the behaviour of SC58x anomaly 20000018 ("Speculative Read Accesses May Lead to System Hang"). The BF70x anomaly list has no such entry.

## What it does

1. **Data CPLBs** are set to the layout the boot ROM uses (`cplb_setup` in `src/main.c`):

   | Entry | Address | Size | DCPLB_DATA | Meaning |
   | --- | --- | --- | --- | --- |
   | 0-2 | 0x08000000, 0x04000000, 0x04040000 | 256 KB | 0x0004109D | L2 and the boot ROM's regions, write-back |
   | 3-6 | 0x80000000 .. 0x8C000000 | 64 MB each | 0x0008109D | DDR, write-back |
   | 7 | 0x70000000 | 4 KB | 0x0001009D | SMC bank 0, not cacheable |
   | 8, 9 | 0x40000000, 0x44000000 | 64 MB each | 0x0008109D | SPI2 memory-mapped window, write-back cacheable |
   | 10 | 0x38000000 | 4 KB | 0x0001009D | OTP, not cacheable |

   `L1DM_DCTL` = 0x206: data block A as cache, ENCPLB, RDCHK. SPI2 is left in register mode: `SPI2_CTL` = 0x2, so MMSE = 0. `SMC0_B0CTL` = 0x1.

2. **A 1 ms core timer interrupt** (`src/isr.S`, IVG6). It writes one 32-byte line in DDR (8 stores), then `FLUSH`es it, then `SSYNC`s. In every hang we recorded, the core had stopped at this kind of `FLUSH`.

3. **The main loop** calls `sr_kernel` (`src/kernel.S`) over a table of 4096 words, 1024 words per call, without pause. Half the words are real pointers into a small table in DDR. The other half are Q31 values between 0.5 and 0.5625, whose bits form an address in the SPI2 window, 0x40000000..0x47FFFFFF. For each word the kernel:
   - does one Q31 multiply-accumulate;
   - copies the word into `P1`, as compiled DSP code does when it runs out of data registers;
   - takes a branch on bit 31 of the word. The data is random, so the branch predictor is wrong about half the time;
   - and right behind the branch, loads through `P1`.

   The load is executed only for real pointers. For a Q31 value it happens only on the wrong path, while the core is still fetching the fall-through after a mispredicted branch. The test makes millions of such wrong-path loads into the SPI2 window every minute.

### Build switches

| Switch | Effect |
| --- | --- |
| `HANG_CURE=1` | After setup, rewrite DCPLBs 7-10 with CPROPS = 4 (I/O device space): 0x0001409D and 0x0008409D. The sequence is the Programming Reference's: ENCPLB cleared, CSYNC, the writes, CSYNC, ENCPLB set, SSYNC |
| `CSYNC_CURE=1` | One `CSYNC` behind the kernel's loop, once per call |
| `TARGET=1` / `TARGET=2` | The Q31 values point into SMC bank 0 / OTP instead of the SPI2 window |
| `WORK_BASE=0x08040000` | Put the table and the breadcrumb lines in L2 instead of DDR. The default is 0x80100000, which needs the DDR initialised |
| `LED_PORT=n LED_PIN=m` | Toggle that GPIO every 256 ms from the timer (0 = PORTA, 1 = PORTB, 2 = PORTC). Off by default. On the ADSP-BF707 EZ-KIT the GPIO LEDs are LED3 = PA_00 (`LED_PORT=0 LED_PIN=0`), LED4 = PA_01 (`LED_PORT=0 LED_PIN=1`) and LED5 = PB_01 (`LED_PORT=1 LED_PIN=1`), active high (EZ-KIT manual, Table 2-12). Each LED's path goes through a switch the board's GPIO expander enables (U38 port B, LEDx_GPIOx_EN, Table 2-9), which this project does not program: if the LED stays dark, enable it as your board support does, or rely on the counters below |
| `CORE_HZ` | Core clock, for the 1 ms tick. The default is 400000000 |

### How a hang shows

- `g_ticks` (the timer) and `g_calls` (the main loop) stop counting, and the LED, if set, stops toggling.
- Halt in the debugger and read `g_ticks`, `g_calls`, the PC, RETI and SEQSTAT.
- `g_dcplb_data[]` holds the DCPLB words as set. `g_variant` records the switches: `HANG_CURE << 8 | CSYNC_CURE << 4 | TARGET`.
- `g_spi2_ctl` and `g_spi2_stat_start` hold SPI2's registers at the start.
- No system MMR is read in the loop. A system MMR read can hang the core by itself (anomaly 19000058).

## Build

### With CCES (ADSP-BF707, silicon revision 1.1)

1. Create a new project: Blackfin, ADSP-BF707, revision 1.1, C, no add-ins.
2. Add `src/main.c`, `src/kernel.S`, `src/isr.S` and `src/regs.h`. Leave out the files in `gcc/`.
3. In Startup Code/LDF, set the caches to **disabled**. The test programs the CPLBs and the cache itself, so the run-time library should install nothing.
4. Add the switches under Preprocessor: for example `HANG_CURE=1`. Set the same `CSYNC_CURE` value for the C and the assembler pages.
5. Build, then load and run it in an EZ-KIT session. The session's pre-load code initialises the DDR that `WORK_BASE` uses. Without it, build with `WORK_BASE=0x08040000` (L2).

This was **not built with CCES**: we have no CCES licence. The C uses `<builtins.h>` (`cli`, `sti`, `csync`, `ssync`), and the assembly is plain Blackfin syntax with `LO()`/`HI()` for the half-register loads.

### With the GNU toolchain (bfin-elf)

```sh
make CC=bfin-elf-gcc                  # the plain test: build/bf707-spec-h0-c0-t0.elf
make CC=bfin-elf-gcc HANG_CURE=1      # build/bf707-spec-h1-c0-t0.elf
make CC=bfin-elf-gcc CSYNC_CURE=1     # build/bf707-spec-h0-c1-t0.elf
```

With only `bfin-elf-g++` available, add `CLANG=c++`. `gcc/crt0.S` and `gcc/bf707.ld` place the code in L1 instruction SRAM (0x11A00000) and the data and stack in L1 data block B (0x11900000). Execution starts at `__start`, which enters `main` at IVG15.

These builds were made with bfin-elf GCC 8. They were **not loaded on an EZ-KIT**.

The kernel itself was checked in GDB's Blackfin instruction-set simulator:

- its result matches a C reference over the whole table, with and without the CSYNC;
- it makes no real load through a Q31 value: the simulator has no memory at 0x40000000, and a copy with the branch inverted stops there with a fault.

## What to expect

On our board the plain kernel stopped the core **within about 10-20 ms** of being switched on, in every start where it ran: 5 of 5. Caught by a hardware watchdog, the outcome was:

- once, the watchdog's NMI was taken. RETI pointed at the last instruction of the kernel's hardware loop, LC0 = 1016 of 1024, and the NMI routine's first access to DDR never completed;
- three times, the NMI routine never ran at all, and the watchdog's reset came 100 ms later.

| Build | Expected on a BF707 1.1, from our board |
| --- | --- |
| plain (`HANG_CURE=0 CSYNC_CURE=0`) | hangs within milliseconds: `g_ticks` and `g_calls` stop |
| `CSYNC_CURE=1` | **also hangs**, in the same way. The wrong-path loads come from inside the loop, and a CSYNC behind it does not stop them |
| `HANG_CURE=1` | **runs clean.** On our board the same kernel with the four device CPLBs as I/O device space ran 16 minutes, and in a second start 12 minutes, with no hang, after hanging within about 20 ms every time without the change |

To see a hang, run, halt after a few seconds, run again and halt again: if `g_ticks` did not move between the two halts, the core had stopped.

## What it was proven on

**Not on an EZ-KIT.** The kernel, the data CPLB layout and the 1 ms `FLUSH`/`SSYNC` in the timer ISR were run on our own ADSP-BF707 silicon 1.1 board, a product board, on 2026-12-02:

- under its own RTOS, with the kernel called once per 64-sample audio block (about 690 times a second), at 1024 words a call;
- with a hardware watchdog that takes an NMI from L1 and records RETI, RETN, LC0 and LB0 before the reset;
- with the board's other software running beside it.

This project is the same kernel and setup without that software, written to reproduce it on an EZ-KIT. It has not been run on one.

The kernel's wrong-path loads were also counted in a cycle model of our own. Over 240 s of the board's run time it counted 40.9 million wrong-path loads into the SPI2 window, with and without `CSYNC_CURE`, and none were issued with the I/O-device-space CPLBs.
