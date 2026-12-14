#ifndef MOUSE_H
#define MOUSE_H

#include <stdint.h>
#include "../include/driver.h"

/*
 * WistarOS Mouse Driver
 * PS/2 mouse driver for WistarOS
 * Supports standard 3-button mouse with scroll wheel
 */

/* Mouse buton durumları (bit field) */
#define MOUSE_BUTTON_LEFT   0x01
#define MOUSE_BUTTON_RIGHT  0x02
#define MOUSE_BUTTON_MIDDLE 0x04

/* Mouse paket tipleri */
enum mouse_packet_type {
    MOUSE_PACKET_STANDARD = 3,    /* Standart 3-byte paket */
    MOUSE_PACKET_INTELLIMOUSE = 4, /* IntelliMouse 4-byte paket (scroll) */
    MOUSE_PACKET_5BUTTON = 5     /* 5-button mouse 5-byte paket */
};

/* Mouse driver yapısı */
extern struct wistar_mouse_driver mouse_driver;

/* Mouse durumunu oku */
uint8_t mouse_get_position(int16_t *x, int16_t *y);
uint8_t mouse_get_delta(int8_t *dx, int8_t *dy);
uint8_t mouse_get_buttons(void);
uint8_t mouse_get_scroll_delta(void);

/* USB mouse support fonksiyonları */
uint8_t usb_mouse_get_position(int16_t *x, int16_t *y);
uint8_t usb_mouse_get_delta(int8_t *dx, int8_t *dy);
uint8_t usb_mouse_get_buttons(void);
void usb_mouse_poll(void);

/* Mouse handler fonksiyonları */
void mouse_handle_packet(uint8_t *packet);
void mouse_set_packet_size(uint8_t size);
void mouse_set_screen_size(uint16_t width, uint16_t height);
void mouse_set_position(int16_t x, int16_t y);
/* Drain pending AUX bytes as a fallback for firmware/QEMU setups where IRQ12
 * is not routed correctly. Safe to call from the idle loop. */
void mouse_poll(void);

#endif
