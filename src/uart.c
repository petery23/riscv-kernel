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

/* Once tasks exist (M5/M6), a real timer tick can preempt a task in
 * the middle of a kprintf() call - between individual uart_putc()s,
 * same as anywhere else - and switch to a different task that also
 * prints, interleaving the two calls' characters into one torn line.
 * Making the whole call atomic w.r.t. interrupts avoids that. This has
 * to save/restore sstatus.SIE rather than just disabling then
 * unconditionally re-enabling it: kprintf() is also called from inside
 * trap handlers (e.g. trap_handler_s's "PAGE FAULT CAUGHT"), which
 * already run with interrupts disabled and must stay that way until
 * their own sret - unconditionally turning them back on here would
 * behave the same as sstatus, so this works whether called from
 * M-mode or S-mode. */
static uint64_t console_lock(void)
{
	uint64_t sstatus;
	__asm__ volatile("csrr %0, sstatus" : "=r"(sstatus));
	__asm__ volatile("csrci sstatus, 0x2");
	return sstatus & 0x2;
}

static void console_unlock(uint64_t was_enabled)
{
	if (was_enabled)
		__asm__ volatile("csrsi sstatus, 0x2");
}

void kprintf(const char *fmt, ...)
{
	uint64_t was_enabled = console_lock();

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
	console_unlock(was_enabled);
}
