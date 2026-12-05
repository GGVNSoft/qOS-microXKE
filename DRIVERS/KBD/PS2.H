#pragma once
#include "TYPES.H"
void ps2_init(void);
int  ps2_poll(void);
int  ps2_keyboard_present(void);
u32  ps2_key_count(void);
