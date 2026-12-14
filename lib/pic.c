#include "../include/pic.h"
#include "../include/io.h"
void pic_init(void) {

    pic_remap(0x20, 0x28);
    
}
void pic_remap(uint8_t offset1, uint8_t offset2) {
    // Slave PIC data port
    outb(0x20, 0x11); // Start initialization sequence for master PIC
    outb(0xA0, 0x11); // Start initialization sequence for slave PIC

    outb(0x21, offset1); // Set vector offset for master PIC
    outb(0xA1, offset2); // Set vector offset for slave PIC

    outb(0x21, 0x04); // Tell master PIC that there is a slave PIC at IRQ2
    outb(0xA1, 0x02); // Tell slave PIC its cascade identity

    outb(0x21, 0x01); // Set master PIC to 8086/88 mode
    outb(0xA1, 0x01); // Set slave PIC to 8086/88 mode . ingilizce bilgim var haberin olsun ben ilk başta 8086 görünce aklıma x86 geldi


    outb(0x21,0xFF);
outb(0xA1,0xFF); // Restore saved masks for slave PIC
}
void pic_send_eoi(uint8_t irq) {
    if (irq >= 8) {
        outb(0xA0, 0x20); // Send EOI to slave PIC
    }
    outb(0x20, 0x20); // Send EOI to master PIC
}

void pic_unmask_irq(uint8_t irq) {
    uint16_t port;
    uint8_t mask;

    if (irq >= 16) {
        return;
    }

    port = irq < 8 ? 0x21 : 0xa1;
    if (irq >= 8) {
        irq -= 8;
    }

    mask = inb(port);
    outb(port, (uint8_t)(mask & ~(1u << irq)));
}
