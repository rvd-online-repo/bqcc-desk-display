# BQCC 10.26" CarPlay screen → desk display

Turning a cheap AliExpress "BQCC 10.26-inch wireless CarPlay" screen into a desk display: a
clock, weather and calendar strip, in the style of the iOS StandBy widgets.

![The desk strip](docs/preview.png)

The stock firmware (Melis RTOS + CarPlay) stays untouched in flash. Linux boots from a microSD
card, and with the card removed the unit is a CarPlay screen again.

This repo has everything that was needed to get there:
- the reverse-engineering notes;
- the Linux build (based on [gamadril/hz-b500-linux](https://github.com/Gamadril/hz-b500-linux));
- the MIPI panel driver and the MCU keep-alive daemon;
- the desk strip app itself.

> Not affiliated with BQCC, Allwinner or Apple. CarPlay is a trademark of Apple Inc. You do this
> at your own risk. Nothing here writes to the unit's flash, and the SD card can always be removed.

## What works

| | |
|---|---|
| Boot | Linux 5.4 (Tina / OpenWrt) from microSD. Stock firmware still boots without the card |
| Display | 600×1600 MIPI DSI panel, used landscape (rotated in software) |
| Wi-Fi | AIC8800D80 (module marked D40L), WPA2, DHCP, NTP |
| Power | MCU keep-alive (`mcud`). Without it the companion MCU cuts power after ~150 s |
| Push button | Screen off/on, like stock |
| App | Clock + weather ([Open-Meteo](https://open-meteo.com), no API key) + calendar (ICS links, or macOS Calendar via a small HTTPS server on your Mac) |

**Not (yet) working:**
- Touch (GT911 on TWI3).
- Audio, Bluetooth, camera input.
- A real power-off: the button only toggles the screen, and a faint backlight glow remains,
  as on stock.
- Wi-Fi after a warm `reboot` (a power cycle fixes it).

## Is your unit the same?

This was done on a board marked **HZ-B500-MB VER2.0**:
- Allwinner **F133-B** (RISC-V, 64 MB DDR2);
- 16 MB SPI NOR;
- AIC8800 Wi-Fi;
- Bluetrum companion MCU;
- 10.26" 1600×600 panel.

Units sold under other names may use the same board. Open the case and compare with
[HARDWARE.md](HARDWARE.md) before you build anything. Gamadril's older HZ-B500 (7", SV6256P Wi-Fi)
is a close relative and needs his image instead.

## What you need

- A microSD card (≥ 1 GB) and a reader.
- A 12–24 V DC supply for the unit.
- A build machine with Docker. The scripts were written on an Apple Silicon Mac with
  [OrbStack](https://orbstack.dev) (x86-64 emulation via Rosetta). An x86-64 Linux box works
  too, but `write_sd.sh` and `stage-rootfs.sh` use macOS tools/paths. Plan ~40 GB of disk; the
  first build takes hours.
- Optional, for debugging: a 3.3 V USB-serial adapter on the board's UART3 header (J6), see
  [HARDWARE.md](HARDWARE.md). Without it you are flying blind if something doesn't boot.

## Build

```bash
git clone --recursive https://github.com/rvd-online-repo/bqcc-desk-display.git
cd bqcc-desk-display/linux-build

./run.sh sdk && ./run.sh logs   # 1. first SDK build, without our package (hours; Ctrl-C stops following, not the build)
./build-apps.sh                 # 2. cross-build deskstrip, mcud, bqcc-bl and the AIC8800 Wi-Fi driver

cp ../secrets/wpa_supplicant.conf.example ../secrets/wpa_supplicant.conf   # 3. your Wi-Fi
cp ../strip/strip.conf.example ../strip/strip.conf                         #    your location, language, calendars
chmod 600 ../secrets/wpa_supplicant.conf ../strip/strip.conf

./stage-rootfs.sh               # 4. collect everything for the image
./run.sh && ./run.sh logs       # 5. build the real image (incremental, much faster)
./write_sd.sh disk5             # 6. flash the card (check the disk number with `diskutil list`)
```

Put the card in the unit and power it up. The strip appears within a minute; weather and calendar
fill in once Wi-Fi and NTP are up.

**Privacy note:** the image in `linux-build/out/` contains your Wi-Fi password and calendar
links. Don't share it.

**Things to change for your location:**
- the time zone and NTP servers in `linux-build/overlay/99-bqcc` (set to Europe/Amsterdam);
- `country=` in your Wi-Fi config.

### Calendars

Two options, both described in [strip/README.md](strip/README.md):

1. **ICS links** (iCloud public calendar, Google "secret address", Outlook published calendar)
   as `calendar =` lines in `strip/strip.conf`. Simplest.
2. **macOS Calendar** (anything your Mac can see, including Exchange): `CalExport.app` exports
   to `.ics` every 15 min, and `calserve.py` serves the files to the unit over HTTPS, with a
   pinned key and a secret token. The unit keeps the last good copy when the Mac is asleep.

### Try the app on your Mac first

The strip also runs in an SDL window on macOS:

```bash
cd strip && brew install sdl2 && make && make preview   # renders build/preview.png from sample data
```

## How it works

- **Boot.** The F133 boot ROM tries the microSD card before the SPI flash, so an SD image boots
  without touching the stock firmware. The image is gamadril's Tina Linux port with:
  - the console moved to UART3;
  - his car packages removed;
  - our additions in `linux-build/overlay/`.
- **Display.** The stock config's `[mipi_reg]` init table drives a Sitronix ST77xx-family
  panel. It is replayed by a replacement for the SDK's `he0801a068` panel driver, plus a
  device-tree patch for 4-lane DSI. See [PANEL.md](PANEL.md).
- **Power.** The unit's companion MCU (UART1, `02 80|81 CMD LEN PAYLOAD XOR` frames) pings
  every 6 s and cuts power if nobody answers. `mcud` answers those pings. A short press of the
  push button arrives as a ping with value `01`; `mcud` then runs `/usr/libexec/bqcc-button`.
  See [BRINGUP.md](BRINGUP.md).
- **Wi-Fi.** [radxa-pkg/aic8800](https://github.com/radxa-pkg/aic8800), built out-of-tree
  against the SDK kernel, with the D80 firmware.
- **App.** `strip/` is C + [LVGL 9.2](https://lvgl.io) on the Linux framebuffer, with libcurl
  and cJSON.

## The story, in order

1. [bqcc-firmware/GUIDE.md](bqcc-firmware/GUIDE.md): teardown, flash backup, tools.
2. [HARDWARE.md](HARDWARE.md): what is on the board.
3. [FINDINGS.md](FINDINGS.md): what is in the stock firmware (Melis modules, panel config, a
   privacy scan).
4. [PANEL.md](PANEL.md): everything needed to drive the panel.
5. [BRINGUP.md](BRINGUP.md): the Linux bring-up log, milestone by milestone. It covers the power
   cuts at 150 s, Wi-Fi, the SD image, the calendar and the button.

Flash dumps, stock firmware and serial captures mentioned in the notes are **not** included:
they are the vendor's software, or contain personal data. Make your own backup first (GUIDE.md).

## Repo layout

| Path | What |
|---|---|
| `strip/` | The desk strip app (macOS SDL + Linux fbdev), calendar tools for macOS |
| `strip/tools/mcud.c` | MCU keep-alive + button daemon |
| `strip/tools/bqcc-bl.c` | Backlight on/off via the display driver |
| `linux-build/` | Docker build of the SD image: `run.sh`, `build-apps.sh`, `stage-rootfs.sh`, `write_sd.sh` |
| `linux-build/overlay/` | Panel driver, DTS patch, init scripts, first-boot config, package Makefile |
| `bqcc-firmware/` | Serial console helpers and flash backup scripts |
| `secrets/` | Your Wi-Fi config (only the `.example` is in git) |

## Credits

- [Gamadril](https://github.com/Gamadril): hz-b500-linux, d1s-melis-tools and the
  [HZ-B500 write-up](https://hackaday.io/project/205793), which made this possible.
- [Radxa](https://github.com/radxa-pkg/aic8800): AIC8800 driver packaging.
- [LVGL](https://lvgl.io), [cJSON](https://github.com/DaveGamble/cJSON),
  [Inter](https://rsms.me/inter/), [Material Icons](https://fonts.google.com/icons),
  [Open-Meteo](https://open-meteo.com).

## License

MIT, see [LICENSE](LICENSE). The exceptions are the kernel panel driver files (GPL-2.0) and
the third-party code and fonts under `strip/third_party/`, which keep their own licenses.
