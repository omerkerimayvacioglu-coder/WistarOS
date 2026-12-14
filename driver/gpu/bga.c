#include "bga.h"
#include "gpu_pci.h"
#include "../../include/io.h"
#include "../../include/debug.h"

#define VBE_DISPI_IOPORT_INDEX 0x01CE
#define VBE_DISPI_IOPORT_DATA  0x01CF

#define VBE_DISPI_INDEX_ID          0x0
#define VBE_DISPI_INDEX_XRES        0x1
#define VBE_DISPI_INDEX_YRES        0x2
#define VBE_DISPI_INDEX_BPP         0x3
#define VBE_DISPI_INDEX_ENABLE      0x4

#define VBE_DISPI_DISABLED          0x00
#define VBE_DISPI_ENABLED           0x01
#define VBE_DISPI_LFB_ENABLED       0x40

static struct wistar_display_driver bga_device;

static inline void bga_write_reg(uint16_t index, uint16_t data) {
    outw(VBE_DISPI_IOPORT_INDEX, index);
    outw(VBE_DISPI_IOPORT_DATA, data);
}

static inline uint16_t bga_read_reg(uint16_t index) {
    outw(VBE_DISPI_IOPORT_INDEX, index);
    return inw(VBE_DISPI_IOPORT_DATA);
}

static void bga_set_mode(uint16_t width, uint16_t height, uint16_t bpp) {
    bga_write_reg(VBE_DISPI_INDEX_ENABLE, VBE_DISPI_DISABLED);
    bga_write_reg(VBE_DISPI_INDEX_XRES, width);
    bga_write_reg(VBE_DISPI_INDEX_YRES, height);
    bga_write_reg(VBE_DISPI_INDEX_BPP, bpp);
    bga_write_reg(VBE_DISPI_INDEX_ENABLE, VBE_DISPI_ENABLED | VBE_DISPI_LFB_ENABLED);

    bga_device.width = width;
    bga_device.height = height;
    bga_device.bpp = bpp;
    bga_device.pitch = width * (bpp / 8);
}

/* WistarOS Driver Interface: Init */
static uint8_t bga_init_handler(void) {
    struct gpu_pci_info gpu_info;

    // GPU PCI Katmanından Birincil Ekran Kartını İstiyoruz
    if (!gpu_pci_find_primary(&gpu_info)) {
        debug_write("bga: System has no PCI Display controller!\n");
        return 0;
    }

    // Ekran kartı BGA veya BGA Uyumlu Generic VGA değilse dur
    if (gpu_info.type != GPU_TYPE_BGA && gpu_info.type != GPU_TYPE_GENERIC_VGA) {
        debug_write("bga: Found GPU is not BGA compatible (Type=");
        debug_write(gpu_type_to_string(gpu_info.type));
        debug_write(")\n");
        return 0;
    }

    // Fiziksel Framebuffer adresini PCI katmanından aktarıyoruz
    bga_device.framebuffer = (uint32_t*)(uintptr_t)gpu_info.lfb_phys;

    // Bochs/QEMU BGA ID Kontrolü
    uint16_t bga_id = bga_read_reg(VBE_DISPI_INDEX_ID);
    if (bga_id < 0xB0C0) {
        debug_write("bga: BGA registers not responding or invalid ID!\n");
        return 0;
    }

    // Varsayılan Çözünürlük: 1024x768 32-bit (ARGB)
    bga_set_mode(1024, 768, 32);

    debug_write("bga: BGA Driver initialized successfully!\n");
    return 1;
}

/* WistarOS Driver Interface: IOCTL */
static uint8_t bga_ioctl_handler(uint64_t request, void *arg) {
    if (!arg) return 0;

    switch (request) {
        case DISPLAY_IOCTL_SET_MODE: {
            struct display_mode_args *mode = (struct display_mode_args *)arg;
            bga_set_mode(mode->width, mode->height, mode->bpp);
            return 1;
        }
        case DISPLAY_IOCTL_GET_INFO: {
            struct display_info_args *info = (struct display_info_args *)arg;
            info->framebuffer = bga_device.framebuffer;
            info->width = bga_device.width;
            info->height = bga_device.height;
            info->bpp = bga_device.bpp;
            info->pitch = bga_device.pitch;
            return 1;
        }
        default:
            return 0;
    }
}

static void bga_deinit_handler(void) {
    bga_write_reg(VBE_DISPI_INDEX_ENABLE, VBE_DISPI_DISABLED);
}

/* Sürücüyü WistarOS Framework'üne Kaydetme */
uint8_t bga_driver_register(void) {
    bga_device.base.name = "Bochs/QEMU BGA Display Driver";
    bga_device.base.os_name = "WistarOS";
    bga_device.base.type = WISTAR_DRIVER_DISPLAY;
    bga_device.base.state = WISTAR_DRIVER_STATE_UNINITIALIZED;
    bga_device.base.version.major = 1;
    bga_device.base.version.minor = 1;
    bga_device.base.version.patch = 0;
    bga_device.base.version.build_info = "GPU-PCI Integration";
    bga_device.base.irq = 0;
    bga_device.base.vendor_id = GPU_VENDOR_BOCHS;
    bga_device.base.device_id = 0x1111;

    bga_device.base.init = bga_init_handler;
    bga_device.base.deinit = bga_deinit_handler;
    bga_device.base.irq_handler = 0;
    bga_device.base.ioctl = bga_ioctl_handler;

    return driver_register(&bga_device.base);
}
