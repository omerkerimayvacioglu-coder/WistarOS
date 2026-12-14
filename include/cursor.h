#ifndef WISTAR_CURSOR_H
#define WISTAR_CURSOR_H

#include <stdint.h>

void cursor_draw_direct(void *framebuffer, uint64_t pitch,
                        uint32_t width, uint32_t height,
                        int32_t x, int32_t y);

#endif
