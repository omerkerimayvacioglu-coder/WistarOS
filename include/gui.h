#ifndef GUI_H
#define GUI_H

#include <stdint.h>
#include "../include/pixel.h"
#include "../include/color.h"
#include "../graphics/wgf.h"

/*
 * WistarOS Graphical User Interface API
 * Temel pencere, widget ve çizim fonksiyonları
 */

/* GUI renkleri */
#define GUI_COLOR_BACKGROUND         RGB(30, 30, 30)
#define GUI_COLOR_WINDOW_BG          RGB(45, 45, 45)
#define GUI_COLOR_WINDOW_BORDER      RGB(100, 100, 100)
#define GUI_COLOR_TITLE_BAR          RGB(60, 60, 80)
#define GUI_COLOR_TITLE_TEXT         RGB(255, 255, 255)
#define GUI_COLOR_BUTTON_NORMAL      RGB(70, 70, 90)
#define GUI_COLOR_BUTTON_HOVER       RGB(90, 90, 110)
#define GUI_COLOR_BUTTON_CLICK       RGB(50, 50, 70)
#define GUI_COLOR_BUTTON_TEXT        RGB(255, 255, 255)
#define GUI_COLOR_TEXT               RGB(220, 220, 220)

/* GUI sabitleri */
#define GUI_TITLE_BAR_HEIGHT         24
#define GUI_WINDOW_BORDER_WIDTH      2
#define GUI_BUTTON_HEIGHT            32
#define GUI_BUTTON_MIN_WIDTH         80
#define GUI_BUTTON_PADDING           8

/* Koordinat ve boyut yapıları */
struct gui_point {
    int32_t x;
    int32_t y;
};

struct gui_rect {
    int32_t x;
    int32_t y;
    uint32_t width;
    uint32_t height;
};

/* Pencere durumları */
enum gui_window_state {
    GUI_WINDOW_STATE_NORMAL = 0,
    GUI_WINDOW_STATE_MINIMIZED,
    GUI_WINDOW_STATE_MAXIMIZED,
    GUI_WINDOW_STATE_CLOSED
};

/* Widget tipleri */
enum gui_widget_type {
    GUI_WIDGET_NONE = 0,
    GUI_WIDGET_BUTTON,
    GUI_WIDGET_LABEL,
    GUI_WIDGET_TEXTBOX,
    GUI_WIDGET_MAX
};

/* Buton durumları */
enum gui_button_state {
    GUI_BUTTON_STATE_NORMAL = 0,
    GUI_BUTTON_STATE_HOVER,
    GUI_BUTTON_STATE_CLICKED,
    GUI_BUTTON_STATE_DISABLED
};

/* Window yapısı */
struct gui_window {
    struct gui_rect rect;
    const char *title;
    enum gui_window_state state;
    uint8_t is_visible;
    uint8_t is_focused;
    uint32_t bg_color;
    uint32_t border_color;
};

/* Button yapısı */
struct gui_button {
    struct gui_rect rect;
    const char *text;
    enum gui_button_state state;
    uint8_t is_visible;
    uint8_t is_enabled;
    void (*on_click)(void);
};

/* Label yapısı */
struct gui_label {
    struct gui_rect rect;
    const char *text;
    uint32_t text_color;
    uint8_t is_visible;
};

/* GUI context - global GUI durumu */
struct gui_context {
    void *framebuffer;
    uint64_t pitch;
    uint32_t width;
    uint32_t height;
    uint32_t bg_color;
    struct gui_window *focused_window;
    struct gui_point mouse_pos;
    uint8_t mouse_buttons;
};

/* Temel GUI fonksiyonları */
void gui_init(void *framebuffer, uint64_t pitch, uint32_t width, uint32_t height);
void gui_set_framebuffer(void *framebuffer);
void gui_set_background_color(uint32_t color);
void gui_clear(void);
void gui_present(void);
void gui_set_presenter(wgf_present_fn present, void *userdata);

/* Pencere fonksiyonları */
struct gui_window* gui_window_create(const char *title, int32_t x, int32_t y, uint32_t width, uint32_t height);
void gui_window_destroy(struct gui_window *window);
void gui_window_show(struct gui_window *window);
void gui_window_hide(struct gui_window *window);
void gui_window_move(struct gui_window *window, int32_t x, int32_t y);
void gui_window_resize(struct gui_window *window, uint32_t width, uint32_t height);
void gui_window_set_focus(struct gui_window *window);
void gui_window_draw(struct gui_window *window);

/* Buton fonksiyonları */
struct gui_button* gui_button_create(const char *text, int32_t x, int32_t y, uint32_t width, uint32_t height);
void gui_button_destroy(struct gui_button *button);
void gui_button_set_position(struct gui_button *button, int32_t x, int32_t y);
void gui_button_set_on_click(struct gui_button *button, void (*callback)(void));
void gui_button_draw(struct gui_button *button);
void gui_button_handle_mouse(struct gui_button *button, int32_t mouse_x, int32_t mouse_y, uint8_t mouse_down);

/* Label fonksiyonları */
struct gui_label* gui_label_create(const char *text, int32_t x, int32_t y, uint32_t text_color);
void gui_label_destroy(struct gui_label *label);
void gui_label_set_text(struct gui_label *label, const char *text);
void gui_label_set_position(struct gui_label *label, int32_t x, int32_t y);
void gui_label_draw(struct gui_label *label);

/* Çizim yardımcı fonksiyonları */
void gui_draw_rect(struct gui_rect *rect, uint32_t color);
void gui_draw_rect_outline(struct gui_rect *rect, uint32_t color, uint32_t border_width);
void gui_draw_line(int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t color);
void gui_draw_circle(int32_t center_x, int32_t center_y, uint32_t radius, uint32_t color);
void gui_draw_triangle(int32_t x1, int32_t y1, int32_t x2, int32_t y2, int32_t x3, int32_t y3, uint32_t color);
void gui_draw_cursor(int32_t x, int32_t y);
/* Paint the cursor directly on the scanout framebuffer after a backbuffer
 * flip. The next flip naturally removes the previous cursor, so no underlay
 * restore is needed. */
void gui_draw_cursor_direct(void *framebuffer, uint64_t pitch,
                           uint32_t width, uint32_t height,
                           int32_t x, int32_t y);
void gui_clear_cursor(int32_t x, int32_t y);

/* Mouse input */
void gui_update_mouse_position(int32_t x, int32_t y);
void gui_update_mouse_buttons(uint8_t buttons);

#endif
