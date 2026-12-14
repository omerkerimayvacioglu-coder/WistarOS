#ifndef VMM_H
#define VMM_H

#include <stdint.h>
#include "memory.h"
#define false 0
#define true 1
#define PAGE_PRESENT  (1ULL << 0)
#define PAGE_WRITE    (1ULL << 1)
#define PAGE_USER     (1ULL << 2)
#define PAGE_PWT      (1ULL << 3)
#define PAGE_PCD      (1ULL << 4)
#define PAGE_ACCESSED (1ULL << 5)
#define PAGE_DIRTY    (1ULL << 6)
#define PAGE_HUGE     (1ULL << 7)
#define PAGE_GLOBAL   (1ULL << 8)
#define PAGE_NX       (1ULL << 63)
#define IA32_EFER 0xC0000080
#define EFER_NXE  (1ULL << 11)

static inline uint64_t rdmsr(uint32_t msr) {
    uint32_t low, high;
    __asm__ volatile("rdmsr" : "=a"(low), "=d"(high) : "c"(msr));
    return ((uint64_t)high << 32) | low;
}

static inline void wrmsr(uint32_t msr, uint64_t value) {
    uint32_t low = (uint32_t)value;
    uint32_t high = (uint32_t)(value >> 32);
    __asm__ volatile("wrmsr" : : "a"(low), "d"(high), "c"(msr));
}

static inline void cpu_enable_nxe(void) {
    uint64_t efer = rdmsr(IA32_EFER);
    efer |= EFER_NXE;
    wrmsr(IA32_EFER, efer);
}
struct VirtualMemoryManager
{
    uint64_t *pml4;      /* Virtual (HHDM) address of PML4 */
    uintptr_t pml4_phys; /* Physical address of PML4 */

    struct usable_region *regions;
    uint64_t region_count;

    uint64_t total_pages;
    uint64_t mapped_pages;
};

void vmm_init(struct VirtualMemoryManager *vmm);

void vmm_map(
    struct VirtualMemoryManager *vmm,
    uintptr_t virtual_addr,
    uintptr_t physical_addr,
    uint64_t flags);

void vmm_unmap(
    struct VirtualMemoryManager *vmm,
    uintptr_t virtual_addr);

uint64_t vmm_translate(
    struct VirtualMemoryManager *vmm,
    uintptr_t virtual_addr);

uint8_t vmm_user_range_valid(struct VirtualMemoryManager *vmm,
                             uintptr_t virtual_addr, uint64_t size);
uint8_t vmm_user_range_writable(struct VirtualMemoryManager *vmm,
                                uintptr_t virtual_addr, uint64_t size);

void vmm_switch(struct VirtualMemoryManager *vmm);
struct VirtualMemoryManager *vmm_get_active(void);
uint8_t vmm_load_user_region(struct VirtualMemoryManager *vmm,
                             uintptr_t virtual_addr, const void *data,
                             uint64_t file_size, uint64_t memory_size,
                             uint64_t flags);
void vmm_release_user_region(struct VirtualMemoryManager *vmm,
                             uintptr_t virtual_addr, uint64_t memory_size);
void vmm_set_hhdm_offset(uint64_t offset);
#define VMM_MMIO_BASE 0xFFFF900000000000ULL
#define VMM_MMIO_SIZE 0x0000100000000000ULL

#define MMIO_PAGE_FLAGS \
    (PAGE_PRESENT | PAGE_WRITE | PAGE_PCD | PAGE_PWT | PAGE_NX)

bool vmm_map_mmio(
    struct VirtualMemoryManager *vmm,
    uintptr_t physical_addr,
    uint64_t size,
    uintptr_t *virtual_addr_out
);

void vmm_unmap_mmio(
    struct VirtualMemoryManager *vmm,
    uintptr_t virtual_addr,
    uint64_t size
);
#endif
