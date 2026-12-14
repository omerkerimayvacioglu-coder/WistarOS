#ifndef BGA_H
#define BGA_H

#include "driver.h"

/* BGA IOCTL Komutları */
#define DISPLAY_IOCTL_SET_MODE    0x1001
#define DISPLAY_IOCTL_GET_INFO    0x1002

/* Mod değiştirme parametre yapısı */
struct display_mode_args {
    uint16_t width;
    uint16_t height;
    uint16_t bpp;
};

/* Framebuffer bilgi yapısı */
struct display_info_args {
    uint32_t *framebuffer;
    uint16_t width;
    uint16_t height;
    uint16_t bpp;
    uint32_t pitch;
};

/* Display Driver Özel Yapısı */
struct wistar_display_driver {
    struct wistar_driver base;
    uint32_t *framebuffer;
    uint16_t width;
    uint16_t height;
    uint16_t bpp;
    uint32_t pitch;
};

/* BGA Sürücüsünü Framework'e kaydetme fonksiyonu */
uint8_t bga_driver_register(void);

#endif // BGA_H