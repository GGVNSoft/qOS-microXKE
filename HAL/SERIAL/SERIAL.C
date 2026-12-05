#include "SERIAL.H"
#include "IO.H"

#define COM1 0x3F8
static int mirror = 0;


extern void console_putc(char c);

void serial_init(void) {
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x80);
    outb(COM1 + 0, 0x03);
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x03);
    outb(COM1 + 2, 0xC7);
    outb(COM1 + 4, 0x0B);
}

void serial_mirror_to_console(int enable) { mirror = enable; }

static int tx_ready(void) { return inb(COM1 + 5) & 0x20; }

void serial_putc(char c) {
    while (!tx_ready()) { }
    outb(COM1, (u8)c);
    if (mirror) console_putc(c);
}

void serial_puts(const char *s) {
    while (*s) serial_putc(*s++);
}

void serial_hex(u64 v, int digits) {
    static const char H[] = "0123456789ABCDEF";
    char buf[17];
    if (digits > 16) digits = 16;
    for (int i = 0; i < digits; i++)
        buf[digits - 1 - i] = H[(v >> (i * 4)) & 0xF];
    buf[digits] = 0;
    serial_puts(buf);
}

void serial_dec(u64 v) {
    char buf[21];
    int i = 20; buf[i] = 0;
    if (v == 0) { serial_putc('0'); return; }
    while (v && i > 0) { buf[--i] = '0' + (v % 10); v /= 10; }
    serial_puts(&buf[i]);
}

int serial_try_getc(int *out) {
    if (!(inb(COM1 + 5) & 0x01)) return 0;
    *out = inb(COM1);
    return 1;
}

int serial_poll(void) {
    int c;
    if (!serial_try_getc(&c)) return 0;
    if (c == '\r') c = '\n';
    if (c == 0x7F) c = '\b';
    return c;
}
