# BQCC 10.26" — Phase 0: teardown & flash backup

Goal of this phase: know exactly what hardware is inside, and have a full,
verified backup of the flash before anything else is touched. That backup is
also the source of the stock CarPlay binaries we want to reuse.

## Confirmed so far

- **Board: HZ-B500-MB VER2.0**, SoC Allwinner F133-B. The **same board family
  as gamadril's HZ-B500**, newer revision (AIC8800 Wi-Fi, different Bluetrum
  chip, 10.26" 1600×600 panel). See `../HARDWARE.md`.
- **Stock OS is almost certainly Melis RTOS**, not Linux. That changes what
  "reuse stock CarPlay" means:
  - CarPlay / Android Auto live in Melis modules (`.mod` files in the ROOTFS
    `mod/` folder, e.g. `wireless.mod`, `auto.mod`). They can't run under Linux.
  - So the plan becomes: **keep Melis as the base and modify it**. Add your own
    `.mod` modules (gamadril's `canbus.mod` is a working example), edit the UI
    (`.data` files), and tune `sys_config.fex`. Stock CarPlay stays untouched.
- Tools that apply directly:
  - **d1s-melis-tools** (https://github.com/Gamadril/d1s-melis-tools):
    `dump_tool extract/pack` for the flash dump, `img_tool` for `LTTF133.img`
    update images (the HZ-B500 SD/USB update file name), `data_renderer` for UI
    files, `compile_fex`, and `sd_fel_switcher` (an SD card that drops the SoC
    into FEL mode, so no shorting pins).
  - **hz-b500-mods** (https://github.com/Gamadril/hz-b500-mods): CAN bridge,
    custom Melis module, audio gain patch.
  - xfel for FEL access over the USB-A port (A-to-A cable).
  - The Linux port (https://github.com/Gamadril/hz-b500-linux) stays an
    option for an SD dual-boot later, but it lacks CarPlay and would need an
    AIC8800 driver and new LCD timings for this revision.

## Shopping list

| Item | Why | Notes |
|---|---|---|
| USB-A to USB-A cable | Talk to the SoC in FEL (USB recovery) mode | Any cheap one |
| 12 V bench supply or the car power cable + a 12 V adapter | Power the unit on the desk | The unit takes 12–30 V |
| USB-UART adapter, **3.3 V** (CP2102 / CH340 / FT232) | Serial console | Never use 5 V logic |
| SOIC-8 clip + flash programmer | Fallback dump if FEL doesn't work | Avoid the plain black CH341A: 5 V on the data lines. Use a 3.3 V-modded one, a CH347, or a Raspberry Pi Pico running `pico-serprog` |
| Fine tweezers / a piece of wire | Forcing FEL mode | |
| Multimeter | Finding GND / 3.3 V on the UART pads | |

## 1. Teardown — what to photograph

Photograph **both sides** of the board in good light, plus close-ups of every
chip marking. In particular, look for:

- **SoC** (the biggest chip): e.g. `Allwinner T113-S3`, `F133`, `V831`, `V853`,
  `SSD202D` (SigmaStar), `MR536`… This decides which tools and kernels we use.
- **Flash**: 8-pin SOIC chip near the SoC, e.g. `W25Q128` (16 MB NOR),
  `GD25Q64` (8 MB NOR), `W25N01` / `F35SQA` (SPI NAND). Note the full marking.
- **RAM**: separate chip, or built into the SoC (T113-S3 has 128 MB built in;
  F133 has 64 MB).
- **Apple MFi auth chip**: small (~3×3 mm) QFN, often marked `337S…` or
  with an Apple-ish code, near the SoC on an I²C bus. **This is the chip the
  stock CarPlay needs.**
- **Wi-Fi/BT module**: e.g. `AIC8800`, `SV6256P`, `RTL8733BU`, `BL616`, or a shielded can.
- **Companion MCU / audio chip**: e.g. `AB5301B`, a small STM8/GD32, FM transmitter IC.
- **Unpopulated pads labelled** `TX RX GND`, `UART`, `DEBUG`, or 3–4 pads in a row.
- **Buttons** labelled `FEL`, `BOOT`, `UBOOT`, `RECOVERY`.
- Every connector on the board (camera input, AUX, speaker, mic, GPS).

## 2. Serial console (optional but very useful)

1. With the unit **off**, use the multimeter to find GND on the candidate pads.
2. Power on and measure: TX sits at ~3.3 V and flickers during boot.
3. Wire adapter **GND→GND, RX→TX, TX→RX**. Don't connect VCC.
4. On the Mac: `screen /dev/tty.usbserial-* 115200`. For older Allwinner boot
   output also try 921600 or 1500000.
5. Save the full boot log, from power-on to the UI appearing. It shows the
   kernel version, partition layout and the CarPlay process starting.

## 3. Full flash dump

### Option A — over USB with xfel (no soldering, preferred for Allwinner)

Install on the Mac:

```bash
brew install libusb pkg-config
```

```bash
git clone https://github.com/xboot/xfel.git ~/src/xfel && make -C ~/src/xfel
```

Enter FEL mode. Allwinner SoCs fall back to FEL when they find nothing to boot:
- If there's a `FEL`/`BOOT` button: hold it while powering on.
- No SD card / no button: short the flash's **DI/MOSI (pin 5) to GND
  (pin 4)** with tweezers while powering on, then release after ~1 s. The
  boot ROM can't read the flash, gives up and enters FEL. This is what gamadril
  did. Pin 1 is marked with a dot; pins count 1→4 down that side, then 5→8 back
  up the other side, so pins 4 and 5 sit opposite each other at the same end.
  Shorting DO (pin 2) to GND also works on most boards.
- Connect the unit's USB-A port to the Mac: **USB-A↔A cable + a USB-C(male)→
  USB-A(female) OTG adapter or a USB-C hub with a USB-A port**. A plain
  A-to-C cable tells the Mac it's the device side and FEL won't show up.
- Easiest: start `./dump_flash.sh` before powering on. It waits for the board,
  reads the flash twice and verifies the reads match.

Check:

```bash
~/src/xfel/xfel version
```

It should print the SoC ID. Then:

```bash
~/src/xfel/xfel spinor
```

If it reports a NOR flash, read the whole thing (use the size it reports; 16 MB shown here):

```bash
~/src/xfel/xfel spinor read 0 16777216 dump1.bin
```

For SPI NAND, use `xfel spinand` and `xfel spinand read …` instead.

### Option B — clip + programmer (fallback)

With the unit unpowered, clip onto the flash:

```bash
flashrom -p serprog:dev=/dev/tty.usbmodem*:4000000 -r dump1.bin
```

That line is for a Pico running pico-serprog. Use `-p ch341a_spi` or `-p ch347_spi` for those programmers.

### Verify — do this, don't skip it

Read the flash **twice** and compare:

```bash
shasum -a 256 dump1.bin dump2.bin
```

The hashes must match. Then store copies in at least two places (laptop + cloud).
**Never write to the flash until this is done.**

## 4. Analyse

**Melis firmware (expected):** unpack with d1s-melis-tools. Grab a release
binary from that repo, or build it with Rust: `cargo build --release`.

```bash
./dump_tool extract dump1.bin dump1.out
```

You get `boot0`, `bootA/epos.img` + `sys_config.fex` (hardware config,
including LCD timings and pin mappings), `2_ROOTFS.bin.out/` (`apps/`, `mod/`,
`res/`, which holds the CarPlay/AA modules), and `3_UDISK.bin.out/`. List
`2_ROOTFS.bin.out/mod/` and keep `sys_config.fex`; those two say the most.

**If it turns out to be Linux** after all, use the generic script:

```bash
./analyze_dump.sh dump1.bin
```

This writes `dump1.bin.analysis/REPORT.md`. Send that report plus the photos
and the boot log, and we pick the next step: SoC → kernel/SDK, CarPlay binary
→ what it needs from the system (display, touch, audio, MFi I²C, Wi-Fi, BT).

## What decides whether "reuse stock CarPlay" works

| Question | Good sign | Bad sign |
|---|---|---|
| Is the stock OS Linux? | squashfs/ext4/jffs2 found, `/etc/init.d` present | Only one big blob, `melis`/`epos` strings → Melis RTOS. CarPlay is then baked into the RTOS image and much harder to reuse |
| Is CarPlay a separate binary? | ELF files with names like `carplay`, `zlink`, `autokit`, `iap2`, `airplay` | Everything in one giant monolithic app |
| How does it draw? | Uses `/dev/fb0`, `/dev/disp`, `/dev/cedar_dev`, or a socket/shared memory to a UI process | Talks straight to proprietary kernel ioctls with no wrapper |
| How does it reach the MFi chip? | `/dev/i2c-N` in strings | Custom kernel driver (still doable, we just carry the driver) |
