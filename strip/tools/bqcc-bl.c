/* bqcc-bl: switch the BQCC panel backlight via the sunxi display driver (/dev/disp).
 * The backlight is PWM7 + enable pin PG15, owned by the display driver, so it is switched with the
 * driver's own ioctls (values from lichee/linux-5.4/include/video/sunxi_display2.h).
 * Usage: bqcc-bl on | off | lcdon | lcdoff | <0-255>
 *   on/off: backlight only; lcdon/lcdoff: whole panel (sleep + panel power + backlight, re-init on);
 *   number: brightness */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define DISP_DEVICE_SWITCH         0x0F    /* a[1] = output type: 0 none (panel off), 1 LCD */
#define DISP_LCD_SET_BRIGHTNESS    0x102
#define DISP_LCD_BACKLIGHT_ENABLE  0x104
#define DISP_LCD_BACKLIGHT_DISABLE 0x105

int main(int argc, char **argv)
{
	if (argc != 2) { fprintf(stderr, "usage: %s on|off|lcdon|lcdoff|0-255\n", argv[0]); return 2; }
	int fd = open("/dev/disp", O_RDWR);
	if (fd < 0) { perror("/dev/disp"); return 1; }
	unsigned long a[4] = {0, 0, 0, 0};          /* a[0] = screen 0 */
	int rc;
	if (!strcmp(argv[1], "on")) rc = ioctl(fd, DISP_LCD_BACKLIGHT_ENABLE, a);
	else if (!strcmp(argv[1], "off")) rc = ioctl(fd, DISP_LCD_BACKLIGHT_DISABLE, a);
	else if (!strcmp(argv[1], "lcdon")) { a[1] = 1; rc = ioctl(fd, DISP_DEVICE_SWITCH, a); }
	else if (!strcmp(argv[1], "lcdoff")) { a[1] = 0; rc = ioctl(fd, DISP_DEVICE_SWITCH, a); }
	else { a[1] = strtoul(argv[1], NULL, 0); rc = ioctl(fd, DISP_LCD_SET_BRIGHTNESS, a); }
	if (rc < 0) { perror("ioctl"); return 1; }
	close(fd);
	return 0;
}
