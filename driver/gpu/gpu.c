#include "gpu_kernel.h"
#include "gpu_pci.h"
#include "../../include/debug.h"

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>


static gpu_device_t gpu_devices[GPU_MAX_DEVICES];

static uint8_t gpu_count = 0;
static int primary_gpu_index = -1;

static uint32_t *backbuffer = NULL;

/* ========================================================= */
/* Yardımcı fonksiyonlar                                     */
/* ========================================================= */

/* ========================================================= */
/* GPU Probe                                                  */
/* ========================================================= */

bool gpu_probe(void)
{
    debug_write(
        "gpu: probing graphics hardware...\n"
    );

    gpu_count = 0;
    primary_gpu_index = -1;

    /*
     * Eski cihaz bilgilerini temizle.
     */
    for (uint8_t i = 0; i < GPU_MAX_DEVICES; ++i)
        gpu_devices[i] = (gpu_device_t){0};


    struct gpu_pci_info pci_gpu;

    if (!gpu_pci_find_primary(&pci_gpu))
    {
        debug_write(
            "gpu: no compatible GPU found!\n"
        );

        return false;
    }


    if (gpu_count >= GPU_MAX_DEVICES)
    {
        debug_write(
            "gpu: device limit reached!\n"
        );

        return false;
    }


    gpu_device_t *dev =
        &gpu_devices[gpu_count];


    /*
     * PCI kimliği.
     */
    dev->vendor_id =
        pci_gpu.pci_dev.vendor_id;

    dev->device_id =
        pci_gpu.pci_dev.device_id;

    dev->bus =
        pci_gpu.pci_dev.bus;

    dev->slot =
        pci_gpu.pci_dev.device;

    dev->function =
        pci_gpu.pci_dev.function;


    /*
     * FİZİKSEL BAR adresleri.
     *
     * Henüz bunları pointer olarak kullanmıyoruz.
     */
    dev->lfb_phys =
        pci_gpu.lfb_phys;

    dev->lfb_size =
        pci_gpu.lfb_size;

    dev->mmio_phys =
        pci_gpu.mmio_phys;

    dev->mmio_size =
        pci_gpu.mmio_size;


    dev->active = false;
    dev->is_primary = true;


    primary_gpu_index =
        gpu_count;

    gpu_count++;


    debug_write(
        "gpu: primary GPU detected.\n"
    );
    if (pci_gpu.type == GPU_TYPE_VIRTIO_GPU)
        debug_write("gpu: VirtIO GPU discovered; virtqueue renderer is the next driver stage\n");
    else
        debug_write("gpu: device identified; keeping Limine scanout active\n");

    return true;
}


/* ========================================================= */
/* GPU initialization                                         */
/* ========================================================= */

bool gpu_init(
    struct VirtualMemoryManager *vmm)
{
    (void)vmm;
    if (!gpu_probe())
        return false;

    gpu_device_t *primary = gpu_get_primary_device();
    if (primary && primary->vendor_id == GPU_VENDOR_VIRTIO &&
        primary->device_id == 0x1050)
        debug_write("gpu: VirtIO GPU detected; command transport is not active yet\n");
    else
        debug_write("gpu: no initialized command backend; keeping Limine framebuffer\n");

    /* Detection is read-only until a device-specific command backend exists. */
    return false;
}


/* ========================================================= */
/* MMIO READ                                                  */
/* ========================================================= */

uint8_t gpu_read8(uintptr_t offset)
{
    gpu_device_t *gpu =
        gpu_get_primary_device();

    if (!gpu ||
        gpu->mmio_base == 0)
        return 0;


    volatile uint8_t *reg =
        (volatile uint8_t *)
        (gpu->mmio_base + offset);


    return *reg;
}


uint16_t gpu_read16(uintptr_t offset)
{
    gpu_device_t *gpu =
        gpu_get_primary_device();

    if (!gpu ||
        gpu->mmio_base == 0)
        return 0;


    volatile uint16_t *reg =
        (volatile uint16_t *)
        (gpu->mmio_base + offset);


    return *reg;
}


uint32_t gpu_read32(uintptr_t offset)
{
    gpu_device_t *gpu =
        gpu_get_primary_device();

    if (!gpu ||
        gpu->mmio_base == 0)
        return 0;


    volatile uint32_t *reg =
        (volatile uint32_t *)
        (gpu->mmio_base + offset);


    return *reg;
}


uint64_t gpu_read64(uintptr_t offset)
{
    gpu_device_t *gpu =
        gpu_get_primary_device();

    if (!gpu ||
        gpu->mmio_base == 0)
        return 0;


    volatile uint64_t *reg =
        (volatile uint64_t *)
        (gpu->mmio_base + offset);


    return *reg;
}


/* ========================================================= */
/* MMIO WRITE                                                 */
/* ========================================================= */

void gpu_write8(
    uintptr_t offset,
    uint8_t value)
{
    gpu_device_t *gpu =
        gpu_get_primary_device();

    if (!gpu ||
        gpu->mmio_base == 0)
        return;


    volatile uint8_t *reg =
        (volatile uint8_t *)
        (gpu->mmio_base + offset);


    *reg = value;
}


void gpu_write16(
    uintptr_t offset,
    uint16_t value)
{
    gpu_device_t *gpu =
        gpu_get_primary_device();

    if (!gpu ||
        gpu->mmio_base == 0)
        return;


    volatile uint16_t *reg =
        (volatile uint16_t *)
        (gpu->mmio_base + offset);


    *reg = value;
}


void gpu_write32(
    uintptr_t offset,
    uint32_t value)
{
    gpu_device_t *gpu =
        gpu_get_primary_device();

    if (!gpu ||
        gpu->mmio_base == 0)
        return;


    volatile uint32_t *reg =
        (volatile uint32_t *)
        (gpu->mmio_base + offset);


    *reg = value;
}


void gpu_write64(
    uintptr_t offset,
    uint64_t value)
{
    gpu_device_t *gpu =
        gpu_get_primary_device();

    if (!gpu ||
        gpu->mmio_base == 0)
        return;


    volatile uint64_t *reg =
        (volatile uint64_t *)
        (gpu->mmio_base + offset);


    *reg = value;
}


/* ========================================================= */
/* Mode setting                                               */
/* ========================================================= */

bool gpu_set_mode(
    uint32_t width,
    uint32_t height,
    uint32_t bpp)
{
    (void)width;
    (void)height;
    (void)bpp;
    debug_write("gpu: mode changes require an initialized device backend\n");
    return false;
}


/* ========================================================= */
/* Framebuffer                                                 */
/* ========================================================= */

uint32_t *gpu_get_framebuffer(void)
{
    gpu_device_t *gpu =
        gpu_get_primary_device();


    if (!gpu)
        return NULL;


    if (!gpu->lfb_base)
        return NULL;


    return (uint32_t *)
        gpu->lfb_base;
}


/* ========================================================= */
/* Primary GPU                                                 */
/* ========================================================= */

gpu_device_t *
gpu_get_primary_device(void)
{
    if (primary_gpu_index < 0)
        return NULL;


    if (primary_gpu_index >= gpu_count)
        return NULL;


    return &gpu_devices[
        primary_gpu_index
    ];
}


/* ========================================================= */
/* Backbuffer                                                  */
/* ========================================================= */

void gpu_set_backbuffer(
    void *backbuffer_addr)
{
    backbuffer =
        (uint32_t *)backbuffer_addr;
}


/* ========================================================= */
/* Buffer swap                                                 */
/* ========================================================= */

void gpu_swap_buffers(void)
{
    gpu_device_t *gpu =
        gpu_get_primary_device();


    if (!gpu ||
        !backbuffer)
        return;


    uint32_t *frontbuffer =
        gpu_get_framebuffer();


    if (!frontbuffer)
        return;


    uint32_t width =
        gpu->current_mode.width;

    uint32_t height =
        gpu->current_mode.height;

    uint32_t bpp =
        gpu->current_mode.bpp;

    uint32_t pitch =
        gpu->current_mode.pitch;


    if (width == 0 ||
        height == 0 ||
        bpp != 32)
        return;


    /*
     * Backbuffer'ın sıkı packed olduğunu varsayıyoruz:
     *
     * backbuffer:
     *     width * 4
     *
     * Frontbuffer ise pitch kullanabilir.
     */
    uint32_t backbuffer_pitch =
        width * sizeof(uint32_t);


    for (uint32_t y = 0;
         y < height;
         ++y)
    {
        uint8_t *dst =
            (uint8_t *)frontbuffer +
            ((uint64_t)y * pitch);

        uint8_t *src =
            (uint8_t *)backbuffer +
            ((uint64_t)y *
             backbuffer_pitch);


        /*
         * 64-bit kopyalama.
         */
        uint32_t bytes =
            width * sizeof(uint32_t);

        uint32_t count64 =
            bytes / sizeof(uint64_t);


        uint64_t *src64 =
            (uint64_t *)src;

        uint64_t *dst64 =
            (uint64_t *)dst;


        for (uint32_t i = 0;
             i < count64;
             ++i)
        {
            dst64[i] =
                src64[i];
        }


        /*
         * Odd byte count ihtimaline karşı
         * kalan uint32.
         */
        if (bytes & 7)
        {
            uint32_t copied =
                count64 * sizeof(uint64_t);

            uint32_t remaining =
                bytes - copied;

            uint32_t *src32 =
                (uint32_t *)
                (src + copied);

            uint32_t *dst32 =
                (uint32_t *)
                (dst + copied);


            if (remaining >= sizeof(uint32_t))
                *dst32 = *src32;
        }
    }
}
