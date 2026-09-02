/* uart.c - NS16550-compatible UART driver for QEMU virt's UART0, and a
 * minimal kprintf (%s %d %x %p %%) built on top of it. QEMU's UART model
 * needs no baud/line-control setup to work, so uart_init() is a no-op. */
#include "uart.h"
#include <stdint.h>

#define UART_BASE     0x10000000UL
#define UART_THR      (*(volatile uint8_t *)(UART_BASE + 0))
#define UART_LSR      (*(volatile uint8_t *)(UART_BASE + 5))
#define UART_LSR_THRE (1u << 5)

void uart_init(void)
{
}

void uart_putc(char c)
{
	while (!(UART_LSR & UART_LSR_THRE))
		;
	UART_THR = (uint8_t)c;
}

void uart_puts(const char *s)
{
	while (*s) {
		if (*s == '\n')
			uart_putc('\r');
		uart_putc(*s++);
	}
}

static void print_uint(unsigned long v, unsigned base)
{
	char buf[32];
	static const char digits[] = "0123456789abcdef";
	int i = 0;

	if (v == 0) {
		uart_putc('0');
		return;
	}
	while (v) {
		buf[i++] = digits[v % base];
		v /= base;
	}
	while (i > 0)
		uart_putc(buf[--i]);
}

static void print_int(long v)
{
	if (v < 0) {
		uart_putc('-');
		print_uint((unsigned long)(-v), 10);
	} else {
		print_uint((unsigned long)v, 10);
	}
}

void kprintf(const char *fmt, ...)
{
	__builtin_va_list ap;
	__builtin_va_start(ap, fmt);

	for (const char *p = fmt; *p; p++) {
		if (*p != '%') {
			uart_putc(*p);
			continue;
		}
		p++;
		switch (*p) {
		case 's': {
			const char *s = __builtin_va_arg(ap, const char *);
			uart_puts(s ? s : "(null)");
			break;
		}
		case 'd':
			print_int(__builtin_va_arg(ap, int));
			break;
		case 'x':
			print_uint(__builtin_va_arg(ap, unsigned int), 16);
			break;
		case 'p':
			uart_puts("0x");
			print_uint((unsigned long)__builtin_va_arg(ap, void *), 16);
			break;
		case '%':
			uart_putc('%');
			break;
		case '\0':
			uart_putc('%');
			goto done;
		default:
			uart_putc('%');
			uart_putc(*p);
			break;
		}
	}
done:
	__builtin_va_end(ap);
}
