#ifndef WISTAR_WGF_RECT_ABI_H
#define WISTAR_WGF_RECT_ABI_H

#include <stdint.h>

/* Shared syscall/driver wire type. The kernel shares this data layout but
 * does not link or call the userspace WGF drawing library. */
typedef struct {
    int32_t x;
    int32_t y;
    uint32_t width;
    uint32_t height;
} wgf_rect_t;

#endif
