#ifndef PCI_H
#define PCI_H

#include <stdint.h>

/*
 * WistarOS PCI Driver
 * PCI enumeration ve config space erişimi için temel yapılar
 */

/* PCI Config Space adresleri */
#define PCI_CONFIG_ADDRESS  0xCF8
#define PCI_CONFIG_DATA     0xCFC

/* PCI Command register bitleri */
#define PCI_CMD_IO_SPACE    0x0001
#define PCI_CMD_MEMORY_SPACE 0x0002
#define PCI_CMD_BUS_MASTER  0x0004
#define PCI_CMD_SPECIAL_CYCLES 0x0008
#define PCI_CMD_MEM_WRITE_INVALIDATE 0x0010
#define PCI_CMD_VGA_PALETTE_SNOOP 0x0020
#define PCI_CMD_PARITY_ERROR_RESPONSE 0x0040
#define PCI_CMD_SERR_ENABLE 0x0100
#define PCI_CMD_FAST_BACK_TO_BACK 0x0200

/* PCI Device class codes */
#define PCI_CLASS_STORAGE    0x01
#define PCI_CLASS_NETWORK    0x02
#define PCI_CLASS_DISPLAY    0x03
#define PCI_CLASS_MULTIMEDIA 0x04
#define PCI_CLASS_SERIAL_BUS 0x0C

/* PCI Storage subclass codes */
#define PCI_STORAGE_SCSI     0x00
#define PCI_STORAGE_IDE      0x01
#define PCI_STORAGE_FLOPPY   0x02
#define PCI_STORAGE_IPI      0x03
#define PCI_STORAGE_RAID     0x04
#define PCI_STORAGE_ATA      0x05
#define PCI_STORAGE_SATA     0x06
#define PCI_STORAGE_SAS      0x07
#define PCI_STORAGE_NVME     0x08

/* PCI Device yapısı */
struct pci_device {
    uint16_t bus;
    uint8_t device;
    uint8_t function;
    uint16_t vendor_id;
    uint16_t device_id;
    uint8_t class_code;
    uint8_t subclass;
    uint8_t prog_if;
    uint8_t revision_id;
    uint32_t bar[6];  /* Base Address Registers */
    uint8_t irq;
};

/* PCI fonksiyonları */
uint32_t pci_config_read_uint32(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset);
uint16_t pci_config_read_uint16(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset);
uint8_t pci_config_read_uint8(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset);
void pci_config_write_uint32(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset, uint32_t value);
void pci_config_write_uint16(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset, uint16_t value);
void pci_config_write_uint8(uint8_t bus, uint8_t device, uint8_t function, uint8_t offset, uint8_t value);

/* PCI enumeration */
void pci_scan_bus(void);
uint8_t pci_get_device(struct pci_device *dev, uint8_t class_code, uint8_t subclass, uint8_t index);
uint8_t pci_get_device_by_id(struct pci_device *dev, uint16_t vendor_id,
                             uint16_t device_id, uint8_t index);
void pci_enable_bus_master(struct pci_device *dev);
void pci_enable_memory_space(struct pci_device *dev);
uint64_t pci_get_bar_size(struct pci_device *dev, uint8_t bar_index);

#endif
