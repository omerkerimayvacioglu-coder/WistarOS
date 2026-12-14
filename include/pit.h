#ifndef PIT_H
#define PIT_H

#include <stdint.h>

/*
 * Initialize the PIT to fire IRQ0 at `frequency` Hz.
 * Pass 0 for a default of 50 Hz.
 */
void pit_init(uint32_t frequency);

/*
 * C-level timer interrupt handler.
 * Called from the IRQ0 assembly stub.
 */
void timer_interrupt_handler_c(void);

/* Returns the number of timer ticks since boot. */
uint64_t pit_get_ticks(void);

/* Returns the configured PIT frequency in Hz. */
uint32_t pit_get_frequency(void);

#endif
