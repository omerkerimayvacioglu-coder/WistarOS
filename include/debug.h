#ifndef DEBUG_H
#define DEBUG_H

#include <stdint.h>

/* QEMU/Bochs debug console, mapped to I/O port 0xe9. */
void debug_write(const char *message);
void debug_write_hex8(uint8_t value);
void debug_write_hex16(uint16_t value);
void debug_write_hex32(uint32_t value);
void debug_write_hex64(uint64_t value);

#endif
