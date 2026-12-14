/* SPDX-License-Identifier: GPL-3.0-or-later */
ENTRY(_start)
SECTIONS {
    . = 0x7c00;
    .text : { *(.text.entry) *(.text .text.*) }
    .rodata : { *(.rodata .rodata.*) }
    .data : { *(.data .data.*) }
    .bss : { *(.bss .bss.*) *(COMMON) }
    ASSERT(. <= 0xc400, "diagnostics exceed first floppy cylinder")
    /DISCARD/ : { *(.eh_frame*) *(.comment) *(.note*) }
}
