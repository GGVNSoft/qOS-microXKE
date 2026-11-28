#include "TYPES.H"
#include "STRING.H"
#include "IDT.H"
#include "PIC.H"
#include "PIT.H"
#include "SERIAL.H"
#include "LOGGER.H"
#include "CONSOLE.H"
#include "VIDEO.H"
#include "PCI.H"
#include "PRINTF.H"
#include "PCI_IDS.H"
#include "XHCI.H"
#include "XHCI_RING.H"
#include "XHCI_HID.H"
#include "SHELL.H"
#include "IO.H"

typedef struct {
    u64 fb_addr;
    u32 width;
    u32 height;
    u32 pitch;
    u32 bpp;
} BOOT_INFO;

void kernel_main(BOOT_INFO *info);
void (*kernel_main_ptr)(BOOT_INFO *) = kernel_main;

extern unsigned char psf_font_data[];
extern unsigned int  psf_font_data_len;

void kernel_main(BOOT_INFO *info) {
    serial_init();
    log_info("microXKE: boot");

     
    log_progress_start("IDT setup");
    idt_init();
    log_progress_ok("IDT ready");

     
    log_progress_start("PIC setup");
    pic_init();
    log_progress_ok("PIC ready");

     
    log_progress_start("PIT setup");
    pit_init(1000);
    sti();
    {
        u64 t0 = pit_ticks();
        delay_loop(2000000);
        u64 t1 = pit_ticks();
        kprintf("  pit ticks: %u -> %u\n", (unsigned)t0, (unsigned)t1);
    }
    log_progress_ok("PIT ready");

     
    if (!info || !info->fb_addr || !info->width || !info->height
              || !info->pitch || !info->bpp) {
        log_err("PANIC: bad BOOT_INFO");
        cli();
        for (;;) hlt();
    }

    kprintf("  fb_addr = 0x%p\n", (void *)info->fb_addr);
    kprintf("  width   = %u\n", info->width);
    kprintf("  height  = %u\n", info->height);
    kprintf("  pitch   = %u\n", info->pitch);
    kprintf("  bpp     = %u\n", info->bpp);

     
    log_progress_start("video init");
    if (console_init(info->fb_addr, info->width, info->height, info->pitch,
                     info->bpp, psf_font_data, psf_font_data_len) != 0) {
        log_progress_fail("video init", "psf_init failed");
        cli();
        for (;;) hlt();
    }
    log_progress_ok("video ready");

     
    serial_mirror_to_console(1);

    console_printf("microXKE v0.1  fb=%p  %ux%u@%u  font=%ux%u\n",
                   (void *)info->fb_addr,
                   info->width, info->height, info->bpp,
                   video_font_width(), video_font_height());

     
    log_info("PCI scan");
    pci_scan();
    log_ok("PCI scan done");

     
    log_progress_start("xHCI init");
    u64 xhci_bar = pci_find_xhci();
    if (!xhci_bar) { log_progress_fail("xHCI init", "not found"); goto halt; }
    xhci_init(xhci_bar);
    log_progress_ok("xHCI ready");
    xhci_dump();

    if (xhci_rings_init() != 0) { log_err("xHCI rings failed"); goto halt; }
    log_ok("xHCI rings ready");

     
    u8 slot_id = 0;
    if (xhci_enable_slot(&slot_id) != 0) { log_err("enable slot failed"); goto halt; }
    log_info("xHCI enable slot OK");

     
    xhci_scan_ports();
    u8 port_id = (u8)(xhci_scan_ports_result & 0xFF);
    u8 speed   = (u8)((xhci_scan_ports_result >> 8) & 0xFF);
    if (!port_id) { log_err("no USB device"); goto halt; }

     
    if (xhci_address_device(slot_id, port_id, speed) != 0) {
        log_err("address device failed"); goto halt;
    }
    log_ok("xHCI address device OK");

     
    u8 desc[18];
    if (xhci_get_device_descriptor(slot_id, desc, 18) != 0) {
        log_err("get desc failed"); goto halt;
    }
    kprintf("  VID=0x%04x PID=0x%04x class=%u sub=%u proto=%u\n",
            (unsigned)(desc[8]  | (desc[9]  << 8)),
            (unsigned)(desc[10] | (desc[11] << 8)),
            desc[4], desc[5], desc[6]);

     
    u8 cfg9[9];
    if (xhci_get_config_descriptor(slot_id, cfg9, 9) != 0) {
        log_err("get config failed"); goto halt;
    }
    u16 total_len = (u16)(cfg9[2] | (cfg9[3] << 8));
    u8  cfg_value = cfg9[5];

    u8 full_cfg[256];
    u16 want = total_len > sizeof(full_cfg) ? (u16)sizeof(full_cfg) : total_len;
    if (xhci_get_config_descriptor(slot_id, full_cfg, want) != 0) {
        log_err("get full cfg failed"); goto halt;
    }

     
    u8 *p = full_cfg, *end = full_cfg + want;
    u8 hid_dci = 0;
    while (p + 2 <= end) {
        u8 dlen = p[0], dtype = p[1];
        if (dlen == 0 || p + dlen > end) break;
        if (dtype == 4) {
            kprintf("  iface: class=%u sub=%u proto=%u\n", p[5], p[6], p[7]);
        } else if (dtype == 5) {
            u8 ea = p[2];
            u16 mps = (u16)(p[4] | (p[5] << 8));
            kprintf("  ep: addr=0x%02x attr=0x%02x mps=%u interval=%u\n",
                    ea, p[3], mps & 0x7FF, p[6]);
            if ((ea & 0x80) && ((p[3] & 0x03) == 0x03))
                hid_dci = (u8)((ea & 0x0F) * 2 + 1);
        }
        p += dlen;
    }
    if (!hid_dci) hid_dci = 3;

     
    if (xhci_set_configuration(slot_id, cfg_value) != 0) {
        log_err("set config failed"); goto halt;
    }
    log_ok("xHCI configured");

     
    if (xhci_hid_init(slot_id, hid_dci, 7, 8) != 0) {
        log_err("HID init failed"); goto halt;
    }
    log_ok("xHCI HID ready");

     
    console_printf("\n");
    shell_run();

halt:
    log_info("microXKE: halt");
    cli();
    for (;;) hlt();
}