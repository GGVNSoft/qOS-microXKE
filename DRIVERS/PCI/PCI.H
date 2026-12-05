#pragma once
#include "TYPES.H"

#define PCI_CONFIG_ADDR  0xCF8
#define PCI_CONFIG_DATA  0xCFC


#define PCI_CLASS_STORAGE   0x01
#define PCI_CLASS_NETWORK   0x02
#define PCI_CLASS_DISPLAY   0x03
#define PCI_CLASS_MULTIMEDIA 0x04
#define PCI_CLASS_BRIDGE    0x06
#define PCI_CLASS_SERIAL    0x0C
#define PCI_CLASS_USB       0x03


#define PCI_USB_UHCI  0x00
#define PCI_USB_OHCI  0x10
#define PCI_USB_EHCI  0x20
#define PCI_USB_XHCI  0x30

u32  pci_read32(u8 bus, u8 slot, u8 func, u8 offset);
void pci_write32(u8 bus, u8 slot, u8 func, u8 offset, u32 val);

void pci_scan(void);


u64  pci_find_usb(u8 prog_if);
u64  pci_find_xhci(void);

 

int  pci_find_class(u8 cls, u8 sub, u8 prog_if, u8 *bus, u8 *slot, u8 *func);
 
u64  pci_bar0(u8 bus, u8 slot, u8 func);
 
void pci_enable_device(u8 bus, u8 slot, u8 func);
 
u64  pci_find_nvme(void);
