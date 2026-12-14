#include "kernel.h"
#include "../include/limine.h"
#include "../include/pixel.h"
#include "../include/font.h"
#include "idt.h"
#include "../include/gdt.h"
#include "../driver/keyboard.h"
#include "../driver/mouse.h"
#include "../driver/e1000.h"
#include "../memory/memory.h"
#include "../include/pic.h"
#include "../include/io.h"
#include "../include/debug.h"
#include "../include/driver.h"
#include "../include/color.h"
#include "../memory/vmm.h"
#include "../memory/hhdm.h"
#include "../include/heap.h"
#include "../include/task.h"
#include "../include/process.h"
#include "../include/pit.h"
#include "../include/cursor.h"
#include "../include/smart_alloc.h"
#include "../include/syscall.h"
#include "../driver/storage.h"
#include "../include/ahci.h"
#include "../driver/display.h"
#include "../include/string.h"
#include "../FileSystem/FileSystem.h"
#include "../driver/gpu/gpu_kernel.h"
#include "../driver/gpu/virtio_gpu.h"
#include "../include/usb.h"
#include "../include/acpi.h"
__attribute__((used, section(".limine_requests_start")))
static volatile uint64_t limine_requests_start_marker[] = LIMINE_REQUESTS_START_MARKER;

__attribute__((used, section(".limine_requests")))
static volatile uint64_t limine_base_revision[] = LIMINE_BASE_REVISION(2);

__attribute__((used, section(".limine_requests_end")))
static volatile uint64_t limine_requests_end_marker[] = LIMINE_REQUESTS_END_MARKER;

struct limine_framebuffer_request framebuffer_request
__attribute__((used, section(".limine_requests"))) = {
    .id = LIMINE_FRAMEBUFFER_REQUEST_ID,
    .revision = 0
};

struct limine_memmap_request memmap_request
__attribute__((used, section(".limine_requests"))) = {
    .id = LIMINE_MEMMAP_REQUEST_ID,
    .revision = 0
};

struct limine_rsdp_request acpi_rsdp_request
__attribute__((used, section(".limine_requests"))) = {
    .id = LIMINE_RSDP_REQUEST_ID,
    .revision = 0
};

struct usable_region usable[100];

extern const unsigned char _binary_apps_file_write_elf_start[];
extern const unsigned char _binary_apps_file_write_elf_end[];
extern const unsigned char _binary_apps_file_read_elf_start[];
extern const unsigned char _binary_apps_file_read_elf_end[];
extern const unsigned char _binary_apps_file_manager_elf_start[];
extern const unsigned char _binary_apps_file_manager_elf_end[];
extern const unsigned char _binary_apps_notepad_elf_start[];
extern const unsigned char _binary_apps_notepad_elf_end[];

static void install_embedded_app(struct wfs_inode *program_dir, const char *name,
                                 const unsigned char *start, const unsigned char *end)
{
    if (!program_dir || !start || !end || end <= start) return;
    uint64_t embedded_size = (uint64_t)(end - start);
    /* Keep an already-installed copy when it matches. Remove stale or partial
     * copies so upgrades and recovery from earlier failed installs can retry. */
    struct wfs_inode *app = wfs_find_in_directory(program_dir, name);
    if (app && app->type == WFS_TYPE_FILE && app->size == embedded_size) return;
    if (app && !wfs_delete_in_directory(program_dir, app)) {
        debug_write("wfs: could not remove stale app ");
        debug_write(name);
        debug_write("\n");
        return;
    }
    app = wfs_create_in_directory(program_dir, name);
    if (app && wfs_write(app, start, embedded_size)) {
        debug_write("wfs: installed app ");
        debug_write(name);
        debug_write("\n");
    } else {
        debug_write("wfs: could not install app ");
        debug_write(name);
        debug_write(" (size=");
        debug_write_hex64(embedded_size);
        debug_write(", storage capacity or write error)\n");
        if (app) (void)wfs_delete_in_directory(program_dir, app);
    }
}

static void install_embedded_apps(void)
{
    struct wfs_inode *program_dir = wfs_find("Program");
    if (!program_dir) return;
    install_embedded_app(program_dir, "file_write.elf",
                         _binary_apps_file_write_elf_start,
                         _binary_apps_file_write_elf_end);
    install_embedded_app(program_dir, "file_read.elf",
                         _binary_apps_file_read_elf_start,
                         _binary_apps_file_read_elf_end);
    install_embedded_app(program_dir, "file_manager.elf",
                         _binary_apps_file_manager_elf_start,
                         _binary_apps_file_manager_elf_end);
    install_embedded_app(program_dir, "notepad.elf",
                         _binary_apps_notepad_elf_start,
                         _binary_apps_notepad_elf_end);
}

#define LOGIN_TEXT_MAX 48
static char username[LOGIN_TEXT_MAX];
static char password[LOGIN_TEXT_MAX];
static uint8_t active_login_field = 0; /* 1=username, 2=password */
static int16_t prev_mouse_x = -1;
static int16_t prev_mouse_y = -1;
static uint8_t desktop_active = 0;
static uint8_t active_app = 0;
static int32_t app_window_x = 150;
static int32_t app_window_y = 90;
static uint8_t app_window_minimized = 0;
static uint8_t app_window_dragging = 0;
static int16_t app_drag_offset_x;
static int16_t app_drag_offset_y;
static char active_directory[WFS_MAX_FILENAME] = "Program";
static uint8_t previous_buttons = 0;
static uint8_t last_click_icon = 0;
static uint64_t last_click_tick = 0;
static uint8_t scene_dirty = 1;
static int16_t presented_mouse_x = -1;
static int16_t presented_mouse_y = -1;
static char power_message[64] = "Unsaved work may be lost.";
struct limine_hhdm_request hhdm_request
__attribute__((used, section(".limine_requests"))) = {
    .id = LIMINE_HHDM_REQUEST_ID,
    .revision = 0
};

static void login_text_input(char character)
{
    char *text = active_login_field == 1 ? username : password;
    uint32_t length = 0;
    while (length + 1 < LOGIN_TEXT_MAX && text[length]) length++;

    if (character == '\b') {
        if (length) text[length - 1] = '\0';
        return;
    }
    if (character < 0x20 || character > 0x7e || !active_login_field) {
        return;
    }
    if (length + 1 < LOGIN_TEXT_MAX) {
        text[length] = character;
        text[length + 1] = '\0';
    }
}

static void draw_boot_banner(struct limine_framebuffer *framebuffer)
{
    void *backbuffer = display_get_backbuffer();
    void *draw_buffer = backbuffer ? backbuffer : framebuffer->address;

    if (!framebuffer || !draw_buffer) {
        return;
    }

    if (framebuffer->bpp != 32 || framebuffer->memory_model != LIMINE_FRAMEBUFFER_RGB) {
        return;
    }

    uint64_t width = framebuffer->width;
    uint64_t height = framebuffer->height;
    uint64_t pitch = framebuffer->pitch;

    if (width == 0 || height == 0 || pitch < width * 4) {
        return;
    }

    /* Ekranı temizle */
    for (uint64_t y = 0; y < height; ++y) {
        for (uint64_t x = 0; x < width; ++x) {
            uint32_t *pixel = (uint32_t *)((uint8_t *)draw_buffer + y * pitch + x * 4);
            *pixel = 0x00000000;
        }
    }
}

static void draw_login_screen(struct limine_framebuffer *framebuffer)
{
    void *backbuffer = display_get_backbuffer();
    void *draw_buffer = backbuffer ? backbuffer : framebuffer->address;

    if (!framebuffer || !draw_buffer) {
        return;
    }

    uint64_t width = framebuffer->width;
    uint64_t height = framebuffer->height;
    uint64_t pitch = framebuffer->pitch;

    /* Arka plan - modern gradient efekti */
    for (uint64_t y = 0; y < height; ++y) {
        for (uint64_t x = 0; x < width; ++x) {
            uint32_t *pixel = (uint32_t *)((uint8_t *)draw_buffer + y * pitch + x * 4);
            /* Koyu mavi gradient */
            uint8_t blue = 40 + (y * 30) / height;
            uint8_t green = 20 + (x * 20) / width;
            *pixel = RGBA(10, green, blue, 255);
        }
    }

    /* Login kutusu */
    uint32_t box_x = (width - 400) / 2;
    uint32_t box_y = (height - 300) / 2;
    uint32_t box_width = 400;
    uint32_t box_height = 300;

    /* Login kutusu arka planı */
    for (uint64_t y = box_y; y < box_y + box_height; ++y) {
        for (uint64_t x = box_x; x < box_x + box_width; ++x) {
            uint32_t *pixel = (uint32_t *)((uint8_t *)draw_buffer + y * pitch + x * 4);
            *pixel = RGBA(30, 30, 40, 200);
        }
    }

    /* Login kutusu border'ı */
    for (uint64_t i = 0; i < 3; ++i) {
        for (uint64_t x = box_x; x < box_x + box_width; ++x) {
            uint32_t *pixel_top = (uint32_t *)((uint8_t *)draw_buffer + (box_y + i) * pitch + x * 4);
            uint32_t *pixel_bottom = (uint32_t *)((uint8_t *)draw_buffer + (box_y + box_height - 1 - i) * pitch + x * 4);
            *pixel_top = RGB(100, 100, 120);
            *pixel_bottom = RGB(100, 100, 120);
        }
        for (uint64_t y = box_y; y < box_y + box_height; ++y) {
            uint32_t *pixel_left = (uint32_t *)((uint8_t *)draw_buffer + y * pitch + (box_x + i) * 4);
            uint32_t *pixel_right = (uint32_t *)((uint8_t *)draw_buffer + y * pitch + (box_x + box_width - 1 - i) * 4);
            *pixel_left = RGB(100, 100, 120);
            *pixel_right = RGB(100, 100, 120);
        }
    }

    /* WistarOS logosu/yazısı */
    DrawString(draw_buffer, "WistarOS", pitch, box_x + 140, box_y + 40, RGB(0, 200, 255));

    /* Username label */
    DrawString(draw_buffer, "Username:", pitch, box_x + 30, box_y + 100, RGB(200, 200, 200));

    /* Username input box */
    for (uint64_t y = box_y + 120; y < box_y + 150; ++y) {
        for (uint64_t x = box_x + 30; x < box_x + 370; ++x) {
            uint32_t *pixel = (uint32_t *)((uint8_t *)draw_buffer + y * pitch + x * 4);
            *pixel = RGB(20, 20, 30);
        }
    }

    /* Password label */
    DrawString(draw_buffer, "Password:", pitch, box_x + 30, box_y + 170, RGB(200, 200, 200));

    /* Password input box */
    for (uint64_t y = box_y + 190; y < box_y + 220; ++y) {
        for (uint64_t x = box_x + 30; x < box_x + 370; ++x) {
            uint32_t *pixel = (uint32_t *)((uint8_t *)draw_buffer + y * pitch + x * 4);
            *pixel = RGB(20, 20, 30);
        }
    }

    DrawString(draw_buffer, username, pitch, box_x + 40, box_y + 130, RGB(240, 240, 240));
    for (uint32_t i = 0; password[i] && i < LOGIN_TEXT_MAX; ++i) {
        DrawChar(draw_buffer, '*', pitch, box_x + 40 + i * WGF_FONT_ADVANCE, box_y + 200,
                 RGB(240, 240, 240));
    }
    if (active_login_field == 1) {
        uint32_t length = 0;
        while (username[length] && length < LOGIN_TEXT_MAX) length++;
        DrawChar(draw_buffer, '|', pitch, box_x + 40 + length * WGF_FONT_ADVANCE, box_y + 130,
                 RGB(0, 200, 255));
    } else if (active_login_field == 2) {
        uint32_t length = 0;
        while (password[length] && length < LOGIN_TEXT_MAX) length++;
        DrawChar(draw_buffer, '|', pitch, box_x + 40 + length * WGF_FONT_ADVANCE, box_y + 200,
                 RGB(0, 200, 255));
    }

    /* Login button */
    uint32_t btn_x = box_x + 150;
    uint32_t btn_y = box_y + 250;
    uint32_t btn_width = 100;
    uint32_t btn_height = 30;

    for (uint64_t y = btn_y; y < btn_y + btn_height; ++y) {
        for (uint64_t x = btn_x; x < btn_x + btn_width; ++x) {
            uint32_t *pixel = (uint32_t *)((uint8_t *)draw_buffer + y * pitch + x * 4);
            *pixel = RGB(0, 120, 200);
        }
    }

    /* Login button text */
    DrawString(draw_buffer, "Login", pitch, btn_x + 30, btn_y + 8, RGB(255, 255, 255));
}

static void fill_rect(void *buffer, uint64_t pitch, uint32_t width, uint32_t height,
                      int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color)
{
    if (!buffer || w <= 0 || h <= 0) return;
    int64_t x0 = x, y0 = y;
    int64_t x1 = x0 + w, y1 = y0 + h;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > width) x1 = width;
    if (y1 > height) y1 = height;
    if (x0 >= x1 || y0 >= y1) return;

    for (int64_t row = y0; row < y1; ++row) {
        uint32_t *pixels = (uint32_t *)((uint8_t *)buffer +
                                        (uint64_t)row * pitch) + x0;
        for (int64_t column = x0; column < x1; ++column)
            pixels[column - x0] = color;
    }
}

static void draw_icon_line(void *buffer, uint64_t pitch, uint32_t width,
                           uint32_t height, int32_t x0, int32_t y0,
                           int32_t x1, int32_t y1, uint32_t color)
{
    int64_t dx = x1 >= x0 ? (int64_t)x1 - x0 : (int64_t)x0 - x1;
    int64_t dy = y1 >= y0 ? (int64_t)y0 - y1 : (int64_t)y1 - y0;
    int64_t sx = x0 < x1 ? 1 : -1;
    int64_t sy = y0 < y1 ? 1 : -1;
    int64_t error = dx + dy;
    int64_t x = x0, y = y0;
    for (;;) {
        if (x >= 0 && y >= 0 && x < width && y < height) {
            uint32_t *pixel = (uint32_t *)((uint8_t *)buffer +
                (uint64_t)y * pitch + (uint64_t)x * sizeof(uint32_t));
            *pixel = color;
        }
        if (x == x1 && y == y1) break;
        int64_t twice = error * 2;
        if (twice >= dy) { error += dy; x += sx; }
        if (twice <= dx) { error += dx; y += sy; }
    }
}

static void draw_desktop_icon(void *buffer, uint64_t pitch, uint32_t width,
                              uint32_t height, int32_t x, int32_t y,
                              uint8_t icon, uint32_t accent)
{
    uint32_t dark = RGB(20, 30, 48);
    uint32_t light = RGB(224, 236, 250);
    fill_rect(buffer, pitch, width, height, x, y, 42, 28, accent);
    switch (icon) {
    case 0: /* Home */
        draw_icon_line(buffer, pitch, width, height, x + 8, y + 14,
                       x + 21, y + 4, light);
        draw_icon_line(buffer, pitch, width, height, x + 21, y + 4,
                       x + 34, y + 14, light);
        fill_rect(buffer, pitch, width, height, x + 12, y + 13, 19, 11, light);
        fill_rect(buffer, pitch, width, height, x + 19, y + 17, 6, 7, accent);
        break;
    case 1: /* Program window */
        fill_rect(buffer, pitch, width, height, x + 6, y + 4, 30, 21, light);
        fill_rect(buffer, pitch, width, height, x + 6, y + 4, 30, 5, dark);
        fill_rect(buffer, pitch, width, height, x + 10, y + 12, 6, 5, accent);
        fill_rect(buffer, pitch, width, height, x + 19, y + 12, 6, 5, accent);
        fill_rect(buffer, pitch, width, height, x + 28, y + 12, 4, 5, accent);
        break;
    case 2: /* Settings */
        fill_rect(buffer, pitch, width, height, x + 18, y + 3, 6, 22, light);
        fill_rect(buffer, pitch, width, height, x + 10, y + 11, 22, 6, light);
        fill_rect(buffer, pitch, width, height, x + 13, y + 6, 16, 16, accent);
        fill_rect(buffer, pitch, width, height, x + 18, y + 10, 6, 8, light);
        break;
    case 3: /* Terminal */
        fill_rect(buffer, pitch, width, height, x + 5, y + 4, 32, 21, dark);
        fill_rect(buffer, pitch, width, height, x + 8, y + 8, 9, 2, light);
        fill_rect(buffer, pitch, width, height, x + 14, y + 10, 2, 6, light);
        fill_rect(buffer, pitch, width, height, x + 9, y + 14, 7, 2, light);
        fill_rect(buffer, pitch, width, height, x + 20, y + 19, 9, 2,
                  RGB(112, 221, 170));
        break;
    case 4: /* Notepad */
        fill_rect(buffer, pitch, width, height, x + 10, y + 3, 22, 23, light);
        fill_rect(buffer, pitch, width, height, x + 14, y + 9, 14, 2, accent);
        fill_rect(buffer, pitch, width, height, x + 14, y + 14, 14, 2, accent);
        fill_rect(buffer, pitch, width, height, x + 14, y + 19, 10, 2, accent);
        break;
    case 5: /* Power */
        draw_icon_line(buffer, pitch, width, height, x + 21, y + 4,
                       x + 21, y + 14, light);
        draw_icon_line(buffer, pitch, width, height, x + 12, y + 9,
                       x + 9, y + 17, light);
        draw_icon_line(buffer, pitch, width, height, x + 9, y + 17,
                       x + 14, y + 24, light);
        draw_icon_line(buffer, pitch, width, height, x + 14, y + 24,
                       x + 28, y + 24, light);
        draw_icon_line(buffer, pitch, width, height, x + 28, y + 24,
                       x + 33, y + 17, light);
        draw_icon_line(buffer, pitch, width, height, x + 33, y + 17,
                       x + 30, y + 9, light);
        break;
    default: /* Files */
        fill_rect(buffer, pitch, width, height, x + 7, y + 6, 14, 5,
                  RGB(255, 211, 112));
        fill_rect(buffer, pitch, width, height, x + 6, y + 10, 30, 14,
                  light);
        fill_rect(buffer, pitch, width, height, x + 9, y + 14, 24, 2, accent);
        break;
    }
}

static void draw_cursor_overlay(struct limine_framebuffer *framebuffer,
                                int32_t x, int32_t y)
{
    if (!framebuffer || !framebuffer->address)
        return;
    void *target = framebuffer->address;
    uint64_t target_pitch = framebuffer->pitch;
    if (virtio_gpu_is_active())
    {
        target = virtio_gpu_framebuffer();
        target_pitch = (uint64_t)framebuffer->width * sizeof(uint32_t);
    }
    cursor_draw_direct(target, target_pitch,
                       framebuffer->width, framebuffer->height, x, y);
    if (virtio_gpu_is_active()) {
        wgf_rect_t cursor = {x, y, 16, 16};
        (void)virtio_gpu_present_rect(&cursor);
    }
}

static uint32_t blend_wallpaper_color(uint32_t base, uint32_t tint,
                                      uint32_t alpha)
{
    uint32_t inverse = 256U - alpha;
    uint32_t red = ((((base >> 16) & 0xFFU) * inverse) +
                    (((tint >> 16) & 0xFFU) * alpha)) >> 8;
    uint32_t green = ((((base >> 8) & 0xFFU) * inverse) +
                      (((tint >> 8) & 0xFFU) * alpha)) >> 8;
    uint32_t blue = (((base & 0xFFU) * inverse) +
                     ((tint & 0xFFU) * alpha)) >> 8;
    return RGB(red, green, blue);
}

static void draw_desktop_wallpaper(void *buffer, uint64_t pitch,
                                   uint32_t width, uint32_t height)
{
    if (!buffer || !width || !height || pitch < (uint64_t)width * 4)
        return;

    uint32_t blue_band = height / 7;
    uint32_t violet_band = height / 8;
    if (blue_band < 32) blue_band = 32;
    if (violet_band < 32) violet_band = 32;
    uint32_t blue_alpha_scale = (48U << 8) / blue_band;
    uint32_t violet_alpha_scale = (42U << 8) / violet_band;

    /* Two low-cost diagonal light bands add depth while keeping wallpaper
     * generation to one linear framebuffer pass. */
    int64_t blue_center = (int64_t)(height / 5) << 16;
    int64_t violet_center = ((int64_t)height * 4 / 5) << 16;
    int64_t blue_step = ((int64_t)height << 16) /
                        ((uint64_t)width * 3U);
    int64_t violet_step = ((int64_t)height << 16) /
                          ((uint64_t)width * 4U);

    for (uint32_t y = 0; y < height; ++y) {
        uint32_t red = 7U + (uint64_t)y * 8U / height;
        uint32_t green = 15U + (uint64_t)y * 11U / height;
        uint32_t blue = 34U + (uint64_t)y * 22U / height;
        uint32_t row_color = RGB(red, green, blue);
        uint32_t horizontal_step = (8U << 8) / width;
        uint32_t horizontal_tint = 0;
        int64_t blue_line = blue_center;
        int64_t violet_line = violet_center;
        int64_t y_fixed = (int64_t)y << 16;
        uint32_t *row = (uint32_t *)((uint8_t *)buffer + (uint64_t)y * pitch);

        for (uint32_t x = 0; x < width; ++x) {
            uint32_t pixel = row_color;
            int64_t blue_delta = y_fixed - blue_line;
            int64_t violet_delta = y_fixed - violet_line;
            uint32_t blue_distance = (uint32_t)((blue_delta < 0
                ? -blue_delta : blue_delta) >> 16);
            uint32_t violet_distance = (uint32_t)((violet_delta < 0
                ? -violet_delta : violet_delta) >> 16);
            if (blue_distance < blue_band) {
                uint32_t alpha = ((blue_band - blue_distance) *
                                  blue_alpha_scale) >> 8;
                pixel = blend_wallpaper_color(pixel, RGB(20, 116, 190), alpha);
            }
            if (violet_distance < violet_band) {
                uint32_t alpha = ((violet_band - violet_distance) *
                                  violet_alpha_scale) >> 8;
                pixel = blend_wallpaper_color(pixel, RGB(78, 61, 160), alpha);
            }
            if (horizontal_tint) {
                pixel = blend_wallpaper_color(pixel, RGB(14, 31, 64),
                                              horizontal_tint >> 8);
            }
            row[x] = pixel;
            horizontal_tint += horizontal_step;
            blue_line += blue_step;
            violet_line -= violet_step;
        }
    }
}

static void draw_desktop(struct limine_framebuffer *framebuffer)
{
    void *buffer = display_get_backbuffer();
    if (!buffer) buffer = framebuffer->address;
    uint32_t w = framebuffer->width, h = framebuffer->height;
    draw_desktop_wallpaper(buffer, framebuffer->pitch, w, h);
    fill_rect(buffer, framebuffer->pitch, w, h, 0, (int32_t)h - 42, (int32_t)w, 42, RGB(22, 25, 38));
    fill_rect(buffer, framebuffer->pitch, w, h, 0, (int32_t)h - 43, (int32_t)w, 1, RGB(40, 72, 112));
    DrawString(buffer, "WistarOS", framebuffer->pitch, 16, h - 27, RGB(120, 220, 255));
    if (active_app && app_window_minimized) {
        fill_rect(buffer, framebuffer->pitch, w, h, 120, h - 34, 130, 24, RGB(48, 65, 95));
        DrawString(buffer, active_app == 1 ? "Terminal" : active_directory,
                   framebuffer->pitch, 130, h - 26, WHITE);
    }
    DrawString(buffer, "Home", framebuffer->pitch, 36, 86, WHITE);
    DrawString(buffer, "Program", framebuffer->pitch, 28, 160, WHITE);
    DrawString(buffer, "Settings", framebuffer->pitch, 24, 234, WHITE);
    DrawString(buffer, "Terminal", framebuffer->pitch, 25, 308, WHITE);
    DrawString(buffer, "Notepad", framebuffer->pitch, 25, 382, WHITE);
    DrawString(buffer, "Power", framebuffer->pitch, 31, 456, WHITE);
    DrawString(buffer, "Files", framebuffer->pitch, 31, 530, WHITE);
    draw_desktop_icon(buffer, framebuffer->pitch, w, h, 18, 48, 0, RGB(52, 86, 130));
    draw_desktop_icon(buffer, framebuffer->pitch, w, h, 18, 122, 1, RGB(75, 105, 155));
    draw_desktop_icon(buffer, framebuffer->pitch, w, h, 18, 196, 2, RGB(96, 78, 130));
    draw_desktop_icon(buffer, framebuffer->pitch, w, h, 18, 270, 3, RGB(40, 120, 110));
    draw_desktop_icon(buffer, framebuffer->pitch, w, h, 18, 344, 4, RGB(110, 92, 48));
    draw_desktop_icon(buffer, framebuffer->pitch, w, h, 18, 418, 5, RGB(150, 60, 60));
    draw_desktop_icon(buffer, framebuffer->pitch, w, h, 18, 492, 6, RGB(55, 125, 95));
    DrawString(buffer, "Double-click an icon to open it", framebuffer->pitch, 24, h - 27, RGB(180, 190, 205));
}

static void draw_active_app(struct limine_framebuffer *framebuffer)
{
    if (!active_app) return;
    void *buffer = display_get_backbuffer();
    if (!buffer) buffer = framebuffer->address;
    uint32_t w = framebuffer->width, h = framebuffer->height;
    int32_t x = app_window_x, y = app_window_y;
    int32_t ww = (int32_t)w - 300, hh = (int32_t)h - 190;
    if (app_window_minimized) return;
    fill_rect(buffer, framebuffer->pitch, w, h, x, y, ww, hh, RGB(238, 240, 245));
    fill_rect(buffer, framebuffer->pitch, w, h, x, y, ww, 28, RGB(35, 48, 72));
    DrawString(buffer, active_app == 1 ? "Terminal" :
               (active_app == 3 ? active_directory :
                (active_app == 5 ? "Power options" : "File Manager")),
               framebuffer->pitch, x + 10, y + 9, WHITE);
    fill_rect(buffer, framebuffer->pitch, w, h, x + ww - 54, y + 6, 18, 16, RGB(210, 170, 55));
    fill_rect(buffer, framebuffer->pitch, w, h, x + ww - 30, y + 6, 18, 16, RGB(180, 70, 70));
    if (active_app == 1) {
        DrawString(buffer, "WistarOS shell ready", framebuffer->pitch, x + 18, y + 52, RGB(30, 30, 35));
        DrawString(buffer, "> _", framebuffer->pitch, x + 18, y + 76, RGB(20, 100, 70));
    } else if (active_app == 2) {
        DrawString(buffer, "Home/", framebuffer->pitch, x + 18, y + 52, RGB(30, 30, 35));
        DrawString(buffer, "System   Settings   Program   Drivers   Boot", framebuffer->pitch, x + 18, y + 80, RGB(50, 60, 80));
    } else if (active_app == 3) {
        DrawString(buffer, active_directory, framebuffer->pitch, x + 18, y + 52, RGB(30, 30, 35));
        struct wfs_dirent entries[8];
        struct wfs_inode *directory = wfs_find(active_directory);
        uint32_t count = wfs_list_directory(directory, entries, 8);
        if (count == 0) {
            DrawString(buffer, "(Programs klasoru bos)", framebuffer->pitch,
                       x + 24, y + 82, RGB(90, 90, 105));
        }
        for (uint32_t i = 0; i < count; ++i) {
            DrawString(buffer, entries[i].name, framebuffer->pitch,
                       x + 24, y + 82 + (int32_t)i * 18,
                       entries[i].type == WFS_TYPE_DIRECTORY ? RGB(40, 100, 190) : RGB(45, 45, 55));
        }
    } else if (active_app == 5) {
        DrawString(buffer, "Power off WistarOS?", framebuffer->pitch,
                   x + 24, y + 54, RGB(35, 45, 60));
        DrawString(buffer, power_message, framebuffer->pitch,
                   x + 24, y + 78, RGB(85, 65, 45));
        fill_rect(buffer, framebuffer->pitch, w, h, x + 24, y + 112,
                  120, 32, RGB(170, 55, 55));
        fill_rect(buffer, framebuffer->pitch, w, h, x + 160, y + 112,
                  120, 32, RGB(60, 85, 120));
        DrawString(buffer, "Power off", framebuffer->pitch,
                   x + 47, y + 124, WHITE);
        DrawString(buffer, "Cancel", framebuffer->pitch,
                   x + 195, y + 124, WHITE);
    }
}

static uint8_t desktop_icon_at(int16_t x, int16_t y)
{
    if (x >= 12 && x < 68 && y >= 40 && y < 112) return 1; /* Home */
    if (x >= 12 && x < 68 && y >= 114 && y < 186) return 2; /* Program */
    if (x >= 12 && x < 68 && y >= 188 && y < 260) return 3; /* Settings */
    if (x >= 12 && x < 68 && y >= 262 && y < 334) return 4; /* Terminal */
    if (x >= 12 && x < 68 && y >= 336 && y < 408) return 5; /* Notepad */
    if (x >= 12 && x < 68 && y >= 410 && y < 482) return 6; /* Power */
    if (x >= 12 && x < 68 && y >= 484 && y < 556) return 7; /* Files */
    return 0;
}

static void initialize_boot_services(void)
{
    debug_write("boot: initialise services\n");
    driver_framework_init();
    driver_register(&keyboard_driver);
    driver_register(&mouse_driver.base);
    driver_register(&display_driver);
    driver_register(&usb_driver);

    spa_init();

    /* 1. ONCE HHDM Offset'ini Limine'den Alıp Ayarla */
    if (hhdm_request.response) {
        hhdm_init(hhdm_request.response->offset);
        vmm_set_hhdm_offset(hhdm_request.response->offset); /* VMM'e dinamik offset'i ver */
        debug_write("boot: HHDM offset set\n");
    }
    if (acpi_rsdp_request.response && acpi_rsdp_request.response->address)
        (void)acpi_init((uintptr_t)acpi_rsdp_request.response->address);
    else
        (void)acpi_init(0);

    /* 2. PMM'i Başlat (.type ataması KALDIRILDI) */
    debug_write("boot: initializing PMM start\n");
    if (memmap_request.response) {
        uint64_t count = memmap_request.response->entry_count;
        uint64_t usable_count = 0;
debug_write("boot: memory map entry count: ");
debug_write_hex64(count);
        for (uint64_t i = 0; i < count && usable_count < 100; ++i) {
            struct limine_memmap_entry *entry = memmap_request.response->entries[i];
            if (entry->type == LIMINE_MEMMAP_USABLE) {
                uint64_t base = (entry->base + 0xfff) & ~0xfffULL;
                uint64_t end = (entry->base + entry->length) & ~0xfffULL;
debug_write("boot: usable region  base:");
debug_write_hex64(base);
                if (end <= base) {
                    continue;
                }
                
                usable[usable_count].base = base;
                usable[usable_count].length = end - base;
                /* HATA DÜZELTİLDİ: usable[usable_count].type KALDIRILDI */
                usable_count++;
            }
        }
debug_write(" evet başlıyor\n");
        PMMInit(usable, usable_count);
    }
debug_write("boot: PMM initialized\n");
    /* PCI scan supports storage, input, and the graphics back-end probe. */
    pci_scan_bus();
    (void)gpu_probe();

    driver_register(&storage_driver.base);
    storage_driver.base.init();

    static struct VirtualMemoryManager vmm;

    pic_init();
    gdt_init();
    init_idt();
    pic_unmask_irq(0);  /* Timer */
    pic_unmask_irq(1);  /* Keyboard */
    pic_unmask_irq(2);  /* Slave Cascade */
    pic_unmask_irq(12); /* Mouse */

    /* PS/2 devices are initialized only after IDT/PIC routing is ready. This
     * avoids losing the first AUX bytes (BAT/ID) before IRQ12 exists. */
    keyboard_driver.init();
    mouse_driver.base.init();
    
    /* 3. VMM Init (Mevcut CR3'teki Kernel/HHDM haritasını koruyarak) */
    vmm_init(&vmm);    
    vmm_map(&vmm, 0xFFFF800010000000ULL, 0x100000ULL, PAGE_WRITE);
    debug_write("boot: VMM Switch baslıyor\n");
    uint64_t before = vmm_translate(&vmm, 0xffffffff8000ce90ULL);
debug_write("BEFORE: ");
debug_write_hex64(before);
debug_write("\n");

    vmm_switch(&vmm);
uint64_t after = vmm_translate(&vmm, 0xffffffff8000ce90ULL);
debug_write("AFTER: ");
debug_write_hex64(after);
debug_write("\n");
debug_write("boot: VMM Switch tamamlandı heap baslıyor\n");
    /* xHCI BARs require the kernel MMIO virtual window managed by the VMM. */
    usb_driver.init();
    heap_init(&vmm);

    /* GPU backends are built and available to the display manager, but are
     * activated only after a capability check.  Limine remains the safe boot
     * framebuffer on machines where the PCI backend is not compatible. */
    debug_write("boot: GPU backends ready; using Limine framebuffer\n");
    
debug_write("boot: heap initialized\n");
    task_init();
    process_table_init();
    syscall_init();
    pit_init(60);
    debug_write("boot: initialized PIT\n");

    debug_write("\n--- [WFS MOUNT START] ---\n");
    if (!wfs_mount_or_format_volatile()) {
        debug_write("WFS: unavailable; boot continues without writable storage\n");
    } else {
        debug_write("WFS: MOUNT OK\n");
        /* Standard OS namespace.  Program is the application root exposed
         * to the C++ API; the others keep drivers and user data separate. */
        const char *system_dirs[] = { "Home", "System", "Settings", "Boot", "Program", "Drivers", "Users" };
        for (uint64_t i = 0; i < sizeof(system_dirs) / sizeof(system_dirs[0]); ++i) {
            if (wfs_mkdir(system_dirs[i])) {
                debug_write("WFS: created directory ");
                debug_write(system_dirs[i]);
                debug_write("\n");
            }
        }
        install_embedded_apps();
    }
    debug_write("--- [WFS MOUNT END] ---\n\n");
}
static void test_task_a(void)
{
    for (;;) {
        debug_write("[task_a] running\n");
        for (volatile int i = 0; i < 5000000; i++);
        task_yield();
    }

debug_write("boot: initializing task_a\n");

}
static void test_task_b(void)
{
    for (;;) {
        debug_write("[task_b] running\n");
        for (volatile int i = 0; i < 5000000; i++);
        task_yield();
    }

debug_write("boot: initializing task_b\n");

}
void kernel_main(void)
{
    
    debug_write("boot: entered kernel_main\n");
    if (!LIMINE_BASE_REVISION_SUPPORTED(limine_base_revision)) {
        debug_write("boot: unsupported Limine base revision\n");
        for (;;) {
            __asm__ volatile("cli; hlt");
        }
    }

    initialize_boot_services();

    struct limine_framebuffer *framebuffer = 0;
    if (framebuffer_request.response && framebuffer_request.response->framebuffer_count > 0) {
        framebuffer = framebuffer_request.response->framebuffers[0];
        mouse_set_screen_size((uint16_t)framebuffer->width,
                              (uint16_t)framebuffer->height);

        /* Display driver'a framebuffer'ı set et */
        display_set_framebuffer(framebuffer);

        /* Display driver'ı init et (PMM/VMM zaten init edildi) */
        debug_write("boot: initializing display driver\n");
        display_driver_init();

        /* Back Buffer'ı başlat */
        debug_write("boot: initializing back buffer\n");
        if (!display_backbuffer_init()) {
            debug_write("boot: ERROR - back buffer initialization failed, using direct framebuffer\n");
        } else {
            if (framebuffer->bpp == 32 &&
                framebuffer->memory_model == LIMINE_FRAMEBUFFER_RGB &&
                virtio_gpu_init(vmm_get_active(), framebuffer->width,
                                framebuffer->height, framebuffer->pitch)) {
                debug_write("boot: VirtIO-GPU 2D scanout enabled\n");
            }
        }

        draw_boot_banner(framebuffer);

        /* Login ekranını çiz */
        debug_write("boot: drawing login screen\n");
        draw_login_screen(framebuffer);

        /* Back buffer'ı framebuffer'a kopyala (sadece back buffer varsa) */
        if (display_get_backbuffer()) {
            debug_write("boot: flipping back buffer to framebuffer\n");
            display_backbuffer_flip();
        }

        /* Mouse imlecini başlangıç pozisyonunda çiz (ekran ortası) */
        int16_t start_x = framebuffer->width / 2;
        int16_t start_y = framebuffer->height / 2;
        mouse_set_position(start_x, start_y);
        prev_mouse_x = start_x;
        prev_mouse_y = start_y;
        debug_write("boot: mouse cursor initialized at center\n");

        /* Present the clean scene first, then draw the cursor on the front buffer. */
        if (display_get_backbuffer()) {
            display_backbuffer_flip();
        }
        draw_cursor_overlay(framebuffer, start_x, start_y);
    }

    /* Keep the UI loop as the only runnable task while input/graphics are
     * being validated. The test tasks can otherwise suspend this loop after
     * its first cursor frame. */
    debug_write("boot: enabling interrupts (UI task only)\n");

    __asm__ volatile("sti");
    debug_write("boot: interrupts enabled — multitasking active\n");

    /* Main kernel loop — also acts as idle task */
    while (1) {
        char character;
        while (keyboard_read_char(&character)) {
            if (!desktop_active && (character == '\n' || character == '\r')) {
                desktop_active = 1;
                active_app = 0;
                draw_desktop(framebuffer);
                scene_dirty = 1;
                continue;
            }
            if (!desktop_active) {
                if (character == '\t') {
                    active_login_field = active_login_field == 1 ? 2 : 1;
                } else if (character == '\n' || character == '\r') {
                    desktop_active = 1;
                    draw_desktop(framebuffer);
                    scene_dirty = 1;
                    continue;
                } else {
                    login_text_input(character);
                }
                draw_login_screen(framebuffer);
                scene_dirty = 1;
            }
            if (desktop_active && active_app == 5) {
                if (character == 'y' || character == 'Y') {
                    if (sys_power_off() < 0) {
                        strcpy(power_message, "Power off failed; ACPI/storage unavailable.");
                        scene_dirty = 1;
                    }
                } else if (character == 'n' || character == 'N' || character == 27) {
                    active_app = 0;
                    draw_desktop(framebuffer);
                    scene_dirty = 1;
                }
            }
        }

        /* Mouse pozisyonunu oku ve imleci çiz */
        int16_t mouse_x, mouse_y;
        if (mouse_get_position(&mouse_x, &mouse_y)) {
            /* Önceki pozisyonu temizle */
            uint8_t buttons = mouse_get_buttons();
            if (desktop_active && (mouse_x != prev_mouse_x || mouse_y != prev_mouse_y ||
                                   buttons != previous_buttons))
                syscall_queue_mouse_event(mouse_x, mouse_y, buttons);
            if (!desktop_active && (buttons & MOUSE_BUTTON_LEFT) && !(previous_buttons & MOUSE_BUTTON_LEFT)) {
                int32_t box_x = ((int32_t)framebuffer->width - 400) / 2;
                int32_t box_y = ((int32_t)framebuffer->height - 300) / 2;
                if (mouse_y >= box_y + 120 && mouse_y < box_y + 150) {
                    active_login_field = 1;
                    draw_login_screen(framebuffer);
                    scene_dirty = 1;
                } else if (mouse_y >= box_y + 190 && mouse_y < box_y + 220) {
                    active_login_field = 2;
                    draw_login_screen(framebuffer);
                    scene_dirty = 1;
                } else if (mouse_x >= box_x + 150 && mouse_x < box_x + 250 &&
                    mouse_y >= box_y + 250 && mouse_y < box_y + 280) {
                    desktop_active = 1;
                    draw_desktop(framebuffer);
                    scene_dirty = 1;
                }
            }
            if (desktop_active && (buttons & MOUSE_BUTTON_LEFT) && !(previous_buttons & MOUSE_BUTTON_LEFT)) {
                uint8_t icon = desktop_icon_at(mouse_x, mouse_y);
                uint64_t now = pit_get_ticks();
                debug_write("desktop click icon=");
                debug_write_hex8(icon);
                debug_write(" x=");
                debug_write_hex16((uint16_t)mouse_x);
                debug_write(" y=");
                debug_write_hex16((uint16_t)mouse_y);
                debug_write("\n");
                if (icon >= 1 && icon <= 3) {
                    const char *folder = icon == 1 ? "Home" :
                                         (icon == 2 ? "Program" : "Settings");
                    strcpy(active_directory, folder);
                    active_app = 3;
                    app_window_x = 150;
                    app_window_y = 90;
                    app_window_minimized = 0;
                    draw_desktop(framebuffer);
                    draw_active_app(framebuffer);
                    scene_dirty = 1;
                } else if (icon == 5) {
                    int64_t exec_result = sys_exec("notepad.elf", 0);
                    if (exec_result < 0)
                        debug_write("notepad: application could not be started\n");
                    active_app = 0;
                    draw_desktop(framebuffer);
                    scene_dirty = 1;
                } else if (icon == 7) {
                    int64_t exec_result = sys_exec("file_manager.elf", 0);
                    if (exec_result < 0)
                        debug_write("file manager: application could not be started\n");
                    active_app = 0;
                    draw_desktop(framebuffer);
                    scene_dirty = 1;
                } else if (icon == 6) {
                    strcpy(power_message, "Unsaved work may be lost.");
                    active_app = 5;
                    app_window_x = 150;
                    app_window_y = 90;
                    app_window_minimized = 0;
                    draw_desktop(framebuffer);
                    draw_active_app(framebuffer);
                    scene_dirty = 1;
                } else if (icon && icon == last_click_icon && now - last_click_tick <= 25) {
                    active_app = icon == 4 ? 1 : (icon == 2 ? 3 : 2);
                    app_window_x = 150;
                    app_window_y = 90;
                    app_window_minimized = 0;
                    draw_desktop(framebuffer);
                    draw_active_app(framebuffer);
                    scene_dirty = 1;
                    last_click_icon = 0;
                } else {
                    last_click_icon = icon;
                    last_click_tick = now;
                }
            }
            if (desktop_active && active_app && (buttons & MOUSE_BUTTON_LEFT) &&
                !(previous_buttons & MOUSE_BUTTON_LEFT)) {
                if (active_app == 5 && !app_window_minimized &&
                    mouse_y >= app_window_y + 112 && mouse_y < app_window_y + 144) {
                    if (mouse_x >= app_window_x + 24 && mouse_x < app_window_x + 144) {
                        if (sys_power_off() < 0) {
                            strcpy(power_message, "Power off failed; ACPI/storage unavailable.");
                            scene_dirty = 1;
                        }
                    } else if (mouse_x >= app_window_x + 160 &&
                               mouse_x < app_window_x + 280) {
                        active_app = 0;
                        scene_dirty = 1;
                    }
                }
                if (active_app == 3 && !app_window_minimized &&
                    mouse_x >= app_window_x + 12 && mouse_x < app_window_x + 320 &&
                    mouse_y >= app_window_y + 62 && mouse_y < app_window_y + 62 + 8 * 18) {
                    struct wfs_inode *directory = wfs_find(active_directory);
                    struct wfs_dirent entries[8];
                    uint32_t count = wfs_list_directory(directory, entries, 8);
                    uint32_t row = (uint32_t)(mouse_y - (app_window_y + 62)) / 18;
                    if (row < count && entries[row].type == WFS_TYPE_FILE) {
                        debug_write("exec click: ");
                        debug_write(entries[row].name);
                        debug_write("\n");
                        int64_t exec_result = sys_exec(entries[row].name, 0);
                        if (exec_result < 0) {
                            debug_write("exec: application could not be started\n");
                        } else {
                            active_app = 0;
                            scene_dirty = 1;
                        }
                    }
                }
                if (app_window_minimized && mouse_x >= 120 && mouse_x < 250 &&
                    mouse_y >= (int16_t)framebuffer->height - 42) {
                    app_window_minimized = 0;
                    scene_dirty = 1;
                }
                int32_t wx = app_window_x;
                int32_t wy = app_window_y;
                int32_t ww = (int32_t)framebuffer->width - 300;
                if (mouse_x >= wx + ww - 30 && mouse_x < wx + ww - 12 &&
                    mouse_y >= wy + 6 && mouse_y < wy + 22) {
                    active_app = 0;
                    app_window_dragging = 0;
                    draw_desktop(framebuffer);
                    scene_dirty = 1;
                } else if (mouse_x >= wx + ww - 54 && mouse_x < wx + ww - 36 &&
                           mouse_y >= wy + 6 && mouse_y < wy + 22) {
                    app_window_minimized = 1;
                    scene_dirty = 1;
                } else if (!app_window_minimized && mouse_x >= wx && mouse_x < wx + ww &&
                           mouse_y >= wy && mouse_y < wy + 28) {
                    app_window_dragging = 1;
                    app_drag_offset_x = mouse_x - wx;
                    app_drag_offset_y = mouse_y - wy;
                }
            }
            if (desktop_active && active_app && app_window_dragging &&
                (buttons & MOUSE_BUTTON_LEFT)) {
                app_window_x = mouse_x - app_drag_offset_x;
                app_window_y = mouse_y - app_drag_offset_y;
                if (app_window_x < 0) app_window_x = 0;
                if (app_window_y < 0) app_window_y = 0;
                if (app_window_x > (int32_t)framebuffer->width - 80)
                    app_window_x = (int32_t)framebuffer->width - 80;
                if (app_window_y > (int32_t)framebuffer->height - 30)
                    app_window_y = (int32_t)framebuffer->height - 30;
                scene_dirty = 1;
            }
            if (!(buttons & MOUSE_BUTTON_LEFT)) app_window_dragging = 0;
            previous_buttons = buttons;
            prev_mouse_x = mouse_x;
            prev_mouse_y = mouse_y;
        }

        /* Static scenes stay on screen; only changed scenes and cursor movement
         * need a present. The clean backbuffer also removes the prior cursor. */
        if (desktop_active && active_app && scene_dirty) {
            draw_desktop(framebuffer);
            draw_active_app(framebuffer);
        }
        uint8_t cursor_moved = prev_mouse_x != presented_mouse_x ||
                               prev_mouse_y != presented_mouse_y;
        if (framebuffer && !display_get_backbuffer() && cursor_moved &&
            !scene_dirty) {
            if (desktop_active) {
                draw_desktop(framebuffer);
                draw_active_app(framebuffer);
            } else {
                draw_login_screen(framebuffer);
            }
            scene_dirty = 1;
        }
        if (framebuffer && display_get_backbuffer() && scene_dirty)
            display_backbuffer_flip();
        else if (framebuffer && display_get_backbuffer() && cursor_moved) {
            /* The backbuffer is the clean scene. Restore only the cursor's
             * previous rectangle before drawing the cursor at its new spot. */
            wgf_rect_t previous_cursor = {
                presented_mouse_x, presented_mouse_y, 16, 16
            };
            display_backbuffer_flip_region(&previous_cursor);
        }
        if (framebuffer && prev_mouse_x >= 0 && prev_mouse_y >= 0 &&
            (scene_dirty || cursor_moved))
            draw_cursor_overlay(framebuffer, prev_mouse_x, prev_mouse_y);
        presented_mouse_x = prev_mouse_x;
        presented_mouse_y = prev_mouse_y;
        scene_dirty = 0;

        task_yield();
        /* Poll AUX output as a compatibility fallback. Some QEMU/firmware
         * combinations expose PS/2 mouse bytes but fail to route IRQ12. */
        mouse_poll();
        
        /* USB mouse polling */
        usb_mouse_poll();
        
        __asm__ volatile("hlt");
    }
}
