# QOS

not Hobby x86-64 OS "microXKE v0.2". BIOS -> VBE -> long mode -> IDT -> PCI -> xHCI ->
USB HID keyboard -> shell. Read-write FAT32 filesystem in kernel, VFS layer with an
in-memory RAMFS mounted at `/tmp`. No comments by design.

## Build

Requires: `fasm`, `gcc`, `binutils` (ld/objcopy), `python3`, `xxd`, `mtools`, `dosfstools`
(QEMU for `make run` / `make test`).

    make clean
    make                # -> QOS.IMG (MBR + FAT32 + KERNEL.BIN)
    make run            # QEMU + qemu-xhci + usb-kbd + usb-mouse, serial->serial.log
    make test           # headless QEMU smoke: clean boot + keyboard + no exception

Makefile is `Makefile`. No `-f`. (Linux GNU make.)

## Shell

`help`. Navigation: `cd [path]`, `pwd`. FAT32 read-write:
`mount fsinfo vfs ls [p] cat <f> stat <p> mkdir rmdir rm touch mv cp write <f> <t> append <f> <t>`.
Other: `clear echo color about lspci xhci kbd msc mem uptime sleep test hello diamond reboot`.
Hotkeys Ctrl+C / Ctrl+L. Keyboard: USB-HID + PS/2 + serial. History (8) Up/Down.

## Layout

BOOT/BIOS (STAGE0 MBR, STAGE1 FAT32 VBR, STAGE2 FAT32 loader, long mode, VBE, BOOT_INFO)
ARCH/X64 (IDT/ISR, IO) HAL (SERIAL VIDEO PIC PIT) DRIVERS (PCI xHCI xHCI_HID, PS2, ATA)
FS (FAT32 read-write, VFS, RAMFS) UI (console logger shell) LIB (string printf, 64-bit) KERNEL INCLUDE FONT
DRIVERS/BLOCK (ATA, USBMSC scaffold; USBMSC not in build) TOOLS (MKFAT32, smoke).

## Block / FS

FAT32 uses block `read/write`. ATA PIO primary (QEMU IDE) + `ata_write_sectors(0x30)` +
`ata_flush(0xE7)`. `fat32_set_block()` allows alternate backend: USB-MSC (Bulk-Only Transport)
in DRIVERS/BLOCK/USBMSC.C is wired into the kernel via `msc_init()` + `fat32_set_block()`.
Image built by TOOLS/MKFAT32.PY (mkfs.vfat + mcopy), partition LBA 2048, reserved 64, 2 FATs, KERNEL.BIN.

VFS mounts FAT32 at `/` and RAMFS at `/tmp`. All shell file commands go through
`vfs_*` (stat/list/read/write/mkdir/remove/touch/truncate/cp/move). RAMFS keeps up to
64 nodes in a 1 MiB pool at `0x600000`; contents are lost on reboot. `vfs` lists mounts.

`make run` / `make test` additionally attach `BUILD/USB.IMG` to QEMU as a USB mass-storage
device (`-device usb-storage`). Use the shell command `msc` to check USB-MSC readiness.

## Memory

Kernel @0x10000 (<=256 KB). identity map 4 GB. page tables @0x100000. stack 0x90000.
BOOT_INFO @0x2000. HID ring @0x200000. -mno-sse -mno-mmx. no SSE.

## Notes

Read-write FAT32 in kernel. `blk_flush` -> `ata_flush`. keyboard baseline stable;
`msc_init` disabled to not disturb keyboard event-ring. comments stripped (`strip.py`).

## Serial

COM1 115200 8N1. kprintf->serial; serial mirrors to console; `serial_poll` input.
