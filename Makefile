FASM    = fasm
CC      = gcc
LD      = ld
OBJCOPY = objcopy
QEMU    = qemu-system-x86_64
PYTHON  = python3

INCLUDES = -IINCLUDE \
           -IARCH/X64 \
           -IHAL/SERIAL -IHAL/VIDEO -IHAL/PIC -IHAL/PIT \
           -IDRIVERS/PCI -IDRIVERS/HCI/XHCI -IDRIVERS/KBD -IDRIVERS/BLOCK -IFS \
           -IUI -IFONT -ILIB

CFLAGS = -x c -ffreestanding -fno-builtin -fno-pic -fno-stack-protector -mno-red-zone \
         -O2 -Wall -Wextra -mno-sse -mno-mmx $(INCLUDES)

C_SRCS = \
    KERNEL/KERNEL.C \
    KERNEL/ELF.C \
    ARCH/X64/IDT.C \
    HAL/SERIAL/SERIAL.C \
    HAL/VIDEO/VIDEO.C \
    HAL/PIC/PIC.C \
    HAL/PIT/PIT.C \
    DRIVERS/KBD/PS2.C \
    DRIVERS/BLOCK/ATA.C \
    DRIVERS/BLOCK/USBMSC.C \
    DRIVERS/BLOCK/NVME.C \
    DRIVERS/BLOCK/BLKDEV.C \
    FS/FAT32.C \
    FS/VFS.C \
    FS/RAMFS.C \
    DRIVERS/PCI/PCI.C \
    DRIVERS/PCI/PCI_IDS.C \
    DRIVERS/HCI/XHCI/XHCI.C \
    DRIVERS/HCI/XHCI/XHCI_RING.C \
    DRIVERS/HCI/XHCI/XHCI_HID.C \
    UI/LOGGER.C \
    UI/CONSOLE.C \
    UI/SHELL.C \
    FONT/PSF.C \
    LIB/STRING.C \
    LIB/PRINTF.C \
    BUILD/FONT_DATA.C

ASM_SRCS = ARCH/X64/ISR.ASM

C_OBJS   = $(C_SRCS:.C=.O)
ASM_OBJS = $(ASM_SRCS:.ASM=.O)
OBJS     = $(ASM_OBJS) $(C_OBJS)

all: QOS.IMG

# --- bootloader ---
BOOT/BIOS/STAGE0.BIN: BOOT/BIOS/STAGE0.ASM
	$(FASM) $< $@
	@test $$(stat -c%s $@) -le 446 || { echo "STAGE0 > 446 bytes"; exit 1; }

BOOT/BIOS/STAGE1.BIN: BOOT/BIOS/STAGE1.ASM
	$(FASM) $< $@
	@test $$(stat -c%s $@) -le 420 || { echo "STAGE1 > 420 bytes"; exit 1; }

BOOT/BIOS/STAGE2.BIN: BOOT/BIOS/STAGE2.ASM
	$(FASM) $< $@
	@test $$(stat -c%s $@) -le 32256 || { echo "STAGE2 > 32KB"; exit 1; }

# --- kernel ---
BUILD/FONT_DATA.C: FONT/FONT.PSF
	@mkdir -p BUILD
	xxd -i -n psf_font_data $< > $@

%.O: %.ASM
	$(FASM) $< $@

%.O: %.C
	$(CC) $(CFLAGS) -c $< -o $@

KERNEL/KERNEL.ELF: $(OBJS) LINKER.ld
	$(LD) -T LINKER.ld --no-warn-rwx-segments -o $@ $(OBJS)

KERNEL/KERNEL.BIN: KERNEL/KERNEL.ELF
	$(OBJCOPY) -O binary $< $@
	@test $$(stat -c%s $@) -le 262144 || { echo "KERNEL.BIN > 256 KB"; exit 1; }

# --- final image: MBR + FAT32 + KERNEL.BIN ---
QOS.IMG: BOOT/BIOS/STAGE0.BIN BOOT/BIOS/STAGE1.BIN BOOT/BIOS/STAGE2.BIN \
         KERNEL/KERNEL.BIN TOOLS/MKFAT32.PY
	$(PYTHON) TOOLS/MKFAT32.PY \
	    --stage0 BOOT/BIOS/STAGE0.BIN \
	    --stage1 BOOT/BIOS/STAGE1.BIN \
	    --stage2 BOOT/BIOS/STAGE2.BIN \
	    --kernel KERNEL/KERNEL.BIN \
	    -o $@

# --- sample freestanding ELF64 program ---
samples/HELLO.ELF: samples/HELLO.C
	$(CC) -x c -nostdlib -nostartfiles -static -fno-pic -ffreestanding \
	      -fno-stack-protector -mno-red-zone -mno-sse -mno-mmx \
	      -Ttext=0x400000 -Wl,-e,_start -o $@ $<

# --- test usb image (FAT32, passed to QEMU as usb-storage) ---
BUILD/USB.IMG: samples/HELLO.ELF
	@mkdir -p BUILD
	@dd if=/dev/zero of=$@ bs=1M count=16 2>/dev/null
	@mkfs.vfat -F 32 -n QOSUSB $@ >/dev/null 2>&1
	@echo "hello from usb-msc" > /tmp/qos_usb_test.txt
	@mcopy -i $@ /tmp/qos_usb_test.txt ::TEST.TXT
	@mcopy -i $@ samples/HELLO.ELF ::HELLO.ELF
	@echo "usb image: $@"

# --- run ---
run: QOS.IMG BUILD/USB.IMG
	$(QEMU) -drive format=raw,file=QOS.IMG -m 256M -vga std \
	    -device qemu-xhci -device usb-kbd -device usb-mouse \
	    -device usb-storage,drive=usbdrive \
	    -drive file=BUILD/USB.IMG,format=raw,if=none,id=usbdrive \
	    -boot order=c \
	    -serial file:serial.log

# --- test ---
test: QOS.IMG BUILD/USB.IMG
	@sh TOOLS/SMOKE.SH

# --- clean ---
clean:
	rm -f BOOT/BIOS/*.BIN KERNEL/*.ELF KERNEL/*.BIN \
	      BUILD/*.C BUILD/USB.IMG samples/HELLO.ELF QOS.IMG QOS.PID serial.log
	@find . -name '*.O' -delete

.PHONY: all run clean test