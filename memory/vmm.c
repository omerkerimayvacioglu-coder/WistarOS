#include "vmm.h"
#include "memory.h"
#include "../include/debug.h"
#include "../include/string.h"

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

#define PAGE_FRAME_MASK  0x000FFFFFFFFFF000ULL
#define PAGE_2MB_MASK    0x000FFFFFFFE00000ULL
#define PAGE_1GB_MASK    0x000FFFFFC0000000ULL

#define PAGE_4K_SIZE     0x1000ULL
#define PAGE_2M_SIZE     0x200000ULL
#define PAGE_1G_SIZE     0x40000000ULL

#define KERNEL_PML4_START 256
#define KERNEL_PML4_END   511

static uint64_t g_hhdm_offset = 0xFFFF800000000000ULL;
static uintptr_t g_mmio_next =
    VMM_MMIO_BASE;
static struct VirtualMemoryManager *g_active_vmm;
static inline void *phys_to_virt(uintptr_t phys)
{
    return (void *)((uint64_t)phys + g_hhdm_offset);
}

static inline uintptr_t virt_to_phys(const void *virt)
{
    return (uintptr_t)((uint64_t)virt - g_hhdm_offset);
}

void vmm_set_hhdm_offset(uint64_t offset)
{
    g_hhdm_offset = offset;
}

static void vmm_memset(void *ptr, int value, size_t size)
{
    uint8_t *p = (uint8_t *)ptr;

    while (size--)
        *p++ = (uint8_t)value;
}

static inline void invlpg(uintptr_t addr)
{
    __asm__ volatile(
        "invlpg (%0)"
        :
        : "r"(addr)
        : "memory"
    );
}

static inline uint64_t read_cr3(void)
{
    uint64_t value;
    __asm__ volatile(
        "mov %%cr3, %0"
        : "=r"(value)
    );
    return value;
}

static inline void write_cr3(uintptr_t value)
{
    __asm__ volatile(
        "mov %0, %%cr3"
        :
        : "r"(value)
        : "memory"
    );
}

/*
 * Entry mevcutsa ve huge page ise alt tabloya çeviremiyoruz.
 * Bu fonksiyon yalnızca normal page-table entry'leri takip eder.
 */
static uint64_t *get_next_table(
    uint64_t *table,
    size_t index,
    int create,
    int user)
{
    uint64_t entry = table[index];

    if (entry & PAGE_PRESENT) {

        /* Never turn an existing kernel-only table into a user table. */
        if (user && !(entry & PAGE_USER))
            return NULL;

        if (entry & PAGE_HUGE)
            return NULL;

        uintptr_t next_phys =
            (uintptr_t)(entry & PAGE_FRAME_MASK);

        return (uint64_t *)phys_to_virt(next_phys);
    }

    if (!create)
        return NULL;

    uintptr_t new_table_phys = (uintptr_t)AllocPage();

    if (!new_table_phys)
        return NULL;

    uint64_t *new_table =
        (uint64_t *)phys_to_virt(new_table_phys);

    vmm_memset(new_table, 0, PAGE_4K_SIZE);

    table[index] =
        (new_table_phys & PAGE_FRAME_MASK) |
        PAGE_PRESENT |
        PAGE_WRITE |
        (user ? PAGE_USER : 0);

    return new_table;
}

void vmm_init(struct VirtualMemoryManager *vmm)
{
    if (!vmm)
        return;

    /* User ELF mappings rely on NX for data and stack protection. */
    cpu_enable_nxe();

    /*
     * Limine'nin bize verdiği mevcut CR3.
     */
    uint64_t current_cr3 = read_cr3();

    uintptr_t current_pml4_phys =
        (uintptr_t)(current_cr3 & PAGE_FRAME_MASK);

    uint64_t *current_pml4 =
        (uint64_t *)phys_to_virt(current_pml4_phys);

    /*
     * Yeni PML4 oluştur.
     */
    uintptr_t new_pml4_phys =
        (uintptr_t)AllocPage();

    if (!new_pml4_phys) {
        vmm->pml4 = NULL;
        vmm->pml4_phys = 0;
        return;
    }

    uint64_t *new_pml4 =
        (uint64_t *)phys_to_virt(new_pml4_phys);

    vmm_memset(new_pml4, 0, PAGE_4K_SIZE);

    /*
     * KERNEL + HHDM mappinglerini koru.
     *
     * x86_64 canonical üst adres alanı için Limine
     * tarafından kullanılan PML4 girdileri burada taşınıyor.
     *
     * Böylece:
     *   0xffffffff80000000  -> kernel .text
     *   0xffffffff8000b000  -> .rodata
     *   0xffffffff80010000  -> .data/.bss
     *
     * gibi mevcut mappingler korunur.
     */
    for (size_t i = KERNEL_PML4_START;
         i <= KERNEL_PML4_END;
         ++i)
    {
        new_pml4[i] = current_pml4[i];
    }

    vmm->pml4_phys = new_pml4_phys;
    vmm->pml4 = new_pml4;

    vmm->total_pages =
        pmm_get_total_memory() / PAGE_4K_SIZE;

    vmm->mapped_pages = 0;
    vmm->regions = NULL;
    vmm->region_count = 0;
}

void vmm_map(
    struct VirtualMemoryManager *vmm,
    uintptr_t virtual_addr,
    uintptr_t physical_addr,
    uint64_t flags)
{
    if (!vmm || !vmm->pml4)
        return;

    virtual_addr &= ~(PAGE_4K_SIZE - 1);
    physical_addr &= ~(PAGE_4K_SIZE - 1);

    flags |= PAGE_PRESENT;

    size_t pml4_idx =
        (virtual_addr >> 39) & 0x1FF;

    size_t pdpt_idx =
        (virtual_addr >> 30) & 0x1FF;

    size_t pd_idx =
        (virtual_addr >> 21) & 0x1FF;

    size_t pt_idx =
        (virtual_addr >> 12) & 0x1FF;

    uint64_t *pdpt =
        get_next_table(vmm->pml4, pml4_idx, 1, (flags & PAGE_USER) != 0);

    if (!pdpt)
        return;

    uint64_t *pd =
        get_next_table(pdpt, pdpt_idx, 1, (flags & PAGE_USER) != 0);

    if (!pd)
        return;

    uint64_t *pt =
        get_next_table(pd, pd_idx, 1, (flags & PAGE_USER) != 0);

    if (!pt)
        return;

    if (!(pt[pt_idx] & PAGE_PRESENT))
        vmm->mapped_pages++;

    pt[pt_idx] =
        (physical_addr & PAGE_FRAME_MASK) |
        flags;

    invlpg(virtual_addr);
}

void vmm_unmap(
    struct VirtualMemoryManager *vmm,
    uintptr_t virtual_addr)
{
    if (!vmm || !vmm->pml4)
        return;

    virtual_addr &= ~(PAGE_4K_SIZE - 1);

    size_t pml4_idx =
        (virtual_addr >> 39) & 0x1FF;

    size_t pdpt_idx =
        (virtual_addr >> 30) & 0x1FF;

    size_t pd_idx =
        (virtual_addr >> 21) & 0x1FF;

    size_t pt_idx =
        (virtual_addr >> 12) & 0x1FF;

    uint64_t pml4e = vmm->pml4[pml4_idx];

    if (!(pml4e & PAGE_PRESENT))
        return;

    if (pml4e & PAGE_HUGE)
        return;

    uint64_t *pdpt =
        (uint64_t *)phys_to_virt(
            pml4e & PAGE_FRAME_MASK
        );

    uint64_t pdpte = pdpt[pdpt_idx];

    if (!(pdpte & PAGE_PRESENT))
        return;

    /*
     * 1 GB huge page ise 4 KB unmap yapmaya çalışma.
     */
    if (pdpte & PAGE_HUGE)
        return;

    uint64_t *pd =
        (uint64_t *)phys_to_virt(
            pdpte & PAGE_FRAME_MASK
        );

    uint64_t pde = pd[pd_idx];

    if (!(pde & PAGE_PRESENT))
        return;

    /*
     * 2 MB huge page ise 4 KB unmap yapmaya çalışma.
     */
    if (pde & PAGE_HUGE)
        return;

    uint64_t *pt =
        (uint64_t *)phys_to_virt(
            pde & PAGE_FRAME_MASK
        );

    uint64_t old_entry = pt[pt_idx];

    if (!(old_entry & PAGE_PRESENT))
        return;

    /*
     * ÖNEMLİ:
     * Burada fiziksel sayfayı FreePage() ile serbest bırakmıyoruz.
     *
     * Çünkü bu mapping:
     * - Limine kernel mappingi
     * - HHDM
     * - framebuffer
     * - başka sahipli bir fiziksel bölge
     *
     * olabilir.
     *
     * Sayfa sahipliği ayrı bir allocator katmanının işi olmalı.
     */
    pt[pt_idx] = 0;

    if (vmm->mapped_pages > 0)
        vmm->mapped_pages--;

    invlpg(virtual_addr);
}
uint64_t vmm_translate(
    struct VirtualMemoryManager *vmm,
    uintptr_t virtual_addr)
{
    if (!vmm || !vmm->pml4)
        return 0;

    size_t pml4_idx =
        (virtual_addr >> 39) & 0x1FF;

    size_t pdpt_idx =
        (virtual_addr >> 30) & 0x1FF;

    size_t pd_idx =
        (virtual_addr >> 21) & 0x1FF;

    size_t pt_idx =
        (virtual_addr >> 12) & 0x1FF;

    /* PML4 */
    uint64_t pml4e = vmm->pml4[pml4_idx];

    if (!(pml4e & PAGE_PRESENT))
        return 0;

    uint64_t *pdpt =
        (uint64_t *)phys_to_virt(
            pml4e & PAGE_FRAME_MASK
        );

    /* PDPT */
    uint64_t pdpte = pdpt[pdpt_idx];

    if (!(pdpte & PAGE_PRESENT))
        return 0;

    /* 1 GiB page */
    if (pdpte & PAGE_HUGE) {

        uint64_t physical =
            (pdpte & PAGE_1GB_MASK) |
            (virtual_addr & (PAGE_1G_SIZE - 1));

        return physical;
    }

    uint64_t *pd =
        (uint64_t *)phys_to_virt(
            pdpte & PAGE_FRAME_MASK
        );

    /* PD */
    uint64_t pde = pd[pd_idx];

    if (!(pde & PAGE_PRESENT))
        return 0;

    /* 2 MiB page */
    if (pde & PAGE_HUGE) {

        uint64_t physical =
            (pde & PAGE_2MB_MASK) |
            (virtual_addr & (PAGE_2M_SIZE - 1));

        return physical;
    }

    uint64_t *pt =
        (uint64_t *)phys_to_virt(
            pde & PAGE_FRAME_MASK
        );

    /* PT */
    uint64_t pte = pt[pt_idx];

    if (!(pte & PAGE_PRESENT))
        return 0;

    uint64_t physical =
        (pte & PAGE_FRAME_MASK) |
        (virtual_addr & 0xFFFULL);

    return physical;
}

static uint8_t vmm_user_range_check(struct VirtualMemoryManager *vmm,
                                    uintptr_t virtual_addr, uint64_t size,
                                    uint8_t require_write)
{
    if (!vmm || !vmm->pml4 || size == 0) return 0;
    if (virtual_addr > 0x00007FFFFFFFFFFFULL ||
        size - 1 > 0x00007FFFFFFFFFFFULL - virtual_addr) return 0;

    uintptr_t last = virtual_addr + (uintptr_t)size - 1;
    uintptr_t page = virtual_addr & ~(PAGE_4K_SIZE - 1);
    uintptr_t last_page = last & ~(PAGE_4K_SIZE - 1);
    for (;;) {
        size_t pml4_idx = (page >> 39) & 0x1FF;
        size_t pdpt_idx = (page >> 30) & 0x1FF;
        size_t pd_idx = (page >> 21) & 0x1FF;
        size_t pt_idx = (page >> 12) & 0x1FF;
        uint64_t required = PAGE_PRESENT | PAGE_USER;
        if (require_write) required |= PAGE_WRITE;
        uint64_t pml4e = vmm->pml4[pml4_idx];
        if ((pml4e & required) != required) return 0;
        uint64_t *pdpt = (uint64_t *)phys_to_virt(pml4e & PAGE_FRAME_MASK);
        uint64_t pdpte = pdpt[pdpt_idx];
        if ((pdpte & required) != required) return 0;
        if (!(pdpte & PAGE_HUGE)) {
            uint64_t *pd = (uint64_t *)phys_to_virt(pdpte & PAGE_FRAME_MASK);
            uint64_t pde = pd[pd_idx];
            if ((pde & required) != required) return 0;
            if (!(pde & PAGE_HUGE)) {
                uint64_t *pt = (uint64_t *)phys_to_virt(pde & PAGE_FRAME_MASK);
                uint64_t pte = pt[pt_idx];
                if ((pte & required) != required) return 0;
            }
        }
        if (page == last_page) return 1;
        if (page > UINTPTR_MAX - PAGE_4K_SIZE) return 0;
        page += PAGE_4K_SIZE;
    }
}

uint8_t vmm_user_range_valid(struct VirtualMemoryManager *vmm,
                             uintptr_t virtual_addr, uint64_t size)
{
    return vmm_user_range_check(vmm, virtual_addr, size, 0);
}

uint8_t vmm_user_range_writable(struct VirtualMemoryManager *vmm,
                                uintptr_t virtual_addr, uint64_t size)
{
    return vmm_user_range_check(vmm, virtual_addr, size, 1);
}

void vmm_switch(struct VirtualMemoryManager *vmm)
{
    if (!vmm || !vmm->pml4_phys)
        return;

    write_cr3(vmm->pml4_phys);
    g_active_vmm = vmm;
}

struct VirtualMemoryManager *vmm_get_active(void)
{
    return g_active_vmm;
}

uint8_t vmm_load_user_region(struct VirtualMemoryManager *vmm,
                             uintptr_t virtual_addr, const void *data,
                             uint64_t file_size, uint64_t memory_size,
                             uint64_t flags)
{
    if (!vmm || !vmm->pml4 || memory_size == 0 || file_size > memory_size ||
        virtual_addr > UINTPTR_MAX - memory_size ||
        virtual_addr + memory_size > UINTPTR_MAX - (PAGE_4K_SIZE - 1) ||
        virtual_addr > 0x00007FFFFFFFFFFFULL ||
        memory_size - 1 > 0x00007FFFFFFFFFFFULL - virtual_addr) return 0;
    uintptr_t start = virtual_addr & ~(PAGE_4K_SIZE - 1);
    uintptr_t end = (virtual_addr + memory_size + PAGE_4K_SIZE - 1) & ~(PAGE_4K_SIZE - 1);
    for (uintptr_t page = start; page < end; page += PAGE_4K_SIZE)
        if (vmm_user_range_valid(vmm, page, PAGE_4K_SIZE)) return 0;

    for (uintptr_t page = start; page < end; page += PAGE_4K_SIZE) {
        void *physical = AllocPage();
        if (!physical) {
            vmm_release_user_region(vmm, start, page - start);
            return 0;
        }
        uintptr_t phys = (uintptr_t)physical;
        vmm_map(vmm, page, phys, flags | PAGE_USER);
        if (!vmm_user_range_valid(vmm, page, PAGE_4K_SIZE)) {
            FreePage(physical);
            vmm_release_user_region(vmm, start, page - start);
            return 0;
        }
        vmm_memset(phys_to_virt(phys), 0, PAGE_4K_SIZE);
    }
    if (data && file_size) {
        uint64_t copied = 0;
        while (copied < file_size) {
            uintptr_t current = virtual_addr + copied;
            uintptr_t phys = vmm_translate(vmm, current) & PAGE_FRAME_MASK;
            uint64_t offset = current & (PAGE_4K_SIZE - 1);
            uint64_t chunk = PAGE_4K_SIZE - offset;
            if (chunk > file_size - copied) chunk = file_size - copied;
            memcpy((uint8_t *)phys_to_virt(phys) + offset,
                   (const uint8_t *)data + copied, chunk);
            copied += chunk;
        }
    }
    return 1;
}

void vmm_release_user_region(struct VirtualMemoryManager *vmm,
                             uintptr_t virtual_addr, uint64_t memory_size)
{
    if (!vmm || !vmm->pml4 || memory_size == 0 ||
        virtual_addr > UINTPTR_MAX - memory_size ||
        virtual_addr + memory_size > UINTPTR_MAX - (PAGE_4K_SIZE - 1)) return;
    uintptr_t page = virtual_addr & ~(PAGE_4K_SIZE - 1);
    uintptr_t end = (virtual_addr + memory_size + PAGE_4K_SIZE - 1) &
                    ~(PAGE_4K_SIZE - 1);
    for (; page < end; page += PAGE_4K_SIZE) {
        if (!vmm_user_range_valid(vmm, page, 1)) continue;
        uintptr_t physical = (uintptr_t)vmm_translate(vmm, page) & PAGE_FRAME_MASK;
        vmm_unmap(vmm, page);
        if (physical) FreePage((void *)physical);
    }
}
static inline uintptr_t align_down_page(uintptr_t value)
{
    return value & ~(PAGE_4K_SIZE - 1);
}

static inline uintptr_t align_up_page(uintptr_t value)
{
    return (value + PAGE_4K_SIZE - 1) &
           ~(PAGE_4K_SIZE - 1);
}
bool vmm_map_mmio(
    struct VirtualMemoryManager *vmm,
    uintptr_t physical_addr,
    uint64_t size,
    uintptr_t *virtual_addr_out)
{
    if (!vmm || !vmm->pml4)
        return false;

    if (!virtual_addr_out || size == 0)
        return false;

    /*
     * Fiziksel adres sayfa başında olmayabilir.
     *
     * Örneğin:
     *
     * BAR = 0xF0000123
     *
     * gerçek mapping:
     *
     * 0xF0000000
     */
    uintptr_t phys_base =
        align_down_page(physical_addr);

    uintptr_t offset =
        physical_addr - phys_base;

    uint64_t map_size =
        align_up_page(size + offset);

    /*
     * Sanal adres tahsis et.
     */
    uintptr_t virt_base =
        g_mmio_next;

    /*
     * MMIO alanının sınırlarını aşma.
     */
    if (virt_base < VMM_MMIO_BASE)
        return false;

    if (virt_base + map_size <
        virt_base)
        return false;

    if (virt_base + map_size >
        VMM_MMIO_BASE + VMM_MMIO_SIZE)
        return false;

    /*
     * Mappingleri oluştur.
     */
    for (uint64_t offset_page = 0;
         offset_page < map_size;
         offset_page += PAGE_4K_SIZE)
    {
        vmm_map(
            vmm,
            virt_base + offset_page,
            phys_base + offset_page,
            MMIO_PAGE_FLAGS
        );
    }

    /*
     * Sonraki MMIO allocation.
     */
    g_mmio_next =
        virt_base + map_size;

    /*
     * Kullanıcıya gerçek BAR offset'ini
     * içeren sanal adresi ver.
     *
     * Örneğin:
     *
     * physical = 0xF0000123
     *
     * virtual  = 0xFFFF000000000123
     */
    *virtual_addr_out =
        virt_base + (physical_addr - phys_base);

    return true;
}
void vmm_unmap_mmio(
    struct VirtualMemoryManager *vmm,
    uintptr_t virtual_addr,
    uint64_t size)
{
    if (!vmm || !vmm->pml4)
        return;

    if (size == 0)
        return;

    uintptr_t virt_base =
        align_down_page(virtual_addr);

    uintptr_t offset =
        virtual_addr - virt_base;

    uint64_t map_size =
        align_up_page(size + offset);

    for (uint64_t i = 0;
         i < map_size;
         i += PAGE_4K_SIZE)
    {
        vmm_unmap(
            vmm,
            virt_base + i
        );
    }
}
