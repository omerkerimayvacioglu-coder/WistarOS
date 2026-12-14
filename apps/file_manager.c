#include "wistar_user.h"
#include "../userspace/wgf/wgf_app.h"

#define MAX_PATH 256
#define PREVIEW_SIZE 2048
#define ROW_HEIGHT 32

static uint32_t *framebuffer;
static uint64_t screen_width;
static uint64_t screen_height;
static uint64_t screen_pitch;
static wgf_app_t graphics_app;
static wgf_context_t *graphics;
static char current_path[MAX_PATH] = "/";
static char status_text[96] = "Ready";
static struct wistar_dirent entries[WISTAR_MAX_ENTRIES];
static int64_t entry_count;
static int32_t selected_entry = -1;
static uint8_t preview_mode;
static char preview_name[64];
static char preview_text[PREVIEW_SIZE];

static uint64_t text_length(const char *text)
{
    uint64_t length = 0;
    while (text[length]) length++;
    return length;
}

static int strings_equal(const char *left, const char *right)
{
    uint64_t i = 0;
    while (left[i] && right[i] && left[i] == right[i]) i++;
    return left[i] == right[i];
}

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

static void present(void)
{
    (void)wgf_app_present(&graphics_app);
}

static void join_path(char *result, const char *name)
{
    uint64_t path_length = text_length(current_path);
    uint64_t name_length = text_length(name);
    uint64_t offset = 0;
    if (path_length == 1 && current_path[0] == '/') {
        result[offset++] = '/';
    } else {
        for (uint64_t i = 0; i < path_length && offset + 1 < MAX_PATH; ++i)
            result[offset++] = current_path[i];
        if (offset + 1 < MAX_PATH) result[offset++] = '/';
    }
    for (uint64_t i = 0; i < name_length && offset + 1 < MAX_PATH; ++i)
        result[offset++] = name[i];
    result[offset] = '\0';
}

static void refresh_directory(void)
{
    entry_count = wistar_readdir(current_path, entries, WISTAR_MAX_ENTRIES);
    if (entry_count < 0) {
        entry_count = 0;
        copy_string(status_text, "Cannot read this directory", sizeof(status_text));
    }
    if (selected_entry >= entry_count) selected_entry = -1;
}

static void go_up(void)
{
    uint64_t length = text_length(current_path);
    if (length <= 1) return;
    while (length > 1 && current_path[length - 1] != '/') length--;
    if (length <= 1) {
        current_path[0] = '/';
        current_path[1] = '\0';
    } else {
        current_path[length - 1] = '\0';
    }
    selected_entry = -1;
    refresh_directory();
}

static void open_preview(uint32_t index)
{
    if (index >= (uint32_t)entry_count || entries[index].type != WISTAR_ENTRY_FILE)
        return;

    char path[MAX_PATH];
    join_path(path, entries[index].name);
    int64_t fd = wistar_open(path, WISTAR_O_RDONLY);
    if (fd < 0) {
        copy_string(status_text, "Could not open file", sizeof(status_text));
        return;
    }
    int64_t amount = wistar_read((int)fd, preview_text, PREVIEW_SIZE - 1);
    (void)wistar_close((int)fd);
    if (amount < 0) {
        copy_string(status_text, "Could not read file", sizeof(status_text));
        return;
    }
    for (int64_t i = 0; i < amount; ++i) {
        if (preview_text[i] == '\0' ||
            ((uint8_t)preview_text[i] < 32 && preview_text[i] != '\n' &&
             preview_text[i] != '\r' && preview_text[i] != '\t'))
            preview_text[i] = '.';
    }
    preview_text[amount] = '\0';
    copy_string(preview_name, entries[index].name, sizeof(preview_name));
    preview_mode = 1;
}

static void create_file(void)
{
    char name[16] = "new-0.txt";
    char path[MAX_PATH];
    for (char digit = '1'; digit <= '9'; ++digit) {
        name[4] = digit;
        uint8_t exists = 0;
        for (int64_t i = 0; i < entry_count; ++i)
            if (strings_equal(entries[i].name, name)) exists = 1;
        if (exists) continue;

        join_path(path, name);
        int64_t fd = wistar_open(path, WISTAR_O_WRONLY | WISTAR_O_CREAT);
        if (fd >= 0) {
            (void)wistar_close((int)fd);
            copy_string(status_text, "Created a new empty file", sizeof(status_text));
            refresh_directory();
            return;
        }
    }
    copy_string(status_text, "No free new-file name", sizeof(status_text));
}

static void delete_selected(void)
{
    if (selected_entry < 0 || selected_entry >= entry_count) {
        copy_string(status_text, "Select an item first", sizeof(status_text));
        return;
    }
    char path[MAX_PATH];
    join_path(path, entries[selected_entry].name);
    if (wistar_unlink(path) < 0) {
        copy_string(status_text, "Delete failed; folder may not be empty", sizeof(status_text));
        return;
    }
    selected_entry = -1;
    copy_string(status_text, "Deleted", sizeof(status_text));
    refresh_directory();
}

static void draw_preview(void)
{
    fill_rect(0, 0, screen_width, screen_height, 0xFF101827);
    fill_rect(0, 0, screen_width, 44, 0xFF243653);
    draw_text(20, 17, "WistarOS File Preview", 0xFFFFFFFF);
    draw_text(20, 62, preview_name, 0xFF9ED0FF);

    char line[120];
    uint64_t line_length = 0, y = 92;
    uint64_t max_columns = (screen_width - 40) / WGF_FONT_ADVANCE;
    if (max_columns >= sizeof(line)) max_columns = sizeof(line) - 1;
    for (uint64_t i = 0; ; ++i) {
        char character = preview_text[i];
        if (character == '\r') continue;
        if (character == '\n' || character == '\0' || line_length >= max_columns) {
            line[line_length] = '\0';
            if (y + WGF_FONT_HEIGHT >= screen_height - 40) break;
            draw_text(20, y, line, 0xFFE7EAF0);
            y += WGF_FONT_LINE_HEIGHT;
            line_length = 0;
            if (character == '\0') break;
            if (character == '\n') continue;
        }
        line[line_length++] = character;
    }
    fill_rect(0, screen_height - 32, screen_width, 32, 0xFF243653);
    draw_text(20, screen_height - 22, "ESC: back to files", 0xFFD1DAE8);
}

static void draw_file_manager(void)
{
    fill_rect(0, 0, screen_width, screen_height, 0xFF101827);
    fill_rect(0, 0, screen_width, 44, 0xFF243653);
    draw_text(20, 17, "WistarOS File Manager", 0xFFFFFFFF);

    fill_rect(16, 54, screen_width - 32, 34, 0xFF202B3D);
    fill_rect(20, 56, 70, 30, 0xFF3D5B83);
    (void)wgf_draw_icon(graphics, WGF_ICON_ARROW_UP, 26, 63, 16, 0xFFFFFFFF);
    draw_text(48, 67, "Up", 0xFFFFFFFF);
    fill_rect(98, 56, 112, 30, 0xFF315E5B);
    (void)wgf_draw_icon(graphics, WGF_ICON_PLUS, 106, 63, 16, 0xFFFFFFFF);
    draw_text(128, 67, "New file", 0xFFFFFFFF);
    fill_rect(218, 56, 112, 30, 0xFF703F4A);
    (void)wgf_draw_icon(graphics, WGF_ICON_TRASH, 226, 63, 16, 0xFFFFFFFF);
    draw_text(248, 67, "Delete", 0xFFFFFFFF);
    draw_text(350, 67, current_path, 0xFFD1DAE8);

    uint64_t list_y = 102;
    for (int64_t i = 0; i < entry_count; ++i) {
        uint64_t row_y = list_y + (uint64_t)i * ROW_HEIGHT;
        if (row_y + ROW_HEIGHT >= screen_height - 68) break;
        if (selected_entry == i)
            fill_rect(18, row_y, screen_width - 36, ROW_HEIGHT - 2, 0xFF344967);
        uint32_t color = entries[i].type == WISTAR_ENTRY_DIRECTORY
            ? 0xFF8DC8FF : 0xFFE7EAF0;
        (void)wgf_draw_icon(graphics,
            entries[i].type == WISTAR_ENTRY_DIRECTORY ? WGF_ICON_FOLDER : WGF_ICON_DOCUMENT,
            28, (int32_t)row_y + 7, 18, color);
        draw_text(54, row_y + 7, entries[i].name, color);
        draw_text(screen_width - 150, row_y + 7,
                  entries[i].type == WISTAR_ENTRY_DIRECTORY ? "Folder" : "File",
                  0xFF9DAABD);
    }

    fill_rect(0, screen_height - 32, screen_width, 32, 0xFF243653);
    draw_text(20, screen_height - 22,
              "Click: open | N: new | D: delete | Backspace: up | ESC: close",
              0xFFD1DAE8);
    draw_text(20, screen_height - 58, status_text, 0xFF9ED0A0);
}

static void redraw(void)
{
    if (preview_mode) draw_preview();
    else draw_file_manager();
    present();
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

    refresh_directory();
    redraw();
    uint8_t previous_buttons = 0;

    for (;;) {
        wgf_event_t event = {0};
        int64_t result = wgf_app_poll_event(&graphics_app, &event);
        uint8_t changed = 0;
        if (result > 0 && event.type == WGF_EVENT_KEY) {
            if (preview_mode && event.key_char == 27) {
                preview_mode = 0;
                changed = 1;
            } else if (!preview_mode && event.key_char == 27) {
                wistar_exit(0);
            } else if (!preview_mode &&
                       (event.key_char == '\b' || event.key_char == 127)) {
                go_up();
                changed = 1;
            } else if (!preview_mode &&
                       (event.key_char == 'n' || event.key_char == 'N')) {
                create_file();
                changed = 1;
            } else if (!preview_mode &&
                       (event.key_char == 'd' || event.key_char == 'D')) {
                delete_selected();
                changed = 1;
            } else if (!preview_mode && event.key_char == '\n') {
                if (selected_entry >= 0 && selected_entry < entry_count) {
                    if (entries[selected_entry].type == WISTAR_ENTRY_DIRECTORY) {
                        join_path(current_path, entries[selected_entry].name);
                        selected_entry = -1;
                        refresh_directory();
                    } else {
                        open_preview((uint32_t)selected_entry);
                    }
                    changed = 1;
                }
            }
        }
        if (result > 0 && event.type == WGF_EVENT_MOUSE) {
            uint8_t pressed = (event.mouse_buttons & 1U) && !(previous_buttons & 1U);
            if (!preview_mode && pressed && event.mouse_y >= 56 && event.mouse_y < 88) {
                if (event.mouse_x >= 20 && event.mouse_x < 90) {
                    go_up();
                    changed = 1;
                } else if (event.mouse_x >= 98 && event.mouse_x < 210) {
                    create_file();
                    changed = 1;
                } else if (event.mouse_x >= 218 && event.mouse_x < 330) {
                    delete_selected();
                    changed = 1;
                }
            } else if (!preview_mode && pressed && event.mouse_y >= 102) {
                uint64_t row = (uint64_t)(event.mouse_y - 102) / ROW_HEIGHT;
                if (row < (uint64_t)entry_count) {
                    selected_entry = (int32_t)row;
                    if (entries[row].type == WISTAR_ENTRY_DIRECTORY) {
                        join_path(current_path, entries[row].name);
                        selected_entry = -1;
                        refresh_directory();
                    } else {
                        open_preview((uint32_t)row);
                    }
                    changed = 1;
                }
            }
            previous_buttons = event.mouse_buttons;
        }
        if (changed) redraw();
        (void)wgf_app_sleep(10);
    }
}
