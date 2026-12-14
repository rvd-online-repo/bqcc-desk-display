#!/usr/bin/env bash
# dump_flash.sh: back up the HZ-B500's SPI NOR flash over USB (FEL mode) with xfel.
#
# Start this FIRST, then put the unit in FEL mode. It waits for the board,
# reads the whole flash twice and checks the two reads are identical.
#
# Usage: ./dump_flash.sh [output-dir]      (default: ./backup-<date>)
# Needs: xfel (on PATH, or at ~/src/xfel/xfel, or set XFEL=/path/to/xfel)

set -euo pipefail

XFEL="${XFEL:-}"
if [ -z "$XFEL" ]; then
  if command -v xfel >/dev/null 2>&1; then XFEL="$(command -v xfel)"
  elif [ -x "$HOME/src/xfel/xfel" ]; then XFEL="$HOME/src/xfel/xfel"
  else echo "xfel not found. Build it first (see GUIDE.md section 3)." >&2; exit 1
  fi
fi

OUT="${1:-backup-$(date +%Y%m%d-%H%M%S)}"
mkdir -p "$OUT"

echo "[1/4] Waiting for the board in FEL mode (USB ID 1f3a:efe8)..."
echo "      Now: FEL SD card in the unit's slot, then power it on."
echo "      (No card? Short flash pin 5 to pin 4 while powering on, release after ~1 s.)"
until "$XFEL" version >/dev/null 2>&1; do sleep 1; printf '.'; done
echo
"$XFEL" version | tee "$OUT/xfel-version.txt"

echo "[2/4] Detecting SPI NOR flash..."
"$XFEL" spinor 2>&1 | tee "$OUT/spinor-detect.txt"
SIZE="$(grep -oE '[0-9]+ bytes' "$OUT/spinor-detect.txt" | head -n1 | awk '{print $1}' || true)"
if [ -z "${SIZE:-}" ] || [ "$SIZE" -lt 1048576 ]; then
  echo "      Could not read the size from xfel; assuming 16 MiB (cFeon EN25QH128A)."
  SIZE=16777216
fi
echo "      Flash size: $SIZE bytes"

for i in 1 2; do
  echo "[3/4] Reading flash, pass $i of 2 (about a minute)..."
  "$XFEL" spinor read 0 "$SIZE" "$OUT/dump$i.bin"
done

echo "[4/4] Verifying..."
H1="$(shasum -a 256 "$OUT/dump1.bin" | awk '{print $1}')"
H2="$(shasum -a 256 "$OUT/dump2.bin" | awk '{print $1}')"
echo "$H1  dump1.bin" >  "$OUT/SHA256SUMS"
echo "$H2  dump2.bin" >> "$OUT/SHA256SUMS"

if [ "$H1" != "$H2" ]; then
  echo "MISMATCH: the two reads differ. Don't trust either; check the cable and run again." >&2
  exit 2
fi

# A blank or failed read is all 0xFF or all 0x00.
nonblank() { LC_ALL=C tr -d "$1" < "$OUT/dump1.bin" | head -c 1 | wc -c | tr -d ' '; }
if [ "$(nonblank '\377')" -eq 0 ]; then
  echo "WARNING: dump is all 0xFF. The read failed or the flash is empty." >&2; exit 3
fi
if [ "$(nonblank '\000')" -eq 0 ]; then
  echo "WARNING: dump is all 0x00. The read failed (pin still shorted?)." >&2; exit 3
fi

echo
echo "OK: two identical reads, sha256 $H1"
echo "Backup in: $OUT/dump1.bin. Copy it somewhere safe (cloud + second disk) now."
