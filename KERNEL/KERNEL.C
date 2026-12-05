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
#include "PS2.H"
#include "FAT32.H"
#include "USBMSC.H"
#include "ATA.H"
#include "NVME.H"
#include "BLKDEV.H"
#include "VFS.H"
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

 


static int usb_probe_port(u8 port, u8 *slot_out, u8 *desc,
                          u8 *cfg, u16 *cfg_len)
{
    u8 s = 0;
    u32 ps = xhci_portsc(port);
    u8 speed = (u8)((ps >> 10) & 0xF);

    if (xhci_enable_slot(&s) != 0) return -1;
    if (xhci_address_device(s, port, speed) != 0) { xhci_disable_slot(s); return -1; }

    int got = -1;
    for (int i = 0; i < 3; i++) {
        if (xhci_get_device_descriptor(s, desc, 18) == 0) { got = 0; break; }
        pit_msleep(200);
    }
    if (got != 0) { xhci_disable_slot(s); return -1; }

    u8 cfg9[9];
    if (xhci_get_config_descriptor(s, cfg9, 9) != 0) { xhci_disable_slot(s); return -1; }
    u16 total = (u16)(cfg9[2] | (cfg9[3] << 8));
    u16 want  = total > 256 ? 256 : total;
    if (xhci_get_config_descriptor(s, cfg, want) != 0) { xhci_disable_slot(s); return -1; }

    *slot_out = s;
    *cfg_len  = want;
    return 0;
}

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

    ps2_init();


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

     


    video_set_back_buffer((u8 *)0x800000);

    serial_mirror_to_console(1);

    console_banner("microXKE v0.2  -  x86_64", 0x003388CCu);
    console_printf("  fb=%p  %ux%u@%u  font=%ux%u\n",
                   (void *)info->fb_addr,
                   info->width, info->height, info->bpp,
                   video_font_width(), video_font_height());


    log_info("PCI scan");
    pci_scan();
    log_ok("PCI scan done");


    log_progress_start("xHCI init");
    u64 xhci_bar = pci_find_xhci();
    if (!xhci_bar) { log_progress_fail("xHCI init", "not found"); goto shell; }
    xhci_init(xhci_bar);
    log_progress_ok("xHCI ready");
    xhci_dump();

    if (xhci_rings_init() != 0) { log_err("xHCI rings failed"); goto shell; }
    log_ok("xHCI rings ready");


     




    u8 max_ports = xhci_get_max_ports();
    u8 kbd_port = 0, kbd_slot = 0, kbd_dci = 0, kbd_cfgval = 0;
    u8 kbd_mps = 8, kbd_intv = 7;
    u8 first_port = 0;

    for (u8 port = 1; port <= max_ports; port++) {
        u32 portsc = xhci_portsc(port);
        if (!(portsc & 1)) continue;
        u8 speed = (u8)((portsc >> 10) & 0xF);
        if (!first_port) first_port = port;
        kprintf("  port %u connected, speed=%u\n", (unsigned)port, (unsigned)speed);

        u8 s = 0, desc[18], cfg[256];
        u16 cfg_len = 0;
        if (usb_probe_port(port, &s, desc, cfg, &cfg_len) != 0) {
            kprintf("  port %u: probe failed\n", (unsigned)port);
            continue;
        }
        kprintf("  port %u VID=0x%04x PID=0x%04x class=%u sub=%u proto=%u\n",
                (unsigned)port,
                (unsigned)(desc[8]  | (desc[9]  << 8)),
                (unsigned)(desc[10] | (desc[11] << 8)),
                desc[4], desc[5], desc[6]);

        u8 *p = cfg, *end = cfg + cfg_len;
        int is_hid_kbd = 0;
        u8 hid_dci = 0;
        u8 hid_mps = 8, hid_intv = 7;
        while (p + 2 <= end) {
            u8 dlen = p[0], dtype = p[1];
            if (dlen == 0 || p + dlen > end) break;
            if (dtype == 4) {
                is_hid_kbd = (p[5] == 3 && p[6] == 1 && (p[7] == 1 || p[7] == 0));
                kprintf("  iface: class=%u sub=%u proto=%u\n", p[5], p[6], p[7]);
            } else if (dtype == 5) {
                u8 ea = p[2];
                u16 mps = (u16)(p[4] | (p[5] << 8));
                kprintf("  ep: addr=0x%02x attr=0x%02x mps=%u interval=%u\n",
                        ea, p[3], mps & 0x7FF, p[6]);
                if (is_hid_kbd && (ea & 0x80) && ((p[3] & 0x03) == 0x03)) {
                    hid_dci = (u8)((ea & 0x0F) * 2 + 1);
                    hid_mps = (u8)(mps & 0x7FF);
                    hid_intv = p[6];
                }
            }
            p += dlen;
        }

        if (is_hid_kbd && hid_dci) {
            kbd_port = port; kbd_slot = s;
            kbd_dci = hid_dci; kbd_cfgval = cfg[5];
            kbd_mps = hid_mps ? hid_mps : 8;
             

            if (speed >= 3) {
                kbd_intv = (hid_intv >= 1 && hid_intv <= 16) ? hid_intv : 7;
            } else {
                u8 n = 1;
                while (n < 16 && (1u << (n - 1)) < (u32)(hid_intv ? hid_intv : 10)) n++;
                kbd_intv = n;
            }
            break;
        }
        xhci_disable_slot(s);
    }

    if (!kbd_port) {
        log_info("no USB keyboard (PS/2 only)");
        xhci_scan_ports_result = first_port;
    } else {
        if (xhci_set_configuration(kbd_slot, kbd_cfgval) != 0) {
            log_err("set config failed");
        } else if (xhci_hid_init(kbd_slot, kbd_dci, kbd_intv, kbd_mps) != 0) {
            log_err("HID init failed");
        } else {
            log_ok("xHCI HID ready");
        }
        xhci_scan_ports_result = (u16)((kbd_port ? kbd_port : first_port));
    }

shell:
    

    console_printf("\n");
    
     
    pit_msleep(2000);



    if (xhci_bar && xhci_scan_ports_result) {
         
        pit_msleep(3000);
        u8 kbd_port = (u8)(xhci_scan_ports_result & 0xFF);
        if (msc_init(kbd_port) == 0)
            fat32_set_block(msc_read_sectors, msc_write_sectors, msc_flush);
    }

     
    blkdev_reset();

    if (ata_init() == 0 && ata_present()) {
        blkdev_register("ata", "ATA/IDE (PIO)", ata_block_count(), 512,
                        ata_read_sectors, ata_write_sectors, ata_flush);
        log_ok("ATA disk registered");
    }

    int nvrc = nvme_init();
    if (nvrc == 0) {
        blkdev_register("nvme", nvme_model(), nvme_block_count(), 512,
                        nvme_read_sectors, nvme_write_sectors, nvme_flush);
        log_ok("NVMe disk registered");
    } else {
        log_info("NVMe not found");
    }

    if (msc_ready()) {
        blkdev_register("usb", "USB mass storage", msc_block_count(), msc_block_size(),
                        msc_read_sectors, msc_write_sectors, msc_flush);
        log_ok("USB-MSC disk registered");
    }

     
    if (blkdev_mount_auto() != 0)
        log_info("no FAT32 volume on any block device");

    vfs_init();
    log_ok("VFS ready (ramfs at /tmp)");

    shell_run();


    cli();
    for (;;) hlt();
}
