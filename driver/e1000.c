#include "e1000.h"
#include "../include/pci.h"
#include "../include/debug.h"
#include "../include/io.h"
#include "../include/driver.h"
#include "../memory/memory.h"
#include "../memory/hhdm.h"

/*
 * WistarOS Intel E1000 Network Driver Implementation
 * Intel 82540EM, 82545EM, 82574L Gigabit Ethernet Controller
 */

static struct e1000_device e1000_dev;

/* MMIO read/write functions */
static uint32_t e1000_read_reg(struct e1000_device *dev, uint32_t reg)
{
    volatile uint32_t *addr = (volatile uint32_t *)(dev->mmio_base + reg);
    return *addr;
}

static void e1000_write_reg(struct e1000_device *dev, uint32_t reg, uint32_t value)
{
    volatile uint32_t *addr = (volatile uint32_t *)(dev->mmio_base + reg);
    *addr = value;
}

/* EEPROM read */
static uint32_t e1000_read_eeprom(struct e1000_device *dev, uint8_t offset)
{
    uint32_t eerd = E1000_REG_EERD;
    eerd |= (uint32_t)offset << 8;
    eerd |= 0x1; /* Start read */
    
    e1000_write_reg(dev, E1000_REG_EERD, eerd);
    
    /* Wait for read to complete */
    while ((e1000_read_reg(dev, E1000_REG_EERD) & 0x1) == 0);
    
    return (e1000_read_reg(dev, E1000_REG_EERD) >> 16) & 0xFFFF;
}

/* MAC address from EEPROM */
static void e1000_read_mac_from_eeprom(struct e1000_device *dev)
{
    uint32_t mac_low = e1000_read_eeprom(dev, 0);
    uint32_t mac_high = e1000_read_eeprom(dev, 1);
    
    dev->mac_addr[0] = mac_low & 0xFF;
    dev->mac_addr[1] = (mac_low >> 8) & 0xFF;
    dev->mac_addr[2] = (mac_low >> 16) & 0xFF;
    dev->mac_addr[3] = mac_high & 0xFF;
    dev->mac_addr[4] = (mac_high >> 8) & 0xFF;
    dev->mac_addr[5] = (mac_high >> 16) & 0xFF;
}

/* Initialize RX descriptors */
static uint8_t e1000_init_rx(struct e1000_device *dev)
{
    debug_write("e1000: initializing RX descriptors\n");
    
    /* Allocate RX descriptor ring */
    dev->rx_desc = (struct e1000_rx_desc *)AllocPage();
    if (!dev->rx_desc) {
        debug_write("e1000: failed to allocate RX descriptors\n");
        return 0;
    }
    
    /* Clear RX descriptors */
    for (int i = 0; i < E1000_NUM_RX_DESC; i++) {
        dev->rx_desc[i].buffer_addr = 0;
        dev->rx_desc[i].length = 0;
        dev->rx_desc[i].csum = 0;
        dev->rx_desc[i].status = 0;
        dev->rx_desc[i].errors = 0;
        dev->rx_desc[i].special = 0;
    }
    
    /* Allocate RX buffers */
    for (int i = 0; i < E1000_NUM_RX_DESC; i++) {
        dev->rx_buffers[i] = (uint8_t *)AllocPage();
        if (!dev->rx_buffers[i]) {
            debug_write("e1000: failed to allocate RX buffer\n");
            return 0;
        }
        
        /* Set buffer address in descriptor */
        uint64_t phys_addr = (uint64_t)dev->rx_buffers[i];
        dev->rx_desc[i].buffer_addr = phys_addr;
    }
    
    /* Set RX descriptor registers */
    uint64_t rx_desc_phys = (uint64_t)dev->rx_desc;
    e1000_write_reg(dev, E1000_REG_RDBAL, rx_desc_phys & 0xFFFFFFFF);
    e1000_write_reg(dev, E1000_REG_RDBAH, (rx_desc_phys >> 32) & 0xFFFFFFFF);
    e1000_write_reg(dev, E1000_REG_RDLEN, E1000_NUM_RX_DESC * sizeof(struct e1000_rx_desc));
    
    dev->rx_head = 0;
    dev->rx_tail = 0;
    
    e1000_write_reg(dev, E1000_REG_RDH, dev->rx_head);
    e1000_write_reg(dev, E1000_REG_RDT, dev->rx_tail);
    
    debug_write("e1000: RX descriptors initialized\n");
    return 1;
}

/* Initialize TX descriptors */
static uint8_t e1000_init_tx(struct e1000_device *dev)
{
    debug_write("e1000: initializing TX descriptors\n");
    
    /* Allocate TX descriptor ring */
    dev->tx_desc = (struct e1000_tx_desc *)AllocPage();
    if (!dev->tx_desc) {
        debug_write("e1000: failed to allocate TX descriptors\n");
        return 0;
    }
    
    /* Clear TX descriptors */
    for (int i = 0; i < E1000_NUM_TX_DESC; i++) {
        dev->tx_desc[i].buffer_addr = 0;
        dev->tx_desc[i].length = 0;
        dev->tx_desc[i].cso = 0;
        dev->tx_desc[i].cmd = 0;
        dev->tx_desc[i].status = 0;
        dev->tx_desc[i].css = 0;
        dev->tx_desc[i].special = 0;
    }
    
    /* Allocate TX buffers */
    for (int i = 0; i < E1000_NUM_TX_DESC; i++) {
        dev->tx_buffers[i] = (uint8_t *)AllocPage();
        if (!dev->tx_buffers[i]) {
            debug_write("e1000: failed to allocate TX buffer\n");
            return 0;
        }
    }
    
    /* Set TX descriptor registers */
    uint64_t tx_desc_phys = (uint64_t)dev->tx_desc;
    e1000_write_reg(dev, E1000_REG_TDBAL, tx_desc_phys & 0xFFFFFFFF);
    e1000_write_reg(dev, E1000_REG_TDBAH, (tx_desc_phys >> 32) & 0xFFFFFFFF);
    e1000_write_reg(dev, E1000_REG_TDLEN, E1000_NUM_TX_DESC * sizeof(struct e1000_tx_desc));
    
    dev->tx_head = 0;
    dev->tx_tail = 0;
    
    e1000_write_reg(dev, E1000_REG_TDH, dev->tx_head);
    e1000_write_reg(dev, E1000_REG_TDT, dev->tx_tail);
    
    debug_write("e1000: TX descriptors initialized\n");
    return 1;
}

/* E1000 initialization */
uint8_t e1000_init(struct e1000_device *dev)
{
    debug_write("e1000: initializing Intel E1000 driver\n");
    
    debug_write("e1000: step 1 - find PCI device\n");
    /* Find E1000 device via PCI */
    struct pci_device pci_dev;
    if (!pci_get_device(&pci_dev, PCI_CLASS_NETWORK, 0x00, 0)) {
        debug_write("e1000: network device not found\n");
        return 0;
    }
    
    dev->pci_vendor = pci_dev.vendor_id;
    dev->pci_device_id = pci_dev.device_id;
    
    debug_write("e1000: found network device vendor=0x");
    debug_write_hex16(dev->pci_vendor);
    debug_write(" device=0x");
    debug_write_hex16(dev->pci_device_id);
    debug_write("\n");
    
    debug_write("e1000: step 2 - enable bus master\n");
    /* Enable bus master and memory space */
    pci_enable_bus_master(&pci_dev);
    pci_enable_memory_space(&pci_dev);
    
    debug_write("e1000: step 3 - get MMIO base\n");
    /* Get MMIO base address (BAR0) */
    uint64_t mmio_phys = pci_dev.bar[0];
    if ((mmio_phys & 0x1) == 0) {
        /* Memory mapped IO */
        mmio_phys &= ~0xF;
    }
    
    debug_write("e1000: MMIO physical=0x");
    debug_write_hex64(mmio_phys);
    debug_write("\n");
    
    debug_write("e1000: step 4 - map MMIO\n");
    /* Map MMIO to virtual address */
    dev->mmio_base = (uint32_t)phys_to_virt(mmio_phys);
    
    debug_write("e1000: MMIO virtual=0x");
    debug_write_hex32(dev->mmio_base);
    debug_write("\n");
    
    debug_write("e1000: step 5 - reset device\n");
    /* Reset the device */
    uint32_t ctrl = e1000_read_reg(dev, E1000_REG_CTRL);
    ctrl |= E1000_CTRL_RST;
    e1000_write_reg(dev, E1000_REG_CTRL, ctrl);
    
    /* Wait for reset to complete */
    while ((e1000_read_reg(dev, E1000_REG_CTRL) & E1000_CTRL_RST) != 0);
    
    debug_write("e1000: device reset complete\n");
    
    debug_write("e1000: step 6 - read MAC from EEPROM\n");
    /* Read MAC address from EEPROM */
    e1000_read_mac_from_eeprom(dev);
    
    debug_write("e1000: MAC address=");
    for (int i = 0; i < 6; i++) {
        debug_write_hex8(dev->mac_addr[i]);
        if (i < 5) debug_write(":");
    }
    debug_write("\n");
    
    debug_write("e1000: step 7 - init RX\n");
    /* Initialize RX and TX */
    if (!e1000_init_rx(dev)) {
        debug_write("e1000: RX initialization failed\n");
        return 0;
    }
    
    debug_write("e1000: step 8 - init TX\n");
    if (!e1000_init_tx(dev)) {
        debug_write("e1000: TX initialization failed\n");
        return 0;
    }
    
    debug_write("e1000: step 9 - configure RX control\n");
    /* Configure RX control */
    uint32_t rctl = e1000_read_reg(dev, E1000_REG_RCTL);
    rctl |= E1000_RCTL_EN;        /* Enable receiver */
    rctl |= E1000_RCTL_SBP;       /* Save bad packets */
    rctl |= E1000_RCTL_UPE;       /* Unicast promiscuous */
    rctl |= E1000_RCTL_MPE;       /* Multicast promiscuous */
    rctl |= E1000_RCTL_LPE;       /* Long packet enable */
    rctl |= E1000_RCTL_BAM;       /* Broadcast accept mode */
    rctl |= E1000_RCTL_SZ_2048;   /* 2048 byte buffer size */
    rctl |= E1000_RCTL_SECRC;     /* Strip CRC */
    e1000_write_reg(dev, E1000_REG_RCTL, rctl);
    
    debug_write("e1000: step 10 - configure TX control\n");
    /* Configure TX control */
    uint32_t tctl = e1000_read_reg(dev, E1000_REG_TCTL);
    tctl |= E1000_TCTL_EN;        /* Enable transmitter */
    tctl |= E1000_TCTL_PSP;       /* Pad short packets */
    tctl |= (0x0F << E1000_TCTL_CT_SHIFT);  /* Collision threshold */
    tctl |= (0x40 << E1000_TCTL_COLD_SHIFT); /* Collision distance */
    e1000_write_reg(dev, E1000_REG_TCTL, tctl);
    
    debug_write("e1000: step 11 - set RX descriptor tail\n");
    /* Set RX descriptor tail to enable RX */
    e1000_write_reg(dev, E1000_REG_RDT, E1000_NUM_RX_DESC - 1);
    
    debug_write("e1000: step 12 - clear interrupts\n");
    /* Clear interrupts */
    e1000_read_reg(dev, E1000_REG_ICR);
    
    debug_write("e1000: step 13 - enable interrupts\n");
    /* Enable interrupts */
    e1000_write_reg(dev, E1000_REG_IMS, E1000_ICR_TXDW | E1000_ICR_LSC | E1000_ICR_RXDMT0 | E1000_ICR_RXT0);
    
    debug_write("e1000: initialization complete\n");
    return 1;
}

/* Send packet */
uint8_t e1000_send_packet(struct e1000_device *dev, const void *data, uint16_t length)
{
    if (!dev || !data || length == 0 || length > E1000_TX_BUFFER_SIZE) {
        return 0;
    }
    
    uint16_t tx_index = dev->tx_tail;
    
    /* Check if descriptor is available */
    if ((dev->tx_desc[tx_index].status & E1000_TXD_STAT_DD) == 0) {
        debug_write("e1000: TX descriptor not available\n");
        return 0;
    }
    
    /* Copy data to TX buffer */
    uint8_t *tx_buffer = dev->tx_buffers[tx_index];
    for (uint16_t i = 0; i < length; i++) {
        tx_buffer[i] = ((const uint8_t *)data)[i];
    }
    
    /* Setup TX descriptor */
    dev->tx_desc[tx_index].buffer_addr = (uint64_t)tx_buffer;
    dev->tx_desc[tx_index].length = length;
    dev->tx_desc[tx_index].cmd = E1000_TXD_CMD_EOP | E1000_TXD_CMD_IFCS | E1000_TXD_CMD_RS;
    dev->tx_desc[tx_index].status = 0;
    
    /* Advance tail */
    dev->tx_tail = (dev->tx_tail + 1) % E1000_NUM_TX_DESC;
    e1000_write_reg(dev, E1000_REG_TDT, dev->tx_tail);
    
    debug_write("e1000: sent packet length=");
    debug_write_hex16(length);
    debug_write("\n");
    
    return 1;
}

/* Receive packet */
uint8_t e1000_receive_packet(struct e1000_device *dev, void *buffer, uint16_t *length)
{
    if (!dev || !buffer || !length) {
        return 0;
    }
    
    uint16_t rx_index = dev->rx_tail;
    
    /* Check if descriptor has data */
    if ((dev->rx_desc[rx_index].status & E1000_RXD_STAT_DD) == 0) {
        return 0; /* No data available */
    }
    
    /* Get packet length */
    uint16_t pkt_length = dev->rx_desc[rx_index].length - 4; /* Subtract CRC */
    
    if (pkt_length > *length) {
        debug_write("e1000: packet too large for buffer\n");
        return 0;
    }
    
    /* Copy data from RX buffer */
    uint8_t *rx_buffer = dev->rx_buffers[rx_index];
    for (uint16_t i = 0; i < pkt_length; i++) {
        ((uint8_t *)buffer)[i] = rx_buffer[i];
    }
    
    *length = pkt_length;
    
    /* Clear descriptor status */
    dev->rx_desc[rx_index].status = 0;
    
    /* Advance tail */
    dev->rx_tail = (dev->rx_tail + 1) % E1000_NUM_RX_DESC;
    e1000_write_reg(dev, E1000_REG_RDT, dev->rx_tail);
    
    debug_write("e1000: received packet length=");
    debug_write_hex16(pkt_length);
    debug_write("\n");
    
    return 1;
}

/* IRQ handler */
void e1000_irq_handler(void)
{
    uint32_t icr = e1000_read_reg(&e1000_dev, E1000_REG_ICR);
    
    debug_write("e1000: IRQ icr=0x");
    debug_write_hex32(icr);
    debug_write("\n");
    
    if (icr & E1000_ICR_LSC) {
        debug_write("e1000: link status change\n");
    }
    
    if (icr & E1000_ICR_TXDW) {
        debug_write("e1000: TX descriptor written back\n");
    }
    
    if (icr & E1000_ICR_RXT0) {
        debug_write("e1000: RX timer\n");
    }
}

/* Get MAC address */
uint8_t e1000_get_mac(struct e1000_device *dev, uint8_t *mac)
{
    if (!dev || !mac) {
        return 0;
    }
    
    for (int i = 0; i < 6; i++) {
        mac[i] = dev->mac_addr[i];
    }
    
    return 1;
}

/* Check link status */
uint8_t e1000_link_up(struct e1000_device *dev)
{
    uint32_t status = e1000_read_reg(dev, E1000_REG_STATUS);
    return (status & E1000_STATUS_LU) != 0;
}

/* Driver structure */
static uint8_t e1000_driver_init(void)
{
    debug_write("e1000: initializing driver\n");
    debug_write("e1000: calling e1000_init\n");
    uint8_t result = e1000_init(&e1000_dev);
    debug_write("e1000: e1000_init returned=");
    debug_write_hex8(result);
    debug_write("\n");
    return result;
}

static void e1000_driver_irq(void)
{
    e1000_irq_handler();
}

const struct wistar_driver e1000_driver = {
    .name = "e1000",
    .os_name = "WistarOS",
    .type = WISTAR_DRIVER_NETWORK,
    .state = WISTAR_DRIVER_STATE_UNINITIALIZED,
    .version = {1, 0, 0, "Initial Intel E1000 driver"},
    .irq = 0, /* Will be set from PCI */
    .vendor_id = 0x8086,
    .device_id = 0,
    .init = e1000_driver_init,
    .deinit = 0,
    .irq_handler = e1000_driver_irq,
    .ioctl = 0
};
