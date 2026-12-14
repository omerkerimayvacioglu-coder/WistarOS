#include "virtio_gpu.h"

#include "../../include/debug.h"
#include "../../include/pci.h"
#include "../../memory/hhdm.h"
#include "../../memory/memory.h"
#include "../../memory/vmm.h"

#include <stddef.h>

#define VIRTIO_VENDOR_ID 0x1AF4
#define VIRTIO_GPU_DEVICE_ID 0x1050

#define PCI_STATUS_OFFSET 0x06
#define PCI_CAP_PTR_OFFSET 0x34
#define PCI_STATUS_CAP_LIST 0x10
#define PCI_CAP_VENDOR 0x09

#define VIRTIO_PCI_CAP_COMMON 1
#define VIRTIO_PCI_CAP_NOTIFY 2
#define VIRTIO_PCI_CAP_DEVICE 4

#define VIRTIO_COMMON_DEVICE_FEATURE_SELECT 0
#define VIRTIO_COMMON_DEVICE_FEATURE 4
#define VIRTIO_COMMON_DRIVER_FEATURE_SELECT 8
#define VIRTIO_COMMON_DRIVER_FEATURE 12
#define VIRTIO_COMMON_NUM_QUEUES 18
#define VIRTIO_COMMON_DEVICE_STATUS 20
#define VIRTIO_COMMON_QUEUE_SELECT 22
#define VIRTIO_COMMON_QUEUE_SIZE 24
#define VIRTIO_COMMON_QUEUE_ENABLE 28
#define VIRTIO_COMMON_QUEUE_NOTIFY_OFF 30
#define VIRTIO_COMMON_QUEUE_DESC 32
#define VIRTIO_COMMON_QUEUE_DRIVER 40
#define VIRTIO_COMMON_QUEUE_DEVICE 48

#define VIRTIO_STATUS_ACKNOWLEDGE 1
#define VIRTIO_STATUS_DRIVER 2
#define VIRTIO_STATUS_DRIVER_OK 4
#define VIRTIO_STATUS_FEATURES_OK 8
#define VIRTIO_STATUS_FAILED 128
#define VIRTIO_F_VERSION_1 32

#define VIRTQ_SIZE_MAX 64
#define VIRTQ_DESC_NEXT 1
#define VIRTQ_DESC_WRITE 2
#define VIRTQ_TIMEOUT 50000000u

#define GPU_CMD_GET_DISPLAY_INFO 0x0100
#define GPU_CMD_RESOURCE_CREATE_2D 0x0101
#define GPU_CMD_SET_SCANOUT 0x0103
#define GPU_CMD_RESOURCE_FLUSH 0x0104
#define GPU_CMD_TRANSFER_TO_HOST_2D 0x0105
#define GPU_CMD_RESOURCE_ATTACH_BACKING 0x0106
#define GPU_RESP_OK_NODATA 0x1100
#define GPU_RESP_OK_DISPLAY_INFO 0x1101
#define GPU_FORMAT_B8G8R8X8_UNORM 2
#define GPU_RESOURCE_ID 1

struct virtio_pci_region {
    uintptr_t base;
    uint32_t length;
};

struct virtq_desc {
    uint64_t address;
    uint32_t length;
    uint16_t flags;
    uint16_t next;
};

struct virtq_used_element {
    uint32_t id;
    uint32_t length;
};

struct virtio_gpu_ctrl_hdr {
    uint32_t type;
    uint32_t flags;
    uint64_t fence_id;
    uint32_t context_id;
    uint8_t ring_idx;
    uint8_t padding[3];
};

struct virtio_gpu_rect {
    uint32_t x;
    uint32_t y;
    uint32_t width;
    uint32_t height;
};

struct virtio_gpu_display_one {
    struct virtio_gpu_rect rect;
    uint32_t enabled;
    uint32_t flags;
};

struct virtio_gpu_display_info {
    struct virtio_gpu_ctrl_hdr header;
    struct virtio_gpu_display_one scanouts[16];
};

struct virtio_gpu_resource_create_2d {
    struct virtio_gpu_ctrl_hdr header;
    uint32_t resource_id;
    uint32_t format;
    uint32_t width;
    uint32_t height;
};

struct virtio_gpu_resource_attach_backing {
    struct virtio_gpu_ctrl_hdr header;
    uint32_t resource_id;
    uint32_t entry_count;
    uint64_t address;
    uint32_t length;
    uint32_t padding;
};

struct virtio_gpu_set_scanout {
    struct virtio_gpu_ctrl_hdr header;
    struct virtio_gpu_rect rect;
    uint32_t scanout_id;
    uint32_t resource_id;
};

struct virtio_gpu_transfer_to_host_2d {
    struct virtio_gpu_ctrl_hdr header;
    struct virtio_gpu_rect rect;
    uint64_t offset;
    uint32_t resource_id;
    uint32_t padding;
};

struct virtio_gpu_resource_flush {
    struct virtio_gpu_ctrl_hdr header;
    struct virtio_gpu_rect rect;
    uint32_t resource_id;
    uint32_t padding;
};

static struct VirtualMemoryManager *gpu_vmm;
static struct pci_device gpu_pci;
static uintptr_t common_cfg;
static uintptr_t notify_cfg;
static uintptr_t device_cfg;
static uint32_t notify_multiplier;
static uint32_t notify_region_length;
static struct virtq_desc *queue_desc;
static volatile uint16_t *queue_avail_flags;
static volatile uint16_t *queue_avail_index;
static volatile uint16_t *queue_avail_ring;
static volatile uint16_t *queue_used_index;
static volatile struct virtq_used_element *queue_used_ring;
static uint16_t queue_size;
static uint16_t queue_last_used;
static uintptr_t queue_notify;
static void *queue_memory;
static uint64_t framebuffer_phys;
static void *framebuffer_virt;
static uint64_t framebuffer_bytes;
static uint64_t framebuffer_alloc_bytes;
static size_t framebuffer_pages;
static uint32_t framebuffer_width;
static uint32_t framebuffer_height;
static uint8_t gpu_active;

static uint8_t command_buffer[1024] __attribute__((aligned(16)));
static uint8_t response_buffer[1024] __attribute__((aligned(16)));

static void byte_zero(void *memory, size_t size)
{
    volatile uint8_t *out = (volatile uint8_t *)memory;
    while (size--)
        *out++ = 0;
}

static void byte_copy(void *destination, const void *source, size_t size)
{
    uint8_t *out = (uint8_t *)destination;
    const uint8_t *in = (const uint8_t *)source;
    for (size_t i = 0; i < size; ++i)
        out[i] = in[i];
}

static void dma_barrier(void)
{
    __asm__ volatile("mfence" ::: "memory");
}

static uint32_t mmio_read32(uintptr_t address)
{
    return *(volatile uint32_t *)address;
}

static void mmio_write32(uintptr_t address, uint32_t value)
{
    *(volatile uint32_t *)address = value;
}

static uint16_t mmio_read16(uintptr_t address)
{
    return *(volatile uint16_t *)address;
}

static void mmio_write16(uintptr_t address, uint16_t value)
{
    *(volatile uint16_t *)address = value;
}

static void mmio_write64(uintptr_t address, uint64_t value)
{
    *(volatile uint32_t *)address = (uint32_t)value;
    *(volatile uint32_t *)(address + 4) = (uint32_t)(value >> 32);
}

static uint8_t map_region(uint8_t bar, uint32_t offset, uint32_t length,
                          uintptr_t *mapped)
{
    if (!mapped || bar >= 6 || !length || offset > UINT32_MAX - length)
        return 0;

    uint32_t raw = gpu_pci.bar[bar];
    if (!raw || raw == 0xFFFFFFFFu || (raw & 1u))
        return 0;

    uint32_t memory_type = (raw >> 1) & 3u;
    uint64_t physical = (uint64_t)(raw & ~0xFu);
    if (memory_type == 2u) {
        if (bar >= 5)
            return 0;
        uint32_t high = pci_config_read_uint32((uint8_t)gpu_pci.bus,
                                               gpu_pci.device,
                                               gpu_pci.function,
                                               (uint8_t)(0x10 + (bar + 1) * 4));
        physical |= (uint64_t)high << 32;
    } else if (memory_type != 0u) {
        return 0;
    }

    if (!physical || physical > UINT64_MAX - offset)
        return 0;

    pci_enable_memory_space(&gpu_pci);
    uintptr_t mapped_base = 0;
    if (!vmm_map_mmio(gpu_vmm, (uintptr_t)(physical + offset), length,
                      &mapped_base))
        return 0;
    *mapped = mapped_base;
    return 1;
}

static uint8_t find_capabilities(void)
{
    uint16_t status = pci_config_read_uint16((uint8_t)gpu_pci.bus,
                                             gpu_pci.device,
                                             gpu_pci.function,
                                             PCI_STATUS_OFFSET);
    if (!(status & PCI_STATUS_CAP_LIST))
        return 0;

    uint8_t cap = pci_config_read_uint8((uint8_t)gpu_pci.bus,
                                        gpu_pci.device,
                                        gpu_pci.function,
                                        PCI_CAP_PTR_OFFSET) & 0xFCu;
    struct virtio_pci_region common = {0};
    struct virtio_pci_region notify = {0};
    struct virtio_pci_region device = {0};

    for (uint8_t count = 0; cap && count < 48; ++count) {
        if (cap < 0x40 || cap > 0xFC || (cap & 3u))
            return 0;

        uint8_t id = pci_config_read_uint8((uint8_t)gpu_pci.bus,
                                           gpu_pci.device,
                                           gpu_pci.function, cap);
        uint8_t next = pci_config_read_uint8((uint8_t)gpu_pci.bus,
                                             gpu_pci.device,
                                             gpu_pci.function,
                                             (uint8_t)(cap + 1)) & 0xFCu;
        uint8_t cap_len = pci_config_read_uint8((uint8_t)gpu_pci.bus,
                                                gpu_pci.device,
                                                gpu_pci.function,
                                                (uint8_t)(cap + 2));
        if (id == PCI_CAP_VENDOR && cap_len >= 16) {
            uint8_t type = pci_config_read_uint8((uint8_t)gpu_pci.bus,
                                                 gpu_pci.device,
                                                 gpu_pci.function,
                                                 (uint8_t)(cap + 3));
            uint8_t bar = pci_config_read_uint8((uint8_t)gpu_pci.bus,
                                                gpu_pci.device,
                                                gpu_pci.function,
                                                (uint8_t)(cap + 4));
            uint32_t offset = pci_config_read_uint32((uint8_t)gpu_pci.bus,
                                                     gpu_pci.device,
                                                     gpu_pci.function,
                                                     (uint8_t)(cap + 8));
            uint32_t length = pci_config_read_uint32((uint8_t)gpu_pci.bus,
                                                     gpu_pci.device,
                                                     gpu_pci.function,
                                                     (uint8_t)(cap + 12));
            uintptr_t mapped = 0;
            if (type == VIRTIO_PCI_CAP_NOTIFY) {
                if (cap_len < 20 || cap > 0xEC || !length ||
                    !map_region(bar, offset, length, &mapped))
                    return 0;
                notify_multiplier = pci_config_read_uint32((uint8_t)gpu_pci.bus,
                                                           gpu_pci.device,
                                                           gpu_pci.function,
                                                           (uint8_t)(cap + 16));
                notify_region_length = length;
                notify = (struct virtio_pci_region){ mapped, length };
            } else if (type == VIRTIO_PCI_CAP_COMMON) {
                if (!map_region(bar, offset, length, &mapped))
                    return 0;
                common = (struct virtio_pci_region){ mapped, length };
            } else if (type == VIRTIO_PCI_CAP_DEVICE) {
                if (!map_region(bar, offset, length, &mapped))
                    return 0;
                device = (struct virtio_pci_region){ mapped, length };
            }
        }
        cap = next;
    }

    if (!common.base || common.length < 56 || !notify.base ||
        !device.base || device.length < 12)
        return 0;

    common_cfg = common.base;
    notify_cfg = notify.base;
    device_cfg = device.base;
    return 1;
}

static uint8_t negotiate_features(void)
{
    uint8_t status = VIRTIO_STATUS_ACKNOWLEDGE | VIRTIO_STATUS_DRIVER;
    *(volatile uint8_t *)(common_cfg + VIRTIO_COMMON_DEVICE_STATUS) = status;

    mmio_write32(common_cfg + VIRTIO_COMMON_DEVICE_FEATURE_SELECT, 0);
    uint32_t features_low = mmio_read32(common_cfg + VIRTIO_COMMON_DEVICE_FEATURE);
    mmio_write32(common_cfg + VIRTIO_COMMON_DEVICE_FEATURE_SELECT, 1);
    uint32_t features_high = mmio_read32(common_cfg + VIRTIO_COMMON_DEVICE_FEATURE);
    (void)features_low;
    if (!(features_high & (1u << (VIRTIO_F_VERSION_1 - 32))))
        goto fail;

    mmio_write32(common_cfg + VIRTIO_COMMON_DRIVER_FEATURE_SELECT, 0);
    mmio_write32(common_cfg + VIRTIO_COMMON_DRIVER_FEATURE, 0);
    mmio_write32(common_cfg + VIRTIO_COMMON_DRIVER_FEATURE_SELECT, 1);
    mmio_write32(common_cfg + VIRTIO_COMMON_DRIVER_FEATURE,
                 1u << (VIRTIO_F_VERSION_1 - 32));

    status |= VIRTIO_STATUS_FEATURES_OK;
    *(volatile uint8_t *)(common_cfg + VIRTIO_COMMON_DEVICE_STATUS) = status;
    if (!(*(volatile uint8_t *)(common_cfg + VIRTIO_COMMON_DEVICE_STATUS) &
          VIRTIO_STATUS_FEATURES_OK))
        goto fail;
    return 1;

fail:
    *(volatile uint8_t *)(common_cfg + VIRTIO_COMMON_DEVICE_STATUS) =
        status | VIRTIO_STATUS_FAILED;
    return 0;
}

static uint8_t initialize_control_queue(void)
{
    if (mmio_read16(common_cfg + VIRTIO_COMMON_NUM_QUEUES) < 1)
        return 0;

    mmio_write16(common_cfg + VIRTIO_COMMON_QUEUE_SELECT, 0);
    uint16_t max_size = mmio_read16(common_cfg + VIRTIO_COMMON_QUEUE_SIZE);
    if (max_size < 2)
        return 0;
    queue_size = max_size < VIRTQ_SIZE_MAX ? max_size : VIRTQ_SIZE_MAX;
    uint16_t power_of_two = 1;
    while ((uint16_t)(power_of_two << 1) <= queue_size)
        power_of_two <<= 1;
    queue_size = power_of_two;

    void *queue_phys = AllocPagesBelow(1, 0xFFFFFFFFULL);
    if (!queue_phys)
        return 0;
    queue_memory = (void *)phys_to_virt((uintptr_t)queue_phys);
    byte_zero(queue_memory, PAGE_SIZE);

    queue_desc = (struct virtq_desc *)queue_memory;
    uint64_t desc_bytes = (uint64_t)queue_size * sizeof(struct virtq_desc);
    uint64_t avail_offset = desc_bytes;
    uint64_t used_offset = (avail_offset + 4u + 2u * queue_size + 3u) & ~3ULL;
    queue_avail_flags = (volatile uint16_t *)((uint8_t *)queue_memory + avail_offset);
    queue_avail_index = queue_avail_flags + 1;
    queue_avail_ring = queue_avail_index + 1;
    queue_used_index = (volatile uint16_t *)((uint8_t *)queue_memory + used_offset + 2);
    queue_used_ring = (volatile struct virtq_used_element *)(
        (uint8_t *)queue_memory + used_offset + 4);
    queue_last_used = 0;
    *queue_avail_flags = 1;

    mmio_write16(common_cfg + VIRTIO_COMMON_QUEUE_SIZE, queue_size);
    mmio_write64(common_cfg + VIRTIO_COMMON_QUEUE_DESC, (uintptr_t)queue_phys);
    mmio_write64(common_cfg + VIRTIO_COMMON_QUEUE_DRIVER,
                 (uintptr_t)queue_phys + avail_offset);
    mmio_write64(common_cfg + VIRTIO_COMMON_QUEUE_DEVICE,
                 (uintptr_t)queue_phys + used_offset);

    uint16_t notify_offset = mmio_read16(common_cfg + VIRTIO_COMMON_QUEUE_NOTIFY_OFF);
    uint64_t notify_byte_offset = (uint64_t)notify_offset * notify_multiplier;
    if (notify_byte_offset > UINTPTR_MAX - notify_cfg ||
        notify_byte_offset + 2 > notify_region_length)
        return 0;
    queue_notify = notify_cfg + (uintptr_t)notify_byte_offset;
    dma_barrier();
    mmio_write16(common_cfg + VIRTIO_COMMON_QUEUE_ENABLE, 1);
    return mmio_read16(common_cfg + VIRTIO_COMMON_QUEUE_ENABLE) == 1;
}

static uint64_t physical_address(const void *address)
{
    return vmm_translate(gpu_vmm, (uintptr_t)address);
}

static uint8_t submit_command(const void *request, uint32_t request_size,
                              uint32_t response_size, uint32_t expected_response)
{
    if (!request || request_size > sizeof(command_buffer) ||
        response_size > sizeof(response_buffer) || queue_size < 2)
        return 0;

    uint64_t command_phys = physical_address(command_buffer);
    uint64_t response_phys = physical_address(response_buffer);
    if (!command_phys || !response_phys)
        return 0;

    byte_zero(command_buffer, sizeof(command_buffer));
    byte_zero(response_buffer, sizeof(response_buffer));
    byte_copy(command_buffer, request, request_size);

    queue_desc[0].address = command_phys;
    queue_desc[0].length = request_size;
    queue_desc[0].flags = VIRTQ_DESC_NEXT;
    queue_desc[0].next = 1;
    queue_desc[1].address = response_phys;
    queue_desc[1].length = response_size;
    queue_desc[1].flags = VIRTQ_DESC_WRITE;
    queue_desc[1].next = 0;

    uint16_t avail = *queue_avail_index;
    queue_avail_ring[avail % queue_size] = 0;
    dma_barrier();
    *queue_avail_index = (uint16_t)(avail + 1);
    dma_barrier();
    mmio_write16(queue_notify, 0);

    uint32_t spin;
    for (spin = 0; spin < VIRTQ_TIMEOUT; ++spin) {
        if (*queue_used_index != queue_last_used)
            break;
        __asm__ volatile("pause");
    }
    if (spin == VIRTQ_TIMEOUT) {
        debug_write("virtio-gpu: control queue timed out\n");
        return 0;
    }

    dma_barrier();
    uint16_t used_slot = queue_last_used % queue_size;
    uint32_t used_id = queue_used_ring[used_slot].id;
    uint32_t used_length = queue_used_ring[used_slot].length;
    queue_last_used++;
    if (used_id != 0 ||
        used_length < sizeof(struct virtio_gpu_ctrl_hdr) ||
        used_length > response_size)
        return 0;

    struct virtio_gpu_ctrl_hdr *response =
        (struct virtio_gpu_ctrl_hdr *)response_buffer;
    if (response->type != expected_response) {
        debug_write("virtio-gpu: command response type=0x");
        debug_write_hex32(response->type);
        debug_write(" expected=0x");
        debug_write_hex32(expected_response);
        debug_write("\n");
        return 0;
    }
    return 1;
}

static void initialize_header(struct virtio_gpu_ctrl_hdr *header,
                              uint32_t command)
{
    byte_zero(header, sizeof(*header));
    header->type = command;
}

static uint8_t query_display(uint32_t expected_width,
                             uint32_t expected_height)
{
    struct virtio_gpu_ctrl_hdr request;
    initialize_header(&request, GPU_CMD_GET_DISPLAY_INFO);
    if (!submit_command(&request, sizeof(request),
                       sizeof(struct virtio_gpu_display_info),
                       GPU_RESP_OK_DISPLAY_INFO))
        return 0;

    struct virtio_gpu_display_info *info =
        (struct virtio_gpu_display_info *)response_buffer;
    if (!info->scanouts[0].enabled) {
        debug_write("virtio-gpu: scanout 0 is disabled\n");
        return 0;
    }
    if (info->scanouts[0].rect.width != expected_width ||
        info->scanouts[0].rect.height != expected_height) {
        debug_write("virtio-gpu: scanout and framebuffer sizes differ\n");
        return 0;
    }
    debug_write("virtio-gpu: scanout 0 is ");
    debug_write_hex32(info->scanouts[0].rect.width);
    debug_write("x");
    debug_write_hex32(info->scanouts[0].rect.height);
    debug_write("\n");
    return 1;
}

static uint8_t create_scanout_resource(void)
{
    struct virtio_gpu_resource_create_2d create;
    byte_zero(&create, sizeof(create));
    initialize_header(&create.header, GPU_CMD_RESOURCE_CREATE_2D);
    create.resource_id = GPU_RESOURCE_ID;
    create.format = GPU_FORMAT_B8G8R8X8_UNORM;
    create.width = framebuffer_width;
    create.height = framebuffer_height;
    if (!submit_command(&create, sizeof(create), sizeof(struct virtio_gpu_ctrl_hdr),
                        GPU_RESP_OK_NODATA))
        return 0;

    struct virtio_gpu_resource_attach_backing attach;
    byte_zero(&attach, sizeof(attach));
    initialize_header(&attach.header, GPU_CMD_RESOURCE_ATTACH_BACKING);
    attach.resource_id = GPU_RESOURCE_ID;
    attach.entry_count = 1;
    attach.address = framebuffer_phys;
    attach.length = (uint32_t)framebuffer_alloc_bytes;
    if (!submit_command(&attach, sizeof(attach), sizeof(struct virtio_gpu_ctrl_hdr),
                        GPU_RESP_OK_NODATA))
        return 0;

    struct virtio_gpu_transfer_to_host_2d transfer;
    byte_zero(&transfer, sizeof(transfer));
    initialize_header(&transfer.header, GPU_CMD_TRANSFER_TO_HOST_2D);
    transfer.rect = (struct virtio_gpu_rect){0, 0, framebuffer_width,
                                             framebuffer_height};
    transfer.resource_id = GPU_RESOURCE_ID;
    if (!submit_command(&transfer, sizeof(transfer), sizeof(struct virtio_gpu_ctrl_hdr),
                        GPU_RESP_OK_NODATA))
        return 0;

    struct virtio_gpu_set_scanout scanout;
    byte_zero(&scanout, sizeof(scanout));
    initialize_header(&scanout.header, GPU_CMD_SET_SCANOUT);
    scanout.rect = (struct virtio_gpu_rect){0, 0, framebuffer_width,
                                            framebuffer_height};
    scanout.scanout_id = 0;
    scanout.resource_id = GPU_RESOURCE_ID;
    if (!submit_command(&scanout, sizeof(scanout), sizeof(struct virtio_gpu_ctrl_hdr),
                        GPU_RESP_OK_NODATA))
        return 0;

    struct virtio_gpu_resource_flush flush;
    byte_zero(&flush, sizeof(flush));
    initialize_header(&flush.header, GPU_CMD_RESOURCE_FLUSH);
    flush.rect = (struct virtio_gpu_rect){0, 0, framebuffer_width,
                                          framebuffer_height};
    flush.resource_id = GPU_RESOURCE_ID;
    return submit_command(&flush, sizeof(flush), sizeof(struct virtio_gpu_ctrl_hdr),
                          GPU_RESP_OK_NODATA);
}

uint8_t virtio_gpu_init(struct VirtualMemoryManager *vmm,
                        uint32_t width, uint32_t height, uint32_t pitch)
{
    gpu_active = 0;
    if (!vmm || !width || !height ||
        (uint64_t)pitch < (uint64_t)width * sizeof(uint32_t) ||
        (pitch & (sizeof(uint32_t) - 1U)) != 0) {
        debug_write("virtio-gpu: unsupported framebuffer geometry\n");
        return 0;
    }
    if (!pci_get_device_by_id(&gpu_pci, VIRTIO_VENDOR_ID,
                              VIRTIO_GPU_DEVICE_ID, 0)) {
        debug_write("virtio-gpu: PCI device not found\n");
        return 0;
    }

    gpu_vmm = vmm;
    common_cfg = notify_cfg = device_cfg = 0;
    notify_multiplier = 0;
    notify_region_length = 0;
    if (!find_capabilities()) {
        debug_write("virtio-gpu: required PCI capabilities unavailable\n");
        return 0;
    }

    pci_enable_bus_master(&gpu_pci);
    *(volatile uint8_t *)(common_cfg + VIRTIO_COMMON_DEVICE_STATUS) = 0;
    if (*(volatile uint8_t *)(common_cfg + VIRTIO_COMMON_DEVICE_STATUS) != 0) {
        debug_write("virtio-gpu: device reset failed\n");
        return 0;
    }
    if (!negotiate_features() || !initialize_control_queue()) {
        debug_write("virtio-gpu: transport initialization failed\n");
        return 0;
    }

    uint8_t status = *(volatile uint8_t *)(common_cfg + VIRTIO_COMMON_DEVICE_STATUS);
    status |= VIRTIO_STATUS_DRIVER_OK;
    *(volatile uint8_t *)(common_cfg + VIRTIO_COMMON_DEVICE_STATUS) = status;

    if (mmio_read32(device_cfg + 8) < 1) {
        debug_write("virtio-gpu: device reports no scanouts\n");
        return 0;
    }

    if (!query_display(width, height))
        return 0;

    framebuffer_width = width;
    framebuffer_height = height;
    uint64_t pixel_count = (uint64_t)width * height;
    if (pixel_count > UINT64_MAX / sizeof(uint32_t)) {
        debug_write("virtio-gpu: framebuffer size calculation overflow\n");
        return 0;
    }
    framebuffer_bytes = pixel_count * sizeof(uint32_t);
    if (framebuffer_bytes > UINT32_MAX) {
        debug_write("virtio-gpu: framebuffer is too large\n");
        return 0;
    }
    framebuffer_alloc_bytes =
        (framebuffer_bytes + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
    if (framebuffer_alloc_bytes > UINT32_MAX) {
        debug_write("virtio-gpu: page-aligned framebuffer exceeds DMA limit\n");
        return 0;
    }
    framebuffer_pages = (size_t)(framebuffer_alloc_bytes / PAGE_SIZE);
    void *physical = AllocPagesBelow(framebuffer_pages, 0xFFFFFFFFULL);
    if (!physical) {
        debug_write("virtio-gpu: DMA framebuffer allocation failed\n");
        return 0;
    }
    framebuffer_phys = (uintptr_t)physical;
    framebuffer_virt = (void *)phys_to_virt(framebuffer_phys);
    byte_zero(framebuffer_virt, (size_t)framebuffer_alloc_bytes);

    if (!create_scanout_resource()) {
        debug_write("virtio-gpu: resource/scanout setup failed\n");
        return 0;
    }

    gpu_active = 1;
    debug_write("virtio-gpu: 2D scanout backend active\n");
    return 1;
}

uint8_t virtio_gpu_is_active(void)
{
    return gpu_active;
}

uint8_t virtio_gpu_present_frame(void)
{
    wgf_rect_t full = {0, 0, framebuffer_width, framebuffer_height};
    return virtio_gpu_present_rect(&full);
}

uint8_t virtio_gpu_present_rect(const wgf_rect_t *rect)
{
    if (!gpu_active || !rect)
        return 0;

    int64_t x0 = rect->x;
    int64_t y0 = rect->y;
    int64_t x1 = x0 + (int64_t)rect->width;
    int64_t y1 = y0 + (int64_t)rect->height;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > framebuffer_width) x1 = framebuffer_width;
    if (y1 > framebuffer_height) y1 = framebuffer_height;
    if (x0 >= x1 || y0 >= y1)
        return 1;

    struct virtio_gpu_rect region = {
        (uint32_t)x0, (uint32_t)y0,
        (uint32_t)(x1 - x0), (uint32_t)(y1 - y0)
    };

    struct virtio_gpu_transfer_to_host_2d transfer;
    byte_zero(&transfer, sizeof(transfer));
    initialize_header(&transfer.header, GPU_CMD_TRANSFER_TO_HOST_2D);
    transfer.rect = region;
    transfer.resource_id = GPU_RESOURCE_ID;
    if (!submit_command(&transfer, sizeof(transfer), sizeof(struct virtio_gpu_ctrl_hdr),
                        GPU_RESP_OK_NODATA))
        return 0;

    struct virtio_gpu_resource_flush flush;
    byte_zero(&flush, sizeof(flush));
    initialize_header(&flush.header, GPU_CMD_RESOURCE_FLUSH);
    flush.rect = region;
    flush.resource_id = GPU_RESOURCE_ID;
    return submit_command(&flush, sizeof(flush), sizeof(struct virtio_gpu_ctrl_hdr),
                          GPU_RESP_OK_NODATA);
}

uint8_t virtio_gpu_present_buffer(const void *pixels,
                                 uint32_t width, uint32_t height,
                                 uint64_t pitch,
                                 const wgf_rect_t *damage)
{
    uint64_t tight_pitch = (uint64_t)framebuffer_width * sizeof(uint32_t);
    if (!gpu_active || !pixels || !damage ||
        width != framebuffer_width || height != framebuffer_height ||
        pitch < (uint64_t)framebuffer_width * sizeof(uint32_t) ||
        (pitch & (sizeof(uint32_t) - 1U)) != 0 ||
        pitch > UINT64_MAX / height || !framebuffer_virt ||
        (pixels == framebuffer_virt && pitch != tight_pitch))
        return 0;

    int64_t x0 = damage->x;
    int64_t y0 = damage->y;
    int64_t x1 = x0 + (int64_t)damage->width;
    int64_t y1 = y0 + (int64_t)damage->height;
    if (x0 < 0 || y0 < 0 || x1 > framebuffer_width ||
        y1 > framebuffer_height || x0 >= x1 || y0 >= y1)
        return 0;

    if (pixels != framebuffer_virt) {
        uint64_t row_bytes = (uint64_t)damage->width * sizeof(uint32_t);
        for (uint32_t row = 0; row < damage->height; ++row) {
            uint64_t y = (uint64_t)(uint32_t)damage->y + row;
            uint64_t offset = y * framebuffer_width + (uint32_t)damage->x;
            const uint8_t *source = (const uint8_t *)pixels +
                                    y * pitch +
                                    (uint64_t)(uint32_t)damage->x * sizeof(uint32_t);
            byte_copy((uint8_t *)framebuffer_virt + offset * sizeof(uint32_t),
                      source, (size_t)row_bytes);
        }
    }
    return virtio_gpu_present_rect(damage);
}

void *virtio_gpu_framebuffer(void)
{
    return framebuffer_virt;
}

uint64_t virtio_gpu_framebuffer_size(void)
{
    return framebuffer_alloc_bytes;
}
