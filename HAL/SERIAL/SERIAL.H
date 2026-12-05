#pragma once
#include "TYPES.H"

void serial_init(void);
void serial_putc(char c);
void serial_puts(const char *s);
void serial_hex(u64 v, int digits);
void serial_dec(u64 v);
void serial_mirror_to_console(int enable);
int serial_try_getc(int *out);
int serial_poll(void);
