#!/usr/bin/env python3
"""BQCC display: switch gamadril's board.dts from his 1024x600 RGB panel to our 600x1600 MIPI DSI panel.

Idempotent. Values come from the stock BQCC sys_config.fex [lcd0] (see PANEL.md).
- &lcd0: lcd_if = 4 (DSI), 4 lanes, stock timings, PWM7 backlight, PG15 enable, DSI pins PD0..PD9.
  No "allwinner,opensbi-splash": with lcd_if != 0 OpenSBI's RGB splash/LCD code skips itself too.
- &disp: fb0 600x1600 RGB565 (fits the 8 MB CMA pool double-buffered), no OpenSBI clock override.
Usage: patch_display_dts.py path/to/board.dts
"""
import re
import sys

path = sys.argv[1]
dts = open(path).read()

LCD0 = """&lcd0 {
	/* BQCC 10.26": 600x1600 MIPI DSI video mode, 4 lanes, RGB888 (stock sys_config [lcd0]). */
	lcd_used            = <1>;
	lcd_driver_name     = "he0801a068";
	lcd_backlight       = <128>;
	lcd_if              = <4>;
	lcd_x               = <600>;
	lcd_y               = <1600>;
	lcd_width           = <150>;
	lcd_height          = <94>;
	lcd_dclk_freq       = <60>;
	lcd_pwm_used        = <1>;
	lcd_pwm_ch          = <7>;
	lcd_pwm_freq        = <50000>;
	lcd_pwm_pol         = <1>;
	lcd_pwm_max_limit   = <255>;
	lcd_hbp             = <58>;
	lcd_ht              = <724>;
	lcd_hspw            = <8>;
	lcd_vbp             = <16>;
	lcd_vt              = <1636>;
	lcd_vspw            = <4>;
	lcd_dsi_if          = <0>;
	lcd_dsi_lane        = <4>;
	lcd_dsi_format      = <0>;
	lcd_dsi_te          = <0>;
	lcd_dsi_eotp        = <0>;
	lcd_lvds_if         = <0>;
	lcd_lvds_colordepth = <0>;
	lcd_lvds_mode       = <0>;
	lcd_frm             = <0>;
	lcd_rb_swap         = <0>;
	lcd_hv_clk_phase    = <0>;
	lcd_hv_sync_polarity= <0>;
	lcd_io_phase        = <0x0000>;
	lcd_gamma_en        = <0>;
	lcd_bright_curve_en = <0>;
	lcd_cmap_en         = <0>;
	lcd_fsync_en        = <0>;
	deu_mode            = <0>;
	lcdgamma4iep        = <22>;
	smart_color         = <90>;
	lcd_bl_en = <&pio PG 15 GPIO_ACTIVE_HIGH>;
	pinctrl-0 = <&dsi4lane_pins_a>;
	pinctrl-1 = <&dsi4lane_pins_b>;
};
"""

# 1. Replace the whole &lcd0 { ... }; block (no nested braces inside it).
dts, n = re.subn(r"^&lcd0 \{.*?^\};\n", LCD0, dts, count=1, flags=re.S | re.M)
assert n == 1, "no &lcd0 block found"

# 2. &disp: drop the OpenSBI clock-preserve override, set fb0 to 600x1600 RGB565.
m = re.search(r"^&disp \{.*?^\};\n", dts, flags=re.S | re.M)
assert m, "no &disp block found"
disp = m.group(0)
disp = re.sub(r"\t/\* Preserve OpenSBI's running DE.*?\*/\n", "", disp, flags=re.S)
disp = re.sub(r"\tassigned-clock-parents = .*?;\n", "", disp, flags=re.S)
disp = re.sub(r"\tassigned-clock-rates = .*?;\n", "", disp, flags=re.S)
disp = re.sub(r"(fb0_format\s*=\s*)<\d+>", r"\g<1><10>", disp)
disp = re.sub(r"(fb0_width\s*=\s*)<\d+>", r"\g<1><600>", disp)
disp = re.sub(r"(fb0_height\s*=\s*)<\d+>", r"\g<1><1600>", disp)
dts = dts[:m.start()] + disp + dts[m.end():]

open(path, "w").write(dts)
for key in ("lcd_if", "lcd_driver_name", "fb0_format", "fb0_width", "fb0_height",
            "assigned-clock", "opensbi-splash", "dsi4lane_pins_a"):
    hits = [l.strip() for l in dts.splitlines() if key in l and not l.strip().startswith("*")]
    print(f"{key}: {hits[:3]}")
