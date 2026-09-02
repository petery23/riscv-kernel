/* vm.h - Sv39 (3-level, 4KiB page) virtual memory: page table construction
 * and satp programming. Enabling/entering S-mode itself lives in trap.c
 * (it's a privilege-mode concern, not a page-table one). */
#ifndef VM_H
#define VM_H

#include <stdint.h>

#define PTE_V (1UL << 0) /* valid */
#define PTE_R (1UL << 1) /* readable */
#define PTE_W (1UL << 2) /* writable */
#define PTE_X (1UL << 3) /* executable */
#define PTE_U (1UL << 4) /* accessible in U-mode */
#define PTE_G (1UL << 5) /* global */
#define PTE_A (1UL << 6) /* accessed */
#define PTE_D (1UL << 7) /* dirty */

/* Allocates and zeroes a fresh root page table (one pmm page). */
uint64_t *vm_root_create(void);

/* Maps one 4KiB page, allocating intermediate page-table levels from pmm
 * as needed. flags is some combination of PTE_R/W/X/U (V/A/D are added
 * automatically). Returns 0 on success, -1 if pmm ran out of pages. */
int vm_map(uint64_t *root, uint64_t va, uint64_t pa, uint64_t flags);

/* Identity-maps [base, base+size) a page at a time. */
int vm_identity_map_range(uint64_t *root, uint64_t base, uint64_t size,
			   uint64_t flags);

/* Builds the satp value for Sv39 with the given root table and writes
 * it, then flushes stale TLB entries with sfence.vma. Safe to call from
 * M-mode: satp only affects S/U-mode address translation, so this is
 * inert until the caller later switches down to S-mode. */
void vm_enable(uint64_t *root);

#endif
