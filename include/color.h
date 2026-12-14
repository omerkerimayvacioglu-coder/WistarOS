#ifndef COLOR_H
#define COLOR_H

#define BLACK   0x000000
#define WHITE   0xFFFFFF
#define RED     0xFF0000
#define GREEN   0x00FF00
#define BLUE    0x0000FF
#define YELLOW  0xFFFF00
#define CYAN    0x00FFFF
#define MAGENTA 0xFF00FF
#define GRAY    0x808080
#define ORANGE  0xFFA500
#define PURPLE  0x800080
#define BROWN   0xA52A2A
#define PINK    0xFFC0CB
#define LIGHT_GRAY 0xD3D3D3
#define DARK_GRAY  0xA9A9A9
#define LIGHT_BLUE 0xADD8E6
#define DARK_BLUE  0x00008B
#define LIGHT_GREEN 0x90EE90
#define DARK_GREEN  0x006400
#define LIGHT_RED   0xFF6347
#define DARK_RED    0x8B0000
#define RGBA(r, g, b, a) ((uint32_t)(((a) << 24) | ((r) << 16) | ((g) << 8) | (b)))
#define RGB(r, g, b) RGBA(r, g, b, 0xFF)













#endif