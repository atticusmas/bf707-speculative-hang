/* regs.h: the few registers this test touches, by address (ADSP-BF7xx Blackfin+ Programming Reference rev 1.0 and
 * ADSP-BF70x Hardware Reference). Written out so the project needs no header of either toolchain. */
#ifndef REGS_H
#define REGS_H

#define MMR32(a) (*(volatile unsigned int *)(a))

/* core */
#define L1DM_DCTL          MMR32(0x1FC00004)   /* bit 1 ENCPLB, bits 3:2 CFG, bit 9 RDCHK */
#define L1DM_DCPLB_DFLT    MMR32(0x1FC00010)
#define L1DM_DCPLB_ADDR(n) MMR32(0x1FC00100 + 4 * (n))
#define L1DM_DCPLB_DATA(n) MMR32(0x1FC00200 + 4 * (n))
#define L1IM_ICTL          MMR32(0x1FC01004)
#define EVT(n)             MMR32(0x1FC02000 + 4 * (n))
#define TCNTL              MMR32(0x1FC03000)   /* bit 0 TMPWR, 1 TMREN, 2 TAUTORLD, 3 TINT (W1C) */
#define TPERIOD            MMR32(0x1FC03004)
#define TSCALE             MMR32(0x1FC03008)
#define TCOUNT             MMR32(0x1FC0300C)

/* system */
#define SPI2_CTL           MMR32(0x20057004)   /* bit 31 MMSE: memory-mapped mode */
#define SPI2_STAT          MMR32(0x20057040)   /* bit 29 MMRE: a read of the window while MMSE = 0 (sticky, W1C) */
#define SMC0_B0CTL         MMR32(0x2005D00C)
#define PORT_BASE(p)       (0x20040000 + 0x80 * (p))   /* 0 = PORTA, 1 = PORTB, 2 = PORTC */
#define PORT_FER_CLR(p)    MMR32(PORT_BASE(p) + 0x08)
#define PORT_DIR_SET(p)    MMR32(PORT_BASE(p) + 0x1C)
#define PORT_DATA_TGL(p)   MMR32(PORT_BASE(p) + 0x34)

/* DCPLB data words. Bits: 0 VALID, 1 LOCK, 2 UREAD, 3 UWRITE, 4 SWRITE, 7 DIRTY, 14:12 CPROPS, 19:16 PSIZE.
 * CPROPS 0 not cacheable, 1 write-back cacheable, 4 I/O device space (reads never speculative). */
#define DCPLB_4K_NC        0x0001009Du          /* 4 KB,   CPROPS 0 */
#define DCPLB_4K_IO        0x0001409Du          /* 4 KB,   CPROPS 4 */
#define DCPLB_64M_WB       0x0008109Du          /* 64 MB,  CPROPS 1 */
#define DCPLB_64M_IO       0x0008409Du          /* 64 MB,  CPROPS 4 */
#define DCPLB_256K_WB      0x0004109Du          /* 256 KB, CPROPS 1 */

#endif
