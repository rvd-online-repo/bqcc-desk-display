#!/usr/bin/env bash
# write_fel_sd.sh: put gamadril's sd_fel_switcher on a microSD card (macOS).
#
# The 16 KiB image goes at byte offset 8 KiB (sector 16), where the F133 boot
# ROM looks for an SD bootloader. With the card in the unit, power-on drops the
# SoC straight into FEL (USB 1f3a:efe8) instead of booting the flash.
#
# Usage: ./write_fel_sd.sh                 list external disks
#        ./write_fel_sd.sh disk4           write to /dev/disk4 (asks to confirm)

set -euo pipefail

BIN="${BIN:-$HOME/src/d1s-melis-tools/sd_fel_switcher/sd_fel_switcher.bin}"
[ -f "$BIN" ] || { echo "Image not found: $BIN" >&2; exit 1; }

if [ $# -eq 0 ]; then
  echo "Candidate disks (insert the microSD first). The MacBook's built-in SD slot"
  echo "shows up as 'internal' with Protocol: Secure Digital:"
  echo
  for d in $(diskutil list physical | awk '/^\/dev\/disk/{print $1}'); do
    i="$(diskutil info "$d")"
    proto="$(echo "$i" | awk -F': *' '/^ *Protocol:/{print $2; exit}')"
    loc="$(echo "$i" | awk -F': *' '/^ *Device Location:/{print $2; exit}')"
    size="$(echo "$i" | awk -F': *' '/^ *Disk Size:/{split($2,a," \\(");print a[1]; exit}')"
    name="$(echo "$i" | awk -F': *' '/^ *Device \/ Media Name:/{print $2; exit}')"
    if [ "$loc" = "External" ] || [ "$proto" = "Secure Digital" ]; then
      printf '  %-12s %-10s %-16s %s\n' "${d#/dev/}" "$size" "$proto" "$name"
    fi
  done
  echo
  echo "Then run: $0 diskN   (the identifier of the SD card)"
  exit 0
fi

DISK="${1#/dev/}"
case "$DISK" in disk[0-9]*) ;; *) echo "Expected something like disk4, got '$1'" >&2; exit 1;; esac
DISK="${DISK%%s[0-9]*}"   # disk4s1 → disk4

INFO="$(diskutil info "$DISK")" || { echo "No such disk: $DISK" >&2; exit 1; }
field() { echo "$INFO" | awk -F': *' -v k="$1" '$1 ~ "^ *"k"$" {print $2; exit}'; }

LOCATION="$(field 'Device Location')"
INTERNAL="$(field 'Internal')"
PROTOCOL="$(field 'Protocol')"
MEDIA="$(field 'Device / Media Name')"
SIZE="$(field 'Disk Size')"
SCHEME="$(field 'Content \(IOContent\)')"

if [ "$LOCATION" = "Internal" ] && [ "$PROTOCOL" != "Secure Digital" ]; then
  echo "REFUSING: $DISK is an internal disk ($MEDIA)." >&2; exit 1
fi
if [ "$INTERNAL" = "Yes" ] && [ "$PROTOCOL" != "Secure Digital" ]; then
  echo "REFUSING: $DISK is an internal disk ($MEDIA)." >&2; exit 1
fi

echo "Target : /dev/$DISK"
echo "Name   : $MEDIA"
echo "Size   : $SIZE"
echo "Bus    : $PROTOCOL ($LOCATION)"
echo "Table  : $SCHEME"
if echo "$SCHEME" | grep -qi 'GUID'; then
  echo
  echo "Note: this card uses a GUID partition table. The image overlaps the GPT"
  echo "entries, so the card's partitions will look broken afterwards. That's"
  echo "harmless for this purpose; reformat the card later to reuse it."
fi
echo
echo "This writes $(wc -c < "$BIN" | tr -d ' ') bytes at offset 8 KiB. The rest of the card is untouched."
printf 'Type YES to write to /dev/%s: ' "$DISK"
read -r ans
case "$ans" in [Yy][Ee][Ss]) ;; *) echo "Aborted."; exit 1;; esac

diskutil unmountDisk "/dev/$DISK"
sudo dd if="$BIN" of="/dev/r$DISK" bs=1024 seek=8 conv=notrunc
sync

echo "Verifying..."
N=$(( $(wc -c < "$BIN") / 1024 ))
if sudo dd if="/dev/r$DISK" bs=1024 skip=8 count="$N" 2>/dev/null | cmp -s - "$BIN"; then
  echo "OK: image on card matches."
else
  echo "VERIFY FAILED: card contents differ from the image." >&2; exit 2
fi

diskutil eject "/dev/$DISK"
echo "Done. Card ejected; put it in the unit's microSD slot."
