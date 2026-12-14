#ifndef PMM_H
#define PMM_H

#include <stdint.h>
#include <stddef.h>

#define PAGE_SIZE 4096ULL

struct usable_region {
    uint64_t base;
    uint64_t length;
};

/* Temel PMM Fonksiyonları */
void PMMInit(struct usable_region *regions, uint64_t count);
void *AllocPage(void);
void FreePage(void *ptr);

/* Blok/Çoklu Sayfa Fonksiyonları */
void *AllocPages(size_t count);
/* Allocate contiguous pages below an exclusive physical-address limit. */
void *AllocPagesBelow(size_t count, uint64_t max_address);
void FreePages(void *ptr, size_t count);

/* Bellek İstatistik Fonksiyonları */
uint64_t pmm_get_free_memory(void);
uint64_t pmm_get_used_memory(void);
uint64_t pmm_get_total_memory(void);

#endif
