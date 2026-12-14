#ifndef DISPLAY_H
#define DISPLAY_H

#include <stdint.h>
#include "../include/driver.h"
#include "../include/limine.h"
#include "../include/wgf_rect.h"

/*
 * WistarOS Display Driver
 * Framebuffer tabanlı grafik çıktı driver'ı
 */

/* Display modları */
enum display_mode {
    DISPLAY_MODE_TEXT = 0,
    DISPLAY_MODE_GRAPHICAL,
    DISPLAY_MODE_MAX
};

/* Display bilgileri */
struct display_info {
    uint32_t width;
    uint32_t height;
    uint32_t bpp;
    uint32_t pitch;
    uint64_t address;
    uint8_t memory_model;
};

/* Display driver yapısı */
extern struct wistar_driver display_driver;

/* Display driver fonksiyonları */
uint8_t display_driver_init(void);
void display_driver_deinit(void);

/* Display fonksiyonları */
void display_set_framebuffer(struct limine_framebuffer *framebuffer);
struct limine_framebuffer* display_get_framebuffer(void);
void display_get_info(struct display_info *info);
void display_clear(uint32_t color);
void display_set_pixel(uint32_t x, uint32_t y, uint32_t color);
uint32_t display_get_pixel(uint32_t x, uint32_t y);

/* Display mode kontrolü */
void display_set_mode(enum display_mode mode);
enum display_mode display_get_mode(void);

/* Back Buffer fonksiyonları */
uint8_t display_backbuffer_init(void);
void display_backbuffer_deinit(void);
void display_backbuffer_flip(void);
void display_backbuffer_flip_region(const wgf_rect_t *rect);
void* display_get_backbuffer(void);

#endif
