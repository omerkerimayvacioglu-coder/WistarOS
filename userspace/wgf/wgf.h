#ifndef WGF_H
#define WGF_H

#include <stdint.h>
#include "../../include/wgf_rect.h"
#include "../../include/wgf_font.h"

#ifdef __cplusplus
extern "C" {
#endif

#define WGF_ABI_VERSION 3u

typedef enum {
    WGF_OK = 0,
    WGF_INVALID_ARGUMENT = 1,
    WGF_UNSUPPORTED_FORMAT = 2,
    WGF_BACKEND_ERROR = 3
} wgf_status_t;

typedef enum {
    WGF_PIXEL_XRGB8888 = 1
} wgf_pixel_format_t;

typedef enum {
    WGF_ICON_DOCUMENT = 1,
    WGF_ICON_FOLDER,
    WGF_ICON_SAVE,
    WGF_ICON_ARROW_UP,
    WGF_ICON_PLUS,
    WGF_ICON_TRASH,
    WGF_ICON_HOME,
    WGF_ICON_POWER
} wgf_icon_t;

typedef struct {
    void *pixels;
    uint32_t width;
    uint32_t height;
    uint64_t pitch;
    wgf_pixel_format_t format;
} wgf_surface_t;

typedef wgf_status_t (*wgf_present_fn)(void *userdata,
                                       const wgf_surface_t *surface,
                                       const wgf_rect_t *damage);

typedef struct {
    uint32_t abi_version;
    wgf_surface_t surface;
    wgf_present_fn present;
    void *present_userdata;
    wgf_rect_t damage;
    uint8_t has_damage;
    uint8_t reserved[3];
} wgf_context_t;

/* Public C ABI for the userspace WGF library. The kernel shares only the
 * standalone rectangle wire type from include/wgf_rect.h. */
wgf_status_t wgf_surface_init(wgf_surface_t *surface, void *pixels,
                              uint32_t width, uint32_t height,
                              uint64_t pitch, wgf_pixel_format_t format);
wgf_status_t wgf_context_init(wgf_context_t *context,
                              const wgf_surface_t *surface);
wgf_status_t wgf_context_set_presenter(wgf_context_t *context,
                                       wgf_present_fn present,
                                       void *userdata);
/* Mark writes made directly to surface.pixels so present can update them. */
wgf_status_t wgf_context_damage(wgf_context_t *context,
                                const wgf_rect_t *rect);
wgf_status_t wgf_context_damage_all(wgf_context_t *context);
wgf_status_t wgf_clear(wgf_context_t *context, uint32_t color);
wgf_status_t wgf_put_pixel(wgf_context_t *context, int32_t x, int32_t y,
                           uint32_t color);
wgf_status_t wgf_fill_rect(wgf_context_t *context, const wgf_rect_t *rect,
                           uint32_t color);
wgf_status_t wgf_draw_text(wgf_context_t *context, int32_t x, int32_t y,
                           const char *text, uint32_t color);
uint32_t wgf_text_width(const char *text);
wgf_status_t wgf_draw_icon(wgf_context_t *context, wgf_icon_t icon,
                           int32_t x, int32_t y, uint32_t size,
                           uint32_t color);
wgf_status_t wgf_present(wgf_context_t *context);

/* Stateless helper for existing compositor paths with their own buffers. */
wgf_status_t wgf_surface_fill_rect(const wgf_surface_t *surface,
                                   const wgf_rect_t *rect, uint32_t color);

#ifdef __cplusplus
}
#endif

#endif
