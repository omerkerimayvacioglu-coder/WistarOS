#ifndef WISTAR_GDT_H
#define WISTAR_GDT_H

#include <stdint.h>

#define GDT_KERNEL_CODE 0x08
#define GDT_KERNEL_DATA 0x10
#define GDT_USER_CODE   0x23 /* GDT entry 4, RPL 3 */
#define GDT_USER_DATA   0x1B /* GDT entry 3, RPL 3 */
#define GDT_TSS         0x28

void gdt_init(void);

#endif
