#include "keyboard.h"
#include "../include/io.h"
#include "../include/debug.h"
#include "mouse.h"

#define KEYBOARD_BUFFER_SIZE 128

static volatile char keyboard_buffer[KEYBOARD_BUFFER_SIZE];
static volatile uint8_t buffer_head;
static volatile uint8_t buffer_tail;
static uint8_t left_shift;
static uint8_t right_shift;
static uint8_t caps_lock;
static uint8_t extended_prefix;

static const char keymap[128] = {
    [0x01] = 27,
    [0x02] = '1', [0x03] = '2', [0x04] = '3', [0x05] = '4',
    [0x06] = '5', [0x07] = '6', [0x08] = '7', [0x09] = '8',
    [0x0a] = '9', [0x0b] = '0', [0x0c] = '-', [0x0d] = '=',
    [0x0e] = '\b', [0x0f] = '\t',
    [0x10] = 'q', [0x11] = 'w', [0x12] = 'e', [0x13] = 'r',
    [0x14] = 't', [0x15] = 'y', [0x16] = 'u', [0x17] = 'i',
    [0x18] = 'o', [0x19] = 'p', [0x1a] = '[', [0x1b] = ']',
    [0x1c] = '\n',
    [0x1e] = 'a', [0x1f] = 's', [0x20] = 'd', [0x21] = 'f',
    [0x22] = 'g', [0x23] = 'h', [0x24] = 'j', [0x25] = 'k',
    [0x26] = 'l', [0x27] = ';', [0x28] = '\'', [0x29] = '`',
    [0x2b] = '\\',
    [0x2c] = 'z', [0x2d] = 'x', [0x2e] = 'c', [0x2f] = 'v',
    [0x30] = 'b', [0x31] = 'n', [0x32] = 'm', [0x33] = ',',
    [0x34] = '.', [0x35] = '/', [0x39] = ' '
};

static char apply_shift(char character)
{
    if (character >= 'a' && character <= 'z') {
        uint8_t upper = (left_shift || right_shift) ^ caps_lock;
        return upper ? (char)(character - 'a' + 'A') : character;
    }

    if (!(left_shift || right_shift)) {
        return character;
    }

    switch (character) {
    case '1': return '!'; case '2': return '@'; case '3': return '#';
    case '4': return '$'; case '5': return '%'; case '6': return '^';
    case '7': return '&'; case '8': return '*'; case '9': return '(';
    case '0': return ')'; case '-': return '_'; case '=': return '+';
    case '[': return '{'; case ']': return '}'; case '\\': return '|';
    case ';': return ':'; case '\'': return '"'; case '`': return '~';
    case ',': return '<'; case '.': return '>'; case '/': return '?';
    default: return character;
    }
}

static void push_character(char character)
{
    uint8_t next = (uint8_t)((buffer_head + 1) % KEYBOARD_BUFFER_SIZE);

    if (next == buffer_tail) {
        return;
    }

    keyboard_buffer[buffer_head] = character;
    buffer_head = next;
}

uint8_t keyboard_driver_init(void)
{
    debug_write("keyboard: init starting\n");
    buffer_head = 0;
    buffer_tail = 0;
    left_shift = 0;
    right_shift = 0;
    caps_lock = 0;
    extended_prefix = 0;
    debug_write("keyboard: init complete\n");
    return 1;
}

static void keyboard_driver_irq(void)
{
    /* i8042 may deliver AUX bytes through IRQ1 on some firmware/QEMU
     * combinations. Never consume a mouse byte as a keyboard scancode. */
    if (inb(0x64) & 0x20) {
        mouse_poll();
        return;
    }
    uint8_t scancode = inb(0x60);

    debug_write("IRQ1 scancode=0x");
    debug_write_hex8(scancode);
    debug_write("\n");
    keyboard_handle_scancode(scancode);
}

struct wistar_driver keyboard_driver = {
    .name = "keyboard",
    .os_name = "WistarOS",
    .type = WISTAR_DRIVER_KEYBOARD,
    .state = WISTAR_DRIVER_STATE_UNINITIALIZED,
    .version = {1, 0, 0, "Initial PS/2 keyboard driver"},
    .irq = 1,
    .vendor_id = 0,
    .device_id = 0,
    .init = keyboard_driver_init,
    .deinit = 0,
    .irq_handler = keyboard_driver_irq,
    .ioctl = 0
};

void keyboard_handle_scancode(uint8_t scancode)
{
    if (scancode == 0xe0) {
        extended_prefix = 1;
        return;
    }

    if (extended_prefix) {
        extended_prefix = 0;
        return;
    }

    if (scancode == 0x2a || scancode == 0x36) {
        if (scancode == 0x2a) left_shift = 1; else right_shift = 1;
        return;
    }

    if (scancode == 0xaa || scancode == 0xb6) {
        if (scancode == 0xaa) left_shift = 0; else right_shift = 0;
        return;
    }

    if (scancode & 0x80) {
        return;
    }

    if (scancode == 0x3a) {
        caps_lock ^= 1;
        return;
    }

    if (scancode < 128 && keymap[scancode] != 0) {
        push_character(apply_shift(keymap[scancode]));
    }
}

uint8_t keyboard_read_char(char *character)
{
    if (!character || buffer_tail == buffer_head) {
        return 0;
    }

    *character = keyboard_buffer[buffer_tail];
    buffer_tail = (uint8_t)((buffer_tail + 1) % KEYBOARD_BUFFER_SIZE);
    return 1;
}
