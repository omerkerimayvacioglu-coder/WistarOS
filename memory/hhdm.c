#include "hhdm.h"
#include "../include/debug.h"
 uint64_t hhdm_offset = 0;
void hhdm_init(uint64_t offset)
{
    debug_write("boot: initializing HHDM with offset 0x");
    debug_write_hex64(offset);
    debug_write("\n");
    // Initialize the HHDM offset
    // This function can be expanded to perform any necessary setup for HHDM
    hhdm_offset = offset;
    
}
uintptr_t phys_to_virt(uintptr_t physical) {

    // Convert physical address to virtual address using HHDM offset
    return physical + hhdm_get_offset();
}
uintptr_t virt_to_phys(uintptr_t virtual) {
    // Convert virtual address to physical address using HHDM offset
    return virtual - hhdm_get_offset();
}

uint64_t hhdm_get_offset(void)
{
    // Return the HHDM offset
    return hhdm_offset; // Example offset, adjust as needed
}
