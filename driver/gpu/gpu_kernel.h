#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#include "../../memory/vmm.h"

#define GPU_MAX_DEVICES 4

/* GPU Vendor ID'leri */
#define GPU_VENDOR_INTEL   0x8086
#define GPU_VENDOR_NVIDIA  0x10DE
#define GPU_VENDOR_AMD     0x1002
#define GPU_VENDOR_BOCHS   0x1234
#define GPU_VENDOR_VIRTIO  0x1AF4
#define GPU_VENDOR_VMWARE  0x15AD


/*
 * Ekran modu.
 */
typedef struct
{
    uint32_t width;
    uint32_t height;
    uint32_t bpp;
    uint32_t pitch;
} gpu_mode_t;


/*
 * GPU cihazı.
 *
 * mmio_base ve lfb_base:
 *     CPU'nun kullanacağı SANAL adreslerdir.
 *
 * mmio_phys ve lfb_phys:
 *     PCI BAR'lardan gelen FİZİKSEL adreslerdir.
 */
typedef struct
{
    uint16_t vendor_id;
    uint16_t device_id;

    uint8_t bus;
    uint8_t slot;
    uint8_t function;

    /* MMIO */
    uintptr_t mmio_phys;
    uintptr_t mmio_base;
    uint64_t mmio_size;

    /* Linear Framebuffer */
    uintptr_t lfb_phys;
    uintptr_t lfb_base;
    uint64_t lfb_size;

    gpu_mode_t current_mode;

    bool active;
    bool is_primary;

} gpu_device_t;


/*
 * GPU subsystem.
 */
bool gpu_probe(void);

bool gpu_init(
    struct VirtualMemoryManager *vmm
);


/*
 * MMIO.
 *
 * offset:
 *     GPU MMIO register offseti.
 */
uint8_t  gpu_read8(uintptr_t offset);
uint16_t gpu_read16(uintptr_t offset);
uint32_t gpu_read32(uintptr_t offset);
uint64_t gpu_read64(uintptr_t offset);

void gpu_write8(
    uintptr_t offset,
    uint8_t value
);

void gpu_write16(
    uintptr_t offset,
    uint16_t value
);

void gpu_write32(
    uintptr_t offset,
    uint32_t value
);

void gpu_write64(
    uintptr_t offset,
    uint64_t value
);


/*
 * Display.
 */
bool gpu_set_mode(
    uint32_t width,
    uint32_t height,
    uint32_t bpp
);

uint32_t *gpu_get_framebuffer(void);

gpu_device_t *gpu_get_primary_device(void);


/*
 * Double buffering.
 */
void gpu_set_backbuffer(
    void *backbuffer_addr
);

void gpu_swap_buffers(void);
