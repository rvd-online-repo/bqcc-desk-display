#!/usr/bin/env bash
# flash_rootfs.sh: write only the ROOTFS partition of a repacked image to the
# HZ-B500 over FEL, leaving boot0, bootA (kernel) and UDISK (settings) untouched.
#
# Usage:
#   ./flash_rootfs.sh carplay-only.bin     flash the stripped ROOTFS
#   ./flash_rootfs.sh --restore            put the original ROOTFS back from the backup
#
# Start it first, then power the unit with the FEL SD card inserted.

set -euo pipefail

BACKUP="${BACKUP:-backup-20261201-195659/dump1.bin}"
OFFSET=1589248          # 0x184000, ROOTFS start (from the GPT of this dump)
END=16203776            # 0xF74000, UDISK start
LEN=$((END - OFFSET))   # 14614528 bytes

XFEL="${XFEL:-}"
if [ -z "$XFEL" ]; then
  if command -v xfel >/dev/null 2>&1; then XFEL="$(command -v xfel)"
  elif [ -x "$HOME/src/xfel/xfel" ]; then XFEL="$HOME/src/xfel/xfel"
  else echo "xfel not found" >&2; exit 1; fi
fi

[ $# -eq 1 ] || { echo "usage: $0 <image.bin> | --restore" >&2; exit 1; }
[ -f "$BACKUP" ] || { echo "Backup not found: $BACKUP" >&2; exit 1; }

WORK="flash-$(date +%Y%m%d-%H%M%S)"
mkdir -p "$WORK"

slice() { dd if="$1" of="$2" bs=4096 skip=$((OFFSET / 4096)) count=$((LEN / 4096)) 2>/dev/null; }
sha() { shasum -a 256 "$1" | awk '{print $1}'; }

slice "$BACKUP" "$WORK/rootfs-original.bin"
if [ "$1" = "--restore" ]; then
  cp "$WORK/rootfs-original.bin" "$WORK/rootfs-new.bin"
  MODE=restore
else
  [ "$(wc -c < "$1" | tr -d ' ')" = "16777216" ] || { echo "$1 is not a 16 MiB image" >&2; exit 1; }
  slice "$1" "$WORK/rootfs-new.bin"
  MODE=flash
  if cmp -s "$WORK/rootfs-new.bin" "$WORK/rootfs-original.bin"; then
    echo "New ROOTFS is identical to the original; nothing to do."; exit 0
  fi
fi
echo "Mode: $MODE   ROOTFS @0x$(printf %X $OFFSET), $LEN bytes"
echo "  new ROOTFS sha256: $(sha "$WORK/rootfs-new.bin")"

echo "[1/4] Waiting for the board in FEL mode..."
until "$XFEL" version >/dev/null 2>&1; do sleep 1; printf '.'; done; echo
"$XFEL" version
"$XFEL" spinor | tee "$WORK/spinor.txt"
grep -q '16777216 bytes' "$WORK/spinor.txt" || { echo "Unexpected flash size; stopping." >&2; exit 1; }

echo "[2/4] Reading current ROOTFS to check the device state..."
"$XFEL" spinor read "$OFFSET" "$LEN" "$WORK/rootfs-before.bin"
if cmp -s "$WORK/rootfs-before.bin" "$WORK/rootfs-new.bin"; then
  echo "Device already has this ROOTFS; nothing to write."; exit 0
fi
if [ "$MODE" = flash ] && ! cmp -s "$WORK/rootfs-before.bin" "$WORK/rootfs-original.bin"; then
  echo "Device ROOTFS does not match the backup (sha $(sha "$WORK/rootfs-before.bin"))." >&2
  echo "Refusing to flash. Saved what's there to $WORK/rootfs-before.bin." >&2
  exit 1
fi

echo "[3/4] Writing ROOTFS (erase + program, a few minutes)..."
"$XFEL" spinor write "$OFFSET" "$WORK/rootfs-new.bin"

echo "[4/4] Reading back and verifying..."
"$XFEL" spinor read "$OFFSET" "$LEN" "$WORK/rootfs-after.bin"
if cmp -s "$WORK/rootfs-after.bin" "$WORK/rootfs-new.bin"; then
  echo
  echo "OK: ROOTFS written and verified. Power off, remove the SD card, power on."
else
  echo "VERIFY FAILED. Don't power-cycle yet; run: $0 --restore" >&2
  exit 2
fi
