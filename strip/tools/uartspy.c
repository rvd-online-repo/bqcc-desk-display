/* uartspy DEV BAUD SECONDS [HEX-TO-SEND]
   Raw-reads a UART for SECONDS and prints "t=<ms> <hex>  |ascii|" per burst (gap > 20 ms).
   Optionally writes HEX-TO-SEND (e.g. "55aa0102") first. Built for the BQCC unit (no hexdump/od). */
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
static long now_ms(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000L + t.tv_nsec / 1000000L;
}
static speed_t sp(int b)
{
	switch (b) {
	case 9600: return B9600; case 19200: return B19200; case 38400: return B38400;
	case 57600: return B57600; case 115200: return B115200; case 230400: return B230400;
	case 460800: return B460800; case 500000: return B500000; case 576000: return B576000;
	case 921600: return B921600; case 1000000: return B1000000; case 1500000: return B1500000;
	default: return B115200;
	}
}
static void dump(long t, const unsigned char *b, int n)
{
	printf("t=%6ld n=%3d ", t, n);
	for (int i = 0; i < n; i++) printf("%02x", b[i]);
	printf("  |");
	for (int i = 0; i < n; i++) putchar(b[i] >= 32 && b[i] < 127 ? b[i] : '.');
	printf("|\n");
	fflush(stdout);
}
int main(int argc, char **argv)
{
	if (argc < 4) { fprintf(stderr, "usage: uartspy DEV BAUD SECONDS [HEX]\n"); return 2; }
	int fd = open(argv[1], O_RDWR | O_NOCTTY);
	if (fd < 0) { perror(argv[1]); return 1; }
	struct termios tio;
	tcgetattr(fd, &tio);
	cfmakeraw(&tio);
	tio.c_cflag |= CLOCAL | CREAD;
	tio.c_cflag &= ~CRTSCTS;
	cfsetispeed(&tio, sp(atoi(argv[2])));
	cfsetospeed(&tio, sp(atoi(argv[2])));
	tcsetattr(fd, TCSANOW, &tio);
	tcflush(fd, TCIOFLUSH);
	long t0 = now_ms(), end = t0 + atol(argv[3]) * 1000L;
	if (argc > 4) {
		unsigned char o[512]; int n = 0;
		for (const char *h = argv[4]; h[0] && h[1] && n < 512; h += 2) { char x[3] = {h[0], h[1], 0}; o[n++] = strtoul(x, 0, 16); }
		if (write(fd, o, n) != n) perror("write");
	}
	unsigned char buf[256]; int n = 0; long first = 0;
	while (now_ms() < end) {
		struct pollfd p = {fd, POLLIN, 0};
		int r = poll(&p, 1, 20);
		if (r > 0) {
			if (!n) first = now_ms() - t0;
			int k = read(fd, buf + n, sizeof buf - n);
			if (k > 0) n += k;
			if (n == (int)sizeof buf) { dump(first, buf, n); n = 0; }
		} else if (n) { dump(first, buf, n); n = 0; }
	}
	if (n) dump(first, buf, n);
	return 0;
}
