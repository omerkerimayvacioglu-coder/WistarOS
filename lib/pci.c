#include "../include/pci.h"
#include "../include/io.h"
#include "../include/debug.h"

#define PCI_MAX_DEVICES 32

static struct pci_device pci_devices[PCI_MAX_DEVICES];
static uint8_t pci_device_count = 0;

static inline uint32_t pci_make_address(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset)
{
    return (1 << 31) | (bus << 16) | (device << 11) | (function << 8) | (offset & 0xFC);
}

uint32_t pci_config_read_uint32(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset)
{
    uint32_t address = pci_make_address(bus, device, function, offset);
    outl(PCI_CONFIG_ADDRESS, address);
    return inl(PCI_CONFIG_DATA);
}

uint16_t pci_config_read_uint16(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset)
{
    uint32_t address = pci_make_address(bus, device, function, offset);
    outl(PCI_CONFIG_ADDRESS, address);
    return inw(PCI_CONFIG_DATA + (offset & 0x02));
}

uint8_t pci_config_read_uint8(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset)
{
    uint32_t address = pci_make_address(bus, device, function, offset);
    outl(PCI_CONFIG_ADDRESS, address);
    return inb(PCI_CONFIG_DATA + (offset & 0x03));
}

void pci_config_write_uint32(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset, uint32_t value)
{
    uint32_t address = pci_make_address(bus, device, function, offset);
    outl(PCI_CONFIG_ADDRESS, address);
    outl(PCI_CONFIG_DATA, value);
}

void pci_config_write_uint16(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset, uint16_t value)
{
    uint32_t address = pci_make_address(bus, device, function, offset);
    outl(PCI_CONFIG_ADDRESS, address);
    outw(PCI_CONFIG_DATA + (offset & 0x02), value);
}

void pci_config_write_uint8(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset, uint8_t value)
{
    uint32_t address = pci_make_address(bus, device, function, offset);
    outl(PCI_CONFIG_ADDRESS, address);
    outb(PCI_CONFIG_DATA + (offset & 0x03), value);
}

static uint8_t pci_read_device(uint8_t bus, uint8_t device, uint8_t function, struct pci_device *dev)
{
    uint32_t vendor_device = pci_config_read_uint32(bus, device, function, 0x00);
    uint16_t vendor_id = vendor_device & 0xFFFF;
    uint16_t device_id = (vendor_device >> 16) & 0xFFFF;

    if (vendor_id == 0xFFFF || vendor_id == 0x0000) {
        /* Device yok */
        return 0;
    }
    
    dev->bus = bus;
    dev->device = device;
    dev->function = function;
    dev->vendor_id = vendor_id;
    dev->device_id = device_id;
    
    uint32_t class_rev = pci_config_read_uint32(bus, device, function, 0x08);
    dev->class_code = (class_rev >> 24) & 0xFF;
    dev->subclass = (class_rev >> 16) & 0xFF;
    dev->prog_if = (class_rev >> 8) & 0xFF;
    dev->revision_id = class_rev & 0xFF;
    
    /* BAR'ları oku */
    for (int i = 0; i < 6; i++) {
        dev->bar[i] = pci_config_read_uint32(bus, device, function, 0x10 + (i * 4));
    }
    
    /* IRQ'yi oku (offset 0x3C, bit 0-7) */
    uint8_t irq_line = pci_config_read_uint8(bus, device, function, 0x3C);
    dev->irq = irq_line;
    return 1;
}

void pci_scan_bus(void)
{
    debug_write("pci: scanning PCI bus...\n");
    pci_device_count = 0;
    
    for (uint16_t bus = 0; bus < 256; bus++) {
        for (uint8_t device = 0; device < 32; device++) {
            uint8_t header_type = pci_config_read_uint8(bus, device, 0, 0x0E);
            uint8_t max_function = (header_type & 0x80) ? 8 : 1;

            for (uint8_t function = 0; function < max_function; function++) {
                if (pci_device_count >= PCI_MAX_DEVICES) {
                    debug_write("pci: max devices reached\n");
                    return;
                }
                
                struct pci_device *dev = &pci_devices[pci_device_count];
                if (pci_read_device(bus, device, function, dev)) {
                    debug_write("pci: found device ");
                    debug_write_hex8(bus);
                    debug_write(":");
                    debug_write_hex8(device);
                    debug_write(".");
                    debug_write_hex8(function);
                    debug_write(" vendor=0x");
                    debug_write_hex16(dev->vendor_id);
                    debug_write(" device=0x");
                    debug_write_hex16(dev->device_id);
                    debug_write(" class=0x");
                    debug_write_hex8(dev->class_code);
                    debug_write(" subclass=0x");
                    debug_write_hex8(dev->subclass);
                    debug_write("\n");
                    pci_device_count++;
                }
            }
        }
    }
    
    debug_write("pci: scan complete, found ");
    debug_write_hex8(pci_device_count);
    debug_write(" devices\n");
}

uint8_t pci_get_device(struct pci_device *dev, uint8_t class_code, uint8_t subclass, uint8_t index)
{
    uint8_t found = 0;
    
    for (uint8_t i = 0; i < pci_device_count; i++) {
        if (pci_devices[i].class_code == class_code && pci_devices[i].subclass == subclass) {
            if (found == index) {
                *dev = pci_devices[i];
                return 1;
            }
            found++;
        }
    }
    
    return 0;
}

uint8_t pci_get_device_by_id(struct pci_device *dev, uint16_t vendor_id,
                             uint16_t device_id, uint8_t index)
{
    if (!dev) return 0;

    uint8_t found = 0;
    for (uint8_t i = 0; i < pci_device_count; ++i) {
        if (pci_devices[i].vendor_id != vendor_id ||
            pci_devices[i].device_id != device_id)
            continue;
        if (found++ == index) {
            *dev = pci_devices[i];
            return 1;
        }
    }
    return 0;
}

void pci_enable_bus_master(struct pci_device *dev)
{
    uint16_t command = pci_config_read_uint16(dev->bus, dev->device, dev->function, 0x04);
    command |= PCI_CMD_BUS_MASTER;
    pci_config_write_uint16(dev->bus, dev->device, dev->function, 0x04, command);
    
    debug_write("pci: enabled bus master for device ");
    debug_write_hex8(dev->bus);
    debug_write(":");
    debug_write_hex8(dev->device);
    debug_write("\n");
}

void pci_enable_memory_space(struct pci_device *dev)
{
    uint16_t command = pci_config_read_uint16(dev->bus, dev->device, dev->function, 0x04);
    command |= PCI_CMD_MEMORY_SPACE;
    pci_config_write_uint16(dev->bus, dev->device, dev->function, 0x04, command);
    
    debug_write("pci: enabled memory space for device ");
    debug_write_hex8(dev->bus);
    debug_write(":");
    debug_write_hex8(dev->device);
    debug_write("\n");
}

uint64_t pci_get_bar_size(struct pci_device *dev, uint8_t bar_index)
{
    if (!dev || bar_index >= 6) return 0;
    uint8_t offset = (uint8_t)(0x10 + bar_index * 4);
    uint32_t original_low = pci_config_read_uint32(
        dev->bus, dev->device, dev->function, offset);
    if (original_low == 0 || original_low == 0xFFFFFFFF || (original_low & 1))
        return 0;

    uint8_t memory_type = (original_low >> 1) & 0x3;
    uint8_t is_64_bit = memory_type == 0x2;
    if (memory_type != 0 && !is_64_bit) return 0;
    if (is_64_bit && bar_index == 5) return 0;

    uint32_t original_high = is_64_bit
        ? pci_config_read_uint32(dev->bus, dev->device, dev->function,
                                 (uint8_t)(offset + 4))
        : 0;
    uint16_t command = pci_config_read_uint16(
        dev->bus, dev->device, dev->function, 0x04);
    pci_config_write_uint16(dev->bus, dev->device, dev->function, 0x04,
                            (uint16_t)(command &
                                ~(PCI_CMD_MEMORY_SPACE | PCI_CMD_IO_SPACE)));
    pci_config_write_uint32(dev->bus, dev->device, dev->function, offset,
                            0xFFFFFFFF);
    if (is_64_bit)
        pci_config_write_uint32(dev->bus, dev->device, dev->function,
                                (uint8_t)(offset + 4), 0xFFFFFFFF);
    uint32_t mask_low = pci_config_read_uint32(
        dev->bus, dev->device, dev->function, offset);
    uint32_t mask_high = is_64_bit
        ? pci_config_read_uint32(dev->bus, dev->device, dev->function,
                                 (uint8_t)(offset + 4))
        : 0;
    if (is_64_bit)
        pci_config_write_uint32(dev->bus, dev->device, dev->function,
                                (uint8_t)(offset + 4), original_high);
    pci_config_write_uint32(dev->bus, dev->device, dev->function, offset,
                            original_low);
    pci_config_write_uint16(dev->bus, dev->device, dev->function, 0x04, command);

    if (is_64_bit) {
        uint64_t mask = ((uint64_t)mask_high << 32) | (mask_low & ~0xFULL);
        return mask ? (~mask + 1) : 0;
    }
    uint32_t mask = mask_low & ~0xFU;
    return mask ? (uint32_t)(~mask + 1U) : 0;
}
