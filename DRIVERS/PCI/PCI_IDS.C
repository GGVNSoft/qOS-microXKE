#include "PCI_IDS.H"
#include "PCI.H"

 
static const PCI_ID_ENTRY pci_vendors[] = {
    { 0x0000, "Unknown" },
    { 0x8086, "Intel Corporation" },
    { 0x1234, "Bochs/QEMU" },
    { 0x1B36, "Red Hat, Inc." },
    { 0x1AF4, "Red Hat, Inc. (virtio)" },
    { 0x10EC, "Realtek" },
    { 0x10DE, "NVIDIA" },
    { 0x1002, "AMD/ATI" },
    { 0x1013, "Cirrus Logic" },
    { 0x5333, "S3 Graphics" },
    { 0x80EE, "VirtualBox" },
    { 0x15AD, "VMware" },
    { 0x0E11, "Compaq" },
    { 0x1022, "AMD" },
    { 0x1106, "VIA" },
    { 0x1039, "SiS" },
    { 0x14E4, "Broadcom" },
    { 0x1969, "Atheros" },
    { 0x10DF, "Emulex" },
    { 0x8086, "Intel" },           
};

 
static const PCI_DEV_ENTRY pci_devices[] = {
     
    { 0x8086, 0x1237, "440FX - 82441FX PMC [Natoma]" },
    { 0x8086, 0x7000, "82371SB PIIX3 ISA [Natoma/Triton II]" },
    { 0x8086, 0x7010, "82371SB PIIX3 IDE [Natoma/Triton II]" },
    { 0x8086, 0x7110, "82371AB/EB/MB PIIX4 ISA" },
    { 0x8086, 0x7111, "82371AB/EB/MB PIIX4 IDE" },
    { 0x8086, 0x7113, "82371AB/EB/MB PIIX4 ACPI" },
    { 0x8086, 0x100E, "82540EM Gigabit Ethernet Controller" },
    { 0x8086, 0x10D3, "82574L Gigabit Network Connection" },
    { 0x8086, 0x153A, "Ethernet Connection I217-LM" },
    { 0x8086, 0x2415, "82801AA AC'97 Audio Controller" },

     
    { 0x1234, 0x1111, "QEMU Virtual Video Controller" },
    { 0x1B36, 0x000D, "QEMU XHCI Host Controller" },
    { 0x1B36, 0x000C, "QEMU PCIe Root Port" },
    { 0x1B36, 0x000E, "QEMU PCIe-to-PCI Bridge" },

     
    { 0x1AF4, 0x1000, "Virtio network device" },
    { 0x1AF4, 0x1001, "Virtio block device" },
    { 0x1AF4, 0x1002, "Virtio memory balloon" },
    { 0x1AF4, 0x1003, "Virtio console" },
    { 0x1AF4, 0x1004, "Virtio SCSI" },
    { 0x1AF4, 0x1005, "Virtio entropy" },
    { 0x1AF4, 0x1009, "Virtio filesystem" },
    { 0x1AF4, 0x1041, "Virtio 1.0 network device" },
    { 0x1AF4, 0x1042, "Virtio 1.0 block device" },
    { 0x1AF4, 0x1043, "Virtio 1.0 console" },
    { 0x1AF4, 0x1044, "Virtio 1.0 SCSI" },
    { 0x1AF4, 0x1045, "Virtio 1.0 entropy" },
    { 0x1AF4, 0x1049, "Virtio 1.0 filesystem" },

     
    { 0x80EE, 0xBEEF, "VirtualBox Graphics Adapter" },
    { 0x15AD, 0x0405, "VMware SVGA II Adapter" },
    { 0x15AD, 0x0779, "VMware USB 2.0 Controller" },

     
    { 0x1013, 0x00B8, "CL-GD5446" },
    { 0x5333, 0x8811, "S3 86C764/765 [Trio32/64/64V+]" },
    { 0x10DE, 0x0000, "NVIDIA (specific model unknown)" },
    { 0x1002, 0x0000, "AMD/ATI (specific model unknown)" },
};

static const u32 vendors_count = sizeof(pci_vendors) / sizeof(pci_vendors[0]);
static const u32 devices_count = sizeof(pci_devices) / sizeof(pci_devices[0]);

 
const char *pci_vendor_name(u16 vendor) {
    for (u32 i = 0; i < vendors_count; i++)
        if (pci_vendors[i].id == vendor) return pci_vendors[i].name;
    return "Unknown vendor";
}

const char *pci_device_name(u16 vendor, u16 device) {
    for (u32 i = 0; i < devices_count; i++)
        if (pci_devices[i].vendor == vendor && pci_devices[i].device == device)
            return pci_devices[i].name;
    return "Unknown device";
}

const char *pci_usb_name(u8 prog_if) {
    switch (prog_if) {
        case PCI_USB_UHCI: return "UHCI (USB 1.0)";
        case PCI_USB_OHCI: return "OHCI (USB 1.1)";
        case PCI_USB_EHCI: return "EHCI (USB 2.0)";
        case PCI_USB_XHCI: return "xHCI (USB 3.0)";
        case 0x80:         return "USB (no specific)";
        case 0xFE:         return "USB device";
        default:           return "USB (unknown)";
    }
}