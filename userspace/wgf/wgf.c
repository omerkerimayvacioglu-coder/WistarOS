#include "wgf.h"
#include "../../include/font.h"

#include <stddef.h>

static int surface_is_valid(const wgf_surface_t *surface)
{
    if (!surface || !surface->pixels || !surface->width || !surface->height)
        return 0;
    if (surface->format != WGF_PIXEL_XRGB8888)
        return 0;
    if (surface->pitch < (uint64_t)surface->width * sizeof(uint32_t))
        return 0;
    if (surface->pitch > UINT64_MAX / surface->height)
        return 0;
    return 1;
}

static int clip_rect(const wgf_surface_t *surface, const wgf_rect_t *rect,
                     wgf_rect_t *clipped)
{
    if (!surface_is_valid(surface) || !rect || !clipped ||
        !rect->width || !rect->height)
        return 0;

    int64_t x0 = rect->x;
    int64_t y0 = rect->y;
    int64_t x1 = x0 + (int64_t)rect->width;
    int64_t y1 = y0 + (int64_t)rect->height;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > surface->width) x1 = surface->width;
    if (y1 > surface->height) y1 = surface->height;
    if (x0 >= x1 || y0 >= y1)
        return 0;

    *clipped = (wgf_rect_t){ (int32_t)x0, (int32_t)y0,
                             (uint32_t)(x1 - x0),
                             (uint32_t)(y1 - y0) };
    return 1;
}

static int context_is_valid(const wgf_context_t *context)
{
    return context && context->abi_version == WGF_ABI_VERSION &&
           surface_is_valid(&context->surface);
}

static void context_mark_damage(wgf_context_t *context,
                                const wgf_rect_t *rect)
{
    if (!context->has_damage) {
        context->damage = *rect;
        context->has_damage = 1;
        return;
    }

    int64_t x0 = context->damage.x < rect->x ? context->damage.x : rect->x;
    int64_t y0 = context->damage.y < rect->y ? context->damage.y : rect->y;
    int64_t old_x1 = (int64_t)context->damage.x + context->damage.width;
    int64_t old_y1 = (int64_t)context->damage.y + context->damage.height;
    int64_t new_x1 = (int64_t)rect->x + rect->width;
    int64_t new_y1 = (int64_t)rect->y + rect->height;
    int64_t x1 = old_x1 > new_x1 ? old_x1 : new_x1;
    int64_t y1 = old_y1 > new_y1 ? old_y1 : new_y1;
    context->damage = (wgf_rect_t){ (int32_t)x0, (int32_t)y0,
                                    (uint32_t)(x1 - x0),
                                    (uint32_t)(y1 - y0) };
}

wgf_status_t wgf_surface_init(wgf_surface_t *surface, void *pixels,
                              uint32_t width, uint32_t height,
                              uint64_t pitch, wgf_pixel_format_t format)
{
    if (!surface || !pixels || !width || !height)
        return WGF_INVALID_ARGUMENT;
    if (format != WGF_PIXEL_XRGB8888)
        return WGF_UNSUPPORTED_FORMAT;

    wgf_surface_t candidate = {
        .pixels = pixels,
        .width = width,
        .height = height,
        .pitch = pitch,
        .format = format
    };
    if (!surface_is_valid(&candidate))
        return WGF_INVALID_ARGUMENT;

    *surface = candidate;
    return WGF_OK;
}

wgf_status_t wgf_context_init(wgf_context_t *context,
                              const wgf_surface_t *surface)
{
    if (!context || !surface_is_valid(surface))
        return WGF_INVALID_ARGUMENT;

    context->abi_version = WGF_ABI_VERSION;
    context->surface = *surface;
    context->present = NULL;
    context->present_userdata = NULL;
    context->damage = (wgf_rect_t){0, 0, surface->width, surface->height};
    context->has_damage = 1;
    context->reserved[0] = context->reserved[1] = context->reserved[2] = 0;
    return WGF_OK;
}

wgf_status_t wgf_context_set_presenter(wgf_context_t *context,
                                       wgf_present_fn present,
                                       void *userdata)
{
    if (!context_is_valid(context))
        return WGF_INVALID_ARGUMENT;

    context->present = present;
    context->present_userdata = userdata;
    if (present)
        (void)wgf_context_damage_all(context);
    return WGF_OK;
}

wgf_status_t wgf_context_damage(wgf_context_t *context,
                                const wgf_rect_t *rect)
{
    if (!context_is_valid(context) || !rect)
        return WGF_INVALID_ARGUMENT;

    wgf_rect_t clipped;
    if (clip_rect(&context->surface, rect, &clipped))
        context_mark_damage(context, &clipped);
    return WGF_OK;
}

wgf_status_t wgf_context_damage_all(wgf_context_t *context)
{
    if (!context_is_valid(context))
        return WGF_INVALID_ARGUMENT;
    context_mark_damage(context, &(wgf_rect_t){
        0, 0, context->surface.width, context->surface.height
    });
    return WGF_OK;
}

wgf_status_t wgf_clear(wgf_context_t *context, uint32_t color)
{
    if (!context_is_valid(context))
        return WGF_INVALID_ARGUMENT;

    for (uint32_t y = 0; y < context->surface.height; ++y) {
        uint32_t *row = (uint32_t *)((uint8_t *)context->surface.pixels +
                                     (uint64_t)y * context->surface.pitch);
        for (uint32_t x = 0; x < context->surface.width; ++x)
            row[x] = color;
    }
    (void)wgf_context_damage_all(context);
    return WGF_OK;
}

wgf_status_t wgf_put_pixel(wgf_context_t *context, int32_t x, int32_t y,
                           uint32_t color)
{
    if (!context_is_valid(context))
        return WGF_INVALID_ARGUMENT;
    if (x < 0 || y < 0 || (uint32_t)x >= context->surface.width ||
        (uint32_t)y >= context->surface.height)
        return WGF_OK;

    uint32_t *pixel = (uint32_t *)((uint8_t *)context->surface.pixels +
                                   (uint64_t)(uint32_t)y * context->surface.pitch +
                                   (uint64_t)(uint32_t)x * sizeof(uint32_t));
    *pixel = color;
    (void)wgf_context_damage(context, &(wgf_rect_t){x, y, 1, 1});
    return WGF_OK;
}

wgf_status_t wgf_surface_fill_rect(const wgf_surface_t *surface,
                                   const wgf_rect_t *rect, uint32_t color)
{
    if (!surface_is_valid(surface) || !rect)
        return WGF_INVALID_ARGUMENT;

    wgf_rect_t clipped;
    if (!clip_rect(surface, rect, &clipped))
        return WGF_OK;

    uint64_t x_end = (uint64_t)(uint32_t)clipped.x + clipped.width;
    uint64_t y_end = (uint64_t)(uint32_t)clipped.y + clipped.height;
    for (uint64_t y = (uint32_t)clipped.y; y < y_end; ++y) {
        uint32_t *row = (uint32_t *)((uint8_t *)surface->pixels +
                                     (uint64_t)y * surface->pitch);
        for (uint64_t x = (uint32_t)clipped.x; x < x_end; ++x)
            row[x] = color;
    }
    return WGF_OK;
}

wgf_status_t wgf_fill_rect(wgf_context_t *context, const wgf_rect_t *rect,
                           uint32_t color)
{
    if (!context_is_valid(context) || !rect)
        return WGF_INVALID_ARGUMENT;
    wgf_rect_t clipped;
    if (!clip_rect(&context->surface, rect, &clipped))
        return WGF_OK;
    wgf_status_t status = wgf_surface_fill_rect(&context->surface,
                                                 &clipped, color);
    if (status == WGF_OK)
        context_mark_damage(context, &clipped);
    return status;
}

wgf_status_t wgf_draw_text(wgf_context_t *context, int32_t x, int32_t y,
                           const char *text, uint32_t color)
{
    if (!context_is_valid(context) || !text)
        return WGF_INVALID_ARGUMENT;

    int64_t cursor_x = x;
    int64_t cursor_y = y;
    int64_t line_x = x;
    int64_t damage_x0 = INT64_MAX;
    int64_t damage_y0 = INT64_MAX;
    int64_t damage_x1 = INT64_MIN;
    int64_t damage_y1 = INT64_MIN;
    for (const unsigned char *character = (const unsigned char *)text;
         *character; ++character) {
        if (*character == '\n') {
            if (cursor_y > INT32_MAX - WGF_FONT_LINE_HEIGHT)
                break;
            cursor_y += WGF_FONT_LINE_HEIGHT;
            cursor_x = line_x;
            continue;
        }

        if (cursor_x > INT32_MAX - WGF_FONT_WIDTH ||
            cursor_y > INT32_MAX - WGF_FONT_HEIGHT)
            break;

        uint8_t glyph = *character >= WGF_FONT_FIRST_CHAR && *character < 127
            ? (uint8_t)(*character - WGF_FONT_FIRST_CHAR)
            : (uint8_t)('?' - WGF_FONT_FIRST_CHAR);
        for (uint32_t row = 0; row < WGF_FONT_HEIGHT; ++row) {
            for (uint32_t column = 0; column < WGF_FONT_WIDTH; ++column) {
                uint32_t alpha = wgf_font_coverage[glyph][row][column];
                if (!alpha)
                    continue;
                int64_t pixel_x = cursor_x + column;
                int64_t pixel_y = cursor_y + row;
                if (pixel_x < 0 || pixel_y < 0 ||
                    pixel_x >= context->surface.width ||
                    pixel_y >= context->surface.height)
                    continue;
                uint32_t *pixel = (uint32_t *)(
                    (uint8_t *)context->surface.pixels +
                    (uint64_t)pixel_y * context->surface.pitch +
                    (uint64_t)pixel_x * sizeof(uint32_t));
                uint32_t background = *pixel;
                uint32_t inverse = 255u - alpha;
                uint32_t red = (((color >> 16) & 0xffu) * alpha +
                                ((background >> 16) & 0xffu) * inverse + 127u) / 255u;
                uint32_t green = (((color >> 8) & 0xffu) * alpha +
                                  ((background >> 8) & 0xffu) * inverse + 127u) / 255u;
                uint32_t blue = ((color & 0xffu) * alpha +
                                 (background & 0xffu) * inverse + 127u) / 255u;
                *pixel = 0xff000000u | (red << 16) | (green << 8) | blue;
                if (pixel_x < damage_x0) damage_x0 = pixel_x;
                if (pixel_y < damage_y0) damage_y0 = pixel_y;
                if (pixel_x + 1 > damage_x1) damage_x1 = pixel_x + 1;
                if (pixel_y + 1 > damage_y1) damage_y1 = pixel_y + 1;
            }
        }
        if (cursor_x > INT32_MAX - WGF_FONT_ADVANCE)
            break;
        cursor_x += WGF_FONT_ADVANCE;
    }
    if (damage_x0 < damage_x1 && damage_y0 < damage_y1)
        context_mark_damage(context, &(wgf_rect_t){
            (int32_t)damage_x0, (int32_t)damage_y0,
            (uint32_t)(damage_x1 - damage_x0),
            (uint32_t)(damage_y1 - damage_y0)
        });
    return WGF_OK;
}

uint32_t wgf_text_width(const char *text)
{
    if (!text) return 0;
    uint32_t width = 0;
    uint32_t maximum = 0;
    for (const unsigned char *character = (const unsigned char *)text;
         *character; ++character) {
        if (*character == '\n') {
            if (width > maximum) maximum = width;
            width = 0;
        } else if (width <= UINT32_MAX - WGF_FONT_ADVANCE) {
            width += WGF_FONT_ADVANCE;
        } else {
            return UINT32_MAX;
        }
    }
    return width > maximum ? width : maximum;
}

static void icon_line(wgf_context_t *context, int32_t x0, int32_t y0,
                      int32_t x1, int32_t y1, uint32_t color, uint32_t thickness)
{
    int64_t dx = x1 >= x0 ? (int64_t)x1 - x0 : (int64_t)x0 - x1;
    int64_t dy = y1 >= y0 ? (int64_t)y1 - y0 : (int64_t)y0 - y1;
    int64_t sx = x0 < x1 ? 1 : -1;
    int64_t sy = y0 < y1 ? 1 : -1;
    int64_t error = dx - dy;
    int64_t x = x0, y = y0;
    int64_t x_min = x0 < x1 ? x0 : x1;
    int64_t y_min = y0 < y1 ? y0 : y1;
    int64_t x_max = (x0 > x1 ? x0 : x1) + 1;
    int64_t y_max = (y0 > y1 ? y0 : y1) + 1;
    int32_t offset = (int32_t)(thickness / 2);
    for (;;) {
        for (uint32_t ty = 0; ty < thickness; ++ty) {
            int64_t py = y + (int64_t)ty - offset;
            if (py < 0 || py >= context->surface.height) continue;
            uint32_t *row = (uint32_t *)((uint8_t *)context->surface.pixels +
                                         (uint64_t)py * context->surface.pitch);
            for (uint32_t tx = 0; tx < thickness; ++tx) {
                int64_t px = x + (int64_t)tx - offset;
                if (px >= 0 && px < context->surface.width)
                    row[px] = color;
            }
        }
        if (x == x1 && y == y1) break;
        int64_t twice_error = error * 2;
        if (twice_error > -dy) { error -= dy; x += sx; }
        if (twice_error < dx) { error += dx; y += sy; }
    }
    wgf_rect_t bounds = { (int32_t)x_min, (int32_t)y_min,
                           (uint32_t)(x_max - x_min),
                           (uint32_t)(y_max - y_min) };
    (void)wgf_context_damage(context, &bounds);
}

static void icon_outline(wgf_context_t *context, int32_t x, int32_t y,
                         uint32_t width, uint32_t height, uint32_t stroke,
                         uint32_t color)
{
    if (stroke > width / 2) stroke = width / 2;
    if (stroke > height / 2) stroke = height / 2;
    (void)wgf_fill_rect(context, &(wgf_rect_t){x, y, width, stroke}, color);
    (void)wgf_fill_rect(context, &(wgf_rect_t){x, y + (int32_t)(height - stroke),
                                               width, stroke}, color);
    (void)wgf_fill_rect(context, &(wgf_rect_t){x, y, stroke, height}, color);
    (void)wgf_fill_rect(context, &(wgf_rect_t){x + (int32_t)(width - stroke), y,
                                               stroke, height}, color);
}

wgf_status_t wgf_draw_icon(wgf_context_t *context, wgf_icon_t icon,
                           int32_t x, int32_t y, uint32_t size,
                           uint32_t color)
{
    if (!context_is_valid(context) || !size || size > 4096 ||
        x > INT32_MAX - (int32_t)size || y > INT32_MAX - (int32_t)size)
        return WGF_INVALID_ARGUMENT;

    uint32_t stroke = size >= 16 ? size / 9 : 1;
    uint32_t inset = size / 6;
    uint32_t inner = size - inset * 2;
    int32_t center_x = x + (int32_t)(size / 2);
    int32_t center_y = y + (int32_t)(size / 2);
    switch (icon) {
    case WGF_ICON_DOCUMENT:
        icon_outline(context, x + (int32_t)inset, y + (int32_t)inset,
                     inner, inner, stroke, color);
        (void)wgf_fill_rect(context, &(wgf_rect_t){x + (int32_t)(size / 3),
            y + (int32_t)(size / 2), size / 3, stroke}, color);
        (void)wgf_fill_rect(context, &(wgf_rect_t){x + (int32_t)(size / 3),
            y + (int32_t)(size * 2 / 3), size / 3, stroke}, color);
        break;
    case WGF_ICON_FOLDER:
        (void)wgf_fill_rect(context, &(wgf_rect_t){x + (int32_t)inset,
            y + (int32_t)(size / 4), size / 3, stroke * 2}, color);
        icon_outline(context, x + (int32_t)inset,
                     y + (int32_t)(size / 3), inner, size / 2, stroke, color);
        break;
    case WGF_ICON_SAVE:
        icon_outline(context, x + (int32_t)inset, y + (int32_t)inset,
                     inner, inner, stroke, color);
        (void)wgf_fill_rect(context, &(wgf_rect_t){x + (int32_t)(size / 3),
            y + (int32_t)(size / 2), size / 3, size / 3}, color);
        (void)wgf_fill_rect(context, &(wgf_rect_t){x + (int32_t)(size / 3),
            y + (int32_t)inset, size / 3, size / 5}, color);
        break;
    case WGF_ICON_ARROW_UP:
        icon_line(context, center_x, y + (int32_t)inset,
                  center_x, y + (int32_t)(size - inset), color, stroke * 2);
        icon_line(context, center_x, y + (int32_t)inset,
                  x + (int32_t)inset, center_y, color, stroke * 2);
        icon_line(context, center_x, y + (int32_t)inset,
                  x + (int32_t)(size - inset), center_y, color, stroke * 2);
        break;
    case WGF_ICON_PLUS:
        (void)wgf_fill_rect(context, &(wgf_rect_t){center_x - (int32_t)stroke,
            y + (int32_t)inset, stroke * 2, inner}, color);
        (void)wgf_fill_rect(context, &(wgf_rect_t){x + (int32_t)inset,
            center_y - (int32_t)stroke, inner, stroke * 2}, color);
        break;
    case WGF_ICON_TRASH:
        icon_line(context, x + (int32_t)(size / 3), y + (int32_t)(size / 3),
                  x + (int32_t)(size * 2 / 3), y + (int32_t)(size / 3),
                  color, stroke * 2);
        icon_line(context, x + (int32_t)(size / 2), y + (int32_t)inset,
                  x + (int32_t)(size / 2), y + (int32_t)(size / 4),
                  color, stroke * 2);
        icon_outline(context, x + (int32_t)(size / 3), y + (int32_t)(size / 3),
                     size / 3, size / 2, stroke, color);
        break;
    case WGF_ICON_HOME:
        icon_line(context, x + (int32_t)inset, center_y,
                  center_x, y + (int32_t)inset, color, stroke * 2);
        icon_line(context, center_x, y + (int32_t)inset,
                  x + (int32_t)(size - inset), center_y, color, stroke * 2);
        icon_outline(context, x + (int32_t)(size / 4), center_y,
                     size / 2, size / 3, stroke, color);
        break;
    case WGF_ICON_POWER:
        icon_line(context, center_x, y + (int32_t)inset,
                  center_x, center_y, color, stroke * 2);
        icon_line(context, x + (int32_t)(size / 4), y + (int32_t)(size / 3),
                  x + (int32_t)inset, center_y, color, stroke * 2);
        icon_line(context, x + (int32_t)inset, center_y,
                  center_x, y + (int32_t)(size - inset), color, stroke * 2);
        icon_line(context, center_x, y + (int32_t)(size - inset),
                  x + (int32_t)(size - inset), center_y, color, stroke * 2);
        icon_line(context, x + (int32_t)(size - inset), center_y,
                  x + (int32_t)(size * 3 / 4), y + (int32_t)(size / 3),
                  color, stroke * 2);
        break;
    default:
        return WGF_INVALID_ARGUMENT;
    }
    return WGF_OK;
}

wgf_status_t wgf_present(wgf_context_t *context)
{
    if (!context_is_valid(context))
        return WGF_INVALID_ARGUMENT;
    if (!context->has_damage || !context->present)
        return WGF_OK;
    wgf_status_t status = context->present(context->present_userdata,
                                           &context->surface,
                                           &context->damage);
    if (status == WGF_OK) {
        context->has_damage = 0;
        context->damage = (wgf_rect_t){0, 0, 0, 0};
    }
    return status;
}
