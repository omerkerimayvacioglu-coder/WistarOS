#include "../include/gui.h"
#include "../include/string.h"
#include "../include/debug.h"
#include "wgf.h"

/* Global GUI context */
static struct gui_context g_gui_ctx = {0};
static wgf_context_t g_wgf_ctx;

/* Maksimum pencere ve widget sayısı */
#define MAX_WINDOWS 16
#define MAX_BUTTONS 64
#define MAX_LABELS 64

/* Statik pencere ve widget havuzları */
static struct gui_window g_windows[MAX_WINDOWS];
static struct gui_button g_buttons[MAX_BUTTONS];
static struct gui_label g_labels[MAX_LABELS];

static uint8_t g_window_count = 0;
static uint8_t g_button_count = 0;
static uint8_t g_label_count = 0;

/* Cursor compositing state.  The old implementation erased the cursor with
 * the global background colour, which destroyed the login form underneath. */
static uint32_t g_cursor_saved[16 * 16];
static int32_t g_cursor_saved_x;
static int32_t g_cursor_saved_y;
static uint8_t g_cursor_saved_valid = 0;

/* Yardımcı fonksiyonlar */
static uint8_t rect_contains_point(struct gui_rect *rect, int32_t x, int32_t y) {
    return (x >= rect->x && x < (int32_t)(rect->x + rect->width) &&
            y >= rect->y && y < (int32_t)(rect->y + rect->height));
}

/* Temel GUI fonksiyonları */
void gui_init(void *framebuffer, uint64_t pitch, uint32_t width, uint32_t height) {
    debug_write("gui: initializing GUI API\n");

    g_gui_ctx.framebuffer = framebuffer;
    g_gui_ctx.pitch = pitch;
    g_gui_ctx.width = width;
    g_gui_ctx.height = height;
    g_gui_ctx.bg_color = GUI_COLOR_BACKGROUND;
    g_gui_ctx.focused_window = 0;
    g_gui_ctx.mouse_pos.x = 0;
    g_gui_ctx.mouse_pos.y = 0;
    g_gui_ctx.mouse_buttons = 0;

    wgf_surface_t surface;
    if (wgf_surface_init(&surface, framebuffer, width, height, pitch,
                         WGF_PIXEL_XRGB8888) == WGF_OK)
        (void)wgf_context_init(&g_wgf_ctx, &surface);

    /* Widget havuzlarını sıfırla */
    for (int i = 0; i < MAX_WINDOWS; i++) {
        g_windows[i].title = 0;
        g_windows[i].is_visible = 0;
    }
    for (int i = 0; i < MAX_BUTTONS; i++) {
        g_buttons[i].text = 0;
        g_buttons[i].is_visible = 0;
    }
    for (int i = 0; i < MAX_LABELS; i++) {
        g_labels[i].text = 0;
        g_labels[i].is_visible = 0;
    }

    g_window_count = 0;
    g_button_count = 0;
    g_label_count = 0;

    debug_write("gui: GUI API initialized\n");
}

void gui_set_framebuffer(void *framebuffer) {
    g_gui_ctx.framebuffer = framebuffer;
    wgf_surface_t surface;
    if (wgf_surface_init(&surface, framebuffer, g_gui_ctx.width,
                         g_gui_ctx.height, g_gui_ctx.pitch,
                         WGF_PIXEL_XRGB8888) == WGF_OK)
        (void)wgf_context_init(&g_wgf_ctx, &surface);
}

void gui_set_background_color(uint32_t color) {
    g_gui_ctx.bg_color = color;
}

void gui_clear(void) {
    (void)wgf_clear(&g_wgf_ctx, g_gui_ctx.bg_color);
}

void gui_present(void) {
    (void)wgf_present(&g_wgf_ctx);
}

void gui_set_presenter(wgf_present_fn present, void *userdata) {
    (void)wgf_context_set_presenter(&g_wgf_ctx, present, userdata);
}

/* Pencere fonksiyonları */
struct gui_window* gui_window_create(const char *title, int32_t x, int32_t y, uint32_t width, uint32_t height) {
    if (g_window_count >= MAX_WINDOWS) {
        debug_write("gui: ERROR - max windows reached\n");
        return 0;
    }
    
    struct gui_window *window = &g_windows[g_window_count];
    
    window->rect.x = x;
    window->rect.y = y;
    window->rect.width = width;
    window->rect.height = height;
    window->title = title;
    window->state = GUI_WINDOW_STATE_NORMAL;
    window->is_visible = 1;
    window->is_focused = 0;
    window->bg_color = GUI_COLOR_WINDOW_BG;
    window->border_color = GUI_COLOR_WINDOW_BORDER;
    
    g_window_count++;
    
    debug_write("gui: window created '");
    debug_write(title);
    debug_write("'\n");
    
    return window;
}

void gui_window_destroy(struct gui_window *window) {
    if (!window) {
        return;
    }
    
    window->is_visible = 0;
    window->title = 0;
}

void gui_window_show(struct gui_window *window) {
    if (window) {
        window->is_visible = 1;
    }
}

void gui_window_hide(struct gui_window *window) {
    if (window) {
        window->is_visible = 0;
    }
}

void gui_window_move(struct gui_window *window, int32_t x, int32_t y) {
    if (window) {
        window->rect.x = x;
        window->rect.y = y;
    }
}

void gui_window_resize(struct gui_window *window, uint32_t width, uint32_t height) {
    if (window) {
        window->rect.width = width;
        window->rect.height = height;
    }
}

void gui_window_set_focus(struct gui_window *window) {
    /* Tüm pencerelerin focus'unu kaldır */
    for (int i = 0; i < MAX_WINDOWS; i++) {
        g_windows[i].is_focused = 0;
    }
    
    if (window) {
        window->is_focused = 1;
        g_gui_ctx.focused_window = window;
    }
}

void gui_window_draw(struct gui_window *window) {
    if (!window || !window->is_visible || !g_gui_ctx.framebuffer) {
        return;
    }
    
    struct gui_rect *rect = &window->rect;
    
    /* Pencere arka planını çiz */
    gui_draw_rect(rect, window->bg_color);
    
    /* Pencere border'ını çiz */
    gui_draw_rect_outline(rect, window->border_color, GUI_WINDOW_BORDER_WIDTH);
    
    /* Title bar'ı çiz */
    struct gui_rect title_rect;
    title_rect.x = rect->x;
    title_rect.y = rect->y;
    title_rect.width = rect->width;
    title_rect.height = GUI_TITLE_BAR_HEIGHT;
    gui_draw_rect(&title_rect, GUI_COLOR_TITLE_BAR);
    
    /* Title text'i çiz */
    if (window->title) {
        DrawString(g_gui_ctx.framebuffer, (char*)window->title, 
                   g_gui_ctx.pitch, rect->x + 4, rect->y + 4, GUI_COLOR_TITLE_TEXT);
    }
}

/* Buton fonksiyonları */
struct gui_button* gui_button_create(const char *text, int32_t x, int32_t y, uint32_t width, uint32_t height) {
    if (g_button_count >= MAX_BUTTONS) {
        debug_write("gui: ERROR - max buttons reached\n");
        return 0;
    }
    
    struct gui_button *button = &g_buttons[g_button_count];
    
    button->rect.x = x;
    button->rect.y = y;
    button->rect.width = width;
    button->rect.height = height;
    button->text = text;
    button->state = GUI_BUTTON_STATE_NORMAL;
    button->is_visible = 1;
    button->is_enabled = 1;
    button->on_click = 0;
    
    g_button_count++;
    
    debug_write("gui: button created '");
    debug_write(text);
    debug_write("'\n");
    
    return button;
}

void gui_button_destroy(struct gui_button *button) {
    if (!button) {
        return;
    }
    
    button->is_visible = 0;
    button->text = 0;
    button->on_click = 0;
}

void gui_button_set_position(struct gui_button *button, int32_t x, int32_t y) {
    if (button) {
        button->rect.x = x;
        button->rect.y = y;
    }
}

void gui_button_set_on_click(struct gui_button *button, void (*callback)(void)) {
    if (button) {
        button->on_click = callback;
    }
}

void gui_button_draw(struct gui_button *button) {
    if (!button || !button->is_visible || !g_gui_ctx.framebuffer) {
        return;
    }
    
    uint32_t bg_color;
    
    switch (button->state) {
        case GUI_BUTTON_STATE_NORMAL:
            bg_color = GUI_COLOR_BUTTON_NORMAL;
            break;
        case GUI_BUTTON_STATE_HOVER:
            bg_color = GUI_COLOR_BUTTON_HOVER;
            break;
        case GUI_BUTTON_STATE_CLICKED:
            bg_color = GUI_COLOR_BUTTON_CLICK;
            break;
        case GUI_BUTTON_STATE_DISABLED:
            bg_color = RGB(50, 50, 50);
            break;
        default:
            bg_color = GUI_COLOR_BUTTON_NORMAL;
            break;
    }
    
    /* Buton arka planını çiz */
    gui_draw_rect(&button->rect, bg_color);
    
    /* Buton border'ını çiz */
    gui_draw_rect_outline(&button->rect, GUI_COLOR_WINDOW_BORDER, 1);
    
    /* Buton text'ini çiz */
    if (button->text) {
        uint32_t text_len = strlen(button->text);
        int32_t text_x = button->rect.x + (button->rect.width - text_len * 8) / 2;
        int32_t text_y = button->rect.y + (button->rect.height - 8) / 2;
        
        DrawString(g_gui_ctx.framebuffer, (char*)button->text,
                   g_gui_ctx.pitch, text_x, text_y, GUI_COLOR_BUTTON_TEXT);
    }
}

void gui_button_handle_mouse(struct gui_button *button, int32_t mouse_x, int32_t mouse_y, uint8_t mouse_down) {
    if (!button || !button->is_enabled) {
        return;
    }
    
    if (rect_contains_point(&button->rect, mouse_x, mouse_y)) {
        if (mouse_down) {
            button->state = GUI_BUTTON_STATE_CLICKED;
            
            /* Click callback'ini çağır */
            if (button->on_click) {
                button->on_click();
            }
        } else {
            button->state = GUI_BUTTON_STATE_HOVER;
        }
    } else {
        button->state = GUI_BUTTON_STATE_NORMAL;
    }
}

/* Label fonksiyonları */
struct gui_label* gui_label_create(const char *text, int32_t x, int32_t y, uint32_t text_color) {
    if (g_label_count >= MAX_LABELS) {
        debug_write("gui: ERROR - max labels reached\n");
        return 0;
    }
    
    struct gui_label *label = &g_labels[g_label_count];
    
    label->rect.x = x;
    label->rect.y = y;
    label->rect.width = strlen(text) * 8;
    label->rect.height = 8;
    label->text = text;
    label->text_color = text_color;
    label->is_visible = 1;
    
    g_label_count++;
    
    debug_write("gui: label created '");
    debug_write(text);
    debug_write("'\n");
    
    return label;
}

void gui_label_destroy(struct gui_label *label) {
    if (!label) {
        return;
    }
    
    label->is_visible = 0;
    label->text = 0;
}

void gui_label_set_text(struct gui_label *label, const char *text) {
    if (label) {
        label->text = text;
        label->rect.width = strlen(text) * 8;
    }
}

void gui_label_set_position(struct gui_label *label, int32_t x, int32_t y) {
    if (label) {
        label->rect.x = x;
        label->rect.y = y;
    }
}

void gui_label_draw(struct gui_label *label) {
    if (!label || !label->is_visible || !label->text || !g_gui_ctx.framebuffer) {
        return;
    }
    
    DrawString(g_gui_ctx.framebuffer, (char*)label->text,
               g_gui_ctx.pitch, label->rect.x, label->rect.y, label->text_color);
}

/* Çizim yardımcı fonksiyonları */
void gui_draw_rect(struct gui_rect *rect, uint32_t color) {
    if (!rect || !g_gui_ctx.framebuffer) {
        return;
    }
    wgf_rect_t wgf_rect = { rect->x, rect->y, rect->width, rect->height };
    (void)wgf_fill_rect(&g_wgf_ctx, &wgf_rect, color);
}

void gui_draw_rect_outline(struct gui_rect *rect, uint32_t color, uint32_t border_width) {
    if (!rect || !g_gui_ctx.framebuffer || border_width == 0) {
        return;
    }
    
    int32_t x1 = rect->x;
    int32_t y1 = rect->y;
    int32_t x2 = x1 + (int32_t)rect->width - 1;
    int32_t y2 = y1 + (int32_t)rect->height - 1;
    
    /* Üst kenar */
    for (uint32_t w = 0; w < border_width && (y1 + (int32_t)w) <= y2; w++) {
        gui_draw_line(x1, y1 + w, x2, y1 + w, color);
    }
    
    /* Alt kenar */
    for (uint32_t w = 0; w < border_width && (y2 - (int32_t)w) >= y1; w++) {
        gui_draw_line(x1, y2 - w, x2, y2 - w, color);
    }
    
    /* Sol kenar */
    for (uint32_t w = 0; w < border_width && (x1 + (int32_t)w) <= x2; w++) {
        gui_draw_line(x1 + w, y1, x1 + w, y2, color);
    }
    
    /* Sağ kenar */
    for (uint32_t w = 0; w < border_width && (x2 - (int32_t)w) >= x1; w++) {
        gui_draw_line(x2 - w, y1, x2 - w, y2, color);
    }
}

void gui_draw_line(int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t color) {
    if (!g_gui_ctx.framebuffer) {
        return;
    }
    
    int32_t dx = (x2 > x1) ? (x2 - x1) : (x1 - x2);
    int32_t dy = (y2 > y1) ? (y2 - y1) : (y1 - y2);
    int32_t sx = (x1 < x2) ? 1 : -1;
    int32_t sy = (y1 < y2) ? 1 : -1;
    int32_t err = dx - dy;
    
    while (1) {
        if (x1 >= 0 && x1 < (int32_t)g_gui_ctx.width && 
            y1 >= 0 && y1 < (int32_t)g_gui_ctx.height) {
            PutPixel(g_gui_ctx.framebuffer, g_gui_ctx.pitch, x1, y1, color);
        }
        
        if (x1 == x2 && y1 == y2) {
            break;
        }
        
        int32_t e2 = 2 * err;
        if (e2 > -dy) {
            err -= dy;
            x1 += sx;
        }
        if (e2 < dx) {
            err += dx;
            y1 += sy;
        }
    }
}

void gui_draw_circle(int32_t center_x, int32_t center_y, uint32_t radius, uint32_t color) {
    if (!g_gui_ctx.framebuffer || radius == 0) {
        return;
    }
    
    int32_t x = 0;
    int32_t y = radius;
    int32_t d = 1 - (int32_t)radius;
    
    while (x <= y) {
        /* 8 simetrik nokta */
        if (center_x + x >= 0 && center_x + x < (int32_t)g_gui_ctx.width &&
            center_y + y >= 0 && center_y + y < (int32_t)g_gui_ctx.height) {
            PutPixel(g_gui_ctx.framebuffer, g_gui_ctx.pitch, center_x + x, center_y + y, color);
        }
        if (center_x - x >= 0 && center_x - x < (int32_t)g_gui_ctx.width &&
            center_y + y >= 0 && center_y + y < (int32_t)g_gui_ctx.height) {
            PutPixel(g_gui_ctx.framebuffer, g_gui_ctx.pitch, center_x - x, center_y + y, color);
        }
        if (center_x + x >= 0 && center_x + x < (int32_t)g_gui_ctx.width &&
            center_y - y >= 0 && center_y - y < (int32_t)g_gui_ctx.height) {
            PutPixel(g_gui_ctx.framebuffer, g_gui_ctx.pitch, center_x + x, center_y - y, color);
        }
        if (center_x - x >= 0 && center_x - x < (int32_t)g_gui_ctx.width &&
            center_y - y >= 0 && center_y - y < (int32_t)g_gui_ctx.height) {
            PutPixel(g_gui_ctx.framebuffer, g_gui_ctx.pitch, center_x - x, center_y - y, color);
        }
        if (center_x + y >= 0 && center_x + y < (int32_t)g_gui_ctx.width &&
            center_y + x >= 0 && center_y + x < (int32_t)g_gui_ctx.height) {
            PutPixel(g_gui_ctx.framebuffer, g_gui_ctx.pitch, center_x + y, center_y + x, color);
        }
        if (center_x - y >= 0 && center_x - y < (int32_t)g_gui_ctx.width &&
            center_y + x >= 0 && center_y + x < (int32_t)g_gui_ctx.height) {
            PutPixel(g_gui_ctx.framebuffer, g_gui_ctx.pitch, center_x - y, center_y + x, color);
        }
        if (center_x + y >= 0 && center_x + y < (int32_t)g_gui_ctx.width &&
            center_y - x >= 0 && center_y - x < (int32_t)g_gui_ctx.height) {
            PutPixel(g_gui_ctx.framebuffer, g_gui_ctx.pitch, center_x + y, center_y - x, color);
        }
        if (center_x - y >= 0 && center_x - y < (int32_t)g_gui_ctx.width &&
            center_y - x >= 0 && center_y - x < (int32_t)g_gui_ctx.height) {
            PutPixel(g_gui_ctx.framebuffer, g_gui_ctx.pitch, center_x - y, center_y - x, color);
        }
        
        if (d < 0) {
            d += 2 * x + 3;
        } else {
            d += 2 * (x - y) + 5;
            y--;
        }
        x++;
    }
}

void gui_draw_triangle(int32_t x1, int32_t y1, int32_t x2, int32_t y2, int32_t x3, int32_t y3, uint32_t color) {
    if (!g_gui_ctx.framebuffer) {
        return;
    }
    
    /* Üç kenarı çiz */
    gui_draw_line(x1, y1, x2, y2, color);
    gui_draw_line(x2, y2, x3, y3, color);
    gui_draw_line(x3, y3, x1, y1, color);
}

void gui_draw_cursor(int32_t x, int32_t y) {
    if (!g_gui_ctx.framebuffer) {
        return;
    }

    /* Save the complete cursor rectangle before painting it.  Restoring the
     * exact pixels (instead of painting the background colour) keeps windows,
     * text and the login form intact when the pointer moves. */
    for (int32_t row = 0; row < 16; ++row) {
        for (int32_t col = 0; col < 16; ++col) {
            int32_t px = x + col;
            int32_t py = y + row;
            uint32_t saved = g_gui_ctx.bg_color;
            if (px >= 0 && px < (int32_t)g_gui_ctx.width &&
                py >= 0 && py < (int32_t)g_gui_ctx.height) {
                saved = *(uint32_t *)((uint8_t *)g_gui_ctx.framebuffer +
                                      (uint64_t)py * g_gui_ctx.pitch +
                                      (uint64_t)px * 4);
            }
            g_cursor_saved[row * 16 + col] = saved;
        }
    }
    g_cursor_saved_x = x;
    g_cursor_saved_y = y;
    g_cursor_saved_valid = 1;
    
    uint32_t cursor_color = RGB(255, 255, 0); /* Sarı - daha belirgin */
    uint32_t cursor_border = RGB(0, 0, 0);
    
    /* Daha büyük ve belirgin mouse cursor */
    /* Diagonal çizgi */
    for (int i = 0; i < 16; i++) {
        if (x + i >= 0 && x + i < (int32_t)g_gui_ctx.width &&
            y + i >= 0 && y + i < (int32_t)g_gui_ctx.height) {
            PutPixel(g_gui_ctx.framebuffer, g_gui_ctx.pitch, x + i, y + i, cursor_color);
        }
    }
    
    /* Üst kenar */
    for (int i = 0; i < 16; i++) {
        if (x + i >= 0 && x + i < (int32_t)g_gui_ctx.width &&
            y >= 0 && y < (int32_t)g_gui_ctx.height) {
            PutPixel(g_gui_ctx.framebuffer, g_gui_ctx.pitch, x + i, y, cursor_color);
        }
    }
    
    /* Sağ kenar */
    for (int i = 0; i < 6; i++) {
        if (x + 15 >= 0 && x + 15 < (int32_t)g_gui_ctx.width &&
            y + i >= 0 && y + i < (int32_t)g_gui_ctx.height) {
            PutPixel(g_gui_ctx.framebuffer, g_gui_ctx.pitch, x + 15, y + i, cursor_color);
        }
    }
    
    /* Border (siyah), clipped like the rest of the cursor. */
    if (x >= 0 && x < (int32_t)g_gui_ctx.width && y >= 0 && y < (int32_t)g_gui_ctx.height)
        PutPixel(g_gui_ctx.framebuffer, g_gui_ctx.pitch, x, y, cursor_border);
    if (x + 15 >= 0 && x + 15 < (int32_t)g_gui_ctx.width && y >= 0 && y < (int32_t)g_gui_ctx.height)
        PutPixel(g_gui_ctx.framebuffer, g_gui_ctx.pitch, x + 15, y, cursor_border);
    if (x + 15 >= 0 && x + 15 < (int32_t)g_gui_ctx.width && y + 5 >= 0 && y + 5 < (int32_t)g_gui_ctx.height)
        PutPixel(g_gui_ctx.framebuffer, g_gui_ctx.pitch, x + 15, y + 5, cursor_border);
    if (x + 15 >= 0 && x + 15 < (int32_t)g_gui_ctx.width && y + 15 >= 0 && y + 15 < (int32_t)g_gui_ctx.height)
        PutPixel(g_gui_ctx.framebuffer, g_gui_ctx.pitch, x + 15, y + 15, cursor_border);
}

void gui_draw_cursor_direct(void *framebuffer, uint64_t pitch,
                            uint32_t width, uint32_t height,
                            int32_t x, int32_t y)
{
    if (!framebuffer) return;
    uint32_t color = RGB(255, 255, 0);
    uint32_t border = RGB(0, 0, 0);
    for (int i = 0; i < 16; ++i) {
        if (x + i >= 0 && x + i < (int32_t)width && y + i >= 0 && y + i < (int32_t)height)
            PutPixel(framebuffer, pitch, x + i, y + i, color);
        if (x + i >= 0 && x + i < (int32_t)width && y >= 0 && y < (int32_t)height)
            PutPixel(framebuffer, pitch, x + i, y, color);
    }
    for (int i = 0; i < 6; ++i)
        if (x + 15 >= 0 && x + 15 < (int32_t)width && y + i >= 0 && y + i < (int32_t)height)
            PutPixel(framebuffer, pitch, x + 15, y + i, color);
    if (x >= 0 && x < (int32_t)width && y >= 0 && y < (int32_t)height)
        PutPixel(framebuffer, pitch, x, y, border);
    if (x + 15 >= 0 && x + 15 < (int32_t)width && y >= 0 && y < (int32_t)height)
        PutPixel(framebuffer, pitch, x + 15, y, border);
    if (x + 15 >= 0 && x + 15 < (int32_t)width && y + 5 >= 0 && y + 5 < (int32_t)height)
        PutPixel(framebuffer, pitch, x + 15, y + 5, border);
    if (x + 15 >= 0 && x + 15 < (int32_t)width && y + 15 >= 0 && y + 15 < (int32_t)height)
        PutPixel(framebuffer, pitch, x + 15, y + 15, border);
}

void gui_clear_cursor(int32_t x, int32_t y) {
    (void)x;
    (void)y;
    if (!g_gui_ctx.framebuffer || !g_cursor_saved_valid) {
        return;
    }

    for (int32_t row = 0; row < 16; ++row) {
        for (int32_t col = 0; col < 16; ++col) {
            int32_t px = g_cursor_saved_x + col;
            int32_t py = g_cursor_saved_y + row;
            if (px >= 0 && px < (int32_t)g_gui_ctx.width &&
                py >= 0 && py < (int32_t)g_gui_ctx.height) {
                *(uint32_t *)((uint8_t *)g_gui_ctx.framebuffer +
                              (uint64_t)py * g_gui_ctx.pitch +
                              (uint64_t)px * 4) = g_cursor_saved[row * 16 + col];
            }
        }
    }
    g_cursor_saved_valid = 0;
}

/* Mouse input */
void gui_update_mouse_position(int32_t x, int32_t y) {
    g_gui_ctx.mouse_pos.x = x;
    g_gui_ctx.mouse_pos.y = y;
}

void gui_update_mouse_buttons(uint8_t buttons) {
    g_gui_ctx.mouse_buttons = buttons;
}
