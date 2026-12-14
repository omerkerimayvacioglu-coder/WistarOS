#ifndef WISTAR_VIRTIO_GPU_H
#define WISTAR_VIRTIO_GPU_H

#include <stdint.h>
#include "../../include/wgf_rect.h"

struct VirtualMemoryManager;

uint8_t virtio_gpu_init(struct VirtualMemoryManager *vmm,
                        uint32_t width, uint32_t height, uint32_t pitch);
uint8_t virtio_gpu_is_active(void);
uint8_t virtio_gpu_present_frame(void);
uint8_t virtio_gpu_present_rect(const wgf_rect_t *rect);
uint8_t virtio_gpu_present_buffer(const void *pixels,
                                  uint32_t width, uint32_t height,
                                  uint64_t pitch,
                                  const wgf_rect_t *damage);
void *virtio_gpu_framebuffer(void);
uint64_t virtio_gpu_framebuffer_size(void);

#endif
