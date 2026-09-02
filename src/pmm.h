/* pmm.h - physical page-frame allocator (4KiB pages). */
#ifndef PMM_H
#define PMM_H

#include <stddef.h>

#define PMM_PAGE_SIZE 4096UL

void pmm_init(void);

/* Returns a zeroed, page-aligned physical page, or NULL if none are free. */
void *pmm_alloc_page(void);

void pmm_free_page(void *addr);
size_t pmm_free_count(void);

#endif
