#pragma once
#include "TYPES.H"

void pit_init(u32 hz);
u64  pit_ticks(void);
u32  pit_hz(void);
u32  pit_uptime_sec(void);
u64  pit_uptime_ms(void);
void pit_msleep(u32 ms);
void pit_delay_us(u32 us);
