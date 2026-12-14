#ifndef E1000_H
#define E1000_H

#include <stdint.h>

/*
 * WistarOS Intel E1000 Network Driver
 * Intel 82540EM, 82545EM, 82574L Gigabit Ethernet Controller
 */

/* E1000 Register offsets */
#define E1000_REG_CTRL       0x0000  /* Device Control */
#define E1000_REG_STATUS     0x0008  /* Device Status */
#define E1000_REG_EECD       0x0010  /* EEPROM/Flash Control */
#define E1000_REG_EERD       0x0014  /* EEPROM Read */
#define E1000_REG_CTRL_EXT   0x0018  /* Extended Device Control */
#define E1000_REG_FLA        0x001C  /* Flash Access */
#define E1000_REG_MDIC       0x0020  /* MDI Control */
#define E1000_REG_SCTL       0x0024  /* SerDes Control */
#define E1000_REG_FCAL       0x0028  /* Flow Control Address Low */
#define E1000_REG_FCAH       0x002C  /* Flow Control Address High */
#define E1000_REG_FCT        0x0030  /* Flow Control Type */
#define E1000_REG_VET        0x0038  /* VLAN EtherType */
#define E1000_REG_ICR        0x00C0  /* Interrupt Cause Read */
#define E1000_REG_ITR        0x00C4  /* Interrupt Throttling */
#define E1000_REG_ICS        0x00C8  /* Interrupt Cause Set */
#define E1000_REG_IMS        0x00D0  /* Interrupt Mask Set */
#define E1000_REG_IMC        0x00D8  /* Interrupt Mask Clear */
#define E1000_REG_IAM        0x00E0  /* Interrupt Ack Auto Mask */
#define E1000_REG_RCTL       0x0100  /* RX Control */
#define E1000_REG_FCTTV      0x0170  /* Flow Control Transmit Timer */
#define E1000_REG_FCRTL      0x02160 /* Flow Control RX Threshold Low */
#define E1000_REG_FCRTH      0x02168 /* Flow Control RX Threshold High */
#define E1000_REG_PSRCTL     0x02170 /* Packet Split Receive Control */
#define E1000_REG_RDBAL      0x02800 /* RX Descriptor Base Low */
#define E1000_REG_RDBAH      0x02804 /* RX Descriptor Base High */
#define E1000_REG_RDLEN      0x02808 /* RX Descriptor Length */
#define E1000_REG_RDH        0x02810 /* RX Descriptor Head */
#define E1000_REG_RDT        0x02818 /* RX Descriptor Tail */
#define E1000_REG_RDTR       0x02820 /* RX Delay Timer */
#define E1000_REG_RDBAL0     0x02800 /* RX Descriptor Base Low (queue 0) */
#define E1000_REG_RDBAH0     0x02804 /* RX Descriptor Base High (queue 0) */
#define E1000_REG_RDLEN0     0x02808 /* RX Descriptor Length (queue 0) */
#define E1000_REG_RDH0       0x02810 /* RX Descriptor Head (queue 0) */
#define E1000_REG_RDT0       0x02818 /* RX Descriptor Tail (queue 0) */
#define E1000_REG_RXDCTL     0x02828 /* RX Descriptor Control */
#define E1000_REG_RADV       0x0282C /* RX Absolute Delay Timer */
#define E1000_REG_RSRPD      0x02C00 /* RX Small Packet Detect */
#define E1000_REG_RAID       0x02C08 /* Receive Address Initial */
#define E1000_REG_TXCTL      0x0400  /* TX Control */
#define E1000_REG_TCTL       0x0400  /* TX Control */
#define E1000_REG_TDBAL      0x03800 /* TX Descriptor Base Low */
#define E1000_REG_TDBAH      0x03804 /* TX Descriptor Base High */
#define E1000_REG_TDLEN      0x03808 /* TX Descriptor Length */
#define E1000_REG_TDH        0x03810 /* TX Descriptor Head */
#define E1000_REG_TDT        0x03818 /* TX Descriptor Tail */
#define E1000_REG_TIDV       0x03820 /* TX Interrupt Delay Value */
#define E1000_REG_TXDCTL     0x03828 /* TX Descriptor Control */
#define E1000_REG_TADV       0x0382C /* TX Absolute Delay Timer */
#define E1000_REG_TSPMT      0x03830 /* TCP Segmentation Pad & Min Threshold */
#define E1000_REG_CRCERRS    0x04000 /* CRC Error Count */
#define E1000_REG_ALGNERRC   0x04004 /* Alignment Error Count */
#define E1000_REG_SYMERRS    0x04008 /* Symbol Error Count */
#define E1000_REG_RXERRC     0x0400C /* RX Error Count */
#define E1000_REG_MPC        0x04010 /* Missed Packet Count */
#define E1000_REG_SCC        0x04014 /* Single Collision Count */
#define E1000_REG_ECOL       0x04018 /* Excessive Collision Count */
#define E1000_REG_MCC        0x0401C /* Multiple Collision Count */
#define E1000_REG_LATECOL    0x04020 /* Late Collision Count */
#define E1000_REG_COLC       0x04028 /* Collision Count */
#define E1000_REG_DC         0x04030 /* Defer Count */
#define E1000_REG_TNCRS      0x04034 /* TX No CRS Count */
#define E1000_REG_SEC        0x04038 /* Sequence Error Count */
#define E1000_REG_CEXTERR    0x0403C /* Carrier Extension Error Count */
#define E1000_REG_RLEC       0x04040 /* Receive Length Error Count */
#define E1000_REG_XONRXC     0x04048 /* XON RX Count */
#define E1000_REG_XONTXC     0x0404C /* XON TX Count */
#define E1000_REG_XOFFRXC    0x04050 /* XOFF RX Count */
#define E1000_REG_XOFFTXC    0x04054 /* XOFF TX Count */
#define E1000_REG_FCRUC      0x04058 /* FC Received Unsupported Count */
#define E1000_REG_PRC64      0x0405C /* Packets RX (64 bytes) Count */
#define E1000_REG_PRC127     0x04060 /* Packets RX (65-127 bytes) Count */
#define E1000_REG_PRC255     0x04064 /* Packets RX (128-255 bytes) Count */
#define E1000_REG_PRC511     0x04068 /* Packets RX (256-511 bytes) Count */
#define E1000_REG_PRC1023    0x0406C /* Packets RX (512-1023 bytes) Count */
#define E1000_REG_PRC1522    0x04070 /* Packets RX (1024-1522 bytes) Count */
#define E1000_REG_GPRC       0x04074 /* Good Packets RX Count */
#define E1000_REG_BPRC       0x04078 /* Broadcast Packets RX Count */
#define E1000_REG_MPRC       0x0407C /* Multicast Packets RX Count */
#define E1000_REG_GPTC       0x04080 /* Good Packets TX Count */
#define E1000_REG_GORCL      0x04088 /* Good Octets RX Count Low */
#define E1000_REG_GORCH      0x0408C /* Good Octets RX Count High */
#define E1000_REG_GOTCL      0x04090 /* Good Octets TX Count Low */
#define E1000_REG_GOTCH      0x04094 /* Good Octets TX Count High */
#define E1000_REG_RNBC       0x040A0 /* RX No Buffers Count */
#define E1000_REG_RUC        0x040A4 /* RX Undersize Count */
#define E1000_REG_RFC        0x040A8 /* RX Fragment Count */
#define E1000_REG_ROC        0x040AC /* RX Oversize Count */
#define E1000_REG_RJC        0x040B0 /* RX Jabber Count */
#define E1000_REG_MGTPRC     0x040B4 /* Management Packets RX Count */
#define E1000_REG_MGTPDC     0x040B8 /* Management Packets Dropped Count */
#define E1000_REG_MGTPTC     0x040BC /* Management Packets TX Count */
#define E1000_REG_TORL       0x040C0 /* Total Octets RX Low */
#define E1000_REG_TORH       0x040C4 /* Total Octets RX High */
#define E1000_REG_TOTL       0x040C8 /* Total Octets TX Low */
#define E1000_REG_TOTH       0x040CC /* Total Octets TX High */
#define E1000_REG_TPR        0x040D0 /* Total Packets RX */
#define E1000_REG_TPT        0x040D4 /* Total Packets TX */
#define E1000_REG_PTC64      0x040D8 /* Packets TX (64 bytes) Count */
#define E1000_REG_PTC127     0x040DC /* Packets TX (65-127 bytes) Count */
#define E1000_REG_PTC255     0x040E0 /* Packets TX (128-255 bytes) Count */
#define E1000_REG_PTC511     0x040E4 /* Packets TX (256-511 bytes) Count */
#define E1000_REG_PTC1023    0x040E8 /* Packets TX (512-1023 bytes) Count */
#define E1000_REG_PTC1522    0x040EC /* Packets TX (1024-1522 bytes) Count */
#define E1000_REG_MPTC       0x040F0 /* Multicast Packets TX Count */
#define E1000_REG_BPTC       0x040F4 /* Broadcast Packets TX Count */
#define E1000_REG_TSCTC      0x040F8 /* TCP Segmentation Context TX Count */
#define E1000_REG_TSCTFC     0x040FC /* TCP Segmentation Context TX Fail Count */
#define E1000_REG_RXCSUM     0x05000 /* RX Checksum Control */
#define E1000_REG_RLPML      0x05004 /* RX Long Packet Max Length */
#define E1000_REG_RFCTL      0x05008 /* Receive Filter Control */
#define E1000_REG_MTA        0x05200 /* Multicast Table Array */
#define E1000_REG_CRC        0x05200 /* CRC (MTA offset 0) */
#define E1000_REG_RA         0x05400 /* Receive Address */
#define E1000_REG_VFTA       0x05600 /* VLAN Filter Table Array */
#define E1000_REG_WUC        0x05800 /* Wake Up Control */
#define E1000_REG_WUFC       0x05808 /* Wake Up Filter Control */
#define E1000_REG_WUS        0x05810 /* Wake Up Status */
#define E1000_REG_MANC       0x05820 /* Management Control */
#define E1000_REG_SWSM       0x05B50 /* Software Semaphore */
#define E1000_REG_SWFW_SYNC  0x05B54 /* Software Firmware Synchronization */
#define E1000_REG_FFLT       0x05F00 /* Flexible Filter Length Table */
#define E1000_REG_FFMT       0x06000 /* Flexible Filter Mask Table */
#define E1000_REG_FFVT       0x06800 /* Flexible Filter Value Table */
#define E1000_REG_PBA        0x10000 /* Packet Buffer Allocation */

/* CTRL register bits */
#define E1000_CTRL_LRST       0x00000008  /* Link Reset */
#define E1000_CTRL_RST       0x04000000  /* Device Reset */
#define E1000_CTRL_VME       0x40000000  /* VLAN Mode Enable */
#define E1000_CTRL_PHY_RST   0x80000000  /* PHY Reset */

/* STATUS register bits */
#define E1000_STATUS_LU      0x00000002  /* Link Up */
#define E1000_STATUS_TXOFF    0x00000010  /* Transmission Paused */
#define E1000_STATUS_SPEED_10 0x00000000 /* 10 Mbps */
#define E1000_STATUS_SPEED_100 0x00000080 /* 100 Mbps */
#define E1000_STATUS_SPEED_1000 0x00000200 /* 1 Gbps */
#define E1000_STATUS_FD      0x00000100  /* Full Duplex */

/* RCTL register bits */
#define E1000_RCTL_EN        0x80000002  /* Receiver Enable */
#define E1000_RCTL_SBP       0x00000004  /* Save Bad Packets */
#define E1000_RCTL_UPE       0x00000008  /* Unicast Promiscuous */
#define E1000_RCTL_MPE       0x00000010  /* Multicast Promiscuous */
#define E1000_RCTL_LPE       0x00000020  /* Long Packet Enable */
#define E1000_RCTL_LBM_NO    0x00000000  /* No Loopback */
#define E1000_RCTL_LBM_MAC   0x00000040  /* MAC Loopback */
#define E1000_RCTL_RDMTS_HALF 0x00000000 /* RX Descriptor Min Threshold */
#define E1000_RCTL_RDMTS_QUARTER 0x00010000 /* RX Descriptor Min Threshold */
#define E1000_RCTL_RDMTS_EIGHTH 0x00020000 /* RX Descriptor Min Threshold */
#define E1000_RCTL_MO_0      0x00000000 /* Multicast Offset */
#define E1000_RCTL_MO_1      0x00004000 /* Multicast Offset */
#define E1000_RCTL_MO_2      0x00008000 /* Multicast Offset */
#define E1000_RCTL_MO_3      0x0000C000 /* Multicast Offset */
#define E1000_RCTL_BAM       0x00000800 /* Broadcast Accept Mode */
#define E1000_RCTL_SZ_2048   0x00000000 /* RX Buffer Size 2048 */
#define E1000_RCTL_SZ_1024   0x00010000 /* RX Buffer Size 1024 */
#define E1000_RCTL_SZ_512    0x00020000 /* RX Buffer Size 512 */
#define E1000_RCTL_SZ_256    0x00030000 /* RX Buffer Size 256 */
#define E1000_RCTL_SECRC     0x04000000 /* Strip Ethernet CRC */

/* TCTL register bits */
#define E1000_TCTL_EN        0x00000002  /* Transmit Enable */
#define E1000_TCTL_PSP       0x00000008  /* Pad Short Packets */
#define E1000_TCTL_CT_SHIFT  4           /* Collision Threshold */
#define E1000_TCTL_COLD_SHIFT 12         /* Collision Distance */
#define E1000_TCTL_RTLC      0x01000000  /* Re-transmit on Late Collision */

/* Interrupt bits */
#define E1000_ICR_TXDW       0x00000001  /* TX Descriptor Written Back */
#define E1000_ICR_TXQE       0x00000002  /* TX Queue Empty */
#define E1000_ICR_LSC        0x00000004  /* Link Status Change */
#define E1000_ICR_RXSEQ      0x00000008  /* RX Sequence Error */
#define E1000_ICR_RXDMT0     0x00000010  /* RX Descriptor Minimum Threshold */
#define E1000_ICR_RXO        0x00000040  /* RX Overrun */
#define E1000_ICR_RXT0       0x00000080  /* RX Timer */
#define E1000_ICR_MDAC       0x00000200  /* MDIO Access Complete */
#define E1000_ICR_RXCFG      0x00000400  /* RX Configuration */
#define E1000_ICR_GPI0       0x00000800  /* General Purpose Interrupt */
#define E1000_ICR_GPI1       0x00001000  /* General Purpose Interrupt */
#define E1000_ICR_TXD_LOW    0x00008000  /* TX Descriptor Low Threshold */
#define E1000_ICR_SRPD       0x00010000  /* Small Receive Packet Detected */
#define E1000_ICR_ACK        0x00020000  /* Receive ACK */
#define E1000_ICR_INT_ASSERTED 0x80000000 /* Interrupt Asserted */

/* RX Descriptor */
struct e1000_rx_desc {
    uint64_t buffer_addr;    /* Buffer address */
    uint16_t length;         /* Packet length */
    uint16_t csum;           /* Packet checksum */
    uint8_t status;          /* Descriptor status */
    uint8_t errors;          /* Error bits */
    uint16_t special;        /* Special bits */
};

/* RX Descriptor status bits */
#define E1000_RXD_STAT_DD    0x01  /* Descriptor Done */
#define E1000_RXD_STAT_EOP   0x02  /* End of Packet */
#define E1000_RXD_STAT_IXSM  0x04  /* Ignore Checksum */
#define E1000_RXD_STAT_VP    0x08  /* VLAN Packet */
#define E1000_RXD_STAT_TCPCS 0x20  /* TCP Checksum Calculated */
#define E1000_RXD_STAT_IPCS 0x40  /* IP Checksum Calculated */

/* TX Descriptor */
struct e1000_tx_desc {
    uint64_t buffer_addr;    /* Buffer address */
    uint16_t length;         /* Packet length */
    uint8_t cso;             /* Checksum offset */
    uint8_t cmd;             /* Command bits */
    uint8_t status;          /* Descriptor status */
    uint8_t css;             /* Checksum start */
    uint16_t special;        /* Special bits */
};

/* TX Descriptor command bits */
#define E1000_TXD_CMD_EOP    0x01  /* End of Packet */
#define E1000_TXD_CMD_IFCS   0x02  /* Insert FCS */
#define E1000_TXD_CMD_IC     0x04  /* Insert Checksum */
#define E1000_TXD_CMD_RS     0x08  /* Report Status */
#define E1000_TXD_CMD_RPS    0x10  /* Report Packet Sent */
#define E1000_TXD_CMD_DEXT   0x20  /* Descriptor Extension */
#define E1000_TXD_CMD_VLE    0x40  /* VLAN Packet Enable */
#define E1000_TXD_CMD_IDE    0x80  /* Interrupt Delay Enable */

/* TX Descriptor status bits */
#define E1000_TXD_STAT_DD    0x01  /* Descriptor Done */

/* Buffer sizes */
#define E1000_RX_BUFFER_SIZE 2048
#define E1000_TX_BUFFER_SIZE 2048
#define E1000_NUM_RX_DESC    128
#define E1000_NUM_TX_DESC    128

/* E1000 device structure */
struct e1000_device {
    uint32_t mmio_base;      /* MMIO base address */
    uint16_t pci_vendor;     /* PCI vendor ID */
    uint16_t pci_device_id;  /* PCI device ID */
    uint8_t mac_addr[6];     /* MAC address */
    uint8_t irq;             /* IRQ number */
    
    /* RX ring */
    struct e1000_rx_desc *rx_desc;
    uint8_t *rx_buffers[E1000_NUM_RX_DESC];
    uint16_t rx_head;
    uint16_t rx_tail;
    
    /* TX ring */
    struct e1000_tx_desc *tx_desc;
    uint8_t *tx_buffers[E1000_NUM_TX_DESC];
    uint16_t tx_head;
    uint16_t tx_tail;
};

/* E1000 driver functions */
uint8_t e1000_init(struct e1000_device *dev);
uint8_t e1000_send_packet(struct e1000_device *dev, const void *data, uint16_t length);
uint8_t e1000_receive_packet(struct e1000_device *dev, void *buffer, uint16_t *length);
void e1000_irq_handler(void);
uint8_t e1000_get_mac(struct e1000_device *dev, uint8_t *mac);
uint8_t e1000_link_up(struct e1000_device *dev);

/* Driver structure */
extern const struct wistar_driver e1000_driver;

#endif
