#include "wgf_app.h"
#include "../include/wistar_user.h"
#include <stddef.h>

_Static_assert(sizeof(wgf_event_t) == 8, "WGF event ABI size changed");
_Static_assert(offsetof(wgf_event_t, mouse_x) == 2,
               "WGF event ABI mouse offset changed");
_Static_assert(offsetof(wgf_event_t, key_char) == 7,
               "WGF event ABI key offset changed");

static wgf_status_t wgf_app_present_backend(void *userdata,
                                             const wgf_surface_t *surface,
                                             const wgf_rect_t *damage)
{
    (void)userdata;
    if (!surface || !damage || !surface->pitch ||
        surface->height > UINT64_MAX / surface->pitch)
        return WGF_INVALID_ARGUMENT;
    return wistar_gui_flush(surface->pixels,
                            surface->pitch * surface->height,
                            damage) >= 0
        ? WGF_OK : WGF_BACKEND_ERROR;
}

wgf_status_t wgf_app_init(wgf_app_t *app, void *pixels,
                          uint32_t width, uint32_t height, uint64_t pitch)
{
    if (!app)
        return WGF_INVALID_ARGUMENT;

    wgf_surface_t surface;
    wgf_status_t status = wgf_surface_init(&surface, pixels, width, height,
                                            pitch, WGF_PIXEL_XRGB8888);
    if (status != WGF_OK)
        return status;
    status = wgf_context_init(&app->drawing, &surface);
    if (status != WGF_OK)
        return status;
    return wgf_context_set_presenter(&app->drawing,
                                     wgf_app_present_backend, app);
}

wgf_context_t *wgf_app_context(wgf_app_t *app)
{
    return app ? &app->drawing : 0;
}

wgf_status_t wgf_app_present(wgf_app_t *app)
{
    if (!app)
        return WGF_INVALID_ARGUMENT;
    return wgf_present(&app->drawing);
}

int64_t wgf_app_poll_event(wgf_app_t *app, wgf_event_t *event)
{
    if (!app || !event) return WGF_INVALID_ARGUMENT;
    int64_t result = wistar_poll_event((void *)event);
    if (result > 0 && event->type == WGF_EVENT_MOUSE) {
        wgf_rect_t pointer_area = {
            event->mouse_x, event->mouse_y, 16, 16
        };
        (void)wgf_context_damage(&app->drawing, &pointer_area);
        (void)wgf_app_present(app);
    }
    return result;
}

int64_t wgf_app_sleep(uint64_t milliseconds)
{
    return wistar_sleep(milliseconds);
}
