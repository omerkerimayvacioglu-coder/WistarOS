#include "memory.h"
#include "hhdm.h"
#include "../include/debug.h"

#include <stdint.h>
static uint8_t *pmm_bitmap = NULL;

static uint64_t total_pages = 0;
static uint64_t free_pages = 0;
static uint64_t used_pages = 0;

static uint64_t bitmap_physical = 0;
static uint64_t bitmap_size = 0;
static uint64_t bitmap_pages = 0;



static inline void pmm_set_bit(uint64_t page)
{
    pmm_bitmap[page / 8] |= (1U << (page % 8));
}

static inline void pmm_clear_bit(uint64_t page)
{
    pmm_bitmap[page / 8] &= ~(1U << (page % 8));
}

static inline int pmm_test_bit(uint64_t page)
{
    return (pmm_bitmap[page / 8] &
            (1U << (page % 8))) != 0;
}

void PMMInit(struct usable_region *regions, uint64_t count)
{
    debug_write("PMMInit\n");
    if (!regions || count == 0) {
        return;
    }

    /*
     * ---------------------------------------------------------
     * 1. En yüksek fiziksel adresi bul
     * ---------------------------------------------------------
     */

    uint64_t highest_addr = 0;
debug_write("boot: finding highest physical address starting\n");
    for (uint64_t i = 0; i < count; i++) {

        uint64_t top =
            regions[i].base +
            regions[i].length;

        if (top > highest_addr) {
            highest_addr = top;
        }
    }

    /*
     * Fiziksel adres alanındaki toplam page sayısı.
     */
    total_pages = highest_addr / PAGE_SIZE;

    /*
     * Her page için 1 bit.
     */
    bitmap_size =
        (total_pages + 7) / 8;

    /*
     * ---------------------------------------------------------
     * 2. Bitmap'i taşıyabilecek bir usable region bul
     * ---------------------------------------------------------
     *
     * ARTIK SADECE regions[0] KULLANILMIYOR.
     */
debug_write("boot: finding usable region for bitmap\n");
    bitmap_physical = 0;

    for (uint64_t i = 0; i < count; i++) {

        /*
         * Bitmap'in page hizalı olması gerekiyor.
         */
        uint64_t region_start =
            (regions[i].base + PAGE_SIZE - 1)
            & ~(PAGE_SIZE - 1);

        uint64_t region_end =
            regions[i].base +
            regions[i].length;

        /*
         * Region içerisinde bitmap için yeterli alan var mı?
         */
        if (region_end > region_start &&
            (region_end - region_start) >= bitmap_size) {
debug_write("boot: found usable region for bitmap\n");
            bitmap_physical = region_start;
            break;
        }
    }

    /*
     * Hiçbir usable region bitmap'i taşıyamıyorsa
     * PMM başlatılamaz.
     */
    if (bitmap_physical == 0) {
        pmm_bitmap = NULL;
        total_pages = 0;
        free_pages = 0;
        used_pages = 0;
        return;
    }
debug_write("kısım 1 aktif");
    /*
     * Bitmap'i fiziksel adres üzerinden değil,
     * HHDM üzerinden CPU'nun erişebileceği sanal adrese bağla.
     */
    pmm_bitmap =
        (uint8_t *)(uintptr_t)(
            bitmap_physical + hhdm_offset
        );
debug_write("kısım 2 aktif");
    /*
     * Bitmap'in kapladığı page sayısı.
     */
    bitmap_pages =
        (bitmap_size + PAGE_SIZE - 1) /
        PAGE_SIZE;

    /*
     * ---------------------------------------------------------
     * 3. Başlangıçta bütün fiziksel belleği RESERVED kabul et
     * ---------------------------------------------------------
     */
debug_write("bitmap physical = ");
debug_write_hex64(bitmap_physical);
debug_write("\n");

debug_write("bitmap virtual = ");
debug_write_hex64((uint64_t)(uintptr_t)pmm_bitmap);
debug_write("\n");

debug_write("hhdm offset = ");
debug_write_hex64(hhdm_offset);
debug_write("\n");

debug_write("bitmap size = ");
debug_write_hex64(bitmap_size);
debug_write("\n");

for (uint64_t i = 0; i < total_pages; i++) {
        pmm_bitmap[i] = 0xFF;
}

debug_write("kısım 3 aktif");
    free_pages = 0;

    /*
     * ---------------------------------------------------------
     * 4. Bütün usable region'ları FREE yap
     * ---------------------------------------------------------
     */

    for (uint64_t i = 0; i < count; i++) {

        uint64_t start_page =
            regions[i].base / PAGE_SIZE;

        uint64_t page_count =
            regions[i].length / PAGE_SIZE;

        for (uint64_t p = 0;
             p < page_count;
             p++) {

            uint64_t page =
                start_page + p;

            if (page < total_pages) {

                /*
                 * Bitmap'te 0 = FREE
                 */
                if (pmm_test_bit(page)) {

                    pmm_clear_bit(page);
                    free_pages++;
                }
            }
        }
    }
debug_write("kısım 4 aktif");
    /*
     * ---------------------------------------------------------
     * 5. Bitmap'in bulunduğu fiziksel sayfaları tekrar RESERVED
     * ---------------------------------------------------------
     */

    uint64_t bitmap_start_page =
        bitmap_physical / PAGE_SIZE;

    for (uint64_t p = 0;
         p < bitmap_pages;
         p++) {

        uint64_t page =
            bitmap_start_page + p;

        if (page < total_pages &&
            !pmm_test_bit(page)) {

            pmm_set_bit(page);

            if (free_pages > 0) {
                free_pages--;
            }
        }
    }
debug_write("kısım 5 aktif");
    /*
     * ---------------------------------------------------------
     * 6. Null page'i RESERVED yap
     * ---------------------------------------------------------
     */

    if (!pmm_test_bit(0)) {

        pmm_set_bit(0);

        if (free_pages > 0) {
            free_pages--;
        }
    }

    used_pages =
        total_pages -
        free_pages;
}


static uint64_t last_alloc_page = 1; // 🧠 Son aranan/taranan sayfa indeksi

void *AllocPage(void)
{
    uint64_t i = last_alloc_page;

    // İki geçişli arama mantığı (Önce kaldığı yerden sonuna, sonra baştan kaldığı yere kadar)
    for (uint64_t count = 0; count < total_pages; count++) {
        if (i >= total_pages) {
            i = 1; // Bellek sonuna gelindiyse başa dön
        }

        if (!pmm_test_bit(i)) {
            pmm_set_bit(i);
            free_pages--;
            used_pages++;

            last_alloc_page = i; // 📌 Son başarılı konumu bir sonraki sefer için kaydet
            return (void *)(uintptr_t)(i * PAGE_SIZE);
        }
        i++;
    }

    return NULL; // Bellek tamamen dolu
}


void FreePage(void *ptr)
{
    if (!ptr) {
        return;
    }

    uintptr_t addr =
        (uintptr_t)ptr;

    /*
     * 4 KiB hizalama.
     */
    if (addr % PAGE_SIZE != 0) {
        return;
    }

    uint64_t page =
        addr / PAGE_SIZE;

    if (page >= total_pages) {
        return;
    }

    if (pmm_test_bit(page)) {

        pmm_clear_bit(page);

        free_pages++;
        used_pages--;
    }
}


void *AllocPages(size_t count)
{
    return AllocPagesBelow(count, UINT64_MAX);
}

void *AllocPagesBelow(size_t count, uint64_t max_address)
{
    if (count == 0) {
        return NULL;
    }

    uint64_t limit_pages = max_address / PAGE_SIZE;
    if (limit_pages > total_pages) limit_pages = total_pages;
    if ((uint64_t)count > limit_pages) return NULL;

    size_t consecutive = 0;
    uint64_t start_page = 0;

    for (uint64_t i = 1;
         i + (uint64_t)count <= limit_pages;
         i++) {

        if (!pmm_test_bit(i)) {

            if (consecutive == 0) {
                start_page = i;
            }

            consecutive++;

            if (consecutive == count) {

                for (size_t p = 0;
                     p < count;
                     p++) {

                    pmm_set_bit(
                        start_page + p
                    );
                }

                free_pages -= count;
                used_pages += count;

                return (void *)(uintptr_t)(
                    start_page * PAGE_SIZE
                );
            }

        } else {

            consecutive = 0;
        }
    }

    return NULL;
}


void FreePages(void *ptr, size_t count)
{
    if (!ptr || count == 0) {
        return;
    }

    uintptr_t addr =
        (uintptr_t)ptr;

    for (size_t i = 0;
         i < count;
         i++) {

        FreePage(
            (void *)(addr +
                     (i * PAGE_SIZE))
        );
    }
}


uint64_t pmm_get_free_memory(void)
{
    return free_pages * PAGE_SIZE;
}


uint64_t pmm_get_used_memory(void)
{
    return used_pages * PAGE_SIZE;
}


uint64_t pmm_get_total_memory(void)
{
    return total_pages * PAGE_SIZE;
}
