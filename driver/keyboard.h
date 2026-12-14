#ifndef KEYBOARD_H
#define KEYBOARD_H

#include <stdint.h>
#include "../include/driver.h"

/*
 * WistarOS Keyboard Driver
 * PS/2 i8042 keyboard driver for WistarOS
 */

/* IRQ context: consumes an i8042 set-1 scancode. */
extern struct wistar_driver keyboard_driver;

/* Kernel context: returns 1 when a translated character was read. */
uint8_t keyboard_read_char(char *character);
void keyboard_handle_scancode(uint8_t scancode);

#endif
