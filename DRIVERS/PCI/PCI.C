#include "PCI.H"
#include "PCI_IDS.H"
#include "SERIAL.H"
#include "PRINTF.H"
#include "LOGGER.H"
#include "IO.H"

u32 pci_read32(u8 bus, u8 slot, u8 func, u8 offset) {
    u32 addr = 0x80000000u
             | ((u32)bus  << 16)
             | ((u32)slot << 11)
             | ((u32)func << 8)
             | (offset & 0xFC);
    outl(PCI_CONFIG_ADDR, addr);
    return inl(PCI_CONFIG_DATA);
}

void pci_write32(u8 bus, u8 slot, u8 func, u8 offset, u32 val) {
    u32 addr = 0x80000000u
             | ((u32)bus  << 16)
             | ((u32)slot << 11)
             | ((u32)func << 8)
             | (offset & 0xFC);
    outl(PCI_CONFIG_ADDR, addr);
    outl(PCI_CONFIG_DATA, val);
}

static void print_bar(u8 bus, u8 slot, u8 func, int *i) {
    u32 bar = pci_read32(bus, slot, func, (u8)(0x10 + (*i) * 4));
    if (bar == 0) { (*i)++; return; }

    if (bar & 1) {
        kprintf("    BAR%d IO   = 0x%08x\n", *i, bar & ~0x3u);
        (*i)++;
        return;
    }

    u64 base = (u64)(bar & ~0xFu);
    u32 type = (bar >> 1) & 0x3;

    if (type == 0x2 && *i < 5) {
        u32 hi = pci_read32(bus, slot, func, (u8)(0x10 + (*i + 1) * 4));
        base |= ((u64)hi << 32);
        kprintf("    BAR%d MMIO = 0x%p (64-bit)\n", *i, (void *)base);
        *i += 2;
    } else {
        kprintf("    BAR%d MMIO = 0x%p (32-bit)\n", *i, (void *)base);
        (*i)++;
    }
}

static void scan_bus(u8 bus) {
    for (u8 slot = 0; slot < 32; slot++) {
        u32 vd = pci_read32(bus, slot, 0, 0);
        if ((vd & 0xFFFF) == 0xFFFF) continue;

        log_progress_tick();

        u32 ht_reg = pci_read32(bus, slot, 0, 0x0C);
        u8  ht = (u8)((ht_reg >> 16) & 0xFF);
        u8  funcs = (ht & 0x80) ? 8 : 1;

        for (u8 func = 0; func < funcs; func++) {
            u32 vd2 = pci_read32(bus, slot, func, 0);
            if ((vd2 & 0xFFFF) == 0xFFFF) continue;

            u16 vendor = (u16)(vd2 & 0xFFFF);
            u16 device = (u16)((vd2 >> 16) & 0xFFFF);

            u32 cr = pci_read32(bus, slot, func, 0x08);
            u8  rev      = (u8)( cr        & 0xFF);
            u8  prog_if  = (u8)((cr >>  8) & 0xFF);
            u8  subclass = (u8)((cr >> 16) & 0xFF);
            u8  class_c  = (u8)((cr >> 24) & 0xFF);

            kprintf("PCI %02x:%02x.%x: %s %s [%02x.%02x.%02x rev %02x]\n",
                    bus, slot, func,
                    pci_vendor_name(vendor),
                    pci_device_name(vendor, device),
                    class_c, subclass, prog_if, rev);

            if (class_c == PCI_CLASS_SERIAL && subclass == PCI_CLASS_USB) {
                kprintf("         ^-- USB %s\n", pci_usb_name(prog_if));
                int i = 0;
                while (i < 6) print_bar(bus, slot, func, &i);
            }
        }
    }
}

void pci_scan(void) {
    for (u16 bus = 0; bus < 256; bus++)
        scan_bus((u8)bus);
}


u64 pci_find_usb(u8 prog_if) {
    for (u16 bus = 0; bus < 256; bus++) {
        for (u8 slot = 0; slot < 32; slot++) {
            u32 vd = pci_read32((u8)bus, slot, 0, 0);
            if ((vd & 0xFFFF) == 0xFFFF) continue;

            u32 ht_reg = pci_read32((u8)bus, slot, 0, 0x0C);
            u8  ht = (u8)((ht_reg >> 16) & 0xFF);
            u8  funcs = (ht & 0x80) ? 8 : 1;

            for (u8 func = 0; func < funcs; func++) {
                u32 vd2 = pci_read32((u8)bus, slot, func, 0);
                if ((vd2 & 0xFFFF) == 0xFFFF) continue;

                u32 cr = pci_read32((u8)bus, slot, func, 0x08);
                u8  pif = (u8)((cr >>  8) & 0xFF);
                u8  sub = (u8)((cr >> 16) & 0xFF);
                u8  cls = (u8)((cr >> 24) & 0xFF);

                if (cls == PCI_CLASS_SERIAL && sub == PCI_CLASS_USB && pif == prog_if) {
                    u32 bar0 = pci_read32((u8)bus, slot, func, 0x10);
                    u32 type = (bar0 >> 1) & 0x3;
                    u64 base = (u64)(bar0 & ~0xFu);
                    if (type == 0x2) {
                        u32 bar_hi = pci_read32((u8)bus, slot, func, 0x14);
                        base |= ((u64)bar_hi << 32);
                    }
                    return base;
                }
            }
        }
    }
    return 0;
}

u64 pci_find_xhci(void) { return pci_find_usb(PCI_USB_XHCI); }

int pci_find_class(u8 cls, u8 sub, u8 prog_if, u8 *bus, u8 *slot, u8 *func) {
    for (u16 b = 0; b < 256; b++) {
        for (u8 s = 0; s < 32; s++) {
            u32 vd = pci_read32((u8)b, s, 0, 0);
            if ((vd & 0xFFFF) == 0xFFFF) continue;

            u32 ht_reg = pci_read32((u8)b, s, 0, 0x0C);
            u8  ht = (u8)((ht_reg >> 16) & 0xFF);
            u8  funcs = (ht & 0x80) ? 8 : 1;

            for (u8 f = 0; f < funcs; f++) {
                u32 vd2 = pci_read32((u8)b, s, f, 0);
                if ((vd2 & 0xFFFF) == 0xFFFF) continue;

                u32 cr = pci_read32((u8)b, s, f, 0x08);
                u8  pi = (u8)((cr >>  8) & 0xFF);
                u8  sb = (u8)((cr >> 16) & 0xFF);
                u8  cl = (u8)((cr >> 24) & 0xFF);
                if (cl == cls && sb == sub && pi == prog_if) {
                    if (bus)  *bus  = (u8)b;
                    if (slot) *slot = s;
                    if (func) *func = f;
                    return 0;
                }
            }
        }
    }
    return -1;
}

u64 pci_bar0(u8 bus, u8 slot, u8 func) {
    u32 bar0 = pci_read32(bus, slot, func, 0x10);
    u64 base = (u64)(bar0 & ~0xFu);
    if (((bar0 >> 1) & 0x3) == 0x2) {
        u32 hi = pci_read32(bus, slot, func, 0x14);
        base |= ((u64)hi << 32);
    }
    return base;
}

void pci_enable_device(u8 bus, u8 slot, u8 func) {
    u32 cmd = pci_read32(bus, slot, func, 0x04);
    cmd |= 0x6;                  
    pci_write32(bus, slot, func, 0x04, cmd);
}

u64 pci_find_nvme(void) {
    u8 b = 0, s = 0, f = 0;
    if (pci_find_class(0x01, 0x08, 0x02, &b, &s, &f) != 0) return 0;
    pci_enable_device(b, s, f);
    return pci_bar0(b, s, f);
}
