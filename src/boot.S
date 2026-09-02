/* boot.S - kernel entry point. QEMU virt jumps here at 0x80000000 in
 * M-mode with hart state otherwise unspecified, so the first job is to
 * set up a stack before touching any C code. */

.section .text.boot
.global _start
_start:
	la sp, _boot_stack_top
	call kmain

1:	wfi
	j 1b
