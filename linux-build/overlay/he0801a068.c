/* SPDX-License-Identifier: GPL-2.0 */
/* BQCC 10.26" panel (600x1600 MIPI DSI, 4 lanes, Sitronix ST77xx / ST7703-like).
 *
 * Replaces Allwinner's he0801a068.c in the Tina disp2 driver: the stock BQCC firmware
 * also names its panel driver "he0801a068", so the name, Kconfig and panel list stay.
 * The init sequence is the stock firmware's [mipi_reg] table (bqcc_panel_init.h).
 * There is no panel reset GPIO on this board (stock lcd_gpio_0..9 are the DSI pins),
 * and no PMU-controlled panel supply.
 */
#include "he0801a068.h"

struct bqcc_cmd {
	u8 cmd;
	u8 len;
	const u8 *para;
	u16 delay_ms;
};

#include "bqcc_panel_init.h"

static void lcd_power_on(u32 sel);
static void lcd_power_off(u32 sel);
static void lcd_bl_open(u32 sel);
static void lcd_bl_close(u32 sel);
static void lcd_panel_init(u32 sel);
static void lcd_panel_exit(u32 sel);

static void lcd_cfg_panel_info(struct panel_extend_para *info)
{
	/* lcd_gamma_en and lcd_cmap_en are 0: nothing to set up. */
}

static s32 lcd_open_flow(u32 sel)
{
	LCD_OPEN_FUNC(sel, lcd_power_on, 10);
	LCD_OPEN_FUNC(sel, lcd_panel_init, 10);
	LCD_OPEN_FUNC(sel, sunxi_lcd_tcon_enable, 50);
	LCD_OPEN_FUNC(sel, lcd_bl_open, 0);
	return 0;
}

static s32 lcd_close_flow(u32 sel)
{
	LCD_CLOSE_FUNC(sel, lcd_bl_close, 0);
	LCD_CLOSE_FUNC(sel, sunxi_lcd_tcon_disable, 0);
	LCD_CLOSE_FUNC(sel, lcd_panel_exit, 200);
	LCD_CLOSE_FUNC(sel, lcd_power_off, 20);
	return 0;
}

static void lcd_power_on(u32 sel)
{
	sunxi_lcd_pin_cfg(sel, 1);	/* PD0..PD9 -> DSI */
	sunxi_lcd_delay_ms(50);
}

static void lcd_power_off(u32 sel)
{
	sunxi_lcd_pin_cfg(sel, 0);
}

static void lcd_bl_open(u32 sel)
{
	sunxi_lcd_pwm_enable(sel);
	sunxi_lcd_backlight_enable(sel);
}

static void lcd_bl_close(u32 sel)
{
	sunxi_lcd_backlight_disable(sel);
	sunxi_lcd_pwm_disable(sel);
}

static void lcd_panel_init(u32 sel)
{
	u32 i;

	sunxi_lcd_dsi_clk_enable(sel);
	sunxi_lcd_delay_ms(20);
	for (i = 0; i < ARRAY_SIZE(bqcc_init_seq); i++) {
		const struct bqcc_cmd *c = &bqcc_init_seq[i];

		sunxi_lcd_dsi_dcs_write(sel, c->cmd, (u8 *)c->para, c->len);
		if (c->delay_ms)
			sunxi_lcd_delay_ms(c->delay_ms);
	}
	pr_info("bqcc-panel: sent %u init commands\n", (u32)ARRAY_SIZE(bqcc_init_seq));
}

static void lcd_panel_exit(u32 sel)
{
	sunxi_lcd_dsi_dcs_write_0para(sel, 0x28);	/* display off */
	sunxi_lcd_delay_ms(20);
	sunxi_lcd_dsi_dcs_write_0para(sel, 0x10);	/* sleep in */
	sunxi_lcd_delay_ms(120);
}

static s32 lcd_user_defined_func(u32 sel, u32 para1, u32 para2, u32 para3)
{
	return 0;
}

struct __lcd_panel he0801a068_panel = {
	.name = "he0801a068",
	.func = {
		.cfg_panel_info = lcd_cfg_panel_info,
		.cfg_open_flow = lcd_open_flow,
		.cfg_close_flow = lcd_close_flow,
		.lcd_user_defined_func = lcd_user_defined_func,
	},
};
