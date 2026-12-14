#!/bin/bash
# Runs inside the tina-build container (as user "build", home on a Docker volume).
# Idempotent: re-running skips finished setup steps and resumes the build.
log() { echo "[$(date +%H:%M:%S)] $*"; }
fail() { log "FAILED: $*"; exit 1; }
JOBS=${JOBS:-4}   # 6 ran out of memory (cc1 killed) in an 8 GB OrbStack VM under Rosetta
cd ~ || exit 1

log "clone hz-b500-linux"
[ -d hz ] || git clone --depth 1 https://github.com/Gamadril/hz-b500-linux.git hz || fail clone
cd hz || exit 1
git log -1 --format='commit %h %cd' --date=short

log "T-Head glibc toolchain (weidongshan GitLab mirror)"
TC=prebuilt/gcc/linux-x86/riscv/toolchain-thead-glibc
mkdir -p "$TC" prebuilt/bootloader
if [ ! -x "$TC/riscv64-glibc-gcc-thead_20200702/bin/riscv64-unknown-linux-gnu-gcc" ]; then
  curl -fL --retry 3 -o /tmp/thead.tar.xz \
    https://gitlab.com/weidongshan/Toolchain/-/raw/master/riscv64-glibc-gcc-thead_20200702.tar.xz || fail toolchain
  sha256sum /tmp/thead.tar.xz
  tar -xJf /tmp/thead.tar.xz -C "$TC" && rm -f /tmp/thead.tar.xz
fi

log "Boot0 toolchain (MYIR-ALLWINNER/toolchain, sparse)"
if [ ! -d prebuilt/bootloader/riscv64-linux-x86_64-20200528 ]; then
  rm -rf /tmp/myir
  git clone --depth 1 --filter=blob:none --sparse --branch develop-yt113x-toolchain \
      https://github.com/MYIR-ALLWINNER/toolchain.git /tmp/myir || fail boot0-toolchain
  git -C /tmp/myir sparse-checkout set riscv64-linux-x86_64-20200528
  cp -a /tmp/myir/riscv64-linux-x86_64-20200528 prebuilt/bootloader/ && rm -rf /tmp/myir
fi

log "config: drop Android Auto (Rust) and fbDOOM, not needed for the desk strip"
DEF=target/allwinner/d1s-hz-b500_sd/defconfig
sed -i -e 's/^CONFIG_PACKAGE_android-auto=y/# CONFIG_PACKAGE_android-auto is not set/' \
       -e 's/^CONFIG_PACKAGE_fbdoom=y/# CONFIG_PACKAGE_fbdoom is not set/' "$DEF"
grep -nE 'PACKAGE_(android-auto|fbdoom)[ =]' "$DEF"

log "config: libcurl (OpenSSL, HTTP) for the strip's HTTPS fetches (CA bundle comes from rootfs-extra)"
# SDK_ONLY=1 (./run.sh sdk): first build on a fresh machine, without our bqcc-desk package. It provides the
# toolchain sysroot with libcurl that build-apps.sh links deskstrip against.
SDK_ONLY=${SDK_ONLY:-0}
OPTS="CONFIG_PACKAGE_libcurl CONFIG_LIBCURL_OPENSSL CONFIG_LIBCURL_HTTP"
[ "$SDK_ONLY" = 1 ] || OPTS="$OPTS CONFIG_PACKAGE_bqcc-desk"
for opt in $OPTS; do
  sed -i -e "/^# $opt is not set$/d" -e "/^$opt=/d" "$DEF"
  echo "$opt=y" >> "$DEF"
done
if [ "$SDK_ONLY" = 1 ]; then
  sed -i -e "/^CONFIG_PACKAGE_bqcc-desk=y$/d" "$DEF"; echo "# CONFIG_PACKAGE_bqcc-desk is not set" >> "$DEF"
fi
grep -nE '^CONFIG_(PACKAGE_libcurl|LIBCURL_OPENSSL|LIBCURL_HTTP)=y' "$DEF"

log "config: drop gamadril's car packages (dashboard, CAN bridge, SSV Wi-Fi, amp, wifimanager); old CA set"
# hz-ui = car-dashboards, pulls vehicle + hz-ui-fonts. Wi-Fi is the AIC8800 driver from rootfs-extra.
for p in hz-ui hz-ui-fonts vehicle kmod-ssv6x5x ab5301b lv_g2d_test wifimanager wifimanager-demo ca-certificates; do
  sed -i -e "/^CONFIG_PACKAGE_$p=y$/d" -e "/^# CONFIG_PACKAGE_$p is not set$/d" "$DEF"
  echo "# CONFIG_PACKAGE_$p is not set" >> "$DEF"
done
grep -nE '^CONFIG_PACKAGE_(hz-ui|hz-ui-fonts|vehicle|kmod-ssv6x5x|ab5301b|lv_g2d_test|wifimanager|wifimanager-demo|ca-certificates)=y' "$DEF" && fail "car package still enabled"

log "fix: iw's empty version.sh (GNU make 4.3 won't exec an empty file)"
IWMK=package/network/utils/iw/Makefile
if grep -q 'touch $(PKG_BUILD_DIR)/version.sh' "$IWMK"; then
  perl -pi -e 's{\ttouch \$\(PKG_BUILD_DIR\)/version\.sh}{\tprintf "\\043!/bin/sh\\nexit 0\\n" > \$(PKG_BUILD_DIR)/version.sh}' "$IWMK"
  rm -rf out/common/target-*/compile_dir/target/iw-*
fi
grep -n 'version.sh' "$IWMK"

log "sources the SDK expects pre-supplied in dl/ (recipes without a download URL)"
mkdir -p dl
[ -f dl/tslib-1.15.tar.bz2 ] || curl -fsSL -o dl/tslib-1.15.tar.bz2 \
    https://github.com/libts/tslib/releases/download/1.15/tslib-1.15.tar.bz2
echo "6491d4fd9c7c6420690e740c4664b96b  dl/tslib-1.15.tar.bz2" | md5sum -c - || fail tslib-checksum
[ -f dl/nghttp2-1.24.0.tar.bz2 ] || curl -fsSL -o dl/nghttp2-1.24.0.tar.bz2 \
    https://github.com/nghttp2/nghttp2/releases/download/v1.24.0/nghttp2-1.24.0.tar.bz2
bzip2 -t dl/nghttp2-1.24.0.tar.bz2 || fail nghttp2-archive

log "hz-ui: its host art-tool needs FreeType; drop a build dir from a run without it"
if [ -f out/common/target-*/compile_dir/target/hz-ui-1.0/art-tool/CMakeCache.txt ] \
   && grep -q 'FREETYPE_LIBRARY.*NOTFOUND' out/common/target-*/compile_dir/target/hz-ui-1.0/art-tool/CMakeCache.txt; then
  rm -rf out/common/target-*/compile_dir/target/hz-ui-1.0
fi

log "BQCC board: debug console on UART3 (PB06 TX pad next to J6) instead of UART0 (PE2/PE3)"
# The stock BQCC firmware's sys_config uses uart_debug_port = 3, PB06/PB07; gamadril's HZ-B500 uses UART0.
CFG=device/config/chips/d1s/configs/hz-b500_sd
sed -i -e 's/^uart_debug_port = 0$/uart_debug_port = 3/' \
       -e 's/^uart_debug_tx = port:PE2<6><1>.*/uart_debug_tx = port:PB06<7><1><default><default>/' \
       -e 's/^uart_debug_rx = port:PE3<1><1>.*/uart_debug_rx = port:PB07<7><1><default><default>/' \
       -e 's/^uart_debug_baudrate = 576000$/uart_debug_baudrate = 115200/' \
       -e 's/^usb_id_gpio\( *\)= port:PB06/;usb_id_gpio\1= port:PB06/' "$CFG/sys_config.fex"
sed -i -e 's/console=ttyS0,115200/console=ttyS3,115200/' \
       -e 's/stdout-path = "serial0:115200n8"/stdout-path = "serial3:115200n8"/' "$CFG/linux-5.4/board.dts"
sed -i 's/console=ttyS0,115200/console=ttyS3,115200/' "$CFG/linux/config-5.4"
sed -i 's/^ttyS0::/ttyS3::/' target/allwinner/d1s-hz-b500_sd/base-files/etc/inittab
grep -n -E '^uart_debug|usb_id_gpio' "$CFG/sys_config.fex"
grep -n -E 'console=|stdout-path' "$CFG/linux-5.4/board.dts" "$CFG/linux/config-5.4"
grep -n 'ttyS' target/allwinner/d1s-hz-b500_sd/base-files/etc/inittab
# gamadril's vehicle service runs a CAN bridge (vehicle-slcan) on /dev/ttyS3 at 750000 baud, which
# would take over our console. No CAN bridge here: ship it disabled (car-dashboards still depends on it).
sed -i "s/^    option enabled '1'$/    option enabled '0'/" package/utils/vehicle/files/vehicle.config
grep -n 'enabled' package/utils/vehicle/files/vehicle.config

log "BQCC display: 600x1600 MIPI DSI panel (driver + device tree from /bqcc = linux-build/overlay)"
[ -f /bqcc/he0801a068.c ] || fail "overlay not mounted at /bqcc (start via run.sh)"
LCDDIR=lichee/linux-5.4/drivers/video/fbdev/sunxi/disp2/disp/lcd
cp /bqcc/he0801a068.c /bqcc/bqcc_panel_init.h "$LCDDIR/"
python3 /bqcc/patch_display_dts.py "$CFG/linux-5.4/board.dts" || fail dts-patch
grep -q '^CONFIG_LCD_SUPPORT_HE0801A068=y' "$CFG/linux/config-5.4" || fail "kernel config lacks HE0801A068"
UCI=target/allwinner/d1s-hz-b500_sd/base-files/etc/uci-defaults
mkdir -p "$UCI" && cp /bqcc/99-bqcc "$UCI/99-bqcc" && chmod 755 "$UCI/99-bqcc"

log "BQCC desk strip: our binaries, AIC8800 Wi-Fi, init scripts, CA bundle and secrets (from /out/rootfs-extra)"
# Filled on the Mac by stage-rootfs.sh. Contains the Wi-Fi password and calendar token: the image is private.
[ "$SDK_ONLY" = 1 ] || [ -x /out/rootfs-extra/usr/bin/deskstrip ] || fail "run ./stage-rootfs.sh on the Mac first"
# Packaged as bqcc-desk (DEPENDS +libcurl ...), not in base-files: the SDK's dependency check rejects
# deskstrip's libcurl.so.4 in base-files. Remove copies an earlier version of this script put there.
BF=target/allwinner/d1s-hz-b500_sd/base-files
(cd /out/rootfs-extra && find . -type f) | while read -r f; do rm -f "$BF/$f"; done
rm -rf "$BF/usr/lib/bqcc" "$BF/lib/firmware/aic8800D80" "$BF/usr/share/strip"
mkdir -p package/bqcc/bqcc-desk && cp /bqcc/bqcc-desk.mk package/bqcc/bqcc-desk/Makefile

log "SDK asset check"
bash scripts/import-sdk-assets.sh --check || fail asset-check

# Tina's shell functions return non-zero harmlessly: no set -e from here on.
source build/envsetup.sh >/dev/null
lunch d1s_hz_b500_sd-tina >/dev/null
grep -qE '^CONFIG_PACKAGE_android-auto=y' .config && fail ".config still enables android-auto"
# lunch keeps an existing .config: apply the package choices from the defconfig edits above to it too.
for p in hz-ui hz-ui-fonts vehicle kmod-ssv6x5x ab5301b lv_g2d_test wifimanager wifimanager-demo ca-certificates; do
  sed -i -e "/^CONFIG_PACKAGE_$p=[ym]$/d" -e "/^# CONFIG_PACKAGE_$p is not set$/d" .config
  echo "# CONFIG_PACKAGE_$p is not set" >> .config
done
for opt in $OPTS; do
  sed -i -e "/^# $opt is not set$/d" -e "/^$opt=/d" .config; echo "$opt=y" >> .config
done
if [ "$SDK_ONLY" = 1 ]; then
  sed -i -e "/^CONFIG_PACKAGE_bqcc-desk=[ym]$/d" .config; echo "# CONFIG_PACKAGE_bqcc-desk is not set" >> .config
fi
make defconfig >/dev/null 2>&1 || fail defconfig
grep -nE '^CONFIG_PACKAGE_(hz-ui|hz-ui-fonts|vehicle|kmod-ssv6x5x|ab5301b|lv_g2d_test|wifimanager|wifimanager-demo|ca-certificates)=' .config \
  && log "note: reselected by a dependency (99-bqcc disables their services)"
grep -nE '^CONFIG_(PACKAGE_libcurl|LIBCURL_OPENSSL|LIBCURL_HTTP|PACKAGE_wpad-basic|PACKAGE_wpa-cli|PACKAGE_bqcc-desk)=y' .config
[ "$SDK_ONLY" = 1 ] || grep -q '^CONFIG_PACKAGE_bqcc-desk=y' .config || fail "bqcc-desk package not selected"
log "build (m -j$JOBS)"
m -j"$JOBS" || fail build
log "pack (p)"
p || fail pack
mkdir -p /out && cp -v out/d1s-hz-b500_sd/*.img /out/ 2>/dev/null
log "DONE"
ls -la /out
