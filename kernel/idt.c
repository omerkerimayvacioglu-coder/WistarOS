#include "idt.h"
#include "../include/io.h"
#include "../include/pic.h"
#include "../include/pit.h"
#include "../driver/keyboard.h"
#include "../include/driver.h"
#include "../include/debug.h"

struct IDTEntry IDT[256];
volatile uint64_t interrupt_counter = 0;
volatile uint64_t keyboard_interrupt_counter = 0;
volatile uint64_t scancode = 0;

/* --- Diğer ISR ve IRQ Dış Bildirimleri (Assembly Tarafından Gelir) --- */
extern void isr0(void);  /* #DE - Divide Error */
extern void isr1(void);  /* Debug */
extern void isr2(void);  /* NMI */
extern void isr3(void);  /* Breakpoint */
extern void isr4(void);  /* Overflow */
extern void isr5(void);  /* BOUND Range Exceeded */
extern void isr6(void);  /* #UD - Invalid Opcode */
extern void isr7(void);  /* Device Not Available */
extern void isr8(void);  /* #DF - Double Fault */
extern void isr10(void); /* Invalid TSS */
extern void isr11(void); /* Segment Not Present */
extern void isr12(void); /* Stack-Segment Fault */
extern void isr13(void); /* #GP - General Protection Fault */
extern void isr14(void); /* #PF - Page Fault */
extern void isr16(void); /* x87 FPU Error */
extern void isr17(void); /* Alignment Check */
extern void isr18(void); /* Machine Check */
extern void isr19(void); /* SIMD Exception */

extern void irq0(void);  /* Timer */
extern void irq1(void);  /* Keyboard */
extern void irq12(void); /* Mouse */

void set_idt_entry(uint16_t index, uint64_t offset, uint16_t selector, uint8_t type_attr, uint8_t ist)
{
    if (index >= 256) {
        return;
    }

    IDT[index].offset_low = (uint16_t)(offset & 0xFFFF);
    IDT[index].selector = selector;
    IDT[index].ist = ist;
    IDT[index].type_attr = type_attr;
    IDT[index].offset_mid = (uint16_t)((offset >> 16) & 0xFFFF);
    IDT[index].offset_high = (uint32_t)((offset >> 32) & 0xFFFFFFFF);
    IDT[index].zero = 0;
}

void setup_idt_entry(uint16_t index, void (*handler)(), uint16_t selector, uint8_t type_attr, uint8_t ist)
{
    uint64_t offset = (uint64_t)handler;
    set_idt_entry(index, offset, selector, type_attr, ist);
}

void setup_irq_entry(uint8_t irq, void (*handler)(), uint16_t selector, uint8_t type_attr, uint8_t ist)
{
    if (irq >= 16) {
        return;
    }

    setup_idt_entry(0x20 + irq, handler, selector, type_attr, ist);
}

void load_idt(void)
{
    IDTR idtr;
    idtr.limit = (uint16_t)(sizeof(IDT) - 1);
    idtr.base = (uint64_t)&IDT[0];
    idt_load(&idtr);
}

static uint16_t current_code_selector(void)
{
    uint16_t selector;
    __asm__ volatile("mov %%cs, %0" : "=r"(selector));
    return selector;
}

void init_idt(void)
{
    uint16_t code_selector = current_code_selector();

    /* 1. Tüm IDT Tablosunu Temizle */
    for (int i = 0; i < 256; i++) {
        set_idt_entry(i, 0, 0, 0, 0);
    }

    /* 2. Temel CPU İstisnalarını (Exceptions 0-31) Kur */
    setup_idt_entry(0,  isr0,  code_selector, 0x8E, 0); /* #DE - Divide Error */
    setup_idt_entry(1,  isr1,  code_selector, 0x8E, 0); /* Debug */
    setup_idt_entry(2,  isr2,  code_selector, 0x8E, 0); /* NMI */
    setup_idt_entry(3,  isr3,  code_selector, 0x8E, 0); /* Breakpoint */
    setup_idt_entry(4,  isr4,  code_selector, 0x8E, 0); /* Overflow */
    setup_idt_entry(5,  isr5,  code_selector, 0x8E, 0); /* BOUND */
    setup_idt_entry(6,  isr6,  code_selector, 0x8E, 0); /* #UD - Invalid Opcode */
    setup_idt_entry(7,  isr7,  code_selector, 0x8E, 0); /* Device Not Available */
    setup_idt_entry(8,  isr8,  code_selector, 0x8E, 0); /* #DF - Double Fault */
    setup_idt_entry(10, isr10, code_selector, 0x8E, 0); /* Invalid TSS */
    setup_idt_entry(11, isr11, code_selector, 0x8E, 0); /* Segment Not Present */
    setup_idt_entry(12, isr12, code_selector, 0x8E, 0); /* Stack-Segment Fault */
    setup_idt_entry(13, isr13, code_selector, 0x8E, 0); /* #GP - General Protection */
    setup_idt_entry(14, isr14, code_selector, 0x8E, 0); /* #PF - Page Fault (KRİTİK!) */
    setup_idt_entry(16, isr16, code_selector, 0x8E, 0); /* FPU Error */
    setup_idt_entry(17, isr17, code_selector, 0x8E, 0); /* Alignment Check */
    setup_idt_entry(18, isr18, code_selector, 0x8E, 0); /* Machine Check */
    setup_idt_entry(19, isr19, code_selector, 0x8E, 0); /* SIMD Exception */

    /* 3. Donanım Kesmelerini (IRQs) Kur */
    setup_irq_entry(0,  irq0,  code_selector, 0x8E, 0); /* Timer IRQ0 */
    setup_irq_entry(1,  irq1,  code_selector, 0x8E, 0); /* Keyboard IRQ1 */
    setup_irq_entry(12, irq12, code_selector, 0x8E, 0); /* Mouse IRQ12 */

    /* 4. IDT Tablosunu Yükle */
    load_idt();
    debug_write("idt: initialized with full exception handling\n");
}

/* --- C Kesme İşleyicileri --- */

void interrupt_handler_c(void)
{
    interrupt_counter++;
}

void keyboard_interrupt_handler_c(void)
{
    driver_dispatch_irq(1);
    keyboard_interrupt_counter++;
    pic_send_eoi(1);
}

void mouse_interrupt_handler_c(void)
{
    driver_dispatch_irq(12);
    pic_send_eoi(12);
}

/* Page Fault (#PF) Detaylı İşleyici */
void page_fault_handler_c(uint64_t error_code, uint64_t rip)
{
    uint64_t cr2;
    __asm__ volatile("mov %%cr2, %0" : "=r"(cr2));

    debug_write("\n================ [ PAGE FAULT (#PF) DETECTED ] ================\n");
    debug_write("Faulting Address (CR2) : 0x");
    debug_write_hex64(cr2);
    debug_write("\nInstruction Pointer (RIP): 0x");
    debug_write_hex64(rip);
    debug_write("\nError Code              : 0x");
    debug_write_hex64(error_code);
    debug_write("\n================================================================\n");

    /* Sistemi güvenli durdur, Triple Fault engellensin */
    while (1) {
        __asm__ volatile("cli; hlt");
    }
}

/* Genel İstisna İşleyici */
void generic_exception_handler_c(uint64_t vector, uint64_t error_code, uint64_t rip)
{
    debug_write("\n================ [ CPU EXCEPTION DETECTED ] ================\n");
    debug_write("Vector Index            : ");
    debug_write_hex64(vector);
    debug_write("\nInstruction Pointer (RIP): 0x");
    debug_write_hex64(rip);
    debug_write("\nError Code              : 0x");
    debug_write_hex64(error_code);
    debug_write("\n============================================================\n");

    while (1) {
        __asm__ volatile("cli; hlt");
    }
}
