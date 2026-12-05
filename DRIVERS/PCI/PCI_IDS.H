#pragma once
#include "TYPES.H"

typedef struct {
    u16 id;
    const char *name;
} PCI_ID_ENTRY;

typedef struct {
    u16 vendor;
    u16 device;
    const char *name;
} PCI_DEV_ENTRY;

const char *pci_vendor_name(u16 vendor);
const char *pci_device_name(u16 vendor, u16 device);
const char *pci_usb_name(u8 prog_if);
