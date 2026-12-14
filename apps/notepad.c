#include "wistar_user.h"
#include "../userspace/wgf/wgf_app.h"

#define DOCUMENT_NAME "notes.txt"
#define BUFFER_CAPACITY (WISTAR_MAX_FILE_BYTES + 1)
#define LINE_CAPACITY 128
#define TEXT_LEFT 20
#define TEXT_TOP 108
#define TEXT_ROW_HEIGHT 24

static uint32_t *framebuffer;
static uint64_t screen_width;
static uint64_t screen_height;
static uint64_t screen_pitch;
static uint64_t text_columns;
static uint64_t visible_lines;
static uint64_t first_visible_line;
static uint64_t visual_line_count;
static uint64_t cursor_visual_line;
static uint64_t cursor_column;
static uint16_t visual_line_starts[BUFFER_CAPACITY];
static uint8_t visual_line_lengths[BUFFER_CAPACITY];
static uint8_t visual_line_after_newline[BUFFER_CAPACITY];
static wgf_app_t graphics_app;
static wgf_context_t *graphics;
static char document[BUFFER_CAPACITY];
static uint64_t document_length;
static uint8_t dirty;
static char status_text[64] = "Ready";

static void copy_string(char *destination, const char *source, uint64_t capacity)
{
    if (!capacity) return;
    uint64_t i = 0;
    while (i + 1 < capacity && source[i]) {
        destination[i] = source[i];
        i++;
    }
    destination[i] = '\0';
}

static void fill_rect(uint64_t x, uint64_t y, uint64_t width,
                      uint64_t height, uint32_t color)
{
    if (x > INT32_MAX || y > INT32_MAX || width > UINT32_MAX || height > UINT32_MAX)
        return;
    wgf_rect_t rect = { (int32_t)x, (int32_t)y,
                        (uint32_t)width, (uint32_t)height };
    (void)wgf_fill_rect(graphics, &rect, color);
}

static void draw_text(uint64_t x, uint64_t y, const char *text, uint32_t color)
{
    if (x <= INT32_MAX && y <= INT32_MAX)
        (void)wgf_draw_text(graphics, (int32_t)x, (int32_t)y, text, color);
}

/* Build a compact visual-line index once after loading. Appends and backspaces
 * then update only the tail of this index instead of re-layouting the file. */
static void rebuild_layout(void)
{
    visual_line_count = 1;
    visual_line_starts[0] = 0;
    visual_line_lengths[0] = 0;
    visual_line_after_newline[0] = 0;

    for (uint64_t i = 0; i < document_length; ++i) {
        uint64_t line = visual_line_count - 1;
        if (document[i] == '\n') {
            if (visual_line_count >= BUFFER_CAPACITY) break;
            visual_line_count++;
            visual_line_starts[line + 1] = (uint16_t)(i + 1);
            visual_line_lengths[line + 1] = 0;
            visual_line_after_newline[line + 1] = 1;
        } else {
            if (visual_line_lengths[line] >= text_columns) {
                if (visual_line_count >= BUFFER_CAPACITY) break;
                visual_line_count++;
                line++;
                visual_line_starts[line] = (uint16_t)i;
                visual_line_lengths[line] = 0;
                visual_line_after_newline[line] = 0;
            }
            visual_line_lengths[line]++;
        }
    }

    cursor_visual_line = visual_line_count - 1;
    cursor_column = visual_line_lengths[cursor_visual_line];
}

static void append_character(char character)
{
    if (character == '\n') {
        document[document_length++] = character;
        document[document_length] = '\0';
        uint64_t next_line = visual_line_count++;
        visual_line_starts[next_line] = (uint16_t)document_length;
        visual_line_lengths[next_line] = 0;
        visual_line_after_newline[next_line] = 1;
        cursor_visual_line = next_line;
        cursor_column = 0;
        return;
    }

    if (cursor_column >= text_columns) {
        uint64_t next_line = visual_line_count++;
        visual_line_starts[next_line] = (uint16_t)document_length;
        visual_line_lengths[next_line] = 0;
        visual_line_after_newline[next_line] = 0;
        cursor_visual_line = next_line;
        cursor_column = 0;
    }
    document[document_length++] = character;
    document[document_length] = '\0';
    visual_line_lengths[cursor_visual_line]++;
    cursor_column++;
}

static void erase_last_character(void)
{
    char removed = document[--document_length];
    document[document_length] = '\0';

    if (removed == '\n') {
        if (visual_line_count > 1) {
            visual_line_count--;
            cursor_visual_line = visual_line_count - 1;
            cursor_column = visual_line_lengths[cursor_visual_line];
        }
        return;
    }

    if (visual_line_lengths[cursor_visual_line])
        visual_line_lengths[cursor_visual_line]--;
    if (cursor_column) cursor_column--;

    /* Deleting the first byte on a wrapped row merges it with the row above.
     * An empty row created by an explicit newline must remain visible. */
    if (cursor_visual_line > 0 &&
        visual_line_lengths[cursor_visual_line] == 0 &&
        !visual_line_after_newline[cursor_visual_line]) {
        visual_line_count--;
        cursor_visual_line--;
        cursor_column = visual_line_lengths[cursor_visual_line];
    }
}

static void update_status(void)
{
    uint32_t color = dirty ? 0xFFFFD080 : 0xFF9ED0A0;
    fill_rect(108, 54, screen_width - 108, 32, 0xFF101827);
    draw_text(116, 66, dirty ? "Unsaved changes" : status_text, color);
}

static void draw_visual_line(uint64_t line, uint8_t clear_row)
{
    if (line < first_visible_line ||
        line - first_visible_line >= visible_lines)
        return;

    uint64_t row_y = TEXT_TOP + (line - first_visible_line) * TEXT_ROW_HEIGHT;
    if (clear_row)
        fill_rect(12, row_y, screen_width - 24, TEXT_ROW_HEIGHT, 0xFF1A2433);

    if (line < visual_line_count) {
        char text[LINE_CAPACITY];
        uint64_t length = visual_line_lengths[line];
        uint64_t start = visual_line_starts[line];
        for (uint64_t i = 0; i < length; ++i)
            text[i] = document[start + i];
        text[length] = '\0';
        draw_text(TEXT_LEFT, row_y, text, 0xFFE7EAF0);
    }

    if (line == cursor_visual_line) {
        draw_text(TEXT_LEFT + cursor_column * WGF_FONT_ADVANCE, row_y, "|", 0xFF70D6A0);
    }
}

static void update_viewport(void)
{
    if (cursor_visual_line < first_visible_line)
        first_visible_line = cursor_visual_line;
    else if (cursor_visual_line - first_visible_line >= visible_lines)
        first_visible_line = cursor_visual_line - visible_lines + 1;
}

static void redraw_text_area(void)
{
    fill_rect(12, 96, screen_width - 24, screen_height - 144, 0xFF1A2433);
    for (uint64_t row = 0; row < visible_lines; ++row)
        draw_visual_line(first_visible_line + row, 0);
}

static void redraw_full(void)
{
    fill_rect(0, 0, screen_width, screen_height, 0xFF101827);
    fill_rect(0, 0, screen_width, 44, 0xFF243653);
    draw_text(18, 17, "WistarOS Notepad", 0xFFFFFFFF);
    draw_text(190, 17, DOCUMENT_NAME, 0xFFD1DAE8);

    fill_rect(16, 54, 84, 32, 0xFF315E5B);
    (void)wgf_draw_icon(graphics, WGF_ICON_SAVE, 24, 62, 16, 0xFFFFFFFF);
    draw_text(48, 66, "Save", 0xFFFFFFFF);
    update_status();

    redraw_text_area();
    fill_rect(0, screen_height - 32, screen_width, 32, 0xFF243653);
    draw_text(16, screen_height - 22,
              "Type | Backspace: erase | Enter: new line | ESC: save/close",
              0xFFD1DAE8);
    (void)wgf_app_present(&graphics_app);
}

static uint8_t save_document(void)
{
    int64_t fd = wistar_open(DOCUMENT_NAME,
        WISTAR_O_WRONLY | WISTAR_O_CREAT | WISTAR_O_TRUNC);
    if (fd < 0) {
        copy_string(status_text, "Open for save failed", sizeof(status_text));
        return 0;
    }
    int64_t written = wistar_write((int)fd, document, document_length);
    (void)wistar_close((int)fd);
    if (written < 0 || (uint64_t)written != document_length) {
        copy_string(status_text, "Save failed", sizeof(status_text));
        return 0;
    }
    dirty = 0;
    copy_string(status_text, "Saved", sizeof(status_text));
    return 1;
}

static uint8_t load_document(void)
{
    int64_t fd = wistar_open(DOCUMENT_NAME,
                             WISTAR_O_RDWR | WISTAR_O_CREAT);
    if (fd < 0) return 0;
    int64_t amount = wistar_read((int)fd, document, WISTAR_MAX_FILE_BYTES);
    (void)wistar_close((int)fd);
    if (amount < 0) return 0;
    document_length = (uint64_t)amount;
    for (uint64_t i = 0; i < document_length; ++i) {
        uint8_t character = (uint8_t)document[i];
        if (character == '\0' ||
            (character < 32 && character != '\n' && character != '\r' &&
             character != '\t'))
            document[i] = '?';
    }
    document[document_length] = '\0';
    return 1;
}

static void redraw_after_edit(uint64_t old_cursor_line,
                              uint64_t old_first_visible_line,
                              uint8_t status_changed)
{
    update_viewport();
    if (first_visible_line != old_first_visible_line) {
        redraw_text_area();
    } else {
        draw_visual_line(old_cursor_line, 1);
        if (cursor_visual_line != old_cursor_line)
            draw_visual_line(cursor_visual_line, 1);
    }
    if (status_changed) update_status();
    (void)wgf_app_present(&graphics_app);
}

void _start(void)
{
    if (wistar_gui_info(&screen_width, &screen_height, &screen_pitch) < 0 ||
        screen_width < 640 || screen_height < 400 || screen_pitch < screen_width * 4 ||
        screen_height > UINT64_MAX / screen_pitch) {
        wistar_exit(1);
    }
    framebuffer = (uint32_t *)0x40000000ULL;
    if (wgf_app_init(&graphics_app, framebuffer, (uint32_t)screen_width,
                     (uint32_t)screen_height, screen_pitch) != WGF_OK)
        wistar_exit(1);
    graphics = wgf_app_context(&graphics_app);
    if (!graphics) wistar_exit(1);

    text_columns = (screen_width - 40) / WGF_FONT_ADVANCE;
    if (text_columns == 0) text_columns = 1;
    if (text_columns >= LINE_CAPACITY) text_columns = LINE_CAPACITY - 1;
    visible_lines = (screen_height - 170) / TEXT_ROW_HEIGHT;
    if (visible_lines == 0) visible_lines = 1;

    if (!load_document())
        copy_string(status_text, "Could not load notes.txt", sizeof(status_text));
    rebuild_layout();
    update_viewport();
    redraw_full();

    uint8_t previous_buttons = 0;
    for (;;) {
        wgf_event_t event = {0};
        int64_t result = wgf_app_poll_event(&graphics_app, &event);
        uint8_t redraw = 0;
        uint8_t status_changed = 0;
        uint64_t old_cursor_line = cursor_visual_line;
        uint64_t old_first_visible_line = first_visible_line;
        if (result > 0 && event.type == WGF_EVENT_KEY) {
            if (event.key_char == 27) {
                if (dirty && !save_document()) {
                    update_status();
                    (void)wgf_app_present(&graphics_app);
                } else {
                    wistar_exit(0);
                }
            } else if ((event.key_char == '\b' || event.key_char == 127) &&
                       document_length) {
                uint8_t was_dirty = dirty;
                erase_last_character();
                dirty = 1;
                redraw = 1;
                status_changed = !was_dirty;
            } else if ((event.key_char == '\n' || event.key_char == '\r') &&
                       document_length + 1 < sizeof(document)) {
                uint8_t was_dirty = dirty;
                append_character('\n');
                dirty = 1;
                redraw = 1;
                status_changed = !was_dirty;
            } else if ((uint8_t)event.key_char >= 32 &&
                       (uint8_t)event.key_char < 127 &&
                       document_length + 1 < sizeof(document)) {
                uint8_t was_dirty = dirty;
                append_character(event.key_char);
                dirty = 1;
                redraw = 1;
                status_changed = !was_dirty;
            }
        }
        if (result > 0 && event.type == WGF_EVENT_MOUSE) {
            uint8_t pressed = (event.mouse_buttons & 1U) && !(previous_buttons & 1U);
            if (pressed && event.mouse_x >= 16 && event.mouse_x < 100 &&
                event.mouse_y >= 54 && event.mouse_y < 86) {
                (void)save_document();
                update_status();
                (void)wgf_app_present(&graphics_app);
            }
            previous_buttons = event.mouse_buttons;
        }
        if (redraw)
            redraw_after_edit(old_cursor_line, old_first_visible_line,
                              status_changed);
        (void)wgf_app_sleep(10);
    }
}
