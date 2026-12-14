#include "gpu_pci.h"
#include "../../include/debug.h"

#include <stdbool.h>

const char *gpu_vendor_to_string(uint16_t vendor_id)
{
    switch (vendor_id) {
        case GPU_VENDOR_BOCHS: return "QEMU/Bochs";
        case GPU_VENDOR_VIRTIO: return "VirtIO";
        case GPU_VENDOR_VMWARE: return "VMware";
        case GPU_VENDOR_INTEL: return "Intel Corporation";
        case GPU_VENDOR_NVIDIA: return "NVIDIA Corporation";
        case GPU_VENDOR_AMD: return "Advanced Micro Devices (AMD)";
        default: return "Unknown Vendor";
    }
}

const char *gpu_type_to_string(enum gpu_type type)
{
    switch (type) {
        case GPU_TYPE_BGA: return "Bochs Graphics Adapter (BGA)";
        case GPU_TYPE_VIRTIO_GPU: return "VirtIO GPU";
        case GPU_TYPE_VMWARE_SVGA: return "VMware SVGA II";
        case GPU_TYPE_INTEL_HD: return "Intel Integrated Graphics";
        case GPU_TYPE_GENERIC_VGA: return "Generic VGA Compatible Display";
        default: return "Unknown GPU";
    }
}

static enum gpu_type gpu_pci_detect_type(const struct pci_device *dev)
{
    if (!dev)
        return GPU_TYPE_UNKNOWN;

    if (dev->vendor_id == GPU_VENDOR_BOCHS && dev->device_id == 0x1111)
        return GPU_TYPE_BGA;
    if (dev->vendor_id == GPU_VENDOR_VIRTIO && dev->device_id == 0x1050)
        return GPU_TYPE_VIRTIO_GPU;
    if (dev->vendor_id == GPU_VENDOR_VMWARE && dev->device_id == 0x0405)
        return GPU_TYPE_VMWARE_SVGA;
    if (dev->vendor_id == GPU_VENDOR_INTEL)
        return GPU_TYPE_INTEL_HD;
    if (dev->class_code == PCI_CLASS_DISPLAY)
        return GPU_TYPE_GENERIC_VGA;
    return GPU_TYPE_UNKNOWN;
}

static bool find_known_display(struct pci_device *dev)
{
    /* Prefer the paravirtual GPU when present; 0x1050 is virtio-gpu. */
    if (pci_get_device_by_id(dev, GPU_VENDOR_VIRTIO, 0x1050, 0))
        return true;
    if (pci_get_device_by_id(dev, GPU_VENDOR_BOCHS, 0x1111, 0))
        return true;
    if (pci_get_device_by_id(dev, GPU_VENDOR_VMWARE, 0x0405, 0))
        return true;
    return false;
}

uint8_t gpu_pci_find_primary(struct gpu_pci_info *gpu)
{
    if (!gpu)
        return 0;

    *gpu = (struct gpu_pci_info){0};

    struct pci_device dev;
    bool found = find_known_display(&dev);
    if (!found)
        found = pci_get_device(&dev, PCI_CLASS_DISPLAY, 0x00, 0) != 0;
    if (!found)
        found = pci_get_device(&dev, PCI_CLASS_DISPLAY, 0x02, 0) != 0;
    if (!found)
        found = pci_get_device(&dev, PCI_CLASS_DISPLAY, 0x80, 0) != 0;
    if (!found) {
        debug_write("gpu_pci: no PCI display device found\n");
        return 0;
    }

    gpu->pci_dev = dev;
    gpu->type = gpu_pci_detect_type(&dev);
    gpu->vendor_name = gpu_vendor_to_string(dev.vendor_id);
    gpu->device_name = gpu_type_to_string(gpu->type);

    /* Keep discovery read-only: BAR layout/size belongs to a matching driver. */
    gpu_pci_print_info(gpu);
    return 1;
}

void gpu_pci_print_info(const struct gpu_pci_info *gpu)
{
    if (!gpu)
        return;

    debug_write("gpu_pci: display device found: ");
    debug_write(gpu->device_name ? gpu->device_name : "unknown");
    debug_write(" vendor=0x");
    debug_write_hex16(gpu->pci_dev.vendor_id);
    debug_write(" device=0x");
    debug_write_hex16(gpu->pci_dev.device_id);
    debug_write(" at ");
    debug_write_hex8((uint8_t)gpu->pci_dev.bus);
    debug_write(":");
    debug_write_hex8(gpu->pci_dev.device);
    debug_write(".");
    debug_write_hex8(gpu->pci_dev.function);
    debug_write("\n");
}
