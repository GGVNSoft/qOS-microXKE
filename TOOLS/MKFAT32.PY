#!/usr/bin/env python3
"""
MKFAT32.PY — собирает QOS.IMG (USB/HDD образ с MBR + FAT32 + файлами).

Структура образа:
  LBA 0:        MBR (STAGE0 + partition table)
  LBA 1..2047:  свободно (обычно)
  LBA 2048:     VBR (BPB + STAGE1)
  LBA 2049..:   Reserved (STAGE2, до 63 секторов)
  Дальше:       FAT32 — здесь KERNEL.BIN как файл

Требует: mtools (mcopy, mdir, mkfs.vfat).
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

PART_START_LBA  = 2048
DISK_SIZE_MB    = 256
RESERVED_SEC    = 64        # первые 64 сектора партиции под STAGE2


def run(cmd, **kw):
    print('$', ' '.join(cmd))
    r = subprocess.run(cmd, **kw)
    if r.returncode != 0:
        print(f'command failed: {" ".join(cmd)}', file=sys.stderr)
        sys.exit(1)


def patch_bpb_preserve(part_img, stage1_path):
    """Перезаписывает код в boot sector, сохраняя BPB (offset 0-89) и 0xAA55."""
    with open(part_img, 'r+b') as f:
        f.seek(0)
        sector = bytearray(f.read(512))
        with open(stage1_path, 'rb') as s:
            code = s.read()
        if len(code) > 420:  # 90..509 = 420 байт
            print(f'STAGE1 too big: {len(code)} > 420', file=sys.stderr)
            sys.exit(1)

        # BPB (0..89) остаётся как есть
        new_sector = bytearray(512)
        new_sector[0:90] = sector[0:90]
        # BPB_HiddenSectors (offset 28, 4 bytes) = PART_START_LBA
        # это единственный способ, которым VBR узнает, где он на диске
        new_sector[28:32] = PART_START_LBA.to_bytes(4, 'little')
        new_sector[90:90+len(code)] = code
        new_sector[510] = 0x55
        new_sector[511] = 0xAA
        f.seek(0)
        f.write(new_sector)


def patch_mbr(mbr_img, stage0_path):
    """Собирает MBR: STAGE0 код (446) + partition table + 0xAA55."""
    with open(stage0_path, 'rb') as s:
        code = s.read()
    if len(code) > 446:
        print(f'STAGE0 too big: {len(code)} > 446', file=sys.stderr)
        sys.exit(1)

    sector = bytearray(512)
    sector[0:len(code)] = code

    # Partition entry 1 — bootable FAT32 LBA
    off = 446
    part = bytearray(16)
    part[0] = 0x80                     # bootable
    part[1:4] = b'\xFE\xFF\xFF'        # CHS start (ignore)
    part[4]   = 0x0C                   # type: FAT32 LBA
    part[5:8] = b'\xFE\xFF\xFF'        # CHS end (ignore)
    part[8:12]  = PART_START_LBA.to_bytes(4, 'little')
    part[12:16] = (DISK_SIZE_MB*2048 - PART_START_LBA).to_bytes(4, 'little')

    sector[off:off+16] = part
    sector[510] = 0x55
    sector[511] = 0xAA

    with open(mbr_img, 'wb') as f:
        f.write(sector)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--stage0', required=True, help='STAGE0.BIN (MBR code, <=446)')
    ap.add_argument('--stage1', required=True, help='STAGE1.BIN (VBR code, <=420)')
    ap.add_argument('--stage2', required=True, help='STAGE2.BIN (reserved)')
    ap.add_argument('--kernel', required=True, help='KERNEL.BIN')
    ap.add_argument('-o', '--output', required=True, help='QOS.IMG')
    ap.add_argument('--label', default='QOS')
    args = ap.parse_args()

    if not shutil.which('mkfs.vfat'):
        print('mkfs.vfat not found (install dosfstools)', file=sys.stderr)
        sys.exit(1)
    if not shutil.which('mcopy'):
        print('mcopy not found (install mtools)', file=sys.stderr)
        sys.exit(1)

    # 1) создать пустой образ раздела
    part_img = tempfile.mktemp(suffix='.img')
    with open(part_img, 'wb') as f:
        f.truncate(DISK_SIZE_MB * 1024 * 1024)

    # 2) mkfs.vfat -F 32 -R RESERVED_SEC -n LABEL
    run(['mkfs.vfat', '-F', '32', '-S', '512', '-n', args.label,
         '-R', str(RESERVED_SEC), part_img])

    # 3) подменить код в VBR
    patch_bpb_preserve(part_img, args.stage1)

    # 4) записать STAGE2 в reserved sectors (LBA 1 относительно партиции)
    with open(args.stage2, 'rb') as f:
        stage2 = f.read()
    STAGE2_START_SEC = 8
    max_stage2 = (RESERVED_SEC - STAGE2_START_SEC) * 512
    if len(stage2) > max_stage2:
        print(f'STAGE2 too big: {len(stage2)} > {max_stage2}', file=sys.stderr)
        sys.exit(1)
    with open(part_img, 'r+b') as f:
        f.seek(STAGE2_START_SEC * 512)  # LBA 8
        f.write(stage2)

    # 5) скопировать KERNEL.BIN в FAT32
    run(['mcopy', '-i', part_img, args.kernel, '::KERNEL.BIN'])

    # 6) MBR
    mbr_img = tempfile.mktemp(suffix='.mbr')
    patch_mbr(mbr_img, args.stage0)

    # 7) склеить: MBR + zeros + part_img
    with open(args.output, 'wb') as out:
        with open(mbr_img, 'rb') as f:
            out.write(f.read())
        out.seek(PART_START_LBA * 512)
        with open(part_img, 'rb') as f:
            shutil.copyfileobj(f, out)

    os.unlink(part_img)
    os.unlink(mbr_img)

    size = os.path.getsize(args.output)
    print(f'wrote {args.output} ({size} bytes, {size // 1024 // 1024} MiB)')


if __name__ == '__main__':
    main()
