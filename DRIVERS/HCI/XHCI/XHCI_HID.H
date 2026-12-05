#pragma once
#include "TYPES.H"

#define HID_RING_TRBS  4096
#define HID_RING_ADDR  0x200000      

 
#define KEY_UP     0x100
#define KEY_DOWN   0x101
#define KEY_LEFT   0x102
#define KEY_RIGHT  0x103
#define KEY_HOME   0x104
#define KEY_END    0x105
#define KEY_DEL    0x106
#define KEY_PGUP   0x107
#define KEY_PGDN   0x108
#define KEY_CTRL_C 0x110
#define KEY_CTRL_L 0x111

int xhci_hid_init(u8 slot_id, u8 dci, u8 interval, u16 maxpacket);
int xhci_hid_ready(void);
u32 xhci_hid_key_count(void);
int xhci_hid_poll(void);