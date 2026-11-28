#include "PIT.H"
#include "PIC.H"
#include "IDT.H"
#include "IO.H"

#define PIT_CMD   0x43
#define PIT_CH0   0x40
#define PIT_BASE  1193182u

static volatile u64 g_ticks = 0;
static u32 g_hz = 0;

static void pit_irq(INT_FRAME *f) {
    UNUSED(f);
    g_ticks++;
}

void pit_init(u32 hz) {
    g_hz = hz;
    u32 divisor = PIT_BASE / hz;
    if (divisor > 0xFFFF) divisor = 0xFFFF;
    if (divisor < 1) divisor = 1;

    outb(PIT_CMD, 0x34);
    outb(PIT_CH0, (u8)(divisor & 0xFF));
    outb(PIT_CH0, (u8)((divisor >> 8) & 0xFF));

    irq_register(0, pit_irq);
    pic_unmask(0);
}

u64 pit_ticks(void)      { return g_ticks; }
u32 pit_hz(void)         { return g_hz;    }
u32 pit_uptime_sec(void) { return (u32)(g_ticks / g_hz); }
u64 pit_uptime_ms(void)  { return (g_ticks * 1000ull) / g_hz; }

void pit_msleep(u32 ms) {
    u64 target = g_ticks + ((u64)ms * g_hz + 999) / 1000;
    while (g_ticks < target) hlt();
}

void pit_delay_us(u32 us) {
     
    u64 target = g_ticks + ((u64)us * g_hz + 999999) / 1000000;
    while (g_ticks < target) cpu_relax();
}