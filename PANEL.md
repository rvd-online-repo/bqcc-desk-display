# 10.26" panel: everything needed to drive it from another controller

Source: `sys_config.fex` in the stock firmware (`[lcd0]`, `[mipi_reg]`,
`[ctp_para]`) and the `he0801a068` panel driver in `epos.img`. That driver is
generic: at boot it reads `[mipi_reg] reg0..regN` from the config and sends
each one as a DCS packet (`delaymsN` = wait N ms).

## Display

| Parameter | Value |
|---|---|
| Interface | MIPI DSI, **video mode**, 4 lanes (`lcd_dsi_lane = 4`), RGB888 (`lcd_dsi_format = 0`) |
| Native resolution | **600 × 1600** (portrait panel, mounted landscape) |
| Pixel clock | 60 MHz → 60e6 / (724 × 1636) ≈ **50.7 Hz** |
| Horizontal | active 600, HSYNC 8, HBP 50, HFP 66 (HT 724) |
| Vertical | active 1600, VSYNC 4, VBP 12, VFP 20 (VT 1636) |
| Size | 150 × 94 mm active area (as configured) |
| Driver IC | Sitronix ST77xx family (password `B9 F1 12 87`, ST7703-like register map) |
| Backlight | PWM ch7, 50 kHz, active high, enable on PG15. The LED boost converter sits on the **main board** (U10/U21 + 10 µH inductors), not on the panel |

Raw values: `lcd_ht 724, lcd_hbp 58, lcd_hspw 8, lcd_vt 1636, lcd_vbp 16, lcd_vspw 4`.
Allwinner's `lcd_hbp`/`lcd_vbp` include the sync pulse, so back porch = hbp − hspw
and front porch = total − active − hbp. If the image is shifted, try the other
convention (back porch = 58 / 16).

## Init sequence (`[mipi_reg]`, send in order as DCS long/short writes)

```
B9 F1 12 87                                   ; password / extension command enable
B2 90 05 78
B3 10 10 28 28 03 FF 00 00 00 00
B4 80
B5 0A 0A
B6 72 72                                      ; VCOM
B8 26 22 F0 13
BA 33 81 05 F9 0E 0E 20 00 00 00 00 00 00 00 44 25 00 91 0A 00 00 01 4F 01 00 00 37
                                              ; DSI config: 0x33 = 4 lanes (ST7703: low bits = lanes-1)
BC 47
BF 02 10 00 80 04
C0 73 73 50 50 00 00 12 73 00
C1 65 C0 32 32 77 F4 77 77 CC CC FF FF 11 11 00 00 32
C7 10 00 0A 00 00 00 00 00 ED C7 00 A5
C8 10 40 1E 03
CC 0B                                         ; panel orientation / scan direction
E0 00 09 0E 2A 31 38 45 3B 06 0B 0E 13 15 12 14 11 19 00 09 0E 2A 31 38 45 3B 06 0B 0E 13 15 12 14 11 19   ; gamma
E1 11 11 91 00 00 00 00
E3 07 07 0B 0B 0B 0B 00 00 00 00 FF 84 C0 10
E9 C8 10 07 10 0B 80 38 12 31 23 4F 86 80 38 47 08 00 C0 04 00 00 00 00 C0 04 00 00 00 F8 48 F8 11 33 55 77 31 88 88 88 F8 48 F8 00 22 44 66 20 88 88 88 00 00 00 00 00 00 00 00 00 00 00 00   ; GIP timing
EA 97 12 00 00 00 3C 00 00 00 00 00 00 8F 4A B8 66 44 22 00 02 88 88 88 8F 4A B8 77 55 33 11 13 88 88 88 23 06 00 01 10 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 40 80 38 00 00 00 00 00   ; GIP timing
EF FF FF 01
11                                            ; sleep out
(delay 250 ms)
29                                            ; display on
(delay 50 ms)
```

**For an ESP32-P4** (its DSI has **2 lanes**, up to 1.5 Gbps/lane):
- Bandwidth: 60 MHz × 24 bit = 1.44 Gbps → 720 Mbps/lane on 2 lanes (RGB565: 480 Mbps/lane). Fits.
- The panel must be told to use 2 lanes: change `BA 33 …` to `BA 31 …` (assuming the
  ST7703 register layout; to verify).
- Framebuffer 600×1600×2 B = 1.9 MB in PSRAM. Rotate 90° for landscape (PPA or LVGL rotation).

## Touch

| Parameter | Value |
|---|---|
| Controller | Goodix GT9xx (I²C address **0x5D**), on TWI3 |
| Interrupt | PG07 (falling edge) |
| Reset / wake | PG08 |
| Reports | 1280 × 480, `exchange_x_y = 1`, `revert_x = 1` (map to 1600 × 600) |

ESPHome's `gt911` touchscreen component should work; set the transform to match.

## Cables (photos 7–8)

- **Touch:** separate 6-pin flat cable from the touch FPC to board connector **J2**.
  Touch FPC label `HC-1895-088 / HC-128 GT911 / 0801082A` → **GT911** confirmed.
  Orange FPC silkscreen, partly legible: `HC-128_GT911_V2`, likely pinout
  `1 RST · 2 AVDD · 3 GND · 4 INT · 5 SDA · 6 SCL` (verify with a multimeter).
- **Display:** grey FFC (AWM 20624, 0.5 mm pitch) from the panel's connector to
  board connector **CON2**. Standard FFC, so an off-the-shelf FFC breakout or a
  small adapter PCB can take it. No pinout printed.
- **CON1:** wide connector, empty. Probably for RGB/LVDS panel variants of the same board.
- **J7 (+/−):** 2-pin pads near CON1, purpose unknown (speaker? backlight?).

## Measuring the display FFC pinout (plan)

1. Count the conductors of the grey FFC (likely 30–40).
2. Unit off, multimeter on continuity: mark every CON2 pin that beeps to GND.
3. MIPI pairs: the F133 drives DSI on PD0–PD9 (`lcd_gpio_0..9`). They show up
   as 5 adjacent pin pairs, usually separated by GND pins: CLK±, D0±, D1±, D2±, D3±.
4. Unit on (screen showing an image), measure DC voltage on the remaining pins
   against GND: expect ~1.8 V (IOVCC), ~3.3 V (VCI), a pin that is high only
   when running (RESET), and two high-voltage pins (LED+ ≈ 15–30 V, LED−) for the backlight.
5. Note it per pin number; that's the adapter spec.

## Still unknown (needed for hardware)

- [ ] Panel FPC pinout: number of pins, which are DSI CLK/D0–D3, IOVCC/VCI supply, RESET, LED+/LED−. Photograph the FPC and connector, and note any part number printed on the panel back or FPC
- [ ] Panel supply voltages (typically IOVCC 1.8 V + VCI 3.3 V, or a single 3.3 V)
- [ ] Backlight LED string voltage/current (needs its own boost driver once the main board is gone)
- [ ] Touch FPC: separate connector or shared with the display?

## Linux (verified 2026-12-13)

Works with Tina disp2: `linux-build/overlay/he0801a068.c` sends the stock `[mipi_reg]` table
(`bqcc_panel_init.h`, generated from sys_config), lcd0 = DSI 4 lanes with the stock timings
(`overlay/patch_display_dts.py`). Runs at 51.2 fps; backlight PWM7 pol 1 + PG15 OK; no panel reset GPIO needed.
`/dev/fb0`: 600x1600 RGB565 (virtual 600x3200, double buffer), colours correct (no R/B swap).

Orientation (unit landscape on the desk, 1600 wide x 600 high):
fb row r (0..1599) → screen x = r (left → right); fb column c (0..599) → screen y = 599 − c (column 0 at the bottom).
So a landscape image L(x, y) goes into the framebuffer **rotated 90° clockwise**: fb[r][c] = L(r, 599 − c).
