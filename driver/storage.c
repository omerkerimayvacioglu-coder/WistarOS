#include "storage.h"
#include "../include/debug.h"
#include "../include/string.h"
#include "../include/pci.h"
#include "../include/ahci.h"
#include "../memory/memory.h"
#include "../memory/hhdm.h"

/*
 * WistarOS Storage Driver Implementation
 * AHCI SATA disk + RAM disk fallback
 */

#define STORAGE_BLOCK_SIZE 512

static uint8_t *ram_disk = 0;
static uint64_t total_blocks = 0;
static uint32_t block_size = STORAGE_BLOCK_SIZE;
static uint8_t use_ahci = 0;  /* AHCI kullanılıyor mu? */
static struct ahci_device ahci_dev;

/* Storage bilgileri */
static const char storage_model_ram[] = "WistarOS RAM Disk v1.0";
static const char storage_serial_ram[] = "RAM-EMUL-0001";
static const char storage_model_ahci[] = "AHCI SATA Disk";
static const char storage_serial_ahci[] = "SATA-AHCI-0001";

/* Forward declaration */
uint8_t storage_driver_init(void);

/* Storage driver yapısı */
struct wistar_storage_driver storage_driver = {
    .base = {
        .name = "storage",
        .os_name = "WistarOS",
        .type = WISTAR_DRIVER_STORAGE,
        .state = WISTAR_DRIVER_STATE_UNINITIALIZED,
        .version = {1, 0, 0, "Initial RAM disk storage driver"},
        .irq = 0,  /* RAM disk IRQ gerektirmez */
        .vendor_id = 0,
        .device_id = 0,
        .init = storage_driver_init,
        .deinit = 0,
        .irq_handler = 0,
        .ioctl = storage_ioctl
    },
    .total_blocks = 0,
    .block_size = STORAGE_BLOCK_SIZE,
    .total_size = 0,
    .model = storage_model_ram,
    .serial = storage_serial_ram,
    .is_ssd = 1,  /* RAM disk SSD gibi davranır */
    .is_removable = 0
};

uint8_t storage_driver_init(void)
{
    debug_write("storage: init starting\n");

    /*
     * Önce gerçek AHCI diskini dene.
     */
    debug_write("storage: trying AHCI...\n");

    if (ahci_init(&ahci_dev)) {
        use_ahci = 1;
        total_blocks = ahci_dev.sector_count;
        block_size = 512;

        storage_driver.total_blocks = total_blocks;
        storage_driver.block_size = block_size;
        storage_driver.total_size = total_blocks * block_size;
        storage_driver.model = storage_model_ahci;
        storage_driver.serial = storage_serial_ahci;
        storage_driver.is_ssd = ahci_dev.is_ssd;

        debug_write("storage: AHCI mode enabled\n");
        return 1;
    }

    /*
     * AHCI başarısızsa RAM disk fallback.
     */
    debug_write("storage: AHCI unavailable, using RAM disk fallback\n");

    use_ahci = 0;

    void *phys_addr = AllocPages(128);
    if (!phys_addr) {
        phys_addr = AllocPages(32);
        if (!phys_addr) {
            debug_write("storage: ERROR - failed to allocate RAM disk\n");
            return 0;
        }
        total_blocks = 32 * 8;
    } else {
        total_blocks = 128 * 8;
    }

    ram_disk = (uint8_t *)phys_to_virt((uintptr_t)phys_addr);

    for (uint64_t i = 0; i < total_blocks * block_size; i++) {
        ram_disk[i] = 0;
    }

    storage_driver.total_blocks = total_blocks;
    storage_driver.block_size = block_size;
    storage_driver.total_size = total_blocks * block_size;
    storage_driver.model = storage_model_ram;
    storage_driver.serial = storage_serial_ram;
    storage_driver.is_ssd = 1;

    debug_write("storage: RAM disk initialized\n");

    return 1;
}
uint8_t storage_read_block(uint64_t lba, void *buffer)
{
    if (!buffer || lba >= total_blocks) {
        return 0;
    }
    
    if (use_ahci) {
        /* AHCI SATA disk'ten oku */
        return ahci_read(&ahci_dev, lba, 1, buffer);
    }
    
    /* RAM disk'ten oku */
    if (!ram_disk) {
        return 0;
    }
    
    if (lba >= total_blocks) {
        debug_write("storage: ERROR - LBA out of range (");
        debug_write_hex64(lba);
        debug_write(" >= ");
        debug_write_hex64(total_blocks);
        debug_write(")\n");
        return 0;
    }
    
    uint8_t *src = ram_disk + (lba * block_size);
    uint8_t *dst = (uint8_t *)buffer;
    
    for (uint32_t i = 0; i < block_size; i++) {
        dst[i] = src[i];
    }
    
    return 1;
}

uint8_t storage_write_block(uint64_t lba, const void *buffer)
{
    if (!buffer || lba >= total_blocks) {
        return 0;
    }
    
    if (use_ahci) {
        /* AHCI SATA disk'e yaz */
        return ahci_write(&ahci_dev, lba, 1, buffer);
    }
    
    /* RAM disk'e yaz */
    if (!ram_disk) {
        return 0;
    }
    
    if (lba >= total_blocks) {
        debug_write("storage: ERROR - LBA out of range (");
        debug_write_hex64(lba);
        debug_write(" >= ");
        debug_write_hex64(total_blocks);
        debug_write(")\n");
        return 0;
    }
    
    uint8_t *dst = ram_disk + (lba * block_size);
    const uint8_t *src = (const uint8_t *)buffer;
    
    for (uint32_t i = 0; i < block_size; i++) {
        dst[i] = src[i];
    }
    
    return 1;
}

uint8_t storage_read_blocks(uint64_t lba, uint64_t count, void *buffer)
{
    if (!buffer || count == 0 || lba >= total_blocks || count > total_blocks - lba) {
        return 0;
    }
    
    for (uint64_t i = 0; i < count; i++) {
        if (!storage_read_block(lba + i, (uint8_t *)buffer + (i * block_size))) {
            return 0;
        }
    }
    
    return 1;
}

uint8_t storage_write_blocks(uint64_t lba, uint64_t count, const void *buffer)
{
    if (!buffer || count == 0 || lba >= total_blocks || count > total_blocks - lba) {
        return 0;
    }
    
    for (uint64_t i = 0; i < count; i++) {
        if (!storage_write_block(lba + i, (const uint8_t *)buffer + (i * block_size))) {
            return 0;
        }
    }
    
    return 1;
}

uint8_t storage_flush(void)
{
    if (use_ahci) return ahci_flush_cache(&ahci_dev);
    return ram_disk != 0;
}

uint64_t storage_get_total_blocks(void)
{
    return total_blocks;
}

uint32_t storage_get_block_size(void)
{
    return block_size;
}

uint64_t storage_get_total_size(void)
{
    return total_blocks * block_size;
}

const char* storage_get_model(void)
{
    if (use_ahci) {
        return storage_model_ahci;
    }
    return storage_model_ram;
}

const char* storage_get_serial(void)
{
    if (use_ahci) {
        return storage_serial_ahci;
    }
    return storage_serial_ram;
}

uint8_t storage_is_ssd(void)
{
    if (use_ahci) {
        return ahci_dev.is_ssd;
    }
    return 1;  /* RAM disk SSD gibi davranır */
}

uint8_t storage_is_removable(void)
{
    return 0;
}

uint8_t storage_is_volatile(void)
{
    return !use_ahci && ram_disk != 0;
}

uint8_t storage_ioctl(uint64_t request, void *arg)
{
    (void)arg;  /* Unused parameter */
    
    switch (request) {
        case STORAGE_IOCTL_GET_INFO:
            debug_write("storage: IOCTL_GET_INFO - model=");
            debug_write(storage_get_model());
            debug_write(", serial=");
            debug_write(storage_get_serial());
            debug_write("\n");
            return 1;
            
        case STORAGE_IOCTL_FLUSH_CACHE:
            debug_write("storage: IOCTL_FLUSH_CACHE\n");
            return storage_flush();
            
        case STORAGE_IOCTL_TRIM:
            debug_write("storage: IOCTL_TRIM - not applicable for RAM disk\n");
            return 0;
            
        case STORAGE_IOCTL_SMART_STATUS:
            debug_write("storage: IOCTL_SMART_STATUS - RAM disk is healthy\n");
            return 1;
            
        case STORAGE_IOCTL_IDENTIFY:
            debug_write("storage: IOCTL_IDENTIFY - WistarOS RAM Disk v1.0\n");
            return 1;
            
        default:
            debug_write("storage: ERROR - unknown IOCTL request=0x");
            debug_write_hex64(request);
            debug_write("\n");
            return 0;
    }
}
