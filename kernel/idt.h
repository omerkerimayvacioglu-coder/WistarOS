#ifndef IDT_H
#define IDT_H

#include <stdint.h>

/* x86_64 Long Mode IDT Girdisi (16 Bayt) */
typedef struct IDTEntry {
    uint16_t offset_low;   /* Offset bits 0..15 */
    uint16_t selector;     /* Target code segment selector */
    uint8_t  ist;          /* IST bits 0..2, offset zero bits 3..7 */
    uint8_t  type_attr;    /* Type and Attributes (Gate Type, DPL, Present) */
    uint16_t offset_mid;   /* Offset bits 16..31 */
    uint32_t offset_high;  /* Offset bits 32..63 */
    uint32_t zero;         /* Reserved / Zero */
} __attribute__((packed))  IDTEntry ;

/* IDTR (IDT Pointer Structure) */
typedef struct IDTR{
    uint16_t limit;
    uint64_t base;
} __attribute__((packed)) IDTR;

/* --- Fonksiyon Prototipleri --- */

void init_idt(void);
void set_idt_entry(uint16_t index, uint64_t offset, uint16_t selector, uint8_t type_attr, uint8_t ist);
void setup_idt_entry(uint16_t index, void (*handler)(), uint16_t selector, uint8_t type_attr, uint8_t ist);
void setup_irq_entry(uint8_t irq, void (*handler)(), uint16_t selector, uint8_t type_attr, uint8_t ist);
void load_idt(void);

/* Assembly (idt_load) Fonksiyonu */
extern void idt_load(struct IDTR *idtr_ptr);

/* C Kesme/İstisna İşleyicileri (C Handlers) */
void interrupt_handler_c(void);
void keyboard_interrupt_handler_c(void);
void mouse_interrupt_handler_c(void);
void page_fault_handler_c(uint64_t error_code, uint64_t rip);
void generic_exception_handler_c(uint64_t vector, uint64_t error_code, uint64_t rip);

/* Assembly ISR Stub Prototipleri */
extern void isr0(void);
extern void isr1(void);
extern void isr2(void);
extern void isr3(void);
extern void isr4(void);
extern void isr5(void);
extern void isr6(void);
extern void isr7(void);
extern void isr8(void);
extern void isr10(void);
extern void isr11(void);
extern void isr12(void);
extern void isr13(void);
extern void isr14(void);
extern void isr16(void);
extern void isr17(void);
extern void isr18(void);
extern void isr19(void);

/* Assembly IRQ Stub Prototipleri */
extern void irq0(void);
extern void irq1(void);
extern void irq12(void);

#endif /* IDT_H */