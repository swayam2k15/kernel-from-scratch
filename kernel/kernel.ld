/*
 * Linker script: decides the address of every byte of the kernel.
 *
 * The kernel is a "higher-half" kernel. Two addresses matter for each section:
 *
 *   VMA (virtual)  — where the code *believes* it runs: PAGE_OFFSET + physical.
 *   LMA (load)     — where the bytes are physically placed in RAM: 0x80200000+.
 *
 * AT(...) sets the LMA. The boot code in entry.S starts out running at the LMA
 * with paging off, turns paging on, and jumps to the VMA.
 */
OUTPUT_ARCH(riscv)

PAGE_OFFSET      = 0xffffffc000000000;
KERNEL_PHYS_BASE = 0x80200000;

/* The firmware jumps to a *physical* address, so that is our entry point. */
_start_phys = _start - PAGE_OFFSET;
ENTRY(_start_phys)

SECTIONS
{
    . = PAGE_OFFSET + KERNEL_PHYS_BASE;

    .text : AT(ADDR(.text) - PAGE_OFFSET) {
        _text = .;
        KEEP(*(.text.entry))        /* _start must be the very first instruction */
        *(.text .text.*)
        . = ALIGN(0x1000);
        _etext = .;
    }

    .rodata : AT(ADDR(.rodata) - PAGE_OFFSET) {
        *(.rodata .rodata.*)
        *(.srodata .srodata.*)
        . = ALIGN(0x1000);
        _erodata = .;
    }

    .data : AT(ADDR(.data) - PAGE_OFFSET) {
        *(.data .data.*)
        *(.sdata .sdata.*)
        . = ALIGN(0x1000);
    }

    .bss : AT(ADDR(.bss) - PAGE_OFFSET) {
        _bss_start = .;
        *(.sbss .sbss.*)
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(0x1000);
        _bss_end = .;
    }

    _end = .;       /* everything past here is free RAM for the page allocator */

    /DISCARD/ : { *(.eh_frame) *(.note.*) *(.comment) }
}
