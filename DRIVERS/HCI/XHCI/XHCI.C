#include "XHCI.H"
#include "SERIAL.H"
#include "LOGGER.H"
#include "IO.H"

static XHCI_INFO xhci;

static inline u32 rd32(u32 off) { return *(volatile u32 *)((u8 *)(u64)xhci.mmio_base + off); }
static inline u16 rd16(u32 off) { return *(volatile u16 *)((u8 *)(u64)xhci.mmio_base + off); }
static inline u8  rd8 (u32 off) { return *(volatile u8  *)((u8 *)(u64)xhci.mmio_base + off); }

int xhci_init(u64 bar0) {
    xhci.mmio_base = bar0;

    u32 cap0 = rd32(0x00);
    xhci.caplength  = (u8)(cap0 & 0xFF);
    xhci.hciversion = (u16)((cap0 >> 16) & 0xFFFF);
    log_progress_tick();

    u32 hcsparams1 = rd32(0x04);
    xhci.max_slots = (u8)( hcsparams1        & 0xFF);
    xhci.max_intrs = (u16)((hcsparams1 >>  8) & 0x7FF);
    xhci.max_ports = (u8)((hcsparams1 >> 24) & 0xFF);
    log_progress_tick();

    u32 hccparams1 = rd32(0x10);
    xhci.hccparams1 = hccparams1;
    xhci.ac64 = (u8)( hccparams1       & 1);
    u8 csz_bit = (u8)((hccparams1 >> 2) & 1);
    xhci.csz  = csz_bit ? 64 : 32;
    xhci.xecp = (hccparams1 >> 16) & 0xFFFF;
    log_progress_tick();

    xhci.dboff  = rd32(0x14);
    xhci.rtsoff = rd32(0x18);
    log_progress_tick();

    xhci.pagesize = rd32((u32)xhci.caplength + 0x08);
    log_progress_tick();

    (void)rd16; (void)rd8;   
    return 0;
}

void xhci_dump(void) {
    serial_puts("  mmio_base = 0x"); serial_hex(xhci.mmio_base, 16); serial_puts("\n");
    serial_puts("  caplength = 0x"); serial_hex(xhci.caplength, 2);   serial_puts("\n");
    serial_puts("  hciversion= 0x"); serial_hex(xhci.hciversion, 4);  serial_puts("\n");
    serial_puts("  max_slots = ");   serial_dec(xhci.max_slots);        serial_puts("\n");
    serial_puts("  max_intrs = ");   serial_dec(xhci.max_intrs);        serial_puts("\n");
    serial_puts("  max_ports = ");   serial_dec(xhci.max_ports);        serial_puts("\n");
    serial_puts("  ac64      = ");   serial_dec(xhci.ac64);             serial_puts("\n");
    serial_puts("  csz       = ");   serial_dec(xhci.csz);              serial_puts("\n");
    serial_puts("  dboff     = 0x"); serial_hex(xhci.dboff, 8);         serial_puts("\n");
    serial_puts("  rtsoff    = 0x"); serial_hex(xhci.rtsoff, 8);        serial_puts("\n");
    serial_puts("  xecp      = 0x"); serial_hex(xhci.xecp, 8);          serial_puts("\n");
    serial_puts("  pagesize  = 0x"); serial_hex(xhci.pagesize, 8);      serial_puts("\n");
}

u64 xhci_get_base(void)      { return xhci.mmio_base; }
u8  xhci_get_caplength(void){ return xhci.caplength; }
u32 xhci_get_rtsoff(void)   { return xhci.rtsoff;   }
u8  xhci_get_max_slots(void){ return xhci.max_slots;}
u8  xhci_get_max_ports(void){ return xhci.max_ports;}
u32 xhci_get_dboff(void)    { return xhci.dboff;    }