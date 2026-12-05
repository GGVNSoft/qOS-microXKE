#include "PIC.H"
#include "IO.H"

#define PIC1_CMD  0x20
#define PIC1_DATA 0x21
#define PIC2_CMD  0xA0
#define PIC2_DATA 0xA1

#define ICW1_INIT 0x10
#define ICW1_ICW4 0x01
#define ICW4_8086 0x01

void pic_init(void) {
    outb(PIC1_CMD, ICW1_INIT | ICW1_ICW4); io_wait();
    outb(PIC2_CMD, ICW1_INIT | ICW1_ICW4); io_wait();

    outb(PIC1_DATA, 0x20); io_wait();
    outb(PIC2_DATA, 0x28); io_wait();

    outb(PIC1_DATA, 0x04); io_wait();
    outb(PIC2_DATA, 0x02); io_wait();

    outb(PIC1_DATA, ICW4_8086); io_wait();
    outb(PIC2_DATA, ICW4_8086); io_wait();


    outb(PIC1_DATA, 0xFF);
    outb(PIC2_DATA, 0xFF);


    outb(PIC1_DATA, (u8)(inb(PIC1_DATA) & ~(1u << 2)));
}

void pic_eoi(u8 irq) {
    if (irq >= 8) outb(PIC2_CMD, 0x20);
    outb(PIC1_CMD, 0x20);
}

void pic_mask(u8 irq) {
    u16 port = (irq < 8) ? PIC1_DATA : PIC2_DATA;
    outb(port, inb(port) | (u8)(1u << (irq & 7)));
}

void pic_unmask(u8 irq) {
    u16 port = (irq < 8) ? PIC1_DATA : PIC2_DATA;
    outb(port, inb(port) & (u8)~(1u << (irq & 7)));
}

u16 pic_get_mask(void) {
    return (u16)inb(PIC1_DATA) | ((u16)inb(PIC2_DATA) << 8);
}

void pic_set_mask(u16 mask) {
    outb(PIC1_DATA, (u8)(mask & 0xFF));
    outb(PIC2_DATA, (u8)(mask >> 8));
}
