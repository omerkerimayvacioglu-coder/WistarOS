#ifndef WISTAR_ACPI_H
#define WISTAR_ACPI_H

#include <stdint.h>

uint8_t acpi_init(uintptr_t rsdp_address);
uint8_t acpi_power_off(void);

#endif
