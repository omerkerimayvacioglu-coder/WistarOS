#include "usb.h"
#include "../include/io.h"
#include "../include/debug.h"
#include "../include/driver.h"
#include "../include/pci.h"
#include "../include/string.h"
#include "mouse.h"
#include "../memory/hhdm.h"
#include "../memory/vmm.h"

#define USB_MAX_DEVICES 8
#define USB_CLASS_SERIAL_BUS 0x0C
#define USB_SUBCLASS_USB 0x03
#define USB_PROG_IF_XHCI 0x30
#define XHCI_MAX_CAPABILITY_LENGTH 0x40
#define XHCI_MAX_REGISTER_WINDOW (16U * 1024U * 1024U)
#define XHCI_RING_TRBS 256U
#define XHCI_MAX_SCRATCHPADS 1023U
#define XHCI_WAIT_LIMIT 10000000U
#define XHCI_USBCMD_RUN  (1U << 0)
#define XHCI_USBCMD_HCRST (1U << 1)
#define XHCI_USBSTS_HALTED (1U << 0)
#define XHCI_USBSTS_HOST_ERROR (1U << 2)
#define XHCI_USBSTS_NOT_READY (1U << 11)

struct xhci_trb {
    uint64_t parameter;
    uint32_t status;
    uint32_t control;
} __attribute__((packed, aligned(16)));

struct xhci_erst_entry {
    uint64_t ring_segment_base;
    uint32_t ring_segment_size;
    uint32_t reserved;
} __attribute__((packed));

struct xhci_dma_state {
    void *dcbaa;
    uintptr_t dcbaa_phys;
    void *command_ring;
    uintptr_t command_ring_phys;
    void *event_ring;
    uintptr_t event_ring_phys;
    struct xhci_erst_entry *erst;
    uintptr_t erst_phys;
    uint64_t *scratchpad_array;
    uintptr_t scratchpad_array_phys;
    uintptr_t scratchpad_pages[XHCI_MAX_SCRATCHPADS];
    uint16_t scratchpad_count;
    uint16_t scratchpad_array_page_count;
};

static struct xhci_dma_state xhci_dma;
static uintptr_t xhci_mmio;
static uint32_t xhci_caplength;
static uint32_t xhci_doorbell_offset;
static uint32_t xhci_runtime_offset;
static uint8_t xhci_max_slots;
static uint8_t xhci_context_size;
static uint8_t xhci_supports_64bit;
static uint8_t xhci_command_enqueue;
static uint8_t xhci_command_cycle = 1;
static uint16_t xhci_event_dequeue;
static uint8_t xhci_event_cycle = 1;
static struct usb_device xhci_usb_mouse;
static uint8_t xhci_mouse_ready;
static uint8_t xhci_mouse_diag_done;

static uint8_t usb_device_count = 0;


/* USB mouse durumları */
static int16_t usb_mouse_x = 0;
static int16_t usb_mouse_y = 0;
static int8_t usb_mouse_dx = 0;
static int8_t usb_mouse_dy = 0;
static uint8_t usb_mouse_buttons = 0;
static uint8_t usb_mouse_active = 0;

static void *xhci_alloc_dma_pages(size_t count, uint8_t supports_64bit)
{
    uint64_t limit = supports_64bit ? UINT64_MAX : 0x100000000ULL;
    return AllocPagesBelow(count, limit);
}

static void xhci_release_dma(void)
{
    for (uint16_t i = 0; i < xhci_dma.scratchpad_count; ++i) {
        if (xhci_dma.scratchpad_pages[i])
            FreePage((void *)xhci_dma.scratchpad_pages[i]);
    }
    if (xhci_dma.dcbaa) FreePages(xhci_dma.dcbaa, 1);
    if (xhci_dma.command_ring) FreePages(xhci_dma.command_ring, 1);
    if (xhci_dma.event_ring) FreePages(xhci_dma.event_ring, 1);
    if (xhci_dma.erst)
        FreePages(xhci_dma.erst, 1);
    if (xhci_dma.scratchpad_array)
        FreePages(xhci_dma.scratchpad_array,
                  xhci_dma.scratchpad_array_page_count);
    memset(&xhci_dma, 0, sizeof(xhci_dma));
}

static uint8_t xhci_wait_mask(volatile uint32_t *reg, uint32_t mask,
                              uint8_t set)
{
    for (uint32_t i = 0; i < XHCI_WAIT_LIMIT; ++i) {
        uint8_t is_set = ((*reg & mask) == mask);
        if (is_set == set) return 1;
        __asm__ volatile("pause");
    }
    return 0;
}

static struct xhci_trb *xhci_ring_cpu(uintptr_t physical)
{
    return (struct xhci_trb *)phys_to_virt(physical);
}

static uint8_t xhci_ring_enqueue(struct xhci_trb *ring, uint8_t *enqueue,
                                 uint8_t *cycle, struct xhci_trb trb,
                                 uintptr_t ring_phys)
{
    if (*enqueue >= XHCI_RING_TRBS - 1) {
        struct xhci_trb *link = &ring[XHCI_RING_TRBS - 1];
        link->parameter = ring_phys;
        link->status = 0;
        link->control = (6U << 10) | (1U << 1) | *cycle;
        *enqueue = 0;
        *cycle ^= 1U;
    }
    trb.control = (trb.control & ~1U) | *cycle;
    ring[*enqueue] = trb;
    __asm__ volatile("mfence" ::: "memory");
    return (*enqueue)++;
}

static uint8_t xhci_next_event(struct xhci_trb *event)
{
    struct xhci_trb *ring = xhci_ring_cpu(xhci_dma.event_ring_phys);
    struct xhci_trb current = ring[xhci_event_dequeue];
    if ((current.control & 1U) != xhci_event_cycle) return 0;
    *event = current;
    if (++xhci_event_dequeue == XHCI_RING_TRBS) {
        xhci_event_dequeue = 0;
        xhci_event_cycle ^= 1U;
    }
    volatile uint64_t *erdp = (volatile uint64_t *)(xhci_mmio +
        xhci_runtime_offset + 0x38);
    *erdp = (xhci_dma.event_ring_phys +
            (uint64_t)xhci_event_dequeue * sizeof(struct xhci_trb)) | (1U << 3);
    return 1;
}

static uint8_t xhci_wait_command(uintptr_t command_phys, uint8_t *slot_out)
{
    for (uint32_t spin = 0; spin < XHCI_WAIT_LIMIT; ++spin) {
        struct xhci_trb event;
        if (!xhci_next_event(&event)) {
            __asm__ volatile("pause");
            continue;
        }
        if (((event.control >> 10) & 0x3FU) != 33U) continue;
        if ((event.parameter & ~0xFULL) != command_phys) continue;
        uint8_t completion = (uint8_t)(event.status >> 24);
        if (slot_out) *slot_out = (uint8_t)(event.control >> 24);
        if (completion != 1) {
            debug_write("usb: xHCI command completion code=");
            debug_write_hex8(completion);
            debug_write(" type=");
            debug_write_hex8((uint8_t)((event.control >> 10) & 0x3FU));
            debug_write("\n");
        }
        return completion == 1;
    }
    return 0;
}

static uint8_t xhci_command(struct xhci_trb command, uint8_t *slot_out)
{
    struct xhci_trb *ring = xhci_ring_cpu(xhci_dma.command_ring_phys);
    uint8_t index = xhci_ring_enqueue(ring, &xhci_command_enqueue,
        &xhci_command_cycle, command, xhci_dma.command_ring_phys);
    uintptr_t command_phys = xhci_dma.command_ring_phys +
        (uintptr_t)index * sizeof(struct xhci_trb);
    *(volatile uint32_t *)(xhci_mmio + xhci_doorbell_offset) = 0;
    return xhci_wait_command(command_phys, slot_out);
}

static uint8_t xhci_wait_transfer(uint8_t slot, uint8_t endpoint,
                                  uint32_t *residual, uint8_t *completion)
{
    for (uint32_t spin = 0; spin < XHCI_WAIT_LIMIT; ++spin) {
        struct xhci_trb event;
        if (!xhci_next_event(&event)) {
            __asm__ volatile("pause");
            continue;
        }
        if (((event.control >> 10) & 0x3FU) != 32U ||
            (uint8_t)(event.control >> 24) != slot ||
            ((event.control >> 16) & 0x1FU) != endpoint) continue;
        *completion = (uint8_t)(event.status >> 24);
        *residual = event.status & 0x00FFFFFFU;
        return 1;
    }
    return 0;
}

static void xhci_submit_mouse_read(struct usb_device *dev)
{
    if (!dev || dev->interrupt_pending || !dev->initialized) return;
    struct xhci_trb *ring = xhci_ring_cpu(dev->interrupt_ring_phys);
    struct xhci_trb trb = {
        .parameter = dev->interrupt_buffer_phys,
        .status = dev->interrupt_max_packet,
        .control = (1U << 10) | (1U << 5) | (1U << 2)
    };
    (void)xhci_ring_enqueue(ring, &dev->interrupt_enqueue,
        &dev->interrupt_cycle, trb, dev->interrupt_ring_phys);
    __asm__ volatile("mfence" ::: "memory");
    *(volatile uint32_t *)(xhci_mmio + xhci_doorbell_offset +
        (uint32_t)dev->slot_id * 4U) =
        (uint32_t)((dev->endpoint_in.bEndpointAddress & 0x0FU) * 2U + 1U);
    dev->interrupt_pending = 1;
    debug_write("usb: submitted HID input TRB\n");
}

static uint8_t xhci_control_transfer(struct usb_device *dev,
    uint8_t request_type, uint8_t request, uint16_t value, uint16_t index,
    uint16_t length, void *buffer)
{
    if (!dev || !dev->slot_id || length > PAGE_SIZE ||
        (length && !buffer)) return 0;
    void *dma_buffer = (void *)phys_to_virt(dev->interrupt_buffer_phys);
    if (length && !(request_type & 0x80U)) memcpy(dma_buffer, buffer, length);
    struct xhci_trb *ring = xhci_ring_cpu(dev->control_ring_phys);
    uint64_t setup = (uint64_t)request_type | ((uint64_t)request << 8) |
        ((uint64_t)value << 16) | ((uint64_t)index << 32) |
        ((uint64_t)length << 48);
    struct xhci_trb trb = { .parameter = setup, .status = 8,
        .control = (2U << 10) | (1U << 6) | (1U << 4) |
            (length ? ((request_type & 0x80U) ? (3U << 16) : (2U << 16)) : 0) };
    (void)xhci_ring_enqueue(ring, &dev->control_enqueue, &dev->control_cycle,
                            trb, dev->control_ring_phys);
    if (length) {
        trb.parameter = dev->interrupt_buffer_phys;
        trb.status = length;
        trb.control = (3U << 10) | (1U << 4) |
                      ((request_type & 0x80U) ? (1U << 16) : 0);
        (void)xhci_ring_enqueue(ring, &dev->control_enqueue,
            &dev->control_cycle, trb, dev->control_ring_phys);
    }
    trb.parameter = 0;
    trb.status = 0;
    trb.control = (4U << 10) | (1U << 5) |
        ((!length || !(request_type & 0x80U)) ? (1U << 16) : 0);
    (void)xhci_ring_enqueue(ring, &dev->control_enqueue, &dev->control_cycle,
                            trb, dev->control_ring_phys);
    *(volatile uint32_t *)(xhci_mmio + xhci_doorbell_offset +
        (uint32_t)dev->slot_id * 4U) = 1U;

    uint32_t residual = 0;
    uint8_t completion = 0;
    if (!xhci_wait_transfer(dev->slot_id, 1, &residual, &completion)) return 0;
    if (completion != 1 && completion != 13) return 0; /* Success / Short Packet */
    if (length && request_type & 0x80U) {
        uint32_t transferred = length - residual;
        if (transferred > length) return 0;
        memcpy(buffer, dma_buffer, transferred);
    }
    return 1;
}

static uint8_t xhci_address_port(uint8_t port_number, uint32_t port_status)
{
    memset(&xhci_usb_mouse, 0, sizeof(xhci_usb_mouse));
    struct usb_device *dev = &xhci_usb_mouse;
    dev->root_port = port_number;
    dev->speed = (uint8_t)((port_status >> 10) & 0xFU);
    dev->max_packet0 = dev->speed == 3 ? 64 : (dev->speed >= 4 ? 512 : 8);

    void *slot = xhci_alloc_dma_pages(1, xhci_supports_64bit);
    void *input = xhci_alloc_dma_pages(1, xhci_supports_64bit);
    void *control = xhci_alloc_dma_pages(1, xhci_supports_64bit);
    void *interrupt_ring = xhci_alloc_dma_pages(1, xhci_supports_64bit);
    void *transfer = xhci_alloc_dma_pages(1, xhci_supports_64bit);
    if (!slot || !input || !control || !interrupt_ring || !transfer) goto fail;
    dev->output_context_phys = (uintptr_t)slot;
    dev->input_context_phys = (uintptr_t)input;
    dev->control_ring_phys = (uintptr_t)control;
    dev->interrupt_ring_phys = (uintptr_t)interrupt_ring;
    dev->interrupt_buffer_phys = (uintptr_t)transfer;
    memset((void *)phys_to_virt(dev->output_context_phys), 0, PAGE_SIZE);
    memset((void *)phys_to_virt(dev->input_context_phys), 0, PAGE_SIZE);
    memset((void *)phys_to_virt(dev->control_ring_phys), 0, PAGE_SIZE);
    memset((void *)phys_to_virt(dev->interrupt_ring_phys), 0, PAGE_SIZE);
    memset((void *)phys_to_virt(dev->interrupt_buffer_phys), 0, PAGE_SIZE);

    struct xhci_trb *control_ring = xhci_ring_cpu(dev->control_ring_phys);
    control_ring[XHCI_RING_TRBS - 1] = (struct xhci_trb) {
        .parameter = dev->control_ring_phys,
        .control = (6U << 10) | (1U << 1) | 1U
    };
    struct xhci_trb *interrupt_ring_cpu = xhci_ring_cpu(dev->interrupt_ring_phys);
    interrupt_ring_cpu[XHCI_RING_TRBS - 1] = (struct xhci_trb) {
        .parameter = dev->interrupt_ring_phys,
        .control = (6U << 10) | (1U << 1) | 1U
    };

    struct xhci_trb enable = { .control = (9U << 10) };
    if (!xhci_command(enable, &dev->slot_id) || !dev->slot_id ||
        dev->slot_id > xhci_max_slots) goto fail;

    uint64_t *dcbaa = (uint64_t *)phys_to_virt(xhci_dma.dcbaa_phys);
    dcbaa[dev->slot_id] = dev->output_context_phys;

    uint32_t context_dwords = xhci_context_size / 4U;
    uint32_t *input_context = (uint32_t *)phys_to_virt(dev->input_context_phys);
    uint32_t *slot_context = input_context + context_dwords;
    uint32_t *ep0_context = input_context + context_dwords * 2U;
    input_context[1] = 0x3U; /* Add Slot Context and Default Control EP. */
    slot_context[0] = ((uint32_t)dev->speed << 20) | (1U << 27);
    slot_context[1] = (uint32_t)port_number << 16;
    ep0_context[1] = (3U << 1) | (4U << 3) |
                     ((uint32_t)dev->max_packet0 << 16);
    ep0_context[2] = (uint32_t)(dev->control_ring_phys | 1U);
    ep0_context[3] = (uint32_t)(dev->control_ring_phys >> 32);
    ep0_context[4] = 8U;

    struct xhci_trb address = {
        .parameter = dev->input_context_phys,
        .control = (11U << 10) | ((uint32_t)dev->slot_id << 24)
    };
    if (!xhci_command(address, 0)) goto fail_slot;
    uint32_t *output_context = (uint32_t *)phys_to_virt(dev->output_context_phys);
    /* Output Device Context starts with Slot Context (no input-control ctx). */
    dev->address = (uint8_t)output_context[3U];
    dev->state = USB_STATE_ADDRESS;
    dev->control_cycle = 1;
    dev->control_enqueue = 0;
    /* Transfer rings also start with the producer cycle state set. */
    dev->interrupt_cycle = 1;
    dev->interrupt_enqueue = 0;
    debug_write("usb: addressed root port=");
    debug_write_hex8(port_number);
    debug_write(" slot=");
    debug_write_hex8(dev->slot_id);
    debug_write(" speed=");
    debug_write_hex8(dev->speed);
    debug_write(" address=");
    debug_write_hex8(dev->address);
    debug_write("\n");
    return 1;

fail_slot:
    dcbaa[dev->slot_id] = 0;
fail:
    if (slot) FreePages(slot, 1);
    if (input) FreePages(input, 1);
    if (control) FreePages(control, 1);
    if (interrupt_ring) FreePages(interrupt_ring, 1);
    if (transfer) FreePages(transfer, 1);
    memset(dev, 0, sizeof(*dev));
    return 0;
}

static uint8_t xhci_configure_mouse_endpoint(struct usb_device *dev)
{
    uint8_t ep_num = dev->endpoint_in.bEndpointAddress & 0x0FU;
    uint8_t dci = (uint8_t)(ep_num * 2U + 1U);
    if (!ep_num || dci >= 32 || !dev->interrupt_max_packet) return 0;
    uint32_t dwords = xhci_context_size / 4U;
    uint32_t *in = (uint32_t *)phys_to_virt(dev->input_context_phys);
    uint32_t *out = (uint32_t *)phys_to_virt(dev->output_context_phys);
    memset(in, 0, PAGE_SIZE);
    in[0] = 0; /* No contexts are dropped. */
    in[1] = 1U | (1U << dci); /* Add slot and this endpoint context. */
    /* Input contexts have a control-context prefix; output contexts do not. */
    memcpy(in + dwords, out, xhci_context_size);
    uint32_t *slot = in + dwords;
    uint32_t entries = slot[0] >> 27;
    if (entries < dci) slot[0] = (slot[0] & ~(0x1FU << 27)) | ((uint32_t)dci << 27);
    uint32_t *ep = in + dwords * (1U + dci);
    uint8_t interval = dev->endpoint_in.bInterval;
    if (dev->speed <= 2) {
        uint32_t microframes = (uint32_t)(interval ? interval : 1) * 8U;
        uint8_t exp = 0;
        while ((1U << exp) < microframes && exp < 15) exp++;
        interval = exp ? (uint8_t)(exp - 1U) : 0;
    } else interval = interval ? (uint8_t)(interval - 1U) : 0;
    ep[0] = (uint32_t)interval << 16;
    ep[1] = (3U << 1) | (7U << 3) |
            ((uint32_t)dev->interrupt_max_packet << 16);
    ep[2] = (uint32_t)(dev->interrupt_ring_phys | 1U);
    ep[3] = (uint32_t)(dev->interrupt_ring_phys >> 32);
    ep[4] = dev->interrupt_max_packet |
            ((uint32_t)dev->interrupt_max_packet << 16);
    struct xhci_trb command = {
        .parameter = dev->input_context_phys,
        .control = (12U << 10) | ((uint32_t)dev->slot_id << 24)
    };
    if (!xhci_command(command, 0)) return 0;
    /* Output Device Context uses DCI directly: Slot=0, EP0=1, EP1-IN=3. */
    uint32_t *ep_out = out + dwords * dci;
    debug_write("usb: configured interrupt endpoint DCI=");
    debug_write_hex8(dci);
    debug_write(" packet=");
    debug_write_hex16(dev->interrupt_max_packet);
    debug_write(" context=");
    debug_write_hex32(ep_out[0]);
    debug_write("/");
    debug_write_hex32(ep_out[1]);
    debug_write("/");
    debug_write_hex32(ep_out[2]);
    debug_write("/");
    debug_write_hex32(ep_out[3]);
    debug_write("/");
    debug_write_hex32(ep_out[4]);
    debug_write("\n");
    return 1;
}

static uint8_t xhci_reset_port(uint8_t port_number, volatile uint32_t *portsc)
{
    uint32_t status = *portsc;
    if (!(status & 1U)) return 0;
    uint8_t speed = (uint8_t)((status >> 10) & 0xFU);
    /* Keep power, request a USB2 reset or a USB3 warm reset. */
    *portsc = (status & (1U << 9)) | (speed >= 4 ? (1U << 31) : (1U << 4));
    uint32_t mask = speed >= 4 ? (1U << 31) : (1U << 4);
    if (!xhci_wait_mask(portsc, mask, 0) || !xhci_wait_mask(portsc, 1U << 1, 1))
        return 0;
    debug_write("usb: reset port=");
    debug_write_hex8(port_number);
    debug_write(" speed=");
    debug_write_hex8((uint8_t)((*portsc >> 10) & 0xFU));
    debug_write("\n");
    return 1;
}

static uint8_t xhci_prepare_dma(uint8_t supports_64bit,
                               uint8_t max_slots, uint16_t scratchpads)
{
    if (scratchpads > XHCI_MAX_SCRATCHPADS || max_slots == 0) return 0;

    xhci_dma.dcbaa = xhci_alloc_dma_pages(1, supports_64bit);
    xhci_dma.command_ring = xhci_alloc_dma_pages(1, supports_64bit);
    xhci_dma.event_ring = xhci_alloc_dma_pages(1, supports_64bit);
    xhci_dma.erst = xhci_alloc_dma_pages(1, supports_64bit);
    if (!xhci_dma.dcbaa || !xhci_dma.command_ring || !xhci_dma.event_ring ||
        !xhci_dma.erst) goto fail;

    xhci_dma.dcbaa_phys = (uintptr_t)xhci_dma.dcbaa;
    xhci_dma.command_ring_phys = (uintptr_t)xhci_dma.command_ring;
    xhci_dma.event_ring_phys = (uintptr_t)xhci_dma.event_ring;
    xhci_dma.erst_phys = (uintptr_t)xhci_dma.erst;
    memset((void *)phys_to_virt(xhci_dma.dcbaa_phys), 0, PAGE_SIZE);
    memset((void *)phys_to_virt(xhci_dma.command_ring_phys), 0, PAGE_SIZE);
    memset((void *)phys_to_virt(xhci_dma.event_ring_phys), 0, PAGE_SIZE);
    memset((void *)phys_to_virt(xhci_dma.erst_phys), 0, PAGE_SIZE);

    if (scratchpads) {
        size_t array_pages =
            ((size_t)scratchpads * sizeof(uint64_t) + PAGE_SIZE - 1) / PAGE_SIZE;
        xhci_dma.scratchpad_array =
            xhci_alloc_dma_pages(array_pages, supports_64bit);
        if (!xhci_dma.scratchpad_array) goto fail;
        xhci_dma.scratchpad_array_phys =
            (uintptr_t)xhci_dma.scratchpad_array;
        xhci_dma.scratchpad_array_page_count = (uint16_t)array_pages;
        xhci_dma.scratchpad_count = scratchpads;
        memset((void *)phys_to_virt(xhci_dma.scratchpad_array_phys), 0,
               array_pages * PAGE_SIZE);
        uint64_t *scratchpad_array_virt =
            (uint64_t *)phys_to_virt(xhci_dma.scratchpad_array_phys);
        for (uint16_t i = 0; i < scratchpads; ++i) {
            void *page = xhci_alloc_dma_pages(1, supports_64bit);
            if (!page) goto fail;
            xhci_dma.scratchpad_pages[i] = (uintptr_t)page;
            scratchpad_array_virt[i] = (uintptr_t)page;
            memset((void *)phys_to_virt((uintptr_t)page), 0, PAGE_SIZE);
        }
        ((uint64_t *)phys_to_virt(xhci_dma.dcbaa_phys))[0] =
            xhci_dma.scratchpad_array_phys;
    }

    struct xhci_trb *ring =
        (struct xhci_trb *)phys_to_virt(xhci_dma.command_ring_phys);
    ring[XHCI_RING_TRBS - 1].parameter = xhci_dma.command_ring_phys;
    ring[XHCI_RING_TRBS - 1].status = 0;
    ring[XHCI_RING_TRBS - 1].control = (6U << 10) | (1U << 1) | 1U;
    struct xhci_erst_entry *erst =
        (struct xhci_erst_entry *)phys_to_virt(xhci_dma.erst_phys);
    erst[0].ring_segment_base = xhci_dma.event_ring_phys;
    erst[0].ring_segment_size = XHCI_RING_TRBS;
    erst[0].reserved = 0;
    return 1;

fail:
    xhci_release_dma();
    return 0;
}

static void xhci_disable_bus_master(struct pci_device *dev)
{
    uint16_t command = pci_config_read_uint16(
        dev->bus, dev->device, dev->function, 0x04);
    pci_config_write_uint16(dev->bus, dev->device, dev->function, 0x04,
                            (uint16_t)(command & ~PCI_CMD_BUS_MASTER));
}


/* xHCI controller'ı başlat */
uint8_t usb_xhci_init(struct pci_device *dev)
{
    debug_write("usb: initializing xHCI controller\n");
    
    /* BAR0'dan MMIO base adresini al */
    if (!dev || dev->class_code != USB_CLASS_SERIAL_BUS ||
        dev->subclass != USB_SUBCLASS_USB || dev->prog_if != USB_PROG_IF_XHCI) {
        debug_write("usb: PCI function is not xHCI\n");
        return 0;
    }

    uint32_t bar0 = dev->bar[0];
    if (bar0 == 0 || bar0 == 0xFFFFFFFF || (bar0 & 0x1)) {
        debug_write("usb: invalid or I/O BAR0\n");
        return 0;
    }
    uint8_t bar_type = (bar0 >> 1) & 0x3;
    uint64_t mmio_base_phys = bar0 & ~0xFULL;
    if (bar_type == 0x2) {
        mmio_base_phys |= (uint64_t)dev->bar[1] << 32;
    } else if (bar_type != 0) {
        debug_write("usb: unsupported xHCI BAR type\n");
        return 0;
    }
    uint64_t bar_size = pci_get_bar_size(dev, 0);
    if (mmio_base_phys == 0 || bar_size < 0x40 ||
        bar_size > XHCI_MAX_REGISTER_WINDOW) {
        debug_write("usb: invalid or unsupported xHCI BAR range\n");
        return 0;
    }
    debug_write("usb: xHCI MMIO physical base = 0x");
    debug_write_hex64(mmio_base_phys);
    debug_write("\n");

    struct VirtualMemoryManager *vmm = vmm_get_active();
    uintptr_t mmio_base_virt = 0;
    if (!vmm || !vmm_map_mmio(vmm, (uintptr_t)mmio_base_phys, bar_size,
                              &mmio_base_virt)) {
        debug_write("usb: could not map xHCI MMIO BAR\n");
        return 0;
    }
    pci_enable_memory_space(dev);
    debug_write("usb: xHCI MMIO virtual base = 0x");
    debug_write_hex64(mmio_base_virt);
    debug_write("\n");

    volatile struct xhci_cap_regs *cap_regs =
        (volatile struct xhci_cap_regs *)mmio_base_virt;
    uint8_t caplength = cap_regs->caplength;
    uint32_t dbboff = cap_regs->dbboff & ~0x1FU;
    uint32_t rtsoff = cap_regs->rtsoff & ~0x1FU;

    if (caplength < 0x20 || caplength > XHCI_MAX_CAPABILITY_LENGTH ||
        dbboff < caplength || dbboff > bar_size - sizeof(uint32_t) ||
        rtsoff < caplength || rtsoff > bar_size - 0x40) {
        debug_write("usb: invalid xHCI capability register offsets\n");
        vmm_unmap_mmio(vmm, mmio_base_virt, bar_size);
        return 0;
    }

    uint8_t max_slots = (uint8_t)(cap_regs->hcsparams1 & 0xFFU);
    uint8_t max_ports = (uint8_t)(cap_regs->hcsparams1 >> 24);
    uint16_t scratchpads = (uint16_t)(((cap_regs->hcsparams2 >> 27) & 0x1FU) |
        (((cap_regs->hcsparams2 >> 21) & 0x1FU) << 5));
    uint8_t supports_64bit = (uint8_t)(cap_regs->hccparams1 & 1U);
    uint64_t operational_end = (uint64_t)caplength + 0x400ULL +
                               (uint64_t)max_ports * 0x10ULL;
    if (max_slots == 0 || max_ports == 0 ||
        operational_end > bar_size ||
        !xhci_wait_mask((volatile uint32_t *)(mmio_base_virt + caplength + 4),
                        XHCI_USBSTS_NOT_READY, 0)) {
        debug_write("usb: xHCI controller reports unsupported capabilities\n");
        vmm_unmap_mmio(vmm, mmio_base_virt, bar_size);
        return 0;
    }

    volatile uint32_t *op =
        (volatile uint32_t *)(mmio_base_virt + caplength);
    xhci_mmio = mmio_base_virt;
    xhci_caplength = caplength;
    xhci_doorbell_offset = dbboff;
    xhci_runtime_offset = rtsoff;
    xhci_max_slots = max_slots;
    xhci_context_size = (cap_regs->hccparams1 & (1U << 2)) ? 64 : 32;
    xhci_supports_64bit = supports_64bit;
    xhci_command_enqueue = 0;
    xhci_command_cycle = 1;
    xhci_event_dequeue = 0;
    xhci_event_cycle = 1;
    xhci_mouse_ready = 0;
    if (!(op[1] & XHCI_USBSTS_HALTED)) {
        op[0] &= ~XHCI_USBCMD_RUN;
        if (!xhci_wait_mask(&op[1], XHCI_USBSTS_HALTED, 1)) {
            debug_write("usb: xHCI controller would not halt\n");
            vmm_unmap_mmio(vmm, mmio_base_virt, bar_size);
            return 0;
        }
    }

    op[0] |= XHCI_USBCMD_HCRST;
    if (!xhci_wait_mask(&op[0], XHCI_USBCMD_HCRST, 0) ||
        !xhci_wait_mask(&op[1], XHCI_USBSTS_NOT_READY, 0) ||
        (op[1] & XHCI_USBSTS_HOST_ERROR) || !(op[2] & 1U)) {
        debug_write("usb: xHCI reset or 4 KiB page setup failed\n");
        vmm_unmap_mmio(vmm, mmio_base_virt, bar_size);
        return 0;
    }

    if (!xhci_prepare_dma(supports_64bit, max_slots, scratchpads)) {
        debug_write("usb: could not allocate controller DMA rings\n");
        vmm_unmap_mmio(vmm, mmio_base_virt, bar_size);
        return 0;
    }

    volatile uint64_t *crcr =
        (volatile uint64_t *)(mmio_base_virt + caplength + 0x18);
    volatile uint64_t *dcbaap =
        (volatile uint64_t *)(mmio_base_virt + caplength + 0x30);
    volatile uint32_t *interrupter0 =
        (volatile uint32_t *)(mmio_base_virt + rtsoff + 0x20);
    *dcbaap = xhci_dma.dcbaa_phys;
    *crcr = xhci_dma.command_ring_phys | 1ULL;
    op[14] = max_slots;
    interrupter0[0] = 0; /* polling mode: interrupt enable stays clear */
    interrupter0[1] = 0;
    interrupter0[2] = 1;
    *(volatile uint64_t *)(mmio_base_virt + rtsoff + 0x30) = xhci_dma.erst_phys;
    *(volatile uint64_t *)(mmio_base_virt + rtsoff + 0x38) = xhci_dma.event_ring_phys;
    __asm__ volatile("mfence" ::: "memory");

    pci_enable_bus_master(dev);
    op[0] = XHCI_USBCMD_RUN;
    if (!xhci_wait_mask(&op[1], XHCI_USBSTS_HALTED, 0) ||
        (op[1] & XHCI_USBSTS_HOST_ERROR)) {
        op[0] &= ~XHCI_USBCMD_RUN;
        xhci_disable_bus_master(dev);
        if (xhci_wait_mask(&op[1], XHCI_USBSTS_HALTED, 1)) {
            xhci_release_dma();
            vmm_unmap_mmio(vmm, mmio_base_virt, bar_size);
            debug_write("usb: xHCI controller failed to start; DMA stopped\n");
        } else {
            /* Keep DMA memory and MMIO mapped if the controller may still use them. */
            debug_write("usb: xHCI did not halt; retaining DMA memory and MMIO mapping\n");
        }
        return 0;
    }

    debug_write("usb: caplength=");
    debug_write_hex8(caplength);
    debug_write(" hciversion=0x");
    debug_write_hex16(cap_regs->hciversion);
    debug_write("\n");
    debug_write("usb: command/event rings running; scanning root ports\n");
    uint8_t connected_ports = 0;
    for (uint8_t port = 0; port < max_ports; ++port) {
        volatile uint32_t *portsc = (volatile uint32_t *)(
            mmio_base_virt + caplength + 0x400 + (uint64_t)port * 0x10);
        if (*portsc & 1U) {
            connected_ports++;
            if (!xhci_mouse_ready && xhci_reset_port((uint8_t)(port + 1), portsc) &&
                xhci_address_port((uint8_t)(port + 1), *portsc)) {
                if (usb_enumerate_device(&xhci_usb_mouse) &&
                    xhci_usb_mouse.initialized) {
                    xhci_mouse_ready = 1;
                    usb_device_count = 1;
                }
            }
        }
    }
    debug_write("usb: connected xHCI ports=");
    debug_write_hex8(connected_ports);
    debug_write("\n");
    return 1;
}

/* USB control request gönder */
uint8_t usb_control_request(struct usb_device *dev, uint8_t request_type,
                            uint8_t request, uint16_t value, uint16_t index,
                            uint16_t length, void *data)
{
    return xhci_control_transfer(dev, request_type, request, value, index,
                                 length, data);
}

/* USB device descriptor'ı oku */
uint8_t usb_get_device_descriptor(struct usb_device *dev)
{
    debug_write("usb: getting device descriptor\n");
    uint8_t first[8] = {0};
    if (!usb_control_request(dev, 0x80, USB_REQ_GET_DESCRIPTOR,
                             (USB_DT_DEVICE << 8), 0, sizeof(first), first))
        return 0;
    if (first[0] < sizeof(first) || first[1] != USB_DT_DEVICE) return 0;
    dev->max_packet0 = first[7];
    if (!usb_control_request(dev, 0x80, USB_REQ_GET_DESCRIPTOR, 
                            (USB_DT_DEVICE << 8), 0, 
                            sizeof(struct usb_device_descriptor), 
                            &dev->device_desc)) {
        debug_write("usb: failed to get device descriptor\n");
        return 0;
    }
    
    debug_write("usb: device vendor=0x");
    debug_write_hex16(dev->device_desc.idVendor);
    debug_write(" product=0x");
    debug_write_hex16(dev->device_desc.idProduct);
    debug_write(" class=0x");
    debug_write_hex8(dev->device_desc.bDeviceClass);
    debug_write("\n");
    
    return 1;
}

/* USB device'ı enumerate et */
uint8_t usb_enumerate_device(struct usb_device *dev)
{
    debug_write("usb: enumerating device\n");
    
    dev->state = USB_STATE_ATTACHED;
    
    /* Device descriptor'ı al */
    if (!usb_get_device_descriptor(dev)) {
        return 0;
    }
    
    /* xHCI Address Device command assigns the USB address. */
    dev->state = USB_STATE_ADDRESS;

    uint8_t config_head[9] = {0};
    if (!usb_control_request(dev, 0x80, USB_REQ_GET_DESCRIPTOR,
                            (USB_DT_CONFIG << 8), 0,
                            sizeof(config_head), config_head)) {
        debug_write("usb: failed to get config descriptor\n");
        return 0;
    }
    if (config_head[0] < 9 || config_head[1] != USB_DT_CONFIG) return 0;
    uint16_t total = (uint16_t)(config_head[2] | ((uint16_t)config_head[3] << 8));
    if (total < 9 || total > 512) return 0;
    uint8_t descriptors[512];
    if (!usb_control_request(dev, 0x80, USB_REQ_GET_DESCRIPTOR,
        (USB_DT_CONFIG << 8), 0, total, descriptors)) return 0;
    memcpy(&dev->config_desc, descriptors, sizeof(dev->config_desc));
    uint8_t have_mouse = 0;
    for (uint16_t off = 0; off + 2 <= total;) {
        uint8_t len = descriptors[off];
        uint8_t type = descriptors[off + 1];
        if (len < 2 || off + len > total) return 0;
        if (type == USB_DT_INTERFACE && len >= sizeof(struct usb_interface_descriptor)) {
            struct usb_interface_descriptor iface;
            memcpy(&iface, &descriptors[off], sizeof(iface));
            if (iface.bInterfaceClass == USB_CLASS_HID &&
                iface.bInterfaceSubClass == 1 && iface.bInterfaceProtocol == 2) {
                dev->interface_desc = iface;
                have_mouse = 1;
            } else have_mouse = 0;
        } else if (type == USB_DT_ENDPOINT && have_mouse &&
                   len >= sizeof(struct usb_endpoint_descriptor)) {
            struct usb_endpoint_descriptor ep;
            memcpy(&ep, &descriptors[off], sizeof(ep));
            if ((ep.bEndpointAddress & 0x80U) &&
                (ep.bmAttributes & 3U) == USB_ENDPOINT_XFER_INT) {
                dev->endpoint_in = ep;
                dev->interrupt_max_packet = ep.wMaxPacketSize & 0x7FFU;
                dev->is_hid_mouse = 1;
            }
        }
        off += len;
    }
    
    /* Configuration'u ayarla */
    if (!usb_control_request(dev, 0x00, USB_REQ_SET_CONFIGURATION,
                            dev->config_desc.bConfigurationValue, 0, 0, 0)) {
        debug_write("usb: failed to set configuration\n");
        return 0;
    }
    
    dev->state = USB_STATE_CONFIGURED;
    
    /* HID mouse kontrolü */
    if (dev->is_hid_mouse) {
        debug_write("usb: detected HID device\n");
        
        debug_write("usb: detected USB mouse endpoint=0x");
        debug_write_hex8(dev->endpoint_in.bEndpointAddress);
        debug_write("\n");
        return usb_hid_mouse_init(dev);
    }
    
    debug_write("usb: device enumeration complete\n");
    return 1;
}

/* USB HID mouse başlat */
uint8_t usb_hid_mouse_init(struct usb_device *dev)
{
    if (!dev) return 0;
    debug_write("usb: initializing HID mouse\n");
    
    /* HID mouse için Set Protocol ve Set Idle komutları */
    uint16_t iface = dev->interface_desc.bInterfaceNumber;
    if (!usb_control_request(dev, 0x21, 0x0B, 0, iface, 0, 0)) {
        debug_write("usb: set protocol failed\n");
        return 0;
    }
    if (!usb_control_request(dev, 0x21, 0x0A, 0, iface, 0, 0)) {
        debug_write("usb: set idle failed\n");
        return 0;
    }

    if (!xhci_configure_mouse_endpoint(dev)) {
        debug_write("usb: endpoint configuration failed\n");
        return 0;
    }
    
    dev->initialized = 1;
    debug_write("usb: HID mouse initialized\n");
    return 1;
}

/* USB mouse data işleme (HID report) */
void usb_process_hid_mouse_data(uint8_t *data, uint8_t length)
{
    if (length < 3) {
        return;
    }
    
    /* Standard HID mouse report format:
     * Byte 0: Buttons (bit 0=left, bit 1=right, bit 2=middle)
     * Byte 1: X delta (signed)
     * Byte 2: Y delta (signed)
     */
    
    if (!usb_mouse_active) {
        /* Continue from the cursor position chosen by the desktop at boot. */
        int16_t current_x = 0, current_y = 0;
        if (mouse_get_position(&current_x, &current_y)) {
            usb_mouse_x = current_x;
            usb_mouse_y = current_y;
        }
    }
    uint8_t buttons = data[0];
    int8_t dx = (int8_t)data[1];
    int8_t dy = (int8_t)data[2];
    usb_mouse_active = 1;
    
    /* Mouse durumunu güncelle */
    usb_mouse_dx = dx;
    usb_mouse_dy = dy;
    usb_mouse_buttons = buttons;
    
    /* Pozisyonu güncelle */
    int32_t next_x = (int32_t)usb_mouse_x + dx;
    int32_t next_y = (int32_t)usb_mouse_y + dy;
    
    int16_t mouse_max_x = 32767;
    int16_t mouse_max_y = 32767;
    
    if (next_x < 0) next_x = 0;
    if (next_y < 0) next_y = 0;
    if (next_x > mouse_max_x) next_x = mouse_max_x;
    if (next_y > mouse_max_y) next_y = mouse_max_y;
    
    usb_mouse_x = (int16_t)next_x;
    usb_mouse_y = (int16_t)next_y;
    
    /* PS/2 mouse driver'ına da güncelle */
    mouse_set_position(usb_mouse_x, usb_mouse_y);
    
    /* Keep report processing free of serial I/O so high-rate pointer input
     * does not block xHCI event draining or desktop composition. */
}

/* USB mouse poll */
void usb_mouse_poll(void)
{
    struct usb_device *dev = &xhci_usb_mouse;
    if (!xhci_mouse_ready || !dev->initialized) return;
    struct xhci_trb event;
    while (xhci_next_event(&event)) {
        if (((event.control >> 10) & 0x3FU) != 32U ||
            (uint8_t)(event.control >> 24) != dev->slot_id ||
            ((event.control >> 16) & 0x1FU) !=
                (uint8_t)((dev->endpoint_in.bEndpointAddress & 0x0FU) * 2U + 1U))
            continue;
        dev->interrupt_pending = 0;
        uint8_t code = (uint8_t)(event.status >> 24);
        uint32_t residual = event.status & 0x00FFFFFFU;
        if ((code == 1 || code == 13) && residual <= dev->interrupt_max_packet) {
            uint8_t received = (uint8_t)(dev->interrupt_max_packet - residual);
            usb_process_hid_mouse_data(
                (uint8_t *)phys_to_virt(dev->interrupt_buffer_phys), received);
        }
    }
    xhci_submit_mouse_read(dev);

    /* A missing Transfer Event means either the controller never consumed
     * the Normal TRB or it could not schedule the endpoint. Snapshot the
     * controller and ring once without flooding the debug console. */
    if (dev->interrupt_pending && !xhci_mouse_diag_done) {
        uint32_t dwords = xhci_context_size / 4U;
        uint32_t *out = (uint32_t *)phys_to_virt(dev->output_context_phys);
        uint32_t dci = (dev->endpoint_in.bEndpointAddress & 0x0FU) * 2U + 1U;
        uint32_t *ep_out = out + dwords * dci;
        struct xhci_trb *transfer = xhci_ring_cpu(dev->interrupt_ring_phys);
        struct xhci_trb *events = xhci_ring_cpu(xhci_dma.event_ring_phys);
        debug_write("usb: mouse diag ep_state=");
        debug_write_hex32(ep_out[0]);
        debug_write(" dequeue=");
        debug_write_hex32(ep_out[2]);
        debug_write(" trb_control=");
        debug_write_hex32(transfer[0].control);
        debug_write(" event_next=");
        debug_write_hex32(events[xhci_event_dequeue].control);
        debug_write(" event_cycle=");
        debug_write_hex8(xhci_event_cycle);
        debug_write("\n");
        xhci_mouse_diag_done = 1;
    }
}

/* USB mouse pozisyonunu oku */
uint8_t usb_mouse_get_position(int16_t *x, int16_t *y)
{
    if (!x || !y || !usb_mouse_active) {
        return 0;
    }
    
    *x = usb_mouse_x;
    *y = usb_mouse_y;
    return 1;
}

/* USB mouse delta'yı oku */
uint8_t usb_mouse_get_delta(int8_t *dx, int8_t *dy)
{
    if (!dx || !dy || !usb_mouse_active) {
        return 0;
    }
    
    *dx = usb_mouse_dx;
    *dy = usb_mouse_dy;
    
    /* Delta'yı sıfırla */
    usb_mouse_dx = 0;
    usb_mouse_dy = 0;
    
    return 1;
}

/* USB mouse buton durumunu oku */
uint8_t usb_mouse_get_buttons(void)
{
    return usb_mouse_active ? usb_mouse_buttons : 0;
}

/* USB driver başlat */
uint8_t usb_init(void)
{
    debug_write("usb: initializing USB driver\n");
    
    usb_device_count = 0;
    
    /* PCI'dan xHCI controller'ı ara; USB 1.x/2.0 UHCI/OHCI/EHCI
     * function'larını yanlışlıkla xHCI gibi başlatma. */
    struct pci_device dev;
    uint8_t controller_index = 0;
    while (pci_get_device(&dev, USB_CLASS_SERIAL_BUS, USB_SUBCLASS_USB,
                          controller_index++)) {
        if (dev.prog_if != USB_PROG_IF_XHCI) continue;
        debug_write("usb: found xHCI controller\n");
        debug_write("usb: vendor=0x");
        debug_write_hex16(dev.vendor_id);
        debug_write(" device=0x");
        debug_write_hex16(dev.device_id);
        debug_write("\n");
        
        /* xHCI controller initialization - güvenli bir şekilde dene */
        uint8_t xhci_success = usb_xhci_init(&dev);
        if (!xhci_success) {
            debug_write("usb: xHCI support is unavailable; keeping PS/2 input\n");
            continue;
        }

        /* No USB device is registered until real enumeration succeeds. */
        return 1;
    }
    debug_write("usb: no usable xHCI controller found; using PS/2 input\n");
    
    debug_write("usb: USB driver initialized, found ");
    debug_write_hex8(usb_device_count);
    debug_write(" devices\n");
    
    return usb_device_count > 0;
}

/* USB driver framework entegrasyonu */
static uint8_t usb_driver_init(void)
{
    return usb_init();
}

/* USB driver yapısı */
struct wistar_driver usb_driver = {
    .name = "usb",
    .os_name = "WistarOS",
    .type = WISTAR_DRIVER_USB,
    .state = WISTAR_DRIVER_STATE_UNINITIALIZED,
    .version = {1, 0, 0, "Initial xHCI USB driver"},
    .irq = 0,  /* xHCI IRQ PCI'dan dinamik atanır */
    .vendor_id = 0,
    .device_id = 0,
    .init = usb_driver_init,
    .deinit = 0,
    .irq_handler = 0,
    .ioctl = 0
};
