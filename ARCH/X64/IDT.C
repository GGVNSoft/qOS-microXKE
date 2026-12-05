#include "TYPES.H"
#include "IDT.H"
#include "PIC.H"
#include "SERIAL.H"
#include "PRINTF.H"

static IDT_ENTRY idt[256];
static IDTR      idtr;
static irq_handler_t irq_handlers[16] = {0};

extern void *isr_stub_table[];

static void isr_dispatch(INT_FRAME *f);
void syscall_dispatch(INT_FRAME *f);
void (*isr_handler_ptr)(INT_FRAME *) = isr_dispatch;

void irq_register(u8 irq, irq_handler_t h) {
    if (irq < 16) irq_handlers[irq] = h;
}

static void idt_set_gate(int n, u64 handler, u16 cs, u8 attr) {
    idt[n].isr_low    = (u16)(handler & 0xFFFF);
    idt[n].kernel_cs  = cs;
    idt[n].ist        = 0;
    idt[n].attributes = attr;
    idt[n].isr_mid    = (u16)((handler >> 16) & 0xFFFF);
    idt[n].isr_high   = (u32)(handler >> 32);
    idt[n].reserved   = 0;
}

void idt_init(void) {
    for (int i = 0; i < 256; i++) {
        idt[i].isr_low = idt[i].kernel_cs = idt[i].ist = 0;
        idt[i].attributes = idt[i].isr_mid = idt[i].isr_high = idt[i].reserved = 0;
    }
    for (int i = 0; i < 48; i++)
        idt_set_gate(i, (u64)isr_stub_table[i], 0x10, 0x8E);
    idt_set_gate(0x80, (u64)isr_stub_table[48], 0x10, 0x8E);

    idtr.base  = (u64)&idt[0];
    idtr.limit = (u16)(sizeof(idt) - 1);
    __asm__ volatile("lidt %0" :: "m"(idtr));
}

static const char *vec_name(u64 v) {
    switch (v) {
        case 0:  return "#DE divide error";
        case 1:  return "#DB debug";
        case 2:  return "NMI";
        case 3:  return "#BP breakpoint";
        case 4:  return "#OF overflow";
        case 5:  return "#BR bound";
        case 6:  return "#UD invalid opcode";
        case 7:  return "#NM no math coprocessor";
        case 8:  return "#DF double fault";
        case 10: return "#TS invalid TSS";
        case 11: return "#NP segment not present";
        case 12: return "#SS stack fault";
        case 13: return "#GP general protection";
        case 14: return "#PF page fault";
        case 16: return "#MF x87 FP";
        case 17: return "#AC alignment check";
        case 18: return "#MC machine check";
        case 19: return "#XM SIMD FP";
        case 20: return "#VE virtualisation";
        case 21: return "#CP control protection";
        default: return "(unknown)";
    }
}

static void isr_dispatch(INT_FRAME *f) {
    if (f->vector == 0x80) { syscall_dispatch(f); return; }
    if (f->vector >= 32 && f->vector < 48) {
        u8 irq = (u8)(f->vector - 32);
        if (irq_handlers[irq]) irq_handlers[irq](f);
        pic_eoi(irq);
        return;
    }

    kprintf("\n=== EXCEPTION ===\n");
    kprintf("vec      = 0x%02x  %s\n", (unsigned)f->vector, vec_name(f->vector));
    kprintf("err_code = 0x%04x\n", (unsigned)f->err_code);
    kprintf("rip      = 0x%016lx\n", f->rip);
    kprintf("cs       = 0x%04x\n", (unsigned)f->cs);
    kprintf("rflags   = 0x%016lx\n", f->rflags);
    kprintf("rax=0x%016lx  rbx=0x%016lx  rcx=0x%016lx\n", f->rax, f->rbx, f->rcx);
    kprintf("rdx=0x%016lx  rsi=0x%016lx  rdi=0x%016lx\n", f->rdx, f->rsi, f->rdi);
    kprintf("=================\n");
    kprintf("microXKE: halted\n");
    for (;;) __asm__ volatile("cli; hlt");
}


#define SYS_WRITE 1
#define SYS_PUTC  2
#define SYS_PUTS  3
#define SYS_EXIT  0x3C

extern void serial_putc(char c);
extern void console_putc(char c);

void syscall_dispatch(INT_FRAME *f) {
    u64 nr = f->rax;
    u64 a1 = f->rdi;
    u64 a2 = f->rsi;

    switch (nr) {
        case SYS_WRITE: {
            const char *s = (const char *)(u64)a1;
            u64 len = a2, i = 0;
            if (s) { while (i < len) { serial_putc(s[i]); i++; } }
            f->rax = i;
        } break;
        case SYS_PUTC: {
            serial_putc((char)a1); f->rax = 1;
        } break;
        case SYS_PUTS: {
            const char *s = (const char *)(u64)a1; u64 i = 0;
            if (s) { while (s[i]) { serial_putc(s[i]); i++; } }
            f->rax = i;
        } break;
        case SYS_EXIT:
            f->rax = 0;
            break;
        default:
            f->rax = (u64)-1;
            break;
    }
}
