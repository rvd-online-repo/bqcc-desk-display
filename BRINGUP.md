# Linux on the BQCC (HZ-B500-MB VER2.0): bring-up plan

> This is the working log, kept as written. Logs, flash dumps and stock firmware files it refers to
> (`bqcc-firmware/logs/`, `firmware*/`, `backup-*/`) are not in the public repo. Paths like
> `/root/strip/...` are from before the self-contained SD image; the image installs to `/usr/bin`
> and `/etc` (see "Self-contained SD image").

Goal: boot Linux from the microSD card (stock Melis + CarPlay stays in flash and
boots when the card is out) and run `strip/` full-screen.

Base: [Gamadril/hz-b500-linux](https://github.com/Gamadril/hz-b500-linux), a Tina
Linux 5.4 port for the **older** HZ-B500. No prebuilt images; build on an x86-64 Linux host.

## Differences between gamadril's board and ours

| | gamadril HZ-B500 | ours (VER2.0) | Work |
|---|---|---|---|
| Display | 1024×600 parallel RGB, initialised in custom OpenSBI | 600×1600 **MIPI DSI**, ST77xx-family, init sequence in `PANEL.md` | Linux disp2 DSI config + panel driver; skip/adapt the OpenSBI LCD init |
| Touch | GT968 on TWI1 | GT911 on TWI3, INT PG07, RST PG08 | Device tree only |
| Wi-Fi | SV6256P (SSV6x5x driver) | **AIC8800D40L** | Port an open aic8800 driver to 5.4, add firmware |
| Audio/BT MCU | AB5301B | Bluetrum, other marking | Not needed for the strip |
| Console | UART0 PE2/PE3, 115200 | **UART3 PB06/PB07** ("TX" pad near J6). gamadril's image printed nothing there; build script now moves the console to UART3 | Done: listener wired, console patched |

## Prerequisites

1. **Build host**: an x86-64 Linux machine (home server, VM, or cloud box), ~40 GB free.
   Docker on the M1 Mac works only under x86 emulation (slow).
2. **Serial listener** on the TX pad: any Arduino/ESP32 or a 3.3 V USB-serial adapter.
   Only TX → RX and GND; nothing is sent to the board.

## Milestones

| # | Milestone | Proves | Needs |
|---|---|---|---|
| M1 | Build gamadril's image unchanged, boot it from SD | SD boot, DRAM, kernel; boot log on UART (screen stays black: wrong panel type) | Build host + listener |
| M2 | MIPI DSI panel working in Linux | Linux console / framebuffer on the screen | `PANEL.md` init sequence + timings; DSI device-tree node; disable RGB init in OpenSBI |
| M3 | AIC8800 Wi-Fi + wpa_supplicant + NTP | Internet + correct time | Driver port, firmware blobs |
| M4 | `strip` cross-compiled (`make TARGET=fbdev`), 90° rotation, autostart, touch | The desk strip on the device | M2 + M3 |

Fallback at any point: remove the SD card → stock firmware (CarPlay) boots from flash.

## Status 2026-12-13: M1 done

Linux boots from SD on the BQCC board (log: `bqcc-firmware/logs/serial-20261213-153222.log`):
boot0 from SD → DRAM DDR2 528 MHz, 64 MB OK → OpenSBI v1.8 → Linux 5.4.61 (`console=ttyS3,115200`)
→ ext4 root on mmcblk0p1 → procd → "Please press Enter to activate this console" at ~3.7 s.
Display driver still sets up gamadril's 1024x600 RGB panel (screen black, expected → M2).
Console is listen-only: for an interactive shell, wire the board's UART3 RX (PB07, probably on J6) too.

Interactive shell works (2026-12-13): J6 pin 2 (RX) → NodeMCU RX. Tools: `bqcc-firmware/serial_sh.py 'cmd'`
(one command, prints reply) and `serial_boot_cmd.py 'cmd'` (runs a command right after boot).
gamadril's `vehicle` service (vehicle-slcan, CAN bridge on /dev/ttyS3 @ 750000) stole the console at ~13 s:
disabled on the card via uci, and the build script now ships it disabled.
Device: rv64imafdcvu, ~50 MB RAM usable, root 500 MB ext4 (7% used), /dev/fb0 present, no /dev/input yet.
hz-ui (gamadril's dashboard) keeps restarting ("UI main entered" every ~40 s): disable it for M2.

## Status 2026-12-13: M2 done

Screen works under Linux (panel driver + DSI lcd0, see PANEL.md "Linux"). Noise, colour bars and an origin
marker verified on the panel. hz-ui (gamadril's dashboard) is disabled via `overlay/99-bqcc` (uci-defaults);
on the first boot of a fresh card it still starts once, from the second boot on it stays off.
Note: the kernel log ring buffer is tiny (~83 lines) and the console only shows loglevel < 6, so read
early driver messages from the serial capture (`logs/shell-*.log`), not dmesg.
Next: M3 Wi-Fi (AIC8800), M4 strip app on fbdev with 90° clockwise rotation.

## Issue 2026-12-13 (solved, see below): hard reset every ~150 s of uptime

Silent reset (no panic; console goes straight to boot0), very regular. Not the SoC watchdog (max 16 s).
Stock firmware stays up, so likely the companion chip (Bluetrum, UART4 PE4/PE5) or gamadril's `ab5301b`
daemon talking the wrong protocol to it. Tested: still resets with ab5301b + hz-b500-audio disabled, so gamadril's daemon is not the cause.
The RTC (sunxi-rtc, internal RC) is back at 1970-01-01 after every reset, so the whole SoC loses power
(power-on reset, not a warm watchdog reset). Leading hypothesis: the companion MCU (U4, Bluetrum) controls
the SoC supply and expects a keep-alive from the stock firmware (UART4 PE4/PE5 or a GPIO).
Next: listen on /dev/ttyS4 from Linux; otherwise sniff UART4 under the stock firmware.

## Status 2026-12-13: M4 with sample data works

`/root/strip/strip --mock --rotate 270 --assets /root/strip/fonts` (90 = upside down). Autostarts via
`/etc/init.d/strip` (procd, respawn; source `linux-build/overlay/strip.init`). Only on this SD card for now,
not in the image build. Files were copied with `bqcc-firmware/serial_put.py`; the unit's busybox has no
base64, so `strip/tools/b64d` (tiny decoder) was bootstrapped first via `--bootstrap` (ash printf octal).
Build unit binaries without -march/-mabi: the T-Head default gives the right loader
(/lib/ld-linux-riscv64xthead-lp64d.so.1); -march=rv64imafdc links against a loader the unit lacks.
Clock: no RTC backup, time is 1970 after every reset → needs NTP (M3) and the reset fix.

### Reset cause found (stock capture 2026-12-13, `bqcc-firmware/logs/stock-576000-*.bin`)
Stock Melis logs every MCU frame ([SystemLib] "TX"/"RX"; capture at 576000 has bit errors: '`'=0, 'p'=8).
MCU = `/dev/uart1` per stock `apps/Config.ini [MCU] mcuChip=2` (PG12/PG13). Framing as gamadril's ab5301b:
`02 80|81 CMD LEN PAYLOAD XOR(bytes 1..)`; 0x80 = SoC→MCU and replies, 0x81 = MCU-initiated.
Boot handshake starts with TX `02 80 A4 00 24` (reply A4 with 10 bytes), then A0, B7 02, C3 version
("..._WIFI_20240729-2027"), B9 = MCU sends RTC time, AA/B8 settings ...
Keep-alive: every ~6 s the MCU sends `02 81 B2 06 00 CE 00 00 00 00 FB`, the SoC answers
`02 80 B0 05 CE 00 00 00 00 FB`. Stock stays up (268 s captured); Linux (no handshake) loses power at ~150 s.
**Fixed 2026-12-13:** `strip/tools/mcud.c` (service `/etc/init.d/mcud`, START=11, source
`linux-build/overlay/mcud.init`) opens /dev/ttyS1 at 115200, sends A4 and answers every B2 ping with B0.
Verified: MCU answers A4 (`02 80 A4 0A 00 00 06 00 ... 28`), pings arrive, uptime passes 254 s without reset.
Only on this SD card so far (copied with serial_put.py); still to add to the image build, together with strip.
Open: the MCU reports its own RTC time (81 B9) — stock showed a bogus 2049 date; clock still needs NTP.

## Status 2026-12-13: M3 Wi-Fi works (on this SD card)

Chip: SDIO `c8a1:0082/0182` on mmc1 (PG0-PG5) = AIC8800D80 family (module marked D40L). The SDK's in-tree
aic8800 driver only knows `8800:0001`, so we use Radxa's driver (github.com/radxa-pkg/aic8800, commit 5a7b23b,
`src/SDIO/driver_fw/driver/aic8800`), built out-of-tree against `lichee/linux-5.4` (vermagic 5.4.61), platform
UBUNTU (generic; the ALLWINNER option needs a sunxi-wlan node this board does not have), fw path
`/lib/firmware/aic8800D80` (u02 firmware set from the same repo). Build: in the container,
`make KDIR=/home/build/hz/lichee/linux-5.4 ARCH=riscv CROSS_COMPILE=<thead>/riscv64-unknown-linux-gnu- CONFIG_AIC8800_BTLPM_SUPPORT= modules`
in `/home/build/aic-build`; outputs copied to `linux-build/out/aic8800/`.
Service `/etc/init.d/bqcc-wifi` (START=94, source `linux-build/overlay/bqcc-wifi.init`): insmod, wpa_supplicant
with `/etc/wpa_bqcc.conf` (from `secrets/wpa_supplicant.conf`, never in the repo/logs), udhcpc; sysntpd with
nl.pool servers. gamadril's ssv6x5x + wpa_supplicant services disabled. Verified after a cold boot: associated
(5 GHz, Wi-Fi 6, WPA2), DHCP, internet, NTP time correct within ~36 s. RAM: ~11.7 MB free with everything running.

Known issue: after a warm `reboot` the chip no longer answers SDIO CMD5 (mmc1 "cmd 5 RTO"), even with a clean
rmmod first; only a power cycle helps (no Wi-Fi reset/power GPIO in the stock config). Idea: make "reboot" a real
power cycle by stopping mcud and letting the MCU cut power (~150 s), or find an MCU power command.
The driver's debug output is very verbose on the console; lower its log level later.

## Status 2026-12-13: M4 live data works (on this SD card)

- libcurl 7.54.1 (OpenSSL 1.1) from the SDK: needs `CONFIG_LIBCURL_HTTP=y` as well as `CONFIG_LIBCURL_OPENSSL=y`
  (without it curl has no protocols at all: "Protocol https not supported"). Both are in build-in-container.sh.
- CA bundle: the SDK's ca-certificates package is from ~2017 and lacks ISRG Root X1 (Let's Encrypt, used by
  open-meteo) → "unable to get local issuer certificate". The unit uses the macOS bundle (`/etc/ssl/cert.pem`)
  as `/etc/ssl/certs/ca-certificates.crt`; the image build still needs to ship a current bundle.
- Calendars: `strip/tools/calserve.py` on the Mac (LaunchAgent `local.deskstrip.calserve`, port 8443) serves only
  data/work.ics + shared.ics over HTTPS with a secret path token and a self-signed key. The unit's
  `/root/strip/strip.conf` (generated from `strip/data/calserve/unit-strip.conf`, secret) pins that key
  (`pin_url`/`pin` options, CURLOPT_PINNEDPUBLICKEY). Verified: correct pin → events; wrong pin → refused before
  any request. Depends on the Mac's LAN IP: if it changes, rerun `python3 tools/calserve.py --unit-conf`,
  rebuild unit-strip.conf and copy it (a DHCP reservation for the Mac avoids this). When the Mac sleeps the strip
  keeps showing the last data.
- Fast file transfer now that Wi-Fi works: `python3 -m http.server` in a scratch dir on the Mac + busybox `wget`
  on the unit (serial_put.py stays as the fallback without network).
- Strip service runs `--config /root/strip/strip.conf --rotate 270`. User confirmed on screen: time, weather and
  calendar correct. ~8 MB RAM free with everything running.

## Self-contained SD image (2026-12-14)

A freshly flashed card now boots straight into the desk strip, with no manual copying:

1. `linux-build/stage-rootfs.sh` collects prebuilt files into `linux-build/out/rootfs-extra/`:
   deskstrip, mcud, the AIC8800 driver + firmware, fonts, init scripts, the macOS CA bundle,
   and the secrets (Wi-Fi + strip.conf with the calendar token).
2. `./run.sh` builds them in as the package `bqcc-desk` (`overlay/bqcc-desk.mk`, DEPENDS +libcurl).
   Base-files is not an option: the SDK rejects ELF files whose libraries aren't declared.
3. `./write_sd.sh diskN` flashes the card.

Gamadril's car packages are switched off in the target defconfig. Tina's `make defconfig` reads
that file, not `.config`. The packages switched off are hz-ui(-fonts), vehicle, kmod-ssv6x5x,
ab5301b, lv_g2d_test, wifimanager(-demo) and ca-certificates.

`overlay/99-bqcc` (uci-defaults, runs on first boot) does three things:
- disables hz-b500-audio;
- sets the NTP servers and the Europe/Amsterdam time zone;
- chmods the secret configs to 600, because the package build resets them to 644.

The image in `out/` contains the Wi-Fi password and the calendar token: keep it private (chmod 600).

First boot checked over serial:
- mcud keep-alive ok, with uptime past 150 s;
- Wi-Fi COMPLETED with DHCP and ping;
- NTP time correct;
- deskstrip running;
- no old services left.

## Calendar robustness (2026-12-14)

- **Offline cache.** `deskstrip` keeps the last good download of each calendar in
  `/root/deskstrip-cache/cal-<hash>.ics` (mode 600; the hash hides the secret URL). It uses that
  copy when calserve can't be reached, e.g. when the Mac is off. Unchanged data is not rewritten,
  only touched.
- **Stale marker.** The calendar card shows "Updated HH:MM" (or a date) top right once the data
  is older than max(1 h, 3 × refresh_min).
- **Fast retry.** On a failed fetch, or when the cache had to be used, it retries after 20 s,
  doubling up to 5 min. Before NTP has set the clock (year < 2024) it doesn't fetch at all.
- **Tested on the unit.** With calserve stopped: both calendars came from the cache. After
  calserve came back, a fresh fetch followed 20 s later.

## Push button: screen off/on (2026-12-14)

**What the MCU sends.** A short press of the unit's push button reaches the SoC as an extra
keep-alive frame with value 01: `02 81 B2 06 00 01 00 00 00 00 34`. The normal keep-alive has
`CE` there. A long press sends nothing.

**Stock behaviour.** The stock firmware uses the button as screen off/on, never as power off. It
then sends the MCU `B8 01 00`, meaning unknown. The power stays on.

**Our implementation.**
- `mcud` answers the frame like a ping. It then runs `/usr/libexec/bqcc-button`, with a 1 s debounce.
- The script toggles `/usr/bin/bqcc-bl off|on` (backlight via `/dev/disp` ioctls
  `DISP_LCD_BACKLIGHT_DISABLE`/`ENABLE`) plus `fb0/blank`.
- `deskstrip` keeps running.

**Remaining glow.** A faint glow remains when the screen is off, and the stock firmware has it too.
It is not removed by:
- backlight disable;
- brightness 0;
- driving PG15 (lcd_bl_en) low;
- switching the display output to none (`bqcc-bl lcdoff`, `DISP_DEVICE_SWITCH`), which also cuts panel power.

So that light is not under SoC control. Only unplugging makes the panel fully dark.

**No real power off.** There is no known MCU power-off command. For a real off, use a switch on
the DC lead or a smart plug.
