#ifndef PIXEL_H
#define PIXEL_H

#include <stdint.h>

void IntoHex(uint64_t a, char* buffer);
void PutPixel(void* framebuffer,
              uint64_t pitch,
              uint64_t x,
              uint64_t y,
              uint32_t color);

void DrawChar(void* framebuffer,
              char a,
              uint64_t pitch,
              uint64_t x,
              uint64_t y,
              uint32_t color);
void DrawString(
void* framebuffer,
char a[],
uint64_t pitch,
uint64_t x,
uint64_t y,
uint32_t color
);
void DrawInteger(void* framebuffer, 
    uint64_t a,
    uint64_t pitch,
     uint64_t x,
      uint64_t y,
       uint32_t color);
       
       void DrawHex(void* framebuffer, uint64_t a, uint64_t pitch,uint64_t x, uint64_t y, uint32_t color);

#endif