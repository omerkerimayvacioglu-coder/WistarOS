#include "../include/gdt.h"
#include "../include/debug.h"

struct gdt_ptr {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed));

struct tss64 {
    uint32_t reserved0;
    uint64_t rsp0;
    uint64_t rsp1;
    uint64_t rsp2;
    uint64_t reserved1;
    uint64_t ist[7];
    uint64_t reserved2;
    uint16_t reserved3;
    uint16_t iomap;
} __attribute__((packed, aligned(16)));

static uint64_t gdt[7] __attribute__((aligned(16)));
static struct tss64 tss __attribute__((aligned(16)));
static uint8_t kernel_stack[16384] __attribute__((aligned(16)));

void gdt_init(void)
{
    gdt[0] = 0;
    gdt[1] = 0x00AF9A000000FFFFULL; /* kernel code */
    gdt[2] = 0x00AF92000000FFFFULL; /* kernel data */
    gdt[3] = 0x00AFF2000000FFFFULL; /* user data, DPL3 */
    gdt[4] = 0x00AFFA000000FFFFULL; /* user code, DPL3 */

    tss.rsp0 = (uint64_t)(kernel_stack + sizeof(kernel_stack));
    tss.iomap = sizeof(tss);
    uint64_t base = (uint64_t)&tss;
    uint64_t limit = sizeof(tss) - 1;
    gdt[5] = (limit & 0xFFFFULL) |
             ((base & 0xFFFFFFULL) << 16) |
             (0x89ULL << 40) |
             ((limit & 0xF0000ULL) << 32) |
             ((base & 0xFF000000ULL) << 32);
    gdt[6] = base >> 32;

    struct gdt_ptr pointer = { sizeof(gdt) - 1, (uint64_t)&gdt[0] };
    __asm__ volatile("lgdt %0\n"
                     "mov $0x10, %%ax\n"
                     "mov %%ax, %%ds\n"
                     "mov %%ax, %%es\n"
                     "mov %%ax, %%ss\n"
                     "pushq $0x08\n"
                     "lea 1f(%%rip), %%rax\n"
                     "pushq %%rax\n"
                     "lretq\n"
                     "1:\n"
                     "mov $0x28, %%ax\n"
                     "ltr %%ax\n"
                     : : "m"(pointer) : "rax", "memory");
    debug_write("gdt: kernel/user segments and TSS ready\n");
}
