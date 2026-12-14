#include "../include/debug.h"
#include "../include/io.h"

#define DEBUG_PORT 0xe9

void debug_write(const char *message)
{
    if (!message) {
        return;
    }

    while (*message) {
        outb(DEBUG_PORT, (uint8_t)*message++);
    }
}

void debug_write_hex8(uint8_t value)
{
    static const char digits[] = "0123456789ABCDEF";
    outb(DEBUG_PORT, digits[(value >> 4) & 0xf]);
    outb(DEBUG_PORT, digits[value & 0xf]);
}

void debug_write_hex16(uint16_t value)
{
    static const char digits[] = "0123456789ABCDEF";
    for (int shift = 12; shift >= 0; shift -= 4) {
        outb(DEBUG_PORT, digits[(value >> shift) & 0xf]);
    }
}

void debug_write_hex32(uint32_t value)
{
    static const char digits[] = "0123456789ABCDEF";
    for (int shift = 28; shift >= 0; shift -= 4) {
        outb(DEBUG_PORT, digits[(value >> shift) & 0xf]);
    }
}

void debug_write_hex64(uint64_t value)
{
    static const char digits[] = "0123456789ABCDEF";

    for (int shift = 60; shift >= 0; shift -= 4) {
        outb(DEBUG_PORT, digits[(value >> shift) & 0xf]);
    }
}
