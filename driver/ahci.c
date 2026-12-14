#include "ahci.h"
#include "../include/debug.h"
#include "../include/string.h"
#include "../memory/memory.h"
#include "../memory/hhdm.h"
#include <stdint.h>
#include <stddef.h>
#define AHCI_MAX_PORTS       32
#define AHCI_CMD_SLOT_COUNT  32
#define AHCI_TIMEOUT         100000000ULL

static int ahci_find_free_slot(struct hba_port *port);
static uint8_t ahci_wait_command(struct hba_port *port, uint32_t slot);
static uint8_t ahci_identify_device(struct ahci_device *dev);

/*
 * WistarOS AHCI SATA Driver
 *
 * Aşamalar:
 *  1. PCI üzerinden AHCI controller bul
 *  2. ABAR'ı HHDM üzerinden erişilebilir hale getir
 *  3. Portların SSTS/SIG değerlerini kontrol et
 *  4. SATA disk bulunan portu initialize et
 *  5. Command List / FIS / Command Table oluştur
 *  6. READ/WRITE DMA EXT ile disk erişimi
 */

/* --------------------------------------------------------- */
/* Utility                                                   */
/* --------------------------------------------------------- */

static uint8_t ahci_port_is_sata(struct hba_port *port)
{
    if (!port) {
        return 0;
    }

    uint32_t ssts = port->ssts;

    /*
     * SSTS:
     *
     * DET = bits 0..3
     * IPM = bits 8..11
     *
     * DET = 3 -> Device present and communication established
     * IPM = 1 -> Active state
     */
    uint8_t det = ssts & 0x0F;
    uint8_t ipm = (ssts >> 8) & 0x0F;

    if (det != 3) {
        return 0;
    }

    if (ipm != 1) {
        return 0;
    }

    return 1;
}


/* --------------------------------------------------------- */
/* Port Stop                                                 */
/* --------------------------------------------------------- */

static uint8_t ahci_port_stop(struct hba_port *port)
{
    if (!port) {
        return 0;
    }

    uint32_t cmd = port->cmd;

    /*
     * Stop command engine.
     */
    cmd &= ~HBA_PxCMD_ST;
    port->cmd = cmd;

    /*
     * Stop FIS receive.
     */
    cmd &= ~HBA_PxCMD_FRE;
    port->cmd = cmd;

    /*
     * Wait until command engine stops.
     */
    uint64_t timeout = 0;

    while (port->cmd & HBA_PxCMD_CR) {
        timeout++;

        if (timeout >= AHCI_TIMEOUT) {
            debug_write("ahci: timeout waiting for CR=0\n");
            return 0;
        }
    }

    /*
     * Wait until FIS receive stops.
     */
    timeout = 0;

    while (port->cmd & HBA_PxCMD_FR) {
        timeout++;

        if (timeout >= AHCI_TIMEOUT) {
            debug_write("ahci: timeout waiting for FR=0\n");
            return 0;
        }
    }

    return 1;
}


/* --------------------------------------------------------- */
/* Port Start                                                 */
/* --------------------------------------------------------- */

static uint8_t ahci_port_start(struct hba_port *port)
{
    if (!port) {
        return 0;
    }

    /*
     * Make sure command engine is stopped.
     */
    if (!ahci_port_stop(port)) {
        return 0;
    }

    /*
     * Start FIS receive.
     */
    uint32_t cmd = port->cmd;
    cmd |= HBA_PxCMD_FRE;
    port->cmd = cmd;

    /*
     * Start command engine.
     */
    cmd = port->cmd;
    cmd |= HBA_PxCMD_ST;
    port->cmd = cmd;

    return 1;
}


/* --------------------------------------------------------- */
/* Port Setup                                                  */
/* --------------------------------------------------------- */

static uint8_t ahci_port_setup(struct hba_port *port,
                               uint32_t port_num)
{
    if (!port) {
        return 0;
    }

    debug_write("ahci: setting up port ");
    debug_write_hex32(port_num);
    debug_write("\n");

    /*
     * -----------------------------------------------------
     * Command List
     *
     * AHCI command list = 32 command headers.
     *
     * One page is enough:
     * 32 * 32 = 1024 bytes
     * -----------------------------------------------------
     */

    void *cl_base = AllocPage();

    if (!cl_base) {
        debug_write("ahci: failed to allocate command list\n");
        return 0;
    }

    uint8_t *cl = (uint8_t *)phys_to_virt((uintptr_t)cl_base);

    for (uint32_t i = 0; i < 4096; i++) {
        cl[i] = 0;
    }

    /*
     * -----------------------------------------------------
     * FIS receive area
     * -----------------------------------------------------
     */

    void *fb_base = AllocPage();

    if (!fb_base) {
        debug_write("ahci: failed to allocate FIS area\n");
        return 0;
    }

    uint8_t *fb = (uint8_t *)phys_to_virt((uintptr_t)fb_base);

    for (uint32_t i = 0; i < 4096; i++) {
        fb[i] = 0;
    }

    /*
     * -----------------------------------------------------
     * Command Tables
     *
     * Each command slot gets its own command table.
     *
     * 32 tables * 4 KiB = 128 KiB
     *
     * We allocate one page for every slot.
     * -----------------------------------------------------
     */

    uint64_t cl_phys = (uint64_t)(uintptr_t)cl_base;
    uint64_t fb_phys = (uint64_t)(uintptr_t)fb_base;

    /*
     * Set command list address.
     */

    port->clb  = cl_phys & 0xFFFFFFFFULL;
    port->clbu = (cl_phys >> 32) & 0xFFFFFFFFULL;

    /*
     * Set FIS receive address.
     */

    port->fb  = fb_phys & 0xFFFFFFFFULL;
    port->fbu = (fb_phys >> 32) & 0xFFFFFFFFULL;

    /*
     * Command headers.
     */

    struct hba_cmd_header *headers =
        (struct hba_cmd_header *)phys_to_virt(cl_phys);

    if (!headers) {
        debug_write("ahci: failed to map command list\n");
        return 0;
    }

    /*
     * Allocate one command table for every slot.
     */

    for (uint32_t slot = 0;
         slot < AHCI_CMD_SLOT_COUNT;
         slot++)
    {
        void *ct_base = AllocPage();

        if (!ct_base) {
            debug_write("ahci: failed to allocate command table\n");
            return 0;
        }

        uint8_t *ct = (uint8_t *)phys_to_virt((uintptr_t)ct_base);

        for (uint32_t i = 0; i < 4096; i++) {
            ct[i] = 0;
        }

        uint64_t ct_phys = (uint64_t)(uintptr_t)ct_base;

        headers[slot].ctba =
            ct_phys & 0xFFFFFFFFULL;

        headers[slot].ctbau =
            (ct_phys >> 32) & 0xFFFFFFFFULL;

        /*
         * One PRDT entry for now.
         */
        headers[slot].prdtl = 1;
    }

    debug_write("ahci: port setup complete\n");

    return 1;
}


/* --------------------------------------------------------- */
/* Port Init                                                   */
/* --------------------------------------------------------- */

uint8_t ahci_port_init(struct hba_port *port)
{
    if (!port) {
        return 0;
    }

    /*
     * Stop port first.
     */
    if (!ahci_port_stop(port)) {
        return 0;
    }

    /*
     * Check SATA link.
     */

    uint32_t ssts = port->ssts;

    uint8_t det = ssts & 0x0F;
    uint8_t ipm = (ssts >> 8) & 0x0F;

    debug_write("ahci: port SSTS=0x");
    debug_write_hex32(ssts);
    debug_write(" DET=");
    debug_write_hex8(det);
    debug_write(" IPM=");
    debug_write_hex8(ipm);
    debug_write("\n");

    if (det != 3 || ipm != 1) {
        debug_write("ahci: SATA link not active\n");
        return 0;
    }

    /*
     * Power on.
     */

    uint32_t cmd = port->cmd;

    cmd |= HBA_PxCMD_SUD;
    cmd |= HBA_PxCMD_POD;

    port->cmd = cmd;

    /*
     * Start port.
     */

    return ahci_port_start(port);
}


/* --------------------------------------------------------- */
/* Find Controller                                             */
/* --------------------------------------------------------- */

uint8_t ahci_find_controller(struct ahci_device *dev)
{
    if (!dev) {
        return 0;
    }

    debug_write("ahci: searching for SATA controller...\n");

    struct pci_device pci_dev;

    if (!pci_get_device(
            &pci_dev,
            PCI_CLASS_STORAGE,
            PCI_STORAGE_SATA,
            0))
    {
        debug_write("ahci: SATA controller not found\n");
        return 0;
    }

    dev->pci_dev = pci_dev;

    debug_write("ahci: found SATA controller at ");

    debug_write_hex8(pci_dev.bus);
    debug_write(":");
    debug_write_hex8(pci_dev.device);
    debug_write(".");
    debug_write_hex8(pci_dev.function);

    debug_write(" vendor=0x");
    debug_write_hex16(pci_dev.vendor_id);

    debug_write(" device=0x");
    debug_write_hex16(pci_dev.device_id);

    debug_write("\n");

    /*
     * Enable PCI features required by AHCI.
     */

    pci_enable_bus_master(&dev->pci_dev);
    pci_enable_memory_space(&dev->pci_dev);

    /*
     * BAR5 = ABAR.
     */

    uint64_t abar_phys = pci_dev.bar[5];

    if ((abar_phys & 0x1) == 0) {
        abar_phys &= ~0xFULL;
    }

    if (abar_phys == 0) {
        debug_write("ahci: ABAR is zero\n");
        return 0;
    }

    debug_write("ahci: ABAR physical=0x");
    debug_write_hex64(abar_phys);
    debug_write("\n");

    /*
     * HHDM mapping.
     */

    dev->abar =
        (struct hba_mem *)phys_to_virt(abar_phys);

    if (!dev->abar) {
        debug_write("ahci: failed to map ABAR\n");
        return 0;
    }

    debug_write("ahci: ABAR virtual=0x");
    debug_write_hex64((uint64_t)dev->abar);
    debug_write("\n");

    return 1;
}


/* --------------------------------------------------------- */
/* AHCI Init                                                    */
/* --------------------------------------------------------- */

uint8_t ahci_init(struct ahci_device *dev)
{
    if (!dev) {
        return 0;
    }

    debug_write("ahci: initializing AHCI driver\n");

    /*
     * Find PCI controller.
     */

    if (!ahci_find_controller(dev)) {
        return 0;
    }

    struct hba_mem *abar = dev->abar;

    /*
     * Enable AHCI mode.
     */

    uint32_t ghc = abar->ghc;

    ghc |= HBA_GHC_AE;

    abar->ghc = ghc;

    debug_write("ahci: AHCI enabled\n");

    /*
     * Read controller capabilities.
     */

    uint32_t cap = abar->cap;

    dev->port_count =
        (cap & 0x1F) + 1;

    debug_write("ahci: port count=");
    debug_write_hex8(dev->port_count);
    debug_write("\n");

    /*
     * Ports implemented.
     */

    uint32_t pi = abar->pi;

    debug_write("ahci: ports implemented=0x");
    debug_write_hex32(pi);
    debug_write("\n");

    /*
     * Scan ports.
     */

    for (uint8_t i = 0;
         i < dev->port_count &&
         i < AHCI_MAX_PORTS;
         i++)
    {
        if (!(pi & (1U << i))) {
            continue;
        }

        struct hba_port *port =
            &abar->ports[i];

        uint32_t ssts = port->ssts;
        uint32_t sig  = port->sig;
        uint32_t cmd  = port->cmd;
        uint32_t tfd  = port->tfd;
        uint32_t serr = port->serr;

        /*
         * Detailed port debug.
         */

        debug_write("ahci: port ");
        debug_write_hex8(i);

        debug_write(" SSTS=0x");
        debug_write_hex32(ssts);

        debug_write(" SIG=0x");
        debug_write_hex32(sig);

        debug_write(" CMD=0x");
        debug_write_hex32(cmd);

        debug_write(" TFD=0x");
        debug_write_hex32(tfd);

        debug_write(" SERR=0x");
        debug_write_hex32(serr);

        debug_write("\n");

        uint8_t det =
            ssts & 0x0F;

        uint8_t ipm =
            (ssts >> 8) & 0x0F;

        debug_write("ahci: port ");
        debug_write_hex8(i);

        debug_write(" DET=");
        debug_write_hex8(det);

        debug_write(" IPM=");
        debug_write_hex8(ipm);

        debug_write("\n");

        /*
         * No device / inactive link.
         */

        if (det != 3 || ipm != 1) {
            debug_write("ahci: port ");
            debug_write_hex8(i);
            debug_write(" link inactive\n");
            continue;
        }

        /*
         * Device classification.
         */

        if (sig == SATA_SIG_DISK) {

            debug_write("ahci: port ");
            debug_write_hex8(i);
            debug_write(" = SATA DISK\n");

            dev->active_port = i;

            /*
             * Setup command structures.
             */

            if (!ahci_port_setup(port, i)) {
                debug_write(
                    "ahci: failed to setup port\n"
                );

                continue;
            }

            /*
             * Initialize/start port.
             */

            if (!ahci_port_init(port)) {
                debug_write(
                    "ahci: failed to initialize port\n"
                );

                continue;
            }

            if (!dev->dma_buffer_phys) {
                dev->dma_buffer_phys = AllocPage();
                if (!dev->dma_buffer_phys) {
                    debug_write("ahci: failed to allocate DMA buffer\n");
                    return 0;
                }
                dev->dma_buffer_virt = (void *)phys_to_virt((uintptr_t)dev->dma_buffer_phys);
                memset(dev->dma_buffer_virt, 0, 4096);
            }

            debug_write("ahci: active port=");
            debug_write_hex8(i);
            debug_write("\n");

            if (!ahci_identify_device(dev)) {
                debug_write("ahci: IDENTIFY failed or LBA48 capacity unavailable\n");
                return 0;
            }

            debug_write("ahci: sectors=");
            debug_write_hex64(dev->sector_count);
            debug_write("\n");

            return 1;
        }

        if (sig == SATA_SIG_ATAPI) {
            debug_write("ahci: port ");
            debug_write_hex8(i);
            debug_write(" = ATAPI\n");
        }
        else if (sig == SATA_SIG_SEMB) {
            debug_write("ahci: port ");
            debug_write_hex8(i);
            debug_write(" = SEMB\n");
        }
        else if (sig == SATA_SIG_PM) {
            debug_write("ahci: port ");
            debug_write_hex8(i);
            debug_write(" = PORT MULTIPLIER\n");
        }
        else {
            debug_write("ahci: port ");
            debug_write_hex8(i);
            debug_write(" = UNKNOWN DEVICE\n");
        }
    }

    debug_write("ahci: no SATA disk found\n");

    return 0;
}


/* --------------------------------------------------------- */
/* Find Free Command Slot                                      */
/* --------------------------------------------------------- */

static int ahci_find_free_slot(struct hba_port *port)
{
    uint32_t slots =
        port->sact | port->ci;

    for (int i = 0;
         i < AHCI_CMD_SLOT_COUNT;
         i++)
    {
        if (!(slots & (1U << i))) {
            return i;
        }
    }

    return -1;
}


/* --------------------------------------------------------- */
/* Wait Command                                                */
/* --------------------------------------------------------- */

static uint8_t ahci_wait_command(struct hba_port *port,
                                 uint32_t slot)
{
    uint64_t timeout = 0;

    while (port->ci & (1U << slot)) {

        timeout++;

        if (timeout >= AHCI_TIMEOUT) {
            debug_write(
                "ahci: command timeout\n"
            );

            /*
             * Dump important state.
             */

            debug_write("ahci: TFD=0x");
            debug_write_hex32(port->tfd);

            debug_write(" IS=0x");
            debug_write_hex32(port->is);

            debug_write(" SERR=0x");
            debug_write_hex32(port->serr);

            debug_write("\n");

            return 0;
        }
    }

    /*
     * Check task-file errors.
     *
     * TFES = bit 30.
     */

    if (port->is & (1U << 30)) {

        debug_write(
            "ahci: task file error\n"
        );

        debug_write("ahci: TFD=0x");
        debug_write_hex32(port->tfd);

        debug_write(" IS=0x");
        debug_write_hex32(port->is);

        debug_write("\n");

        /*
         * Clear interrupt/error status.
         */

        port->is = port->is;

        return 0;
    }

    return 1;
}

/* Read ATA IDENTIFY data so storage can enforce the device's real capacity. */
static uint8_t ahci_identify_device(struct ahci_device *dev)
{
    if (!dev || !dev->abar || !dev->dma_buffer_phys || !dev->dma_buffer_virt)
        return 0;

    struct hba_port *port = &dev->abar->ports[dev->active_port];
    int slot = ahci_find_free_slot(port);
    if (slot < 0) return 0;

    uint64_t clb_addr = port->clb | ((uint64_t)port->clbu << 32);
    struct hba_cmd_header *headers = (struct hba_cmd_header *)phys_to_virt(clb_addr);
    struct hba_cmd_header *header = &headers[slot];
    uint64_t ctba_addr = header->ctba | ((uint64_t)header->ctbau << 32);
    struct hba_cmd_table *table = (struct hba_cmd_table *)phys_to_virt(ctba_addr);
    memset(table, 0, sizeof(*table));
    memset(dev->dma_buffer_virt, 0, 512);

    struct fis_reg_h2d *fis = (struct fis_reg_h2d *)table->cfis;
    fis->fis_type = FIS_TYPE_REG_H2D;
    fis->c = 1;
    fis->command = 0xEC; /* IDENTIFY DEVICE */

    uint64_t buffer_phys = (uint64_t)(uintptr_t)dev->dma_buffer_phys;
    table->prdt[0].dba = (uint32_t)buffer_phys;
    table->prdt[0].dbau = (uint32_t)(buffer_phys >> 32);
    table->prdt[0].dbc = 511;

    header->cfl = 5;
    header->w = 0;
    header->prdtl = 1;
    header->prdbc = 0;
    port->is = port->is;
    port->serr = port->serr;
    port->ci = (1U << slot);
    if (!ahci_wait_command(port, (uint32_t)slot)) return 0;

    const uint16_t *identify = (const uint16_t *)dev->dma_buffer_virt;
    /* READ/WRITE DMA EXT require a drive that advertises 48-bit LBA. */
    if ((identify[83] & 0xC000) != 0x4000 ||
        (identify[83] & (1U << 10)) == 0) return 0;

    uint64_t sectors = (uint64_t)identify[100] |
        ((uint64_t)identify[101] << 16) |
        ((uint64_t)identify[102] << 32) |
        ((uint64_t)identify[103] << 48);
    if (sectors == 0 || sectors > (1ULL << 48)) return 0;
    dev->sector_count = sectors;
    if (identify[83] & (1U << 13)) dev->flush_command = 0xEA;
    else if (identify[82] & (1U << 12)) dev->flush_command = 0xE7;
    else dev->flush_command = 0;
    return 1;
}

uint8_t ahci_flush_cache(struct ahci_device *dev)
{
    if (!dev || !dev->abar || dev->sector_count == 0) return 0;
    if (dev->flush_command == 0) return 1;

    struct hba_port *port = &dev->abar->ports[dev->active_port];
    int slot = ahci_find_free_slot(port);
    if (slot < 0) return 0;

    uint64_t clb_addr = port->clb | ((uint64_t)port->clbu << 32);
    struct hba_cmd_header *headers = (struct hba_cmd_header *)phys_to_virt(clb_addr);
    struct hba_cmd_header *header = &headers[slot];
    uint64_t ctba_addr = header->ctba | ((uint64_t)header->ctbau << 32);
    struct hba_cmd_table *table = (struct hba_cmd_table *)phys_to_virt(ctba_addr);
    memset(table, 0, sizeof(*table));

    struct fis_reg_h2d *fis = (struct fis_reg_h2d *)table->cfis;
    fis->fis_type = FIS_TYPE_REG_H2D;
    fis->c = 1;
    fis->command = dev->flush_command;
    header->cfl = 5;
    header->w = 0;
    header->prdtl = 0;
    header->prdbc = 0;

    port->is = port->is;
    port->serr = port->serr;
    port->ci = (1U << slot);
    return ahci_wait_command(port, (uint32_t)slot);
}


/* --------------------------------------------------------- */
/* READ                                                        */
/* --------------------------------------------------------- */

uint8_t ahci_read(struct ahci_device *dev,
                  uint64_t lba,
                  uint16_t count,
                  void *buffer)
{
    if (!dev ||
        !dev->abar ||
        !buffer ||
        count == 0 || count > 8 || dev->sector_count == 0 ||
        lba >= dev->sector_count || count > dev->sector_count - lba)
    {
        return 0;
    }

    if (!dev->dma_buffer_phys || !dev->dma_buffer_virt) {
        dev->dma_buffer_phys = AllocPage();
        if (!dev->dma_buffer_phys) {
            return 0;
        }
        dev->dma_buffer_virt = (void *)phys_to_virt((uintptr_t)dev->dma_buffer_phys);
    }

    struct hba_port *port =
        &dev->abar->ports[dev->active_port];

    int slot =
        ahci_find_free_slot(port);

    if (slot < 0) {
        debug_write(
            "ahci: no free command slots\n"
        );

        return 0;
    }

    /*
     * Command List.
     */

    uint64_t clb_addr =
        port->clb |
        ((uint64_t)port->clbu << 32);

    struct hba_cmd_header *headers =
        (struct hba_cmd_header *)phys_to_virt(clb_addr);

    struct hba_cmd_header *header =
        &headers[slot];

    /*
     * Command table.
     */

    uint64_t ctba_addr =
        header->ctba |
        ((uint64_t)header->ctbau << 32);

    struct hba_cmd_table *table =
        (struct hba_cmd_table *)phys_to_virt(ctba_addr);

    /*
     * Clear command table.
     */

    uint8_t *raw =
        (uint8_t *)table;

    for (uint32_t i = 0;
         i < sizeof(struct hba_cmd_table);
         i++)
    {
        raw[i] = 0;
    }

    /*
     * Setup FIS (Host to Device Register FIS).
     */

    struct fis_reg_h2d *fis =
        (struct fis_reg_h2d *)table->cfis;

    fis->fis_type =
        FIS_TYPE_REG_H2D;

    fis->c = 1;

    /*
     * READ DMA EXT
     */
    fis->command = 0x25;

    /*
     * LBA.
     */

    fis->lba0 = lba & 0xFF;
    fis->lba1 = (lba >> 8) & 0xFF;
    fis->lba2 = (lba >> 16) & 0xFF;
    fis->lba3 = (lba >> 24) & 0xFF;
    fis->lba4 = (lba >> 32) & 0xFF;
    fis->lba5 = (lba >> 40) & 0xFF;

    fis->device = 0x40; /* LBA mode */

    /*
     * Sector count.
     */

    fis->count_low =
        count & 0xFF;

    fis->count_high =
        (count >> 8) & 0xFF;

    /*
     * PRDT: Use DMA bounce buffer.
     */

    uint64_t buffer_phys = (uint64_t)(uintptr_t)dev->dma_buffer_phys;

    struct hba_prdt *prdt =
        &table->prdt[0];

    prdt->dba =
        buffer_phys & 0xFFFFFFFFULL;

    prdt->dbau =
        (buffer_phys >> 32) & 0xFFFFFFFFULL;

    prdt->dbc =
        ((uint32_t)count * 512) - 1;

    prdt->rsvd = 0;

    /*
     * Command header.
     */

    header->cfl = 5; /* 5 DWords = 20 bytes FIS */
    header->w = 0;   /* Read */
    header->prdtl = 1;
    header->prdbc = 0;

    /* Clear pending interrupts/errors */
    port->is = port->is;
    port->serr = port->serr;

    /*
     * Issue command.
     */

    port->ci =
        (1U << slot);

    /*
     * Wait.
     */

    if (!ahci_wait_command(
            port,
            slot))
    {
        return 0;
    }

    /* Copy received data to caller's buffer */
    memcpy(buffer, dev->dma_buffer_virt, (size_t)count * 512);

    return 1;
}


/* --------------------------------------------------------- */
/* WRITE                                                       */
/* --------------------------------------------------------- */

uint8_t ahci_write(struct ahci_device *dev,
                   uint64_t lba,
                   uint16_t count,
                   const void *buffer)
{
    if (!dev ||
        !dev->abar ||
        !buffer ||
        count == 0 || count > 8 || dev->sector_count == 0 ||
        lba >= dev->sector_count || count > dev->sector_count - lba)
    {
        return 0;
    }

    if (!dev->dma_buffer_phys || !dev->dma_buffer_virt) {
        dev->dma_buffer_phys = AllocPage();
        if (!dev->dma_buffer_phys) {
            return 0;
        }
        dev->dma_buffer_virt = (void *)phys_to_virt((uintptr_t)dev->dma_buffer_phys);
    }

    struct hba_port *port =
        &dev->abar->ports[dev->active_port];

    int slot =
        ahci_find_free_slot(port);

    if (slot < 0) {
        debug_write(
            "ahci: no free command slots\n"
        );

        return 0;
    }

    /* Copy caller's data to DMA bounce buffer */
    memcpy(dev->dma_buffer_virt, buffer, (size_t)count * 512);

    /*
     * Command List.
     */

    uint64_t clb_addr =
        port->clb |
        ((uint64_t)port->clbu << 32);

    struct hba_cmd_header *headers =
        (struct hba_cmd_header *)phys_to_virt(clb_addr);

    struct hba_cmd_header *header =
        &headers[slot];

    /*
     * Command Table.
     */

    uint64_t ctba_addr =
        header->ctba |
        ((uint64_t)header->ctbau << 32);

    struct hba_cmd_table *table =
        (struct hba_cmd_table *)phys_to_virt(ctba_addr);

    /*
     * Clear command table.
     */

    uint8_t *raw =
        (uint8_t *)table;

    for (uint32_t i = 0;
         i < sizeof(struct hba_cmd_table);
         i++)
    {
        raw[i] = 0;
    }

    /*
     * FIS (Host to Device Register FIS).
     */

    struct fis_reg_h2d *fis =
        (struct fis_reg_h2d *)table->cfis;

    fis->fis_type =
        FIS_TYPE_REG_H2D;

    fis->c = 1;

    /*
     * WRITE DMA EXT
     */
    fis->command = 0x35;

    /*
     * LBA.
     */

    fis->lba0 = lba & 0xFF;
    fis->lba1 = (lba >> 8) & 0xFF;
    fis->lba2 = (lba >> 16) & 0xFF;
    fis->lba3 = (lba >> 24) & 0xFF;
    fis->lba4 = (lba >> 32) & 0xFF;
    fis->lba5 = (lba >> 40) & 0xFF;

    fis->device = 0x40; /* LBA mode */

    /*
     * Sector count.
     */

    fis->count_low =
        count & 0xFF;

    fis->count_high =
        (count >> 8) & 0xFF;

    /*
     * PRDT: Use DMA bounce buffer.
     */

    uint64_t buffer_phys = (uint64_t)(uintptr_t)dev->dma_buffer_phys;

    struct hba_prdt *prdt =
        &table->prdt[0];

    prdt->dba =
        buffer_phys & 0xFFFFFFFFULL;

    prdt->dbau =
        (buffer_phys >> 32) & 0xFFFFFFFFULL;

    prdt->dbc =
        ((uint32_t)count * 512) - 1;

    prdt->rsvd = 0;

    /*
     * Header.
     */

    header->cfl = 5; /* 5 DWords = 20 bytes FIS */
    header->w = 1;   /* Write */
    header->prdtl = 1;
    header->prdbc = 0;

    /* Clear pending interrupts/errors */
    port->is = port->is;
    port->serr = port->serr;

    /*
     * Issue command.
     */

    port->ci =
        (1U << slot);

    /*
     * Wait.
     */

    if (!ahci_wait_command(
            port,
            slot))
    {
        return 0;
    }

    return 1;
}
