# BQCC 10.26" — hardware inventory

**Board: `HZ-B500-MB VER2.0`.** Same board family as gamadril's HZ-B500
(https://hackaday.io/project/205793), but a newer revision with different parts:

| | gamadril's HZ-B500 | This unit (VER2.0) |
|---|---|---|
| SoC | F133/D1s | F133-B |
| Flash | 16 MB SPI NOR | 16 MB SPI NOR (cFeon EN25QH128A) |
| Wi-Fi | SV6256P | AIC8800D40L (Wi-Fi 6 + BT 5) |
| BT/audio MCU | Bluetrum AB5301B | Bluetrum, marking ~`P1SA1563F` (protocol may differ) |
| LCD | 7", 1024×600, GT968 touch | 10.26", 1600×600, touch IC unknown |
| Stock OS | Melis RTOS | Almost certainly Melis RTOS (to confirm with the boot log or dump) |

Read from board photos. "?" = marking unclear or role inferred, not confirmed.

## Identified

| Ref | Marking | What it is | Confidence |
|---|---|---|---|
| — | Allwinner **F133-B** `Q5242DA 2661` | Main SoC: RISC-V C906, same family as D1s. Same chip as gamadril's HZ-B500 | Sure |
| U4 | Bluetrum "AB" logo, `P1SA1563F X0B080 2413`? | Companion MCU: Bluetooth radio, audio routing, FM transmitter (sits next to the "FM ANT" pad and its own crystals X3/Y1). Same role as the AB5301B in the HZ-B500, possibly a different part, so its UART protocol may differ | Likely |
| IC1 | `XA8071B`? (SOP-8) | Audio power amplifier for the built-in speaker | Likely |
| U5, U6, U8 | `P26M2` (SOT-23-6) + 2R2 inductors L15/L12/L6 | DC-DC buck converters: SoC core / DDR / 3.3 V rails | Likely |
| U3 | `ABEN 2342C` (SOP-8) + 10 µH L3 + 35 V cap | Main input buck regulator: 12–24 V car supply → 5 V | Likely |
| U10, U21 | SOT-23-6, `HYD9X`? + 10 µH inductors L1/L18, diodes D3/D5/D10 | LCD power: backlight boost and/or panel bias (AVDD/VGH/VGL charge pumps) | Guess |
| Q8, Q15, Q2… | `J3Y` | S8050 NPN transistors (switching) | Sure |
| — | `X7HV` (SOT-23) | Small regulator or MOSFET | Unknown |
| MIC1 | — | Microphone, so Siri and calls are possible | Sure |
| Y2 | crystal near SoC | 24 MHz SoC clock | Likely |

## Back side (photos 2–3)

| Ref | Marking | What it is | Confidence |
|---|---|---|---|
| U9 | **AICSemi AIC8800D40L** module, 40 MHz crystal, IPEX antenna lead | Wi-Fi 6 + Bluetooth 5 combo on SDIO (mmc1, PG0-PG5), enumerates as `c8a1:0082` = AIC8800D80 family (verified 2026-12-13). Different from HZ-B500 (SV6256P). Open Linux drivers exist (`aic8800` driver, used on many SBCs) | Sure |
| — | **cFeon QH128A-104HIP** (SOIC-8) | Eon EN25QH128A: **16 MB SPI NOR flash**, the whole firmware. Supported by flashrom; check xfel support | Sure |
| U1 | empty 8-pad footprint with exposed pad, next to the flash | Unpopulated: probably an alternative WSON-8 footprint for the flash, possibly an unfitted MFi chip | Guess |
| — | pad labelled **TX** next to J6 | UART debug TX = **UART3 TX, PB06** (stock sys_config `uart_debug_port = 3`). Idles at 3.3 V. Stock boot0 prints at 115200, Melis then switches to 576000 baud | Sure (measured, logged 2026-12-13) |
| J6 | unpopulated 4-pin SMD connector footprint | **UART3 debug header**, pins left→right: 1 = 5 V, 2 = RX (PB07, idles 3.3 V), 3 = TX (PB06, same net as TX pad), 4 = GND. Big square pads either side are mounting tabs | Sure (measured 2026-12-13) |
| K1 / GND | red + black wires soldered on | Unknown (speaker? key/trigger input?) | ? |
| — | silkscreen "…-MB" | Board name, partly hidden: read the full text | — |

## Power input & SD slot (photo 4, top-left corner of the front side)

| Ref | What it is |
|---|---|
| J1 | DC power input socket (SMD, small barrel; size TBD, 3.5×1.35 or 4.0×1.7?) |
| D6 | Large SMD diode right after J1: reverse-polarity protection (Schottky) |
| EC2, EC3 | 2× 220 µF 35 V input capacitors |
| L16 "470" + U3 | Input buck converter, 12–24 V → 5 V |
| — | microSD slot directly below J1. It boots before the NOR flash, which is where `sd_fel_switcher` goes |

**Bench power:** 14 V DC adapter. + on D6's J1-side pad (anode; check with
diode mode), − on EC2's negative leg. Keeps the reverse-polarity diode in circuit.

## Still to find

- [ ] Apple MFi auth chip. Not seen on either side yet. If there is none, the
      stock firmware authenticates in software (an embedded key), so the CarPlay
      binary needs no I²C chip at all.
- [ ] Full board name (the "…-MB" silkscreen)
- [x] RX: J6 pin 2 (see J6 row)
- [ ] LCD panel label and touch controller (GT9xx?)
- [ ] Connectors: camera input, AUX out, power harness pins ("RL" pad = reverse trigger?)
