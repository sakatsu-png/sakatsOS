#include "paging.h"

#define PMM_START 0x02000000ULL
static uint64_t next_free_frame = PMM_START;

void pmm_init(void) {
    next_free_frame = PMM_START;
}

uint64_t alloc_frame(void) {
    uint64_t frame = next_free_frame;
    next_free_frame += PAGE_SIZE;

    uint64_t *ptr = (uint64_t *)frame;
    for (uint64_t i = 0; i < PAGE_SIZE / 8; i++) {
        ptr[i] = 0;
    }
    return frame;
}

static inline uint64_t read_cr3(void) {
    uint64_t val;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(val));
    return val;
}

static inline void invlpg(uint64_t virt_addr) {
    __asm__ volatile ("invlpg (%0)" : : "r"(virt_addr) : "memory");
}

static uint64_t *get_or_create_table(uint64_t *table, uint64_t index, uint64_t flags) {
    if (!(table[index] & PAGE_PRESENT)) {
        uint64_t new_table = alloc_frame();
        table[index] = new_table | flags | PAGE_PRESENT | PAGE_WRITABLE;
    } else if (flags & PAGE_USER) {
        // 既存の上位テーブルにもユーザーアクセス権限(PAGE_USER)を付与
        table[index] |= PAGE_USER;
    }
    return (uint64_t *)(table[index] & 0x000FFFFFFFFFF000ULL);
}

void map_page(uint64_t virt_addr, uint64_t phys_addr, uint64_t flags) {
    uint64_t pml4_idx = (virt_addr >> 39) & 0x1FF;
    uint64_t pdpt_idx = (virt_addr >> 30) & 0x1FF;
    uint64_t pd_idx   = (virt_addr >> 21) & 0x1FF;
    uint64_t pt_idx   = (virt_addr >> 12) & 0x1FF;

    uint64_t *pml4 = (uint64_t *)(read_cr3() & 0x000FFFFFFFFFF000ULL);
    uint64_t *pdpt = get_or_create_table(pml4, pml4_idx, flags);
    uint64_t *pd   = get_or_create_table(pdpt, pdpt_idx, flags);

    if ((pd[pd_idx] & PAGE_PRESENT) && (pd[pd_idx] & PAGE_HUGE)) {
        return;
    }

    uint64_t *pt = get_or_create_table(pd, pd_idx, flags);
    pt[pt_idx] = (phys_addr & 0x000FFFFFFFFFF000ULL) | flags | PAGE_PRESENT;

    invlpg(virt_addr);
}

void unmap_page(uint64_t virt_addr) {
    uint64_t pml4_idx = (virt_addr >> 39) & 0x1FF;
    uint64_t pdpt_idx = (virt_addr >> 30) & 0x1FF;
    uint64_t pd_idx   = (virt_addr >> 21) & 0x1FF;
    uint64_t pt_idx   = (virt_addr >> 12) & 0x1FF;

    uint64_t *pml4 = (uint64_t *)(read_cr3() & 0x000FFFFFFFFFF000ULL);
    if (!(pml4[pml4_idx] & PAGE_PRESENT)) return;
    uint64_t *pdpt = (uint64_t *)(pml4[pml4_idx] & 0x000FFFFFFFFFF000ULL);
    if (!(pdpt[pdpt_idx] & PAGE_PRESENT)) return;
    uint64_t *pd = (uint64_t *)(pdpt[pdpt_idx] & 0x000FFFFFFFFFF000ULL);
    if (!(pd[pd_idx] & PAGE_PRESENT) || (pd[pd_idx] & PAGE_HUGE)) return;
    uint64_t *pt = (uint64_t *)(pd[pd_idx] & 0x000FFFFFFFFFF000ULL);
    pt[pt_idx] = 0;

    invlpg(virt_addr);
}

uint64_t virt_to_phys(uint64_t virt_addr) {
    uint64_t pml4_idx = (virt_addr >> 39) & 0x1FF;
    uint64_t pdpt_idx = (virt_addr >> 30) & 0x1FF;
    uint64_t pd_idx   = (virt_addr >> 21) & 0x1FF;
    uint64_t pt_idx   = (virt_addr >> 12) & 0x1FF;
    uint64_t offset   = virt_addr & 0xFFF;

    uint64_t *pml4 = (uint64_t *)(read_cr3() & 0x000FFFFFFFFFF000ULL);
    if (!(pml4[pml4_idx] & PAGE_PRESENT)) return 0;
    uint64_t *pdpt = (uint64_t *)(pml4[pml4_idx] & 0x000FFFFFFFFFF000ULL);
    if (!(pdpt[pdpt_idx] & PAGE_PRESENT)) return 0;
    uint64_t *pd = (uint64_t *)(pdpt[pdpt_idx] & 0x000FFFFFFFFFF000ULL);
    if (!(pd[pd_idx] & PAGE_PRESENT)) return 0;
    if (pd[pd_idx] & PAGE_HUGE) {
        return (pd[pd_idx] & 0x000FFFFFFFE00000ULL) + (virt_addr & 0x1FFFFF);
    }
    uint64_t *pt = (uint64_t *)(pd[pd_idx] & 0x000FFFFFFFFFF000ULL);
    if (!(pt[pt_idx] & PAGE_PRESENT)) return 0;
    return (pt[pt_idx] & 0x000FFFFFFFFFF000ULL) + offset;
}
