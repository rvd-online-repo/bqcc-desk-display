#!/bin/bash
# Collect everything the BQCC image needs on top of gamadril's packages into out/rootfs-extra/,
# which build-in-container.sh copies into the image (target base-files).
#   ./stage-rootfs.sh        (run on the Mac before ./run.sh)
# Needs the cross-built pieces from ./build-apps.sh: strip/build/fbdev-out/strip, strip/tools/{mcud,bqcc-bl},
# out/aic8800/*; plus secrets/wpa_supplicant.conf and strip/strip.conf.
# Includes SECRETS (Wi-Fi password, calendar token): out/rootfs-extra and the SD image stay on this Mac.
set -euo pipefail
cd "$(dirname "$0")"
R=out/rootfs-extra
ROOT=..
S=$ROOT/strip
need() { [ -e "$1" ] || { echo "missing $1" >&2; exit 1; }; }
for f in $S/build/fbdev-out/strip $S/tools/mcud $S/tools/bqcc-bl out/aic8800/aic8800_bsp.ko out/aic8800/aic8800_fdrv.ko \
         $ROOT/secrets/wpa_supplicant.conf $S/strip.conf; do need "$f"; done
grep -qE 'JOUW-WIFI|YOUR-WIFI' $ROOT/secrets/wpa_supplicant.conf && { echo "fill in secrets/wpa_supplicant.conf first" >&2; exit 1; }
# Calendars on the unit: from calserve (Mac Calendar export, data/calserve/unit.conf) if set up,
# otherwise the calendar lines of strip.conf (public/secret ICS links).
CAL=$S/data/calserve/unit.conf

rm -rf "$R"; umask 077; mkdir -p "$R"; chmod 700 "$R"
umask 022
mkdir -p $R/usr/bin $R/usr/libexec $R/usr/lib/bqcc $R/usr/share/strip/fonts $R/lib/firmware/aic8800D80 $R/etc/init.d $R/etc/ssl/certs
install -m 755 $S/build/fbdev-out/strip $R/usr/bin/deskstrip
install -m 755 $S/tools/mcud $R/usr/bin/mcud
install -m 755 $S/tools/bqcc-bl $R/usr/bin/bqcc-bl                    # backlight on/off via the display driver
install -m 755 overlay/bqcc-button $R/usr/libexec/bqcc-button     # push button: screen off/on (run by mcud)
install -m 644 out/aic8800/aic8800_bsp.ko out/aic8800/aic8800_fdrv.ko $R/usr/lib/bqcc/
install -m 644 out/aic8800/fw/* $R/lib/firmware/aic8800D80/
install -m 644 $S/third_party/fonts/*.ttf $R/usr/share/strip/fonts/
install -m 644 /etc/ssl/cert.pem $R/etc/ssl/certs/ca-certificates.crt      # current roots (SDK's are from 2017)
install -m 755 overlay/mcud.init $R/etc/init.d/mcud
install -m 755 overlay/bqcc-wifi.init $R/etc/init.d/bqcc-wifi
install -m 755 overlay/strip.init $R/etc/init.d/strip

# Secrets: Wi-Fi and the strip config with the calendar token/pin.
install -m 600 $ROOT/secrets/wpa_supplicant.conf $R/etc/wpa_bqcc.conf
{
	echo "# strip.conf for the BQCC unit (generated $(date +%F) by stage-rootfs.sh; secret: calendar token)"
	grep -E '^(lat|lon|place|lang|refresh_min) *=' $S/strip.conf
	echo "assets = /usr/share/strip/fonts"
	echo "ca_file = /etc/ssl/certs/ca-certificates.crt"
	echo "cache_dir = /root/deskstrip-cache"     # last good calendars, shown when the Mac is unreachable
	if [ -f "$CAL" ]; then cat "$CAL"; else grep -E '^calendar *=' $S/strip.conf || true; fi
} > $R/etc/strip.conf
chmod 600 $R/etc/strip.conf
echo "staged:"; (cd $R && find . -type f | sort | sed 's#^\./#  /#')
du -sh $R
