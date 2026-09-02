/* pmm.c - physical page-frame allocator over RAM, from the end of the
 * kernel image (_end, from linker.ld) to the top of RAM.
 *
 * Design choice: a bitmap (one bit per page, 1=used), not a free-list.
 * With the locked-in 128MB of RAM there are only 32768 pages total, so
 * the whole bitmap is a fixed 4KiB and a linear scan for a free bit is
 * plenty fast; unlike a free-list it needs no metadata carved out of
 * the pages themselves, which keeps pmm_alloc_page() able to hand back
 * a page that is already fully zeroed.
 */
#include "pmm.h"
#include "string.h"
#include <stdint.h>

#define RAM_BASE  0x80000000UL
#define RAM_SIZE  (128UL * 1024 * 1024)
#define RAM_END   (RAM_BASE + RAM_SIZE)
#define MAX_PAGES (RAM_SIZE / PMM_PAGE_SIZE)

extern char _end[];

static uint8_t bitmap[MAX_PAGES / 8];
static size_t free_pages;
static size_t first_free_index;

static inline void bit_set(size_t i)
{
	bitmap[i / 8] |= (uint8_t)(1u << (i % 8));
}

static inline void bit_clear(size_t i)
{
	bitmap[i / 8] &= (uint8_t)~(1u << (i % 8));
}

static inline int bit_test(size_t i)
{
	return (bitmap[i / 8] >> (i % 8)) & 1;
}

static void *index_to_addr(size_t i)
{
	return (void *)(RAM_BASE + i * PMM_PAGE_SIZE);
}

void pmm_init(void)
{
	uintptr_t kernel_end = (uintptr_t)_end;
	uintptr_t first_free_addr =
		(kernel_end + PMM_PAGE_SIZE - 1) & ~(PMM_PAGE_SIZE - 1);

	first_free_index = (first_free_addr - RAM_BASE) / PMM_PAGE_SIZE;

	memset(bitmap, 0, sizeof(bitmap));
	for (size_t i = 0; i < first_free_index; i++)
		bit_set(i);

	free_pages = MAX_PAGES - first_free_index;
}

void *pmm_alloc_page(void)
{
	for (size_t i = first_free_index; i < MAX_PAGES; i++) {
		if (!bit_test(i)) {
			bit_set(i);
			free_pages--;
			void *addr = index_to_addr(i);
			memset(addr, 0, PMM_PAGE_SIZE);
			return addr;
		}
	}
	return NULL;
}

void pmm_free_page(void *addr)
{
	uintptr_t a = (uintptr_t)addr;

	if (a < RAM_BASE || a >= RAM_END || (a % PMM_PAGE_SIZE) != 0)
		return; /* not a page we own */

	size_t i = (a - RAM_BASE) / PMM_PAGE_SIZE;
	if (i < first_free_index || bit_test(i) == 0)
		return; /* reserved for the kernel image, or already free */

	bit_clear(i);
	free_pages++;
}

size_t pmm_free_count(void)
{
	return free_pages;
}
