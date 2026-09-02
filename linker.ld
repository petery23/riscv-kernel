/* linker.ld - places the kernel at the QEMU virt load address (0x80000000),
 * lays out text/rodata/data/bss, reserves a boot stack, and exports _end
 * as the first free physical address for the page-frame allocator (pmm). */

OUTPUT_ARCH(riscv)
ENTRY(_start)

MEMORY
{
    RAM (rwxa) : ORIGIN = 0x80000000, LENGTH = 128M
}

/* Size of the single boot-time stack used before task switching exists (M5). */
BOOT_STACK_SIZE = 64K;

SECTIONS
{
    . = 0x80000000;
    _kernel_start = .;

    .text : {
        *(.text.boot)
        *(.text .text.*)
    } > RAM

    .rodata : ALIGN(8) {
        *(.rodata .rodata.*)
    } > RAM

    .data : ALIGN(8) {
        *(.data .data.*)
    } > RAM

    .bss : ALIGN(16) {
        _bss_start = .;
        *(.bss .bss.*)
        *(COMMON)
        _bss_end = .;
    } > RAM

    .boot_stack (NOLOAD) : ALIGN(16) {
        _boot_stack_bottom = .;
        . += BOOT_STACK_SIZE;
        _boot_stack_top = .;
    } > RAM

    . = ALIGN(4096);
    _kernel_end = .;
    _end = .;
}
