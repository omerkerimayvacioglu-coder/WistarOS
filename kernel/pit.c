/*
 * WistarOS — PIT (Programmable Interval Timer) driver
 *
 * Configures PIT Channel 0 in rate-generator mode (Mode 2)
 * to fire IRQ0 at ~50 Hz for preemptive multitasking.
 */

#include "../include/pit.h"
#include "../include/io.h"
#include "../include/pic.h"
#include "../include/debug.h"
#include "../include/task.h"

#define PIT_CHANNEL0_DATA  0x40
#define PIT_COMMAND        0x43

/* PIT base frequency: 1,193,182 Hz */
#define PIT_BASE_FREQ      1193182

static volatile uint64_t pit_ticks = 0;
static uint32_t pit_frequency = 0;

void pit_init(uint32_t frequency)
{
    if (frequency == 0) {
        frequency = 50;
    }

    pit_frequency = frequency;
    uint16_t divisor = (uint16_t)(PIT_BASE_FREQ / frequency);

    debug_write("pit: initializing at ");
    debug_write_hex64(frequency);
    debug_write(" Hz (divisor=0x");
    debug_write_hex64(divisor);
    debug_write(")\n");

    /* Channel 0, lobyte/hibyte, Mode 2 (rate generator), binary */
    outb(PIT_COMMAND, 0x34);
    outb(PIT_CHANNEL0_DATA, (uint8_t)(divisor & 0xFF));
    outb(PIT_CHANNEL0_DATA, (uint8_t)((divisor >> 8) & 0xFF));

    debug_write("pit: timer configured\n");
}

void timer_interrupt_handler_c(void)
{
    pit_ticks++;
    pic_send_eoi(0);
}

uint64_t pit_get_ticks(void)
{
    return pit_ticks;
}

uint32_t pit_get_frequency(void)
{
    return pit_frequency;
}
