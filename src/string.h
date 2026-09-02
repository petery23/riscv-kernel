/* string.h - the handful of libc-shaped helpers the kernel needs, since
 * we link with -nostdlib and have no libc available. */
#ifndef STRING_H
#define STRING_H

#include <stddef.h>

void *memset(void *dst, int c, size_t n);
void *memcpy(void *dst, const void *src, size_t n);
size_t strlen(const char *s);

#endif
