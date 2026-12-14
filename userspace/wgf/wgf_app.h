#ifndef WGF_APP_H
#define WGF_APP_H

#include "wgf.h"

#ifdef __cplusplus
extern "C" {
#endif

/* WistarOS userspace window/surface adapter. The kernel owns device access;
 * this object presents dirty rectangles through the GUI syscall. */
typedef struct {
    wgf_context_t drawing;
} wgf_app_t;

typedef enum {
    WGF_EVENT_MOUSE = 1,
    WGF_EVENT_KEY = 2
} wgf_event_type_t;

typedef struct {
    uint8_t type;
    int16_t mouse_x;
    int16_t mouse_y;
    uint8_t mouse_buttons;
    char key_char;
} wgf_event_t;

wgf_status_t wgf_app_init(wgf_app_t *app, void *pixels,
                          uint32_t width, uint32_t height, uint64_t pitch);
wgf_context_t *wgf_app_context(wgf_app_t *app);
wgf_status_t wgf_app_present(wgf_app_t *app);

/* Mouse damage/present is handled here so every WGF app gets the same cursor. */
int64_t wgf_app_poll_event(wgf_app_t *app, wgf_event_t *event);
int64_t wgf_app_sleep(uint64_t milliseconds);

#ifdef __cplusplus
}
#endif

#endif
