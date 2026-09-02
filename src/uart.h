/* uart.h - polling driver for the QEMU virt NS16550-compatible UART0,
 * plus a minimal kprintf built on top of it. */
#ifndef UART_H
#define UART_H

void uart_init(void);
void uart_putc(char c);
void uart_puts(const char *s);

/* Supports only %s %d %x %p %% (no width/precision, no libc). */
void kprintf(const char *fmt, ...);

#endif
