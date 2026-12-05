#!/bin/sh
set -e
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
IMG=${IMG:-$ROOT/QOS.IMG}
USB_IMG=${USB_IMG:-$ROOT/BUILD/USB.IMG}
TMP=${TMPDIR:-/tmp}/qos_smoke.$$.IMG
UTMP=${TMPDIR:-/tmp}/qos_smoke.$$.USB.IMG
SER=${TMPDIR:-/tmp}/qos_smoke.$$.log
SOCK=${TMPDIR:-/tmp}/qos_smoke.$$.sock
cleanup() { kill "$QPID" 2>/dev/null || true; wait "$QPID" 2>/dev/null || true; }
trap 'cleanup; rm -f "$TMP" "$UTMP" "$SER" "$SOCK"' EXIT
cp "$IMG" "$TMP"
cp "$USB_IMG" "$UTMP"
command -v qemu-system-x86_64 >/dev/null 2>&1 || { echo 'smoke: qemu not found' >&2; exit 2; }
qemu-system-x86_64 -drive format=raw,file="$TMP" -m 256M -vga std -device qemu-xhci -device usb-kbd \
    -device usb-storage,drive=usbdrive -drive file="$UTMP",format=raw,if=none,id=usbdrive \
    -boot order=c -serial file:"$SER" -display none -no-reboot -qmp unix:"$SOCK",server,nowait &
QPID=$!
i=0; while [ ! -S "$SOCK" ]; do i=$((i+1)); [ $i -gt 100 ] && { echo 'smoke: qmp timeout' >&2; exit 1; }; sleep 0.1; done
i=0; while ! grep -aq 'xHCI HID ready' "$SER" 2>/dev/null; do i=$((i+1)); [ $i -gt 150 ] && break; sleep 0.1; done
python3 "$ROOT/TOOLS/qmp_keys.py" "$SOCK" || true
sleep 1
if grep -aq 'EXCEPTION' "$SER" || grep -aq 'microXKE: halted' "$SER"; then echo 'smoke FAIL: exception' >&2; cat "$SER" >&2; exit 1; fi
if ! grep -aq 'xHCI HID ready' "$SER"; then echo 'smoke FAIL: keyboard not ready' >&2; cat "$SER" >&2; exit 1; fi
echo 'smoke OK: clean boot + keyboard + no exception'
