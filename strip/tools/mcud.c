/* mcud: keeps the BQCC companion MCU happy so it does not cut the SoC's power (~150 s after boot).
 *
 * Protocol (decoded from the stock Melis log, see BRINGUP.md): UART1 (PG12/PG13), 115200 8N1.
 * Frame: 02, class (0x80 = SoC->MCU and replies, 0x81 = MCU-initiated), cmd, len, payload, XOR of bytes 1..
 * Handshake: SoC sends A4 (no payload), MCU answers A4 with 10 bytes and starts pinging.
 * Keep-alive: MCU sends 81 B2 [00 CE 00 00 00 00] every ~6 s, SoC answers 80 B0 [CE 00 00 00 00].
 * If no ping arrives for 20 s, the handshake is repeated. Other MCU frames are only logged.
 * Button: a short press of the unit's push button arrives as an extra 81 B2 [00 01 00 00 00 00]
 * (a long press sends nothing). It is answered like a ping, and mcud runs BUTTON_HOOK
 * (stock firmware: screen off/on). Presses within 1 s of the previous one are ignored.
 *
 * Usage: mcud [DEV] [-v]     (default /dev/ttyS1; -v logs every frame)
 */
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#define BUTTON_HOOK "/usr/libexec/bqcc-button"

static int fd, verbose;

static void run_hook(void)
{
	if (access(BUTTON_HOOK, X_OK)) { printf("mcud: button pressed (no %s)\n", BUTTON_HOOK); fflush(stdout); return; }
	pid_t p = fork();
	if (p == 0) {
		close(fd);
		setsid();
		execl(BUTTON_HOOK, BUTTON_HOOK, "short", (char *)NULL);
		_exit(127);
	}
	printf("mcud: button pressed, ran %s\n", BUTTON_HOOK);
	fflush(stdout);
}

static long now_s(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec;
}

static void log_frame(const char *dir, const unsigned char *f, int n)
{
	printf("mcud: %s", dir);
	for (int i = 0; i < n; i++) printf(" %02x", f[i]);
	printf("\n");
	fflush(stdout);
}

static void send_frame(unsigned char cmd, const unsigned char *p, int n)
{
	unsigned char f[260], x = 0;
	f[0] = 2; f[1] = 0x80; f[2] = cmd; f[3] = (unsigned char)n;
	memcpy(f + 4, p, n);
	for (int i = 1; i < n + 4; i++) x ^= f[i];
	f[n + 4] = x;
	if (write(fd, f, n + 5) != n + 5) perror("mcud: write");
	if (verbose) log_frame("TX", f, n + 5);
}

int main(int argc, char **argv)
{
	const char *dev = "/dev/ttyS1";
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "-v")) verbose = 1;
		else dev = argv[i];
	}
	fd = open(dev, O_RDWR | O_NOCTTY);
	if (fd < 0) { perror(dev); return 1; }
	struct termios t;
	tcgetattr(fd, &t);
	cfmakeraw(&t);
	t.c_cflag |= CLOCAL | CREAD;
	t.c_cflag &= ~CRTSCTS;
	cfsetispeed(&t, B115200);
	cfsetospeed(&t, B115200);
	tcsetattr(fd, TCSANOW, &t);
	tcflush(fd, TCIOFLUSH);
	signal(SIGCHLD, SIG_IGN);                        /* hook children are reaped automatically */

	unsigned char buf[600];
	int n = 0;
	long last_ping = 0, last_hello = 0, pings = 0, last_button = -10;
	for (;;) {
		long now = now_s();
		if (now - last_ping > 20 && now - last_hello > 5) {
			send_frame(0xa4, NULL, 0);
			last_hello = now;
			printf("mcud: handshake (A4) sent\n");
			fflush(stdout);
		}
		struct pollfd p = {fd, POLLIN, 0};
		if (poll(&p, 1, 1000) <= 0) continue;
		int k = read(fd, buf + n, sizeof buf - n);
		if (k <= 0) continue;
		n += k;
		/* parse as many complete frames as possible */
		for (;;) {
			int s = 0;
			while (s < n && buf[s] != 2) s++;
			if (s) { memmove(buf, buf + s, n - s); n -= s; }
			if (n < 5) break;
			int len = buf[3], tot = len + 5;
			if ((buf[1] != 0x80 && buf[1] != 0x81) || tot > (int)sizeof buf) { memmove(buf, buf + 1, --n); continue; }
			if (n < tot) break;
			unsigned char x = 0;
			for (int i = 1; i < tot; i++) x ^= buf[i];
			if (x) { memmove(buf, buf + 1, --n); continue; }  /* bad checksum: resync */
			if (buf[1] == 0x81 && buf[2] == 0xb2 && len >= 2) {
				send_frame(0xb0, buf + 5, len - 1);           /* echo payload minus first byte */
				last_ping = now_s();
				if (++pings == 1 || pings % 100 == 0) { printf("mcud: keep-alive ok (%ld pings)\n", pings); fflush(stdout); }
				if (verbose) log_frame("RX", buf, tot);
				if (buf[5] == 0x01 && now_s() - last_button >= 1) {   /* push button */
					last_button = now_s();
					run_hook();
				}
			} else {
				if (buf[1] == 0x80 && buf[2] == 0xa4) { last_ping = now_s(); }  /* handshake answered */
				log_frame("RX", buf, tot);
			}
			memmove(buf, buf + tot, n - tot);
			n -= tot;
		}
	}
}
