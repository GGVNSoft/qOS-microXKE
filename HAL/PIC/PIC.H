#pragma once
#include "TYPES.H"

void pic_init(void);
void pic_eoi(u8 irq);
void pic_mask(u8 irq);
void pic_unmask(u8 irq);
u16  pic_get_mask(void);
void pic_set_mask(u16 mask);
