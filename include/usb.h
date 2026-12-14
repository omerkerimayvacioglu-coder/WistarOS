#ifndef USB_H
#define USB_H

#include <stdint.h>
#include "pci.h"

/*
 * WistarOS USB Driver
 * xHCI (eXtensible Host Controller Interface) USB 3.0+ driver
 * USB HID mouse desteği için temel yapılar
 */

/* USB Class codes */
#define USB_CLASS_PER_INTERFACE     0x00
#define USB_CLASS_AUDIO            0x01
#define USB_CLASS_COMM             0x02
#define USB_CLASS_HID              0x03
#define USB_CLASS_PHYSICAL         0x05
#define USB_CLASS_IMAGE            0x06
#define USB_CLASS_PRINTER          0x07
#define USB_CLASS_MASS_STORAGE     0x08
#define USB_CLASS_HUB              0x09
#define USB_CLASS_CDC_DATA         0x0A
#define USB_CLASS_SMART_CARD       0x0B
#define USB_CLASS_CONTENT_SECURITY 0x0D
#define USB_CLASS_VIDEO            0x0E
#define USB_CLASS_WIRELESS         0xE0
#define USB_CLASS_VENDOR_SPECIFIC  0xFF

/* USB Descriptor types */
#define USB_DT_DEVICE               0x01
#define USB_DT_CONFIG               0x02
#define USB_DT_STRING              0x03
#define USB_DT_INTERFACE           0x04
#define USB_DT_ENDPOINT            0x05
#define USB_DT_DEVICE_QUALIFIER    0x06
#define USB_DT_OTHER_SPEED_CONFIG  0x07
#define USB_DT_INTERFACE_POWER     0x08
#define USB_DT_OTG                 0x09
#define USB_DT_DEBUG               0x0A
#define USB_DT_INTERFACE_ASSOCIATION 0x0B

/* USB Endpoint types */
#define USB_ENDPOINT_XFER_CONTROL  0
#define USB_ENDPOINT_XFER_ISOC     1
#define USB_ENDPOINT_XFER_BULK     2
#define USB_ENDPOINT_XFER_INT     3

/* USB HID descriptor types */
#define USB_DT_HID                 0x21
#define USB_DT_REPORT              0x22
#define USB_DT_PHYSICAL            0x23

/* USB Request types */
#define USB_REQ_GET_STATUS         0x00
#define USB_REQ_CLEAR_FEATURE      0x01
#define USB_REQ_SET_FEATURE        0x03
#define USB_REQ_SET_ADDRESS        0x05
#define USB_REQ_GET_DESCRIPTOR     0x06
#define USB_REQ_SET_DESCRIPTOR     0x07
#define USB_REQ_GET_CONFIGURATION  0x08
#define USB_REQ_SET_CONFIGURATION  0x09
#define USB_REQ_GET_INTERFACE      0x0A
#define USB_REQ_SET_INTERFACE      0x0B
#define USB_REQ_SYNCH_FRAME        0x0C

/* USB Device States */
#define USB_STATE_NOTATTACHED      0
#define USB_STATE_ATTACHED         1
#define USB_STATE_POWERED          2
#define USB_STATE_DEFAULT          3
#define USB_STATE_ADDRESS          4
#define USB_STATE_CONFIGURED       5
#define USB_STATE_SUSPENDED        6

/* xHCI Controller Capability Registers */
struct xhci_cap_regs {
    uint8_t  caplength;
    uint8_t  reserved1;
    uint16_t hciversion;
    uint32_t hcsparams1;
    uint32_t hcsparams2;
    uint32_t hcsparams3;
    uint32_t hccparams1;
    uint32_t dbboff;
    uint32_t rtsoff;
    uint32_t hccparams2;
};

/* xHCI Operational Registers */
struct xhci_op_regs {
    uint32_t usbcmd;
    uint32_t usbsts;
    uint32_t pagesize;
    uint32_t reserved1[2];
    uint32_t dnctrl;
    uint32_t crcr_low;
    uint32_t crcr_high;
    uint32_t reserved2[4];
    uint32_t dcbaap_low;
    uint32_t dcbaap_high;
    uint32_t config;
    uint32_t reserved3[241];
    uint32_t portsc_base[256];
};

/* xHCI Runtime Registers */
struct xhci_runtime_regs {
    uint32_t mfindex;
    uint32_t reserved[7];
    struct {
        uint32_t iman;
        uint32_t imod;
        uint32_t erstsz;
        uint32_t reserved;
        uint32_t erstba_low;
        uint32_t erstba_high;
        uint32_t erdp_low;
        uint32_t erdp_high;
    } ir[256];
};

/* USB Device Descriptor */
struct usb_device_descriptor {
    uint8_t  bLength;
    uint8_t  bDescriptorType;
    uint16_t bcdUSB;
    uint8_t  bDeviceClass;
    uint8_t  bDeviceSubClass;
    uint8_t  bDeviceProtocol;
    uint8_t  bMaxPacketSize0;
    uint16_t idVendor;
    uint16_t idProduct;
    uint16_t bcdDevice;
    uint8_t  iManufacturer;
    uint8_t  iProduct;
    uint8_t  iSerialNumber;
    uint8_t  bNumConfigurations;
} __attribute__((packed));

/* USB Configuration Descriptor */
struct usb_config_descriptor {
    uint8_t  bLength;
    uint8_t  bDescriptorType;
    uint16_t wTotalLength;
    uint8_t  bNumInterfaces;
    uint8_t  bConfigurationValue;
    uint8_t  iConfiguration;
    uint8_t  bmAttributes;
    uint8_t  MaxPower;
} __attribute__((packed));

/* USB Interface Descriptor */
struct usb_interface_descriptor {
    uint8_t  bLength;
    uint8_t  bDescriptorType;
    uint8_t  bInterfaceNumber;
    uint8_t  bAlternateSetting;
    uint8_t  bNumEndpoints;
    uint8_t  bInterfaceClass;
    uint8_t  bInterfaceSubClass;
    uint8_t  bInterfaceProtocol;
    uint8_t  iInterface;
} __attribute__((packed));

/* USB Endpoint Descriptor */
struct usb_endpoint_descriptor {
    uint8_t  bLength;
    uint8_t  bDescriptorType;
    uint8_t  bEndpointAddress;
    uint8_t  bmAttributes;
    uint16_t wMaxPacketSize;
    uint8_t  bInterval;
} __attribute__((packed));

/* USB HID Descriptor */
struct usb_hid_descriptor {
    uint8_t  bLength;
    uint8_t  bDescriptorType;
    uint16_t bcdHID;
    uint8_t  bCountryCode;
    uint8_t  bNumDescriptors;
    uint8_t  bReportDescriptorType;
    uint16_t wReportDescriptorLength;
} __attribute__((packed));

/* USB Device yapısı */
struct usb_device {
    struct pci_device *pci_dev;
    uint8_t address;
    uint8_t state;
    uint8_t slot_id;
    uint8_t root_port;
    uint8_t speed;
    uint8_t control_cycle;
    uint8_t control_enqueue;
    uint8_t interrupt_cycle;
    uint8_t interrupt_enqueue;
    uint16_t max_packet0;
    uintptr_t output_context_phys;
    uintptr_t input_context_phys;
    uintptr_t control_ring_phys;
    uintptr_t interrupt_ring_phys;
    uintptr_t interrupt_buffer_phys;
    uint16_t interrupt_max_packet;
    uint8_t interrupt_pending;
    struct usb_device_descriptor device_desc;
    struct usb_config_descriptor config_desc;
    struct usb_interface_descriptor interface_desc;
    struct usb_endpoint_descriptor endpoint_in;
    struct usb_endpoint_descriptor endpoint_out;
    uint8_t is_hid_mouse;
    uint8_t initialized;
};

/* USB Driver fonksiyonları */
uint8_t usb_init(void);
uint8_t usb_xhci_init(struct pci_device *dev);
uint8_t usb_enumerate_device(struct usb_device *dev);
uint8_t usb_hid_mouse_init(struct usb_device *dev);
void usb_mouse_poll(void);

/* USB driver framework entegrasyonu */
extern struct wistar_driver usb_driver;

/* USB helper fonksiyonları */
uint8_t usb_control_request(struct usb_device *dev, uint8_t request_type, 
                            uint8_t request, uint16_t value, uint16_t index,
                            uint16_t length, void *data);

#endif
