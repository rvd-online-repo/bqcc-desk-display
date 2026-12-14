/* Minimal base64 decoder (stdin -> stdout) for the BQCC unit: its busybox has no base64/uudecode.
   Ignores every byte outside the base64 alphabet (newlines, CR, '='). */
#include <unistd.h>
static int val(unsigned char c)
{
	if (c >= 'A' && c <= 'Z') return c - 'A';
	if (c >= 'a' && c <= 'z') return c - 'a' + 26;
	if (c >= '0' && c <= '9') return c - '0' + 52;
	if (c == '+') return 62;
	if (c == '/') return 63;
	return -1;
}
int main(void)
{
	unsigned char in[4096], out[4096];
	unsigned acc = 0;
	int bits = 0;
	ssize_t n;
	while ((n = read(0, in, sizeof in)) > 0) {
		size_t o = 0;
		for (ssize_t i = 0; i < n; i++) {
			int v = val(in[i]);
			if (v < 0) continue;
			acc = (acc << 6) | (unsigned)v;
			bits += 6;
			if (bits >= 8) { bits -= 8; out[o++] = (unsigned char)(acc >> bits); }
		}
		if (o && write(1, out, o) != (ssize_t)o) return 1;
	}
	return n < 0;
}
