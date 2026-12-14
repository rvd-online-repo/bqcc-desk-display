#!/bin/bash
# Cross-build everything the BQCC image adds on top of the SDK, in the tina-build container:
#   - deskstrip (strip/, LVGL fbdev build, links the SDK's libcurl) → strip/build/fbdev-out/strip
#   - mcud and bqcc-bl (strip/tools/*.c)                             → strip/tools/{mcud,bqcc-bl}
#   - AIC8800 Wi-Fi driver + firmware (radxa-pkg/aic8800)           → out/aic8800/
#   ./build-apps.sh
# Needs a finished SDK build on the tina-home volume (first time: ./run.sh sdk).
set -euo pipefail
cd "$(dirname "$0")"
ROOT=$(cd .. && pwd)
mkdir -p out/aic8800
docker run --rm -i --platform linux/amd64 -e JOBS="${JOBS:-4}" \
    -v tina-home:/home/build -v "$ROOT/strip:/strip" -v "$PWD/out:/out" \
    tina-build bash -s <<'EOF'
set -euo pipefail
H=/home/build/hz
TC=$H/prebuilt/gcc/linux-x86/riscv/toolchain-thead-glibc/riscv64-glibc-gcc-thead_20200702/bin/riscv64-unknown-linux-gnu-
ST=$H/out/d1s-hz-b500_sd/staging_dir/target
[ -f "$ST/usr/include/curl/curl.h" ] || { echo "SDK not built yet (no libcurl in staging_dir): run ./run.sh sdk first" >&2; exit 1; }

echo "== deskstrip"
# No -march/-mabi: the T-Head default links against the loader the unit has (ld-linux-riscv64xthead-lp64d).
rm -rf /tmp/s && rsync -a --exclude build --exclude data --exclude .git /strip/ /tmp/s/
cd /tmp/s
CFLAGS="-O2 -I$ST/usr/include" LDFLAGS="-s -L$ST/usr/lib -Wl,-rpath-link,$ST/usr/lib" \
    make -j"$JOBS" TARGET=fbdev CC="${TC}gcc" >/tmp/strip-build.log 2>&1 || { tail -30 /tmp/strip-build.log; exit 1; }
mkdir -p /strip/build/fbdev-out && cp build/fbdev/strip /strip/build/fbdev-out/strip

echo "== mcud, bqcc-bl"
for t in mcud bqcc-bl; do "${TC}gcc" -O2 -s -Wall -o "/strip/tools/$t" "/strip/tools/$t.c"; done

echo "== AIC8800 driver"
A=/home/build/aic8800-radxa
[ -d "$A/.git" ] || git clone -q https://github.com/radxa-pkg/aic8800.git "$A"
git -C "$A" checkout -q 5a7b23b5e0b4f984718dedfa92bb4d85fa94be73
rm -rf /tmp/aic && cp -a "$A/src/SDIO/driver_fw/driver/aic8800" /tmp/aic
sed -i 's#^CONFIG_AIC_FW_PATH = .*#CONFIG_AIC_FW_PATH = "/lib/firmware/aic8800D80"#' /tmp/aic/aic8800_bsp/Makefile
make -C /tmp/aic KDIR=$H/lichee/linux-5.4 ARCH=riscv CROSS_COMPILE="$TC" CONFIG_AIC8800_BTLPM_SUPPORT= \
    modules >/tmp/aic-build.log 2>&1 || { tail -30 /tmp/aic-build.log; exit 1; }
cp /tmp/aic/aic8800_bsp/aic8800_bsp.ko /tmp/aic/aic8800_fdrv/aic8800_fdrv.ko /out/aic8800/
mkdir -p /out/aic8800/fw
F=$A/src/SDIO/driver_fw/fw/aic8800D80
for f in aic_powerlimit_8800d80.txt aic_userconfig_8800d80.txt fmacfw_8800d80_h_u02.bin fmacfw_8800d80_u02.bin \
         fw_adid_8800d80_u02.bin fw_patch_8800d80_u02.bin fw_patch_8800d80_u02_ext0.bin fw_patch_table_8800d80_u02.bin; do
  cp "$F/$f" /out/aic8800/fw/
done
echo "== done"
ls -la /strip/build/fbdev-out/strip /strip/tools/mcud /strip/tools/bqcc-bl /out/aic8800/*.ko
EOF
