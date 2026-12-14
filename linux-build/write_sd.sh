#!/bin/bash
# Write the Tina Linux SD image to a microSD card in the Mac's SD reader, verify it, eject.
#   ./write_sd.sh disk5            (ERASES the whole card)
# Refuses anything that is not a Secure Digital disk, so it can't hit the Mac's SSD or USB drives.
set -euo pipefail
cd "$(dirname "$0")"
IMG=out/tina_d1s-hz-b500_sd_uart3.img   # console on UART3 = the BQCC "TX" pad
DISK="${1:?usage: $0 diskN}"; DISK="${DISK#/dev/}"
[ -f "$IMG" ] || { echo "Missing $IMG: run ./run.sh first." >&2; exit 1; }
INFO="$(diskutil info "$DISK")" || { echo "No such disk: $DISK" >&2; exit 1; }
grep -qE 'Protocol: *Secure Digital' <<<"$INFO" || { echo "$DISK is not an SD card, refusing." >&2; exit 1; }
SIZE=$(stat -f %z "$IMG")
DISKSIZE=$(awk -F'[(]' '/Disk Size/{split($2,a," "); print a[1]}' <<<"$INFO")
[ "$DISKSIZE" -ge "$SIZE" ] || { echo "Card too small." >&2; exit 1; }
echo "Writing $IMG ($SIZE bytes) to /dev/$DISK:"
grep -E 'Media Name|Disk Size' <<<"$INFO"
WANT=$(shasum -a 256 "$IMG" | cut -d' ' -f1)
diskutil unmountDisk "/dev/$DISK"
sudo dd if="$IMG" of="/dev/r$DISK" bs=1m
sync
echo "Verifying..."
diskutil unmountDisk "/dev/$DISK" >/dev/null 2>&1 || true
GOT=$(sudo dd if="/dev/r$DISK" bs=1m count=$(( (SIZE + 1048575) / 1048576 )) 2>/dev/null | head -c "$SIZE" | shasum -a 256 | cut -d' ' -f1)
if [ "$GOT" = "$WANT" ]; then echo "VERIFY OK ($WANT)"; else echo "VERIFY FAILED: $GOT != $WANT" >&2; exit 1; fi
diskutil list "$DISK" | tail -n +3
diskutil eject "/dev/$DISK"
echo "DONE: card can be removed."
