#pragma once
#include "TYPES.H"

static inline void outb(u16 port, u8 val) {
    __asm__ volatile("outb %0, %1" :: "a"(val), "Nd"(port));
}
static inline u8 inb(u16 port) {
    u8 r;
    __asm__ volatile("inb %1, %0" : "=a"(r) : "Nd"(port));
    return r;
}
static inline void outw(u16 port, u16 val) {
    __asm__ volatile("outw %0, %1" :: "a"(val), "Nd"(port));
}
static inline u16 inw(u16 port) {
    u16 r;
    __asm__ volatile("inw %1, %0" : "=a"(r) : "Nd"(port));
    return r;
}
static inline void outl(u16 port, u32 val) {
    __asm__ volatile("outl %0, %1" :: "a"(val), "Nd"(port));
}
static inline u32 inl(u16 port) {
    u32 r;
    __asm__ volatile("inl %1, %0" : "=a"(r) : "Nd"(port));
    return r;
}

 
static inline void io_wait(void) { outb(0x80, 0); }

 
static inline void mb(void)         { __asm__ volatile("mfence" ::: "memory"); }
static inline void rmb(void)        { __asm__ volatile("lfence" ::: "memory"); }
static inline void wmb(void)        { __asm__ volatile("sfence" ::: "memory"); }
static inline void cpu_relax(void)  { __asm__ volatile("pause" ::: "memory"); }

 
static inline void cli(void) { __asm__ volatile("cli"); }
static inline void sti(void) { __asm__ volatile("sti"); }
static inline void hlt(void) { __asm__ volatile("hlt"); }

 
static inline void delay_loop(u32 n) {
    for (volatile u32 i = 0; i < n; i++) cpu_relax();
}