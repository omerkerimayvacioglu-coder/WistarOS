#ifndef STORAGE_H
#define STORAGE_H

#include <stdint.h>
#include "../include/driver.h"

/*
 * WistarOS Storage Driver
 * SSD/HDD storage driver for WistarOS
 * Supports SATA/NVMe storage devices
 */

/* Storage tipleri */
enum storage_type {
    STORAGE_TYPE_UNKNOWN = 0,
    STORAGE_TYPE_HDD,      /* Traditional hard disk */
    STORAGE_TYPE_SSD,      /* Solid state drive */
    STORAGE_TYPE_NVME,     /* NVMe SSD */
    STORAGE_TYPE_USB,      /* USB storage */
    STORAGE_TYPE_MAX
};

/* Storage komutları (ioctl için) */
enum storage_ioctl {
    STORAGE_IOCTL_GET_INFO = 0x100,      /* Disk bilgilerini al */
    STORAGE_IOCTL_FLUSH_CACHE = 0x101,  /* Cache'i flush et */
    STORAGE_IOCTL_TRIM = 0x102,         /* SSD TRIM komutu */
    STORAGE_IOCTL_SMART_STATUS = 0x103, /* SMART durumunu al */
    STORAGE_IOCTL_IDENTIFY = 0x104      /* Device identify */
};

/* Storage driver yapısı */
extern struct wistar_storage_driver storage_driver;

/* Temel storage fonksiyonları */
uint8_t storage_read_block(uint64_t lba, void *buffer);
uint8_t storage_write_block(uint64_t lba, const void *buffer);
uint8_t storage_read_blocks(uint64_t lba, uint64_t count, void *buffer);
uint8_t storage_write_blocks(uint64_t lba, uint64_t count, const void *buffer);
uint8_t storage_flush(void);

/* Storage bilgileri */
uint64_t storage_get_total_blocks(void);
uint32_t storage_get_block_size(void);
uint64_t storage_get_total_size(void);
const char* storage_get_model(void);
const char* storage_get_serial(void);
uint8_t storage_is_ssd(void);
uint8_t storage_is_removable(void);
uint8_t storage_is_volatile(void);

/* Storage durumunu sorgula */
uint8_t storage_ioctl(uint64_t request, void *arg);

#endif
