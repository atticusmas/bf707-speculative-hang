/* bf707.ld (GNU build only): code in L1 instruction SRAM, data and stack in L1 data block B (block A is left to the
 * data cache). The table and the breadcrumb lines are at fixed addresses (main.c, WORK_BASE), outside this file. */
ENTRY(__start)
MEMORY {
    L1_CODE (rx) : ORIGIN = 0x11A00000, LENGTH = 0x8000
    L1_DATA (rw) : ORIGIN = 0x11900000, LENGTH = 0x4000
}
SECTIONS {
    .text : { *(.text.start) *(.text .text.*) } > L1_CODE
    .rodata : { *(.rodata .rodata.*) } > L1_DATA
    .data : { *(.data .data.*) } > L1_DATA
    .bss (NOLOAD) : { __bss_start = .; *(.bss .bss.* COMMON) . = ALIGN(4); __bss_end = .; } > L1_DATA
    __stack_top = ORIGIN(L1_DATA) + LENGTH(L1_DATA) - 16;
    /DISCARD/ : { *(.comment) *(.eh_frame) }
}
