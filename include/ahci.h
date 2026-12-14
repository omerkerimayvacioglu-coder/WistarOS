#ifndef AHCI_H
#define AHCI_H

#include <stdint.h>
#include "../include/pci.h"

/*
 * WistarOS AHCI SATA Driver
 * AHCI (Advanced Host Controller Interface) SATA controller driver
 */

/* AHCI HBA register offsets */
#define HBA_CAP      0x00  /* Host Capabilities */
#define HBA_GHC      0x04  /* Global Host Control */
#define HBA_IS       0x08  /* Interrupt Status */
#define HBA_PI       0x0C  /* Ports Implemented */
#define HBA_VS       0x10  /* Version */
#define HBA_CCC_CTL  0x14  /* Command Completion Coalescing Control */
#define HBA_CCC_PORTS 0x18 /* Command Completion Coalescing Ports */
#define HBA_EM_LOC   0x1C  /* Enclosure Management Location */
#define HBA_EM_CTL   0x20  /* Enclosure Management Control */
#define HBA_CAP2     0x24  /* Host Capabilities Extended */
#define HBA_BOHC     0x28  /* BIOS/OS Handoff Control and Status */

/* HBA GHC bitleri */
#define HBA_GHC_HR   0x01  /* HBA Reset */
#define HBA_GHC_IE   0x02  /* Interrupt Enable */
#define HBA_GHC_AE   0x80000000  /* AHCI Enable */

/* HBA CAP bitleri */
#define HBA_CAP_NP   0x1F  /* Number of Ports */
#define HBA_CAP_S64A 0x80000000  /* Supports 64-bit Addressing */

/* Port register offsets (base + 0x100 * port_num) */
#define HBA_Px_CLB   0x00  /* Command List Base Address */
#define HBA_Px_CLBU  0x04  /* Command List Base Address Upper */
#define HBA_Px_FB    0x08  /* FIS Base Address */
#define HBA_PxFBU    0x0C  /* FIS Base Address Upper */
#define HBA_Px_IS    0x10  /* Interrupt Status */
#define HBA_Px_IE    0x14  /* Interrupt Enable */
#define HBA_Px_CMD   0x18  /* Command and Status */
#define HBA_Px_TFD   0x20  /* Task File Data */
#define HBA_Px_SIG   0x24  /* Signature */
#define HBA_Px_SSTS  0x28  /* SATA Status */
#define HBA_Px_SCTL  0x2C  /* SATA Control */
#define HBA_Px_SERR  0x30  /* SATA Error */
#define HBA_Px_SACT  0x34  /* SATA Active */
#define HBA_Px_CI    0x38  /* Command Issue */
#define HBA_Px_SNTF  0x3C  /* SATA Notification */
#define HBA_Px_FBS   0x40  /* FIS-Based Switching Control */
#define HBA_Px_DEVSLP 0x44 /* Device Sleep */

/* PxCMD bitleri */
#define HBA_PxCMD_ST 0x0001  /* Start */
#define HBA_PxCMD_SUD 0x0002  /* Spin Up Device */
#define HBA_PxCMD_POD 0x0004  /* Power On Device */
#define HBA_PxCMD_CLO 0x0008  /* Command List Override */
#define HBA_PxCMD_FRE 0x0010  /* FIS Receive Enable */
#define HBA_PxCMD_CR 0x8000  /* Command Running */
#define HBA_PxCMD_FR 0x4000  /* FIS Receive Running */
#define HBA_PxCMP_CC 0x0001  /* Cold Presence Detect */
#define HBA_PxCMP_ES 0x0002  /* External SATA */
#define HBA_PxCMP_HPCP 0x0004  /* Hot Plug Capable */
#define HBA_PxCMP_MPSP 0x0008  /* Mechanical Presence Switch Attached */
#define HBA_PxCMP_PME 0x0010  /* Port Multiplier Attached */
#define HBA_PxCMP_FBSCP 0x0020  /* FIS-Based Switching Capable Port */
#define HBA_PxCMP_AP 0x0040  /* Automatic Partial to Slumber transitions */
#define HBA_PxCMP_ALPE 0x0080  /* Aggressive Link Power Management Enable */
#define HBA_PxCMP_ASP 0x0100  /* Aggressive Slumber to Partial */
#define HBA_PxCMP_ICC 0xF0000  /* Interface Communication Control */

/* PxTFD bitleri */
#define HBA_PxTFD_STS 0xFF    /* Status */
#define HBA_PxTFD_ERR 0xFF00  /* Error */
#define HBA_PxTFD_BSY 0x80    /* Busy */
#define HBA_PxTFD_DRQ 0x08    /* Data Request */
#define HBA_PxTFD_ERR_BIT 0x01 /* Error bit */

/* SATA Signature değerleri */
#define SATA_SIG_ATAPI 0xEB140101
#define SATA_SIG_DISK  0x00000101
#define SATA_SIG_PM    0x96690101
#define SATA_SIG_SEMB  0xC33C0101

/* FIS tipleri */
#define FIS_TYPE_REG_H2D 0x27  /* Register FIS - host to device */
#define FIS_TYPE_REG_D2H 0x34  /* Register FIS - device to host */
#define FIS_TYPE_DMA_ACT 0x39  /* DMA Activate FIS - device to host */
#define FIS_TYPE_DMA_SETUP 0x41 /* DMA Setup FIS - device to host */
#define FIS_TYPE_DATA 0x46     /* Data FIS - device to host */
#define FIS_TYPE_BIST 0x58     /* BIST Activate FIS - device to host */
#define FIS_TYPE_PIO_SETUP 0x5F /* PIO Setup FIS - device to host */
#define FIS_TYPE_DEV_BITS 0xA1 /* Set Device Bits FIS - device to host */

/* Command header flags */
#define CMDHDR_CFL (0x1F)  /* Command FIS Length */
#define CMDHDR_A (1 << 5)   /* ATAPI */
#define CMDHDR_W (1 << 6)   /* Write */
#define CMDHDR_P (1 << 7)   /* Prefetchable */
#define CMDHDR_R (1 << 8)   /* Reset */
#define CMDHDR_B (1 << 9)   /* BIST */
#define CMDHDR_C (1 << 10)  /* Clear Busy upon R_OK */
#define CMDHDR_PMP (0xF << 12) /* Port Multiplier Port */
#define CMDHDR_PRDTL (0xFFFF << 16) /* Physical Region Descriptor Table Length */

/* Command FIS */
struct fis_reg_h2d {
    uint8_t fis_type;    /* 0x27 */
    uint8_t pmport:4;    /* Port Multiplier */
    uint8_t rsvd0:3;     /* Reserved */
    uint8_t c:1;         /* 1: Command, 0: Control */
    uint8_t command;     /* Command register */
    uint8_t feature_low; /* Features 7:0 */

    uint8_t lba0;        /* LBA 7:0 */
    uint8_t lba1;        /* LBA 15:8 */
    uint8_t lba2;        /* LBA 23:16 */
    uint8_t device;      /* Device register (0x40 for LBA) */

    uint8_t lba3;        /* LBA 31:24 */
    uint8_t lba4;        /* LBA 39:32 */
    uint8_t lba5;        /* LBA 47:40 */
    uint8_t feature_high;/* Features 15:8 */

    uint8_t count_low;   /* Count 7:0 */
    uint8_t count_high;  /* Count 15:8 */
    uint8_t icc;         /* Isochronous Command Completion */
    uint8_t control;     /* Control register */

    uint8_t reserved[4];
} __attribute__((packed));

/* Command Header (32 bytes = 8 DW) */
struct hba_cmd_header {
    /* DW 0 */
    uint8_t cfl:5;       /* Command FIS Length (in DWords, 2-16) */
    uint8_t a:1;         /* ATAPI */
    uint8_t w:1;         /* Write (1 = Host to Dev, 0 = Dev to Host) */
    uint8_t p:1;         /* Prefetchable */
    uint8_t r:1;         /* Reset */
    uint8_t b:1;         /* BIST */
    uint8_t c:1;         /* Clear Busy upon R_OK */
    uint8_t rsvd0:1;
    uint8_t pmp:4;       /* Port Multiplier Port */
    uint16_t prdtl;      /* Physical Region Descriptor Table Length */

    /* DW 1 */
    volatile uint32_t prdbc; /* Physical Region Descriptor Byte Count */

    /* DW 2, 3 */
    uint32_t ctba;       /* Command Table Base Address (lower 32) */
    uint32_t ctbau;      /* Command Table Base Address Upper */

    /* DW 4-7 */
    uint32_t reserved[4];
} __attribute__((packed));

/* Physical Region Descriptor (16 bytes = 4 DW) */
struct hba_prdt {
    uint32_t dba;        /* Data Base Address */
    uint32_t dbau;       /* Data Base Address Upper 64-bit */
    uint32_t rsvd;
    uint32_t dbc;        /* Byte Count: bit 0-21 (byte_count - 1), bit 31 (IOC) */
} __attribute__((packed));

/* Command Table */
struct hba_cmd_table {
    uint8_t cfis[64];    /* Command FIS */
    uint8_t acmd[16];    /* ATAPI Command (12 or 16 bytes) */
    uint8_t reserved[48];
    struct hba_prdt prdt[1]; /* Physical Region Descriptor Table */
} __attribute__((packed));

/* HBA Port structure (128 bytes = 0x80 bytes per port) */
struct hba_port {
    uint32_t clb;        /* 0x00 Command List Base Address */
    uint32_t clbu;       /* 0x04 Command List Base Address Upper */
    uint32_t fb;         /* 0x08 FIS Base Address */
    uint32_t fbu;        /* 0x0C FIS Base Address Upper */
    uint32_t is;         /* 0x10 Interrupt Status */
    uint32_t ie;         /* 0x14 Interrupt Enable */
    uint32_t cmd;        /* 0x18 Command and Status */
    uint32_t rsvd0;      /* 0x1C Reserved */
    uint32_t tfd;        /* 0x20 Task File Data */
    uint32_t sig;        /* 0x24 Signature */
    uint32_t ssts;       /* 0x28 SATA Status */
    uint32_t sctl;       /* 0x2C SATA Control */
    uint32_t serr;       /* 0x30 SATA Error */
    uint32_t sact;       /* 0x34 SATA Active */
    uint32_t ci;         /* 0x38 Command Issue */
    uint32_t sntf;       /* 0x3C SATA Notification */
    uint32_t fbs;        /* 0x40 FIS-Based Switching Control */
    uint32_t devslp;     /* 0x44 Device Sleep */
    uint32_t rsvd1[10];  /* 0x48-0x6F Reserved (40 bytes = 10 DW) */
    uint32_t vendor[4];  /* 0x70-0x7F Vendor Specific (16 bytes = 4 DW) */
} __attribute__((packed));

/* HBA Memory structure (Generic Host Control: 0x00-0x100, then Ports: 0x100+) */
struct hba_mem {
    uint32_t cap;        /* 0x00 Host Capabilities */
    uint32_t ghc;        /* 0x04 Global Host Control */
    uint32_t is;         /* 0x08 Interrupt Status */
    uint32_t pi;         /* 0x0C Ports Implemented */
    uint32_t vs;         /* 0x10 Version */
    uint32_t ccc_ctl;    /* 0x14 Command Completion Coalescing Control */
    uint32_t ccc_pts;    /* 0x18 Command Completion Coalescing Ports */
    uint32_t em_loc;     /* 0x1C Enclosure Management Location */
    uint32_t em_ctl;     /* 0x20 Enclosure Management Control */
    uint32_t cap2;       /* 0x24 Host Capabilities Extended */
    uint32_t bohc;       /* 0x28 BIOS/OS Handoff Control and Status */
    uint8_t  rsvd[0x100 - 0x2C]; /* 0x2C - 0xFF Reserved (212 bytes) */
    struct hba_port ports[32];   /* 0x100+ Ports 0..31 */
} __attribute__((packed));

/* AHCI Device structure */
struct ahci_device {
    struct pci_device pci_dev;
    struct hba_mem *abar;  /* ABAR memory mapped base */
    uint8_t port_count;
    uint8_t active_port;
    uint8_t is_ssd;
    uint8_t flush_command;
    uint64_t sector_count;
    void *dma_buffer_phys;
    void *dma_buffer_virt;
};

/* AHCI functions */
uint8_t ahci_init(struct ahci_device *dev);
uint8_t ahci_find_controller(struct ahci_device *dev);
uint8_t ahci_port_init(struct hba_port *port);
uint8_t ahci_read(struct ahci_device *dev, uint64_t lba, uint16_t count, void *buffer);
uint8_t ahci_write(struct ahci_device *dev, uint64_t lba, uint16_t count, const void *buffer);
uint8_t ahci_flush_cache(struct ahci_device *dev);

#endif
