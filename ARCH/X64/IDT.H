#pragma once
#include "TYPES.H"

typedef struct {
    u16 isr_low;
    u16 kernel_cs;
    u8  ist;
    u8  attributes;
    u16 isr_mid;
    u32 isr_high;
    u32 reserved;
} __packed IDT_ENTRY;

typedef struct {
    u16 limit;
    u64 base;
} __packed IDTR;

typedef struct {
    u64 r15, r14, r13, r12, r11, r10, r9, r8;
    u64 rbp, rdi, rsi, rdx, rcx, rbx, rax;
    u64 vector;
    u64 err_code;
    u64 rip, cs, rflags;
    u64 rsp, ss;
} __packed INT_FRAME;

typedef void (*irq_handler_t)(INT_FRAME *);

void idt_init(void);
void irq_register(u8 irq, irq_handler_t h);

extern void (*isr_handler_ptr)(INT_FRAME *);
