#ifndef HHDM_H
#define HHDM_H

#include <stdint.h>

extern uint64_t hhdm_offset;
void hhdm_init(uint64_t offset);

uintptr_t phys_to_virt(uintptr_t physical);
uintptr_t virt_to_phys(uintptr_t virtual);

uint64_t hhdm_get_offset(void);
#endif