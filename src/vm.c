/* vm.c - Sv39 page table construction. Sv39 is a 3-level radix tree: each
 * level's 512 entries are indexed by 9 bits of the virtual address (bits
 * 38..30, 29..21, 20..12), with a 12-bit page offset below that. Every
 * page table itself is exactly one 4KiB physical page, so intermediate
 * levels are allocated straight from pmm. */
#include "vm.h"
#include "pmm.h"
#include "string.h"

#define SV39_LEVELS    3
#define PTE_PER_TABLE  512
#define VPN_BITS       9
#define VPN_MASK       0x1ffUL

static uint64_t pte_to_pa(uint64_t pte)
{
	return (pte >> 10) << 12;
}

static uint64_t pa_to_pte_ppn(uint64_t pa)
{
	return (pa >> 12) << 10;
}

static uint64_t vpn(uint64_t va, int level)
{
	return (va >> (12 + VPN_BITS * level)) & VPN_MASK;
}

uint64_t *vm_root_create(void)
{
	return (uint64_t *)pmm_alloc_page();
}

/* Walks to the level-0 (leaf) PTE for va, allocating levels 2 and 1 as
 * needed. Returns NULL only if pmm is out of pages. */
static uint64_t *walk_leaf(uint64_t *root, uint64_t va)
{
	uint64_t *table = root;

	for (int level = SV39_LEVELS - 1; level >= 1; level--) {
		uint64_t *pte = &table[vpn(va, level)];

		if (!(*pte & PTE_V)) {
			uint64_t *child = (uint64_t *)pmm_alloc_page();
			if (!child)
				return NULL;
			*pte = pa_to_pte_ppn((uint64_t)child) | PTE_V;
		}
		table = (uint64_t *)pte_to_pa(*pte);
	}

	return &table[vpn(va, 0)];
}

int vm_map(uint64_t *root, uint64_t va, uint64_t pa, uint64_t flags)
{
	uint64_t *pte = walk_leaf(root, va);
	if (!pte)
		return -1;

	*pte = pa_to_pte_ppn(pa) | flags | PTE_V | PTE_A | PTE_D;
	return 0;
}

int vm_identity_map_range(uint64_t *root, uint64_t base, uint64_t size,
			   uint64_t flags)
{
	for (uint64_t off = 0; off < size; off += PMM_PAGE_SIZE) {
		if (vm_map(root, base + off, base + off, flags) != 0)
			return -1;
	}
	return 0;
}

#define SATP_MODE_SV39 (8UL << 60)

void vm_enable(uint64_t *root)
{
	uint64_t satp_val = SATP_MODE_SV39 | ((uint64_t)root >> 12);

	__asm__ volatile("csrw satp, %0" ::"r"(satp_val));
	__asm__ volatile("sfence.vma zero, zero");
}
