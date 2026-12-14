#!/usr/bin/env bash
# analyze_dump.sh — triage a car-screen flash dump, hunting for the stock
# CarPlay stack and what it needs from the system.
#
# Usage:  ./analyze_dump.sh dump.bin          (raw flash image; extracted with binwalk)
#         ./analyze_dump.sh path/to/rootfs/   (already-extracted filesystem)
#
# Output: <input>.analysis/REPORT.md  (+ extract/ with the unpacked files)
#
# Needs: binwalk (brew install binwalk), file, strings. Optional: readelf
# (brew install binutils) — falls back to macOS objdump.
# Written for macOS's bash 3.2, so no associative arrays or mapfile.

set -u

IN="${1:-}"
if [ -z "$IN" ] || [ ! -e "$IN" ]; then
  echo "usage: $0 <dump.bin | extracted-dir>" >&2
  exit 1
fi

IN="${IN%/}"
OUT="${IN}.analysis"
REPORT="$OUT/REPORT.md"
mkdir -p "$OUT"

# Names that CarPlay / phone-link stacks on these units commonly use.
CAND_RE='carplay|airplay|iap2|iap|mfi|zlink|autokit|carlink|cplay|cpaa|phonelink|phone_link|easyconn|ppcar|mirror|aauto|androidauto|android_auto|aoa|cast|wlink|boxlink|hicar'
# Device nodes / kernel interfaces worth knowing about.
DEV_RE='/dev/(fb[0-9]|dri|disp|cedar_dev|g2d|ion|dma_heap|i2c-[0-9]+|snd|dsp|input/event[0-9]*|video[0-9]+|ttyS[0-9]+|ttyGS[0-9]*|hidg[0-9]|uhid|rfkill|mtd[0-9a-z]*|watchdog|spidev[0-9.]*)'
# Protocol / feature hints inside binaries.
HINT_RE='iAP2|CarPlay|AirPlay|MFi|MFI|Apple Inc|lightning|wifi_direct|p2p|hostapd|wpa_supplicant|bluez|bluetoothd|bt_manager|a2dp|hfp|h264|H264|avc1|ALSA|tinyalsa|pcm|amixer|1600|600x|framebuffer|lvgl|minigui|qt5|Qt5|SDL|directfb'

say() { printf '%s\n' "$*" >> "$REPORT"; }
code_start() { say '```'; }
code_end() { say '```'; say ''; }

READELF=""
for c in readelf greadelf llvm-readelf /opt/homebrew/opt/binutils/bin/readelf /usr/local/opt/binutils/bin/readelf; do
  if command -v "$c" >/dev/null 2>&1; then READELF="$c"; break; fi
done

needed_libs() {
  if [ -n "$READELF" ]; then
    "$READELF" -d "$1" 2>/dev/null | sed -n 's/.*(NEEDED).*\[\(.*\)\].*/\1/p'
  else
    objdump -p "$1" 2>/dev/null | awk '$1=="NEEDED"{print $2}'
  fi
}

: > "$REPORT"
say "# Flash dump analysis"
say ""
say "- Input: \`$IN\`"
say "- Generated: $(date '+%Y-%m-%d %H:%M')"
say ""

# ---------------------------------------------------------------- extraction
if [ -f "$IN" ]; then
  say "- Size: $(wc -c < "$IN" | tr -d ' ') bytes"
  say "- SHA-256: \`$(shasum -a 256 "$IN" | awk '{print $1}')\`"
  say ""

  if ! command -v binwalk >/dev/null 2>&1; then
    echo "binwalk not found — install with: brew install binwalk" >&2
    exit 1
  fi

  echo "[*] Signature scan..."
  say "## 1. Signature scan (binwalk)"
  code_start
  binwalk "$IN" 2>&1 | head -n 80 >> "$REPORT"
  code_end

  echo "[*] Extracting (this can take a minute)..."
  rm -rf "$OUT/extract"
  binwalk -M -e -C "$OUT/extract" "$IN" > "$OUT/binwalk-extract.log" 2>&1
  ROOT="$OUT/extract"

  echo "[*] OS hints from raw image..."
  say "## 2. OS hints from the raw image"
  code_start
  strings -a "$IN" > "$OUT/raw-strings.txt" 2>/dev/null
  {
    echo "Linux version : $(grep -m1 -E 'Linux version [0-9]' "$OUT/raw-strings.txt")"
    echo "U-Boot        : $(grep -m1 -E 'U-Boot [0-9]{4}' "$OUT/raw-strings.txt")"
    echo "OpenSBI       : $(grep -m1 -i 'opensbi' "$OUT/raw-strings.txt")"
    echo "Tina/OpenWrt  : $(grep -m1 -iE 'tina|openwrt' "$OUT/raw-strings.txt")"
    echo "Buildroot     : $(grep -m1 -i 'buildroot' "$OUT/raw-strings.txt")"
    echo "Melis RTOS hits: $(grep -ciE 'melis|epos|elibs' "$OUT/raw-strings.txt")"
    echo "sunxi/Allwinner hits: $(grep -ciE 'sunxi|allwinner|sun8i|sun20i' "$OUT/raw-strings.txt")"
    echo "SigmaStar hits: $(grep -ciE 'sigmastar|mstar|ssd20' "$OUT/raw-strings.txt")"
    echo "CarPlay/iAP2 hits: $(grep -ciE 'carplay|iap2' "$OUT/raw-strings.txt")"
  } >> "$REPORT"
  code_end
else
  ROOT="$IN"
  say "_Input is a directory; skipping extraction._"
  say ""
fi

# ---------------------------------------------------------------- filesystems
echo "[*] Looking for root filesystems..."
say "## 3. Root filesystems found"
ROOTS_FILE="$OUT/roots.txt"
find "$ROOT" -type d -name etc 2>/dev/null | while read -r etc; do
  r="$(dirname "$etc")"
  if [ -d "$r/bin" ] || [ -d "$r/lib" ] || [ -d "$r/usr" ]; then echo "$r"; fi
done | sort -u > "$ROOTS_FILE"

if [ ! -s "$ROOTS_FILE" ]; then
  say ""
  say "**No Linux root filesystem found.** Either extraction failed (check"
  say "\`binwalk-extract.log\`; try \`unblob\` in Docker) or this is not Linux."
  say "A high Melis count in section 2 means Melis RTOS."
  say ""
else
  while read -r r; do
    rel="/${r#$ROOT}"; rel="${rel#//}"
    say ""
    say "### \`$rel\`"
    libc="$(ls "$r"/lib 2>/dev/null | grep -E '^ld-(musl|uClibc|linux)' | tr '\n' ' ')"
    say "- Dynamic loader / libc: ${libc:-unknown}"
    [ -f "$r/etc/openwrt_release" ] && say "- openwrt_release: $(tr '\n' ' ' < "$r/etc/openwrt_release")"
    [ -f "$r/etc/os-release" ] && say "- os-release: $(grep -m1 PRETTY_NAME "$r/etc/os-release")"
    say "- Busybox: $( [ -e "$r/bin/busybox" ] && echo yes || echo no )"
    say ""
    say "Startup files:"
    code_start
    for f in etc/inittab etc/init.d/rcS etc/rc.local etc/profile; do
      if [ -f "$r/$f" ]; then
        echo "=== $f" >> "$REPORT"
        grep -vE '^\s*(#|$)' "$r/$f" | head -n 40 >> "$REPORT"
      fi
    done
    if [ -d "$r/etc/init.d" ]; then
      echo "=== etc/init.d/:" >> "$REPORT"
      ls "$r/etc/init.d" | tr '\n' ' ' >> "$REPORT"
      echo >> "$REPORT"
    fi
    code_end
  done < "$ROOTS_FILE"
fi

# ---------------------------------------------------------------- ELF inventory
echo "[*] Indexing ELF files..."
ELFS="$OUT/elf-files.txt"
find "$ROOT" -type f -size +1k 2>/dev/null | while read -r f; do
  case "$(file -b "$f" 2>/dev/null)" in ELF*) echo "$f";; esac
done > "$ELFS"
say "## 4. ELF files: $(wc -l < "$ELFS" | tr -d ' ') total"
say ""
first="$(head -n1 "$ELFS")"
[ -n "$first" ] && say "Architecture (first ELF): \`$(file -b "$first")\`" && say ""

# Candidates: by name, or by content.
echo "[*] Finding CarPlay candidates..."
CANDS="$OUT/candidates.txt"
: > "$CANDS"
while read -r f; do
  base="$(basename "$f")"
  if echo "$f" | grep -qiE "$CAND_RE"; then
    echo "$f" >> "$CANDS"
  elif strings -a "$f" 2>/dev/null | grep -qE 'iAP2|CarPlay|MFi'; then
    echo "$f" >> "$CANDS"
  fi
done < "$ELFS"
sort -u "$CANDS" -o "$CANDS"

# Also flag scripts/configs mentioning CarPlay.
SCRIPTS="$OUT/script-hits.txt"
grep -rIliE "$CAND_RE" "$ROOT" 2>/dev/null | grep -v -F -f "$ELFS" | head -n 60 > "$SCRIPTS"

say "## 5. CarPlay / phone-link candidates ($(wc -l < "$CANDS" | tr -d ' ') ELF files)"
say ""
if [ ! -s "$CANDS" ]; then
  say "_None found by name or by iAP2/CarPlay/MFi strings._"
  say ""
fi
while read -r f; do
  rel="${f#$ROOT/}"
  sz="$(wc -c < "$f" | tr -d ' ')"
  say "### \`$rel\` ($sz bytes)"
  say "- Type: $(file -b "$f")"
  libs="$(needed_libs "$f" | tr '\n' ' ')"
  say "- Linked libraries: ${libs:-none / static}"
  say ""
  say "Device nodes referenced:"
  code_start
  strings -a "$f" 2>/dev/null | grep -oE "$DEV_RE" | sort -u | head -n 40 >> "$REPORT"
  code_end
  say "Interesting strings (first 40):"
  code_start
  strings -a -n 6 "$f" 2>/dev/null | grep -E "$HINT_RE" | sort -u | head -n 40 >> "$REPORT"
  code_end
done < "$CANDS"

if [ -s "$SCRIPTS" ]; then
  say "### Scripts/configs mentioning phone-link keywords"
  code_start
  sed "s|^$ROOT/||" "$SCRIPTS" >> "$REPORT"
  code_end
fi

# ---------------------------------------------------------------- system-wide
echo "[*] Kernel modules, configs, device trees..."
say "## 6. Kernel modules (.ko)"
code_start
find "$ROOT" -name '*.ko' 2>/dev/null | sed "s|^$ROOT/||" | head -n 80 >> "$REPORT"
code_end

say "## 7. Board config / device tree / display config"
code_start
find "$ROOT" \( -name '*.fex' -o -name '*.dtb' -o -name '*.dts' -o -name 'sys_config*' -o -name '*.xml' -path '*lcd*' -o -name 'cast_config*' \) 2>/dev/null \
  | sed "s|^$ROOT/||" | head -n 40 >> "$REPORT"
code_end

say "## 8. Device nodes referenced across all ELFs"
code_start
while read -r f; do strings -a "$f" 2>/dev/null | grep -oE "$DEV_RE"; done < "$ELFS" \
  | sort | uniq -c | sort -rn | head -n 40 >> "$REPORT"
code_end

say "## 9. Largest ELF files (main apps usually stand out)"
code_start
while read -r f; do printf '%10s  %s\n' "$(wc -c < "$f" | tr -d ' ')" "${f#$ROOT/}"; done < "$ELFS" \
  | sort -rn | head -n 25 >> "$REPORT"
code_end

echo "[✓] Done → $REPORT"
