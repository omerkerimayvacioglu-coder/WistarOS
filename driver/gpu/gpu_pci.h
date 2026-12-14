#ifndef GPU_PCI_H
#define GPU_PCI_H

#include <stdint.h>
#include "../../include/pci.h"

/* Bilinen GPU Vendor ID'leri */
#define GPU_VENDOR_BOCHS    0x1234
#define GPU_VENDOR_VIRTIO   0x1AF4
#define GPU_VENDOR_VMWARE   0x15AD
#define GPU_VENDOR_INTEL    0x8086
#define GPU_VENDOR_NVIDIA   0x10DE
#define GPU_VENDOR_AMD      0x1002

/* GPU Mimarileri / Tipleri */
enum gpu_type {
    GPU_TYPE_UNKNOWN = 0,
    GPU_TYPE_BGA,               /* Bochs/QEMU BGA */
    GPU_TYPE_VIRTIO_GPU,        /* QEMU VirtIO 2D/3D GPU */
    GPU_TYPE_VMWARE_SVGA,       /* VMware SVGA II */
    GPU_TYPE_INTEL_HD,          /* Intel HD / UHD / Iris Graphics */
    GPU_TYPE_GENERIC_VGA        /* Standart VGA Uyumlu Cihaz */
};

/* GPU PCI Bilgi Yapısı */
struct gpu_pci_info {
    struct pci_device pci_dev;  /* PCI Cihaz Yapısı */
    enum gpu_type type;         /* Tespit Etilen GPU Tipi */
    uint64_t lfb_phys;          /* Set only by a device-specific backend */
    uint64_t lfb_size;
    uint64_t mmio_phys;         /* Set only by a device-specific backend */
    uint64_t mmio_size;
    uint32_t bar_sizes[6];      /* Reserved; discovery does not probe BARs */
    const char *vendor_name;    /* Üretici Adı */
    const char *device_name;    /* Sürücü/Cihaz Tipi Adı */
};

/* Fonksiyon Prototipleri */
uint8_t gpu_pci_find_primary(struct gpu_pci_info *gpu);
void gpu_pci_print_info(const struct gpu_pci_info *gpu);
const char* gpu_vendor_to_string(uint16_t vendor_id);
const char* gpu_type_to_string(enum gpu_type type);

#endif // GPU_PCI_H
