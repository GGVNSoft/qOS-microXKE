#pragma once
#include "TYPES.H"

typedef struct {
    u64 mmio_base;
    u8  caplength;
    u16 hciversion;
    u8  max_slots;
    u16 max_intrs;
    u8  max_ports;
    u8  ac64;
    u8  csz;
    u32 hccparams1;
    u32 dboff;
    u32 rtsoff;
    u32 xecp;
    u32 pagesize;
} XHCI_INFO;

int  xhci_init(u64 bar0);
void xhci_dump(void);


u64 xhci_get_base(void);
u8  xhci_get_caplength(void);
u32 xhci_get_rtsoff(void);
u8  xhci_get_max_slots(void);
u8  xhci_get_max_ports(void);
u32 xhci_get_dboff(void);
