#include "../include/pixel.h"
#include "../include/font.h"
#include "../include/string.h"



void IntoHex(uint64_t a, char* buffer)
{
    char hexDigits[] = "0123456789ABCDEF";
    char temp[17];
    int i = 0;

    if (a == 0)
    {
        buffer[0] = '0';
        buffer[1] = '\0';
        return;
    }

    while (a > 0)
    {
        temp[i++] = hexDigits[a & 0xF];
        a >>= 4;
    }

    for (int j = 0; j < i; j++)
    {
        buffer[j] = temp[i - 1 - j];
    }

    buffer[i] = '\0';
}

void PutPixel(void* framebuffer, uint64_t pitch, uint64_t x, uint64_t y, uint32_t color) {
        
    
                uint32_t* pixel =
                (uint32_t*)((uint8_t*)framebuffer + y * pitch + x * 4);

*pixel = color;
}
void DrawChar(void* framebuffer,
              char a,
              uint64_t pitch,
              uint64_t x,
              uint64_t y,
              uint32_t color)
{
    uint8_t character = (uint8_t)a;
    uint8_t glyph = character >= WGF_FONT_FIRST_CHAR && character < 127
        ? (uint8_t)(character - WGF_FONT_FIRST_CHAR)
        : (uint8_t)('?' - WGF_FONT_FIRST_CHAR);
    for (uint32_t row = 0; row < WGF_FONT_HEIGHT; ++row) {
        for (uint32_t column = 0; column < WGF_FONT_WIDTH; ++column) {
            uint32_t alpha = wgf_font_coverage[glyph][row][column];
            if (!alpha) continue;
            uint32_t *pixel = (uint32_t *)((uint8_t *)framebuffer +
                (y + row) * pitch + (x + column) * sizeof(uint32_t));
            uint32_t old = *pixel;
            uint32_t inverse = 255u - alpha;
            uint32_t red = (((color >> 16) & 0xffu) * alpha +
                            ((old >> 16) & 0xffu) * inverse + 127u) / 255u;
            uint32_t green = (((color >> 8) & 0xffu) * alpha +
                              ((old >> 8) & 0xffu) * inverse + 127u) / 255u;
            uint32_t blue = ((color & 0xffu) * alpha +
                             (old & 0xffu) * inverse + 127u) / 255u;
            *pixel = 0xff000000u | (red << 16) | (green << 8) | blue;
        }
    }
}
void DrawString(
void* framebuffer,
char a[],
uint64_t pitch,
uint64_t x,
uint64_t y,
uint32_t color
) 
{
    uint64_t line_x = x;
    for (uint64_t i = 0; a[i]; ++i) {
        if (a[i] == '\n') {
            x = line_x;
            y += WGF_FONT_LINE_HEIGHT;
            continue;
        }
        DrawChar(framebuffer, a[i], pitch, x, y, color);
        x += WGF_FONT_ADVANCE;
    }
}
void DrawInteger(void* framebuffer, uint64_t a, uint64_t pitch,uint64_t x, uint64_t y, uint32_t color) {
char d[30];
    IntToString(a,d);
    DrawString(framebuffer,d,pitch,x,y,color); 
     
  
}
void DrawHex(void* framebuffer, uint64_t a, uint64_t pitch,uint64_t x, uint64_t y, uint32_t color) {
    char hex[17];
    IntoHex(a, hex);
    DrawString(framebuffer, hex, pitch, x, y, color);
}
