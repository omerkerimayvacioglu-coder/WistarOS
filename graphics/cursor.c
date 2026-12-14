#include "../include/cursor.h"
#include "../include/color.h"
#include "../include/pixel.h"

void cursor_draw_direct(void *framebuffer, uint64_t pitch,
                        uint32_t width, uint32_t height,
                        int32_t x, int32_t y)
{
    if (!framebuffer) return;

    static const uint16_t outline[16] = {
        0x8000, 0xC000, 0xE000, 0xF000, 0xF800, 0xFC00, 0xFE00, 0xFF00,
        0xFF80, 0xFFC0, 0xFEE0, 0xDCC0, 0x8E00, 0x0F00, 0x0F80, 0x0700
    };
    static const uint16_t fill[16] = {
        0x0000, 0x8000, 0xC000, 0xE000, 0xF000, 0xF800, 0xFC00, 0xFE00,
        0xFF00, 0xFF80, 0xFC00, 0xCC00, 0x8C00, 0x0E00, 0x0E00, 0x0600
    };
    const uint32_t border_color = RGB(18, 24, 34);
    const uint32_t fill_color = RGB(250, 252, 255);
    for (int32_t row = 0; row < 16; ++row) {
        for (int32_t column = 0; column < 16; ++column) {
            uint16_t bit = (uint16_t)(0x8000u >> column);
            int32_t px = x + column;
            int32_t py = y + row;
            if (px < 0 || py < 0 || (uint32_t)px >= width ||
                (uint32_t)py >= height)
                continue;
            if (outline[row] & bit)
                PutPixel(framebuffer, pitch, (uint32_t)px, (uint32_t)py,
                         border_color);
            if (fill[row] & bit)
                PutPixel(framebuffer, pitch, (uint32_t)px, (uint32_t)py,
                         fill_color);
        }
    }
}
