#include "wistar_user.h"
#include "../userspace/wgf/wgf_app.h"

#define FILE_NAME "write.txt"
#define CONTENT_CAPACITY 2048

static uint64_t screen_width;
static uint64_t screen_height;
static uint64_t screen_pitch;
static wgf_app_t app;
static wgf_context_t *canvas;
static char content[CONTENT_CAPACITY];
static char status_text[80] = "Press R to read again";

static void fill(uint32_t x, uint32_t y, uint32_t width, uint32_t height,
                 uint32_t color)
{
    (void)wgf_fill_rect(canvas, &(wgf_rect_t){(int32_t)x, (int32_t)y,
                                               width, height}, color);
}

static void load_file(void)
{
    int64_t fd = wistar_open(FILE_NAME, WISTAR_O_RDONLY);
    if (fd < 0) {
        content[0] = '\0';
        status_text[0] = '\0';
        const char message[] = "Could not open write.txt";
        for (uint64_t i = 0; i < sizeof(message); ++i) status_text[i] = message[i];
        return;
    }

    int64_t amount = wistar_read((int)fd, content, CONTENT_CAPACITY - 1);
    (void)wistar_close((int)fd);
    if (amount < 0) {
        content[0] = '\0';
        const char message[] = "Read failed";
        for (uint64_t i = 0; i < sizeof(message); ++i) status_text[i] = message[i];
        return;
    }
    for (int64_t i = 0; i < amount; ++i) {
        uint8_t ch = (uint8_t)content[i];
        if (ch == '\0' || (ch < 32 && ch != '\n' && ch != '\r' && ch != '\t'))
            content[i] = '?';
    }
    content[amount] = '\0';
    const char message[] = "Read complete";
    for (uint64_t i = 0; i < sizeof(message); ++i) status_text[i] = message[i];
}

static void redraw(void)
{
    fill(0, 0, (uint32_t)screen_width, (uint32_t)screen_height, 0xff101827);
    fill(0, 0, (uint32_t)screen_width, 52, 0xff202d42);
    (void)wgf_draw_icon(canvas, WGF_ICON_DOCUMENT, 20, 17, 24, 0xff8dc8ff);
    (void)wgf_draw_text(canvas, 56, 20, "WistarOS File Reader", 0xffffffff);
    (void)wgf_draw_text(canvas, 24, 78, "write.txt", 0xff8dc8ff);
    fill(20, 108, (uint32_t)screen_width - 40,
         (uint32_t)screen_height - 176, 0xff1a2433);
    if (content[0])
        (void)wgf_draw_text(canvas, 36, 126, content, 0xffe7eaf0);
    else
        (void)wgf_draw_text(canvas, 36, 126, "The file is empty.", 0xff9daabd);
    (void)wgf_draw_text(canvas, 24, screen_height - 54, status_text, 0xff9ed0a0);
    fill(0, (uint32_t)screen_height - 32, (uint32_t)screen_width, 32,
         0xff202d42);
    (void)wgf_draw_text(canvas, 24, screen_height - 25,
                        "R: read again | ESC: close", 0xffd1dae8);
    (void)wgf_app_present(&app);
}

void _start(void)
{
    if (wistar_gui_info(&screen_width, &screen_height, &screen_pitch) < 0 ||
        screen_width < 320 || screen_height < 240 ||
        screen_pitch < screen_width * sizeof(uint32_t) ||
        screen_height > UINT64_MAX / screen_pitch)
        wistar_exit(1);

    if (wgf_app_init(&app, (void *)0x40000000ULL,
                     (uint32_t)screen_width, (uint32_t)screen_height,
                     screen_pitch) != WGF_OK)
        wistar_exit(1);
    canvas = wgf_app_context(&app);
    load_file();
    redraw();

    for (;;) {
        wgf_event_t event = {0};
        if (wgf_app_poll_event(&app, &event) > 0 && event.type == WGF_EVENT_KEY) {
            if (event.key_char == 27) wistar_exit(0);
            if (event.key_char == 'r' || event.key_char == 'R') {
                load_file();
                redraw();
            }
        }
        (void)wgf_app_sleep(10);
    }
}
