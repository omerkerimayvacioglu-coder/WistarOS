#include "display.h"
#include "../include/debug.h"
#include "../include/pixel.h"
#include "../include/heap.h"
#include "../include/string.h"
#include "../include/io.h"
#include "gpu/virtio_gpu.h"
/*
 * WistarOS Display Driver
 * Limine framebuffer tabanlı grafik çıktı
 */

static struct limine_framebuffer *g_framebuffer = 0;
static enum display_mode g_display_mode = DISPLAY_MODE_GRAPHICAL;

/* Backbuffer */
static void *g_backbuffer = 0;
static uint64_t g_backbuffer_size = 0;

/* --------------------------------------------------------- */
/* Display driver                                            */
/* --------------------------------------------------------- */

uint8_t display_driver_init(void)
{
    debug_write("display: driver init starting\n");

    if (!g_framebuffer || !g_framebuffer->address) {
        debug_write("display: ERROR - no framebuffer set\n");
        return 0;
    }

    debug_write("display: framebuffer at 0x");
    debug_write_hex64((uint64_t)g_framebuffer->address);
    debug_write("\n");

    debug_write("display: resolution=");
    debug_write_hex32(g_framebuffer->width);
    debug_write("x");
    debug_write_hex32(g_framebuffer->height);
    debug_write(", bpp=");
    debug_write_hex32(g_framebuffer->bpp);
    debug_write("\n");

    debug_write("display: pitch=0x");
    debug_write_hex64(g_framebuffer->pitch);
    debug_write("\n");

    debug_write("display: driver init complete\n");

    return 1;
}

void display_driver_deinit(void)
{
    debug_write("display: driver deinit\n");

    display_backbuffer_deinit();

    g_framebuffer = 0;
}

/* --------------------------------------------------------- */
/* Framebuffer                                               */
/* --------------------------------------------------------- */

void display_set_framebuffer(struct limine_framebuffer *framebuffer)
{
    g_framebuffer = framebuffer;

    outb(0xE9, 'X');
}

struct limine_framebuffer *display_get_framebuffer(void)
{
    return g_framebuffer;
}

void display_get_info(struct display_info *info)
{
    if (!info || !g_framebuffer) {
        return;
    }

    info->width = g_framebuffer->width;
    info->height = g_framebuffer->height;
    info->bpp = g_framebuffer->bpp;
    info->pitch = g_framebuffer->pitch;
    info->address = (uint64_t)g_framebuffer->address;
    info->memory_model = g_framebuffer->memory_model;
}

/* --------------------------------------------------------- */
/* Direct framebuffer / Backbuffer Drawing Operations        */
/* --------------------------------------------------------- */

void display_clear(uint32_t color)
{
    if (!g_framebuffer || !g_framebuffer->address) {
        return;
    }

    /* Backbuffer varsa öncelikli olarak ona yaz, yoksa VRAM'e yaz */
    uint8_t *base = (uint8_t *)(g_backbuffer ? g_backbuffer : g_framebuffer->address);

    for (uint64_t y = 0; y < g_framebuffer->height; y++) {

        uint32_t *row =
            (uint32_t *)(base + y * g_framebuffer->pitch);

        for (uint64_t x = 0; x < g_framebuffer->width; x++) {
            row[x] = color;
        }
    }
}

void display_set_pixel(
    uint32_t x,
    uint32_t y,
    uint32_t color)
{
    if (!g_framebuffer || !g_framebuffer->address) {
        return;
    }

    if (x >= g_framebuffer->width ||
        y >= g_framebuffer->height) {
        return;
    }

    /* Backbuffer aktifse ona yaz, yoksa VRAM'e (Frontbuffer) yaz */
    void *target_address = g_backbuffer ? g_backbuffer : g_framebuffer->address;

    PutPixel(
        target_address,
        g_framebuffer->pitch,
        x,
        y,
        color
    );
}

uint32_t display_get_pixel(
    uint32_t x,
    uint32_t y)
{
    if (!g_framebuffer || !g_framebuffer->address) {
        return 0;
    }

    if (x >= g_framebuffer->width ||
        y >= g_framebuffer->height) {
        return 0;
    }

    /* Backbuffer aktifse oradan oku, yoksa VRAM'den oku */
    uint8_t *base = (uint8_t *)(g_backbuffer ? g_backbuffer : g_framebuffer->address);

    uint32_t *pixel =
        (uint32_t *)(base +
                     y * g_framebuffer->pitch +
                     x * 4);

    return *pixel;
}

/* --------------------------------------------------------- */
/* Display mode                                              */
/* --------------------------------------------------------- */

void display_set_mode(enum display_mode mode)
{
    g_display_mode = mode;

    debug_write("display: mode set to ");
    debug_write_hex32(mode);
    debug_write("\n");
}

enum display_mode display_get_mode(void)
{
    return g_display_mode;
}

/* --------------------------------------------------------- */
/* Backbuffer                                                */
/* --------------------------------------------------------- */

uint8_t display_backbuffer_init(void)
{
    if (!g_framebuffer ||
        !g_framebuffer->address) {

        debug_write(
            "display: ERROR - no framebuffer for backbuffer\n"
        );

        return 0;
    }

    /*
     * Backbuffer framebuffer ile aynı byte boyutunda olmalı.
     *
     * width * height * 4 kullanmak yerine pitch * height
     * kullanıyoruz çünkü framebuffer satırları padding içerebilir.
     */
    g_backbuffer_size =
        g_framebuffer->pitch *
        g_framebuffer->height;

    if (g_backbuffer_size == 0) {
        debug_write(
            "display: ERROR - invalid backbuffer size\n"
        );

        return 0;
    }

    debug_write(
        "display: allocating backbuffer, size=0x"
    );
    debug_write_hex64(g_backbuffer_size);
    debug_write("\n");

    /*
     * Heap üzerinden sanal bellek ayır.
     */
    g_backbuffer = kmalloc(g_backbuffer_size);

    if (!g_backbuffer) {

        debug_write(
            "display: ERROR - kmalloc failed\n"
        );

        g_backbuffer_size = 0;

        return 0;
    }

    debug_write(
        "display: backbuffer allocated at 0x"
    );
    debug_write_hex64((uint64_t)g_backbuffer);
    debug_write("\n");

    /*
     * İlk byte'ı test et.
     */
    debug_write(
        "display: testing backbuffer first byte\n"
    );

    ((volatile uint8_t *)g_backbuffer)[0] = 0;

    debug_write(
        "display: backbuffer first byte OK\n"
    );

    /*
     * Son byte'ı test et.
     *
     * Bu özellikle önemli:
     * kmalloc/VMM bütün backbuffer alanını map etmiş mi
     * kontrol ediyoruz.
     */
    debug_write(
        "display: testing backbuffer last byte\n"
    );

    ((volatile uint8_t *)g_backbuffer)
        [g_backbuffer_size - 1] = 0;

    debug_write(
        "display: backbuffer last byte OK\n"
    );

    /*
     * Bütün backbuffer'ı hızlıca memset ile temizle.
     */
    debug_write(
        "display: clearing backbuffer\n"
    );

    memset(g_backbuffer, 0, g_backbuffer_size);

    debug_write(
        "display: backbuffer initialized\n"
    );

    return 1;
}

void display_backbuffer_deinit(void)
{
    if (!g_backbuffer) {
        return;
    }

    debug_write(
        "display: freeing backbuffer\n"
    );

    kfree(g_backbuffer);

    g_backbuffer = 0;
    g_backbuffer_size = 0;
}

void display_backbuffer_flip(void)
{
    if (!g_framebuffer ||
        !g_framebuffer->address) {
        return;
    }

    if (!g_backbuffer) {
        debug_write(
            "display: ERROR - no backbuffer to flip\n"
        );

        return;
    }

    /*
     * Backbuffer ve Framebuffer belleği sıralı (contiguous) olduğu için
     * satır satır kopyalamak yerine tek hamlede tüm bloğu VRAM'e aktarıyoruz.
     */
    if (virtio_gpu_is_active()) {
        wgf_rect_t full = {0, 0, g_framebuffer->width,
                           g_framebuffer->height};
        if (virtio_gpu_present_buffer(g_backbuffer,
                                      g_framebuffer->width,
                                      g_framebuffer->height,
                                      g_framebuffer->pitch, &full))
            return;
        debug_write("display: VirtIO present failed; using Limine framebuffer copy\n");
    }
    memcpy(g_framebuffer->address, g_backbuffer, g_backbuffer_size);
}

void display_backbuffer_flip_region(const wgf_rect_t *rect)
{
    if (!g_framebuffer || !g_framebuffer->address || !g_backbuffer || !rect ||
        !rect->width || !rect->height ||
        g_framebuffer->width > INT32_MAX ||
        g_framebuffer->height > INT32_MAX)
        return;

    int64_t x0 = rect->x;
    int64_t y0 = rect->y;
    int64_t x1 = x0 + (int64_t)rect->width;
    int64_t y1 = y0 + (int64_t)rect->height;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int64_t)g_framebuffer->width)
        x1 = (int64_t)g_framebuffer->width;
    if (y1 > (int64_t)g_framebuffer->height)
        y1 = (int64_t)g_framebuffer->height;
    if (x0 >= x1 || y0 >= y1)
        return;

    wgf_rect_t clipped = { (int32_t)x0, (int32_t)y0,
                           (uint32_t)(x1 - x0), (uint32_t)(y1 - y0) };
    if (virtio_gpu_is_active()) {
        if (virtio_gpu_present_buffer(g_backbuffer,
                                      g_framebuffer->width,
                                      g_framebuffer->height,
                                      g_framebuffer->pitch, &clipped))
            return;
        debug_write("display: VirtIO region present failed; using framebuffer copy\n");
    }

    uint64_t row_bytes = (uint64_t)clipped.width * sizeof(uint32_t);
    for (uint32_t row = 0; row < clipped.height; ++row) {
        uint64_t y = (uint64_t)(uint32_t)clipped.y + row;
        uint64_t x_offset = (uint64_t)(uint32_t)clipped.x * sizeof(uint32_t);
        memcpy((uint8_t *)g_framebuffer->address + y * g_framebuffer->pitch + x_offset,
               (uint8_t *)g_backbuffer + y * g_framebuffer->pitch + x_offset,
               row_bytes);
    }
}

void *display_get_backbuffer(void)
{
    return g_backbuffer;
}

/* --------------------------------------------------------- */
/* Driver structure                                          */
/* --------------------------------------------------------- */

struct wistar_driver display_driver = {
    .name = "display",
    .os_name = "WistarOS",
    .type = WISTAR_DRIVER_DISPLAY,
    .state = WISTAR_DRIVER_STATE_UNINITIALIZED,

    .version = {
        1,
        0,
        0,
        "Initial framebuffer display driver"
    },

    .irq = 0,
    .vendor_id = 0,
    .device_id = 0,

    .init = display_driver_init,
    .deinit = display_driver_deinit,
    .irq_handler = 0,
    .ioctl = 0
};
