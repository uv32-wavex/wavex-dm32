// P25 Phase 2 receive on made-up calls (random voice): clear voice is played, encrypted never
#include <stdio.h>
#include "../src/p25p2.h"
#include "../src/ambe.h"
static int fails;
static void check(const char *what, int ok) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); fails += !ok; }
static int play(const char *file, int slot, int *bad, int *enc)
{
	static int16_t x[256], mem[P25P2_RING]; FILE *f = fopen(file, "rb"); int n, got = 0; uint8_t fr[9], b[49];
	if (!f) { perror(file); return -1; }
	p25p2_mem(mem); p25p2_start(0x12345, 0x123, 0x293, slot); *bad = *enc = 0;
	while ((n = (int)fread(x, 2, 256, f)) > 0) {
		p25p2_samples(x, n); *enc |= p25p2.enc;
		while (p25p2_frame(fr)) { int e0, r = ambe_decode_e0(fr, b, &e0); got++; *bad += r < 0 || r > 5; }
	}
	fclose(f); return got;
}
int main(void)
{
	int bad, enc, n = play("tests/data/p2-clear.raw", 1, &bad, &enc);
	check("a clear call: nearly all of its 126 voice frames played", n >= 110 && n <= 126); check("none beyond correction", !bad); check("not taken for encrypted", !enc);
	n = play("tests/data/p2-clear.raw", 0, &bad, &enc); check("the other time slot: nothing", n == 0);
	n = play("tests/data/p2-encrypted.raw", 1, &bad, &enc); check("an encrypted call: not one frame played", n == 0); check("and known as encrypted", enc);
	n = play("tests/data/p2-clear-then-encrypted.raw", 1, &bad, &enc); check("clear, then encrypted: only the clear part (72 frames)", n >= 60 && n <= 72); check("the change is noticed", enc);
	// with the call's setup on the air first (p25p2sig.c), and a call in the other time slot
	n = play("tests/data/p2-setup-clear.raw", 1, &bad, &enc); check("a clear call's setup: every one of its 90 frames played, from the first", n == 90 && !enc);
	n = play("tests/data/p2-setup-alone.raw", 1, &bad, &enc); check("the same with nothing in the other time slot (the site's markers give the place)", n == 90 && !enc);
	check("its talk group and radio", p25p2_tg == 1000 && p25p2_src == 1234567);
	n = play("tests/data/p2-setup-encrypted.raw", 1, &bad, &enc); check("an encrypted call's setup: nothing played", n == 0 && enc);
	n = play("tests/data/p2-setup-clear-stale.raw", 1, &bad, &enc); check("a clear setup, no voice, then an encrypted call without one: nothing played", n == 0 && enc);
	n = play("tests/data/p2-setup-clear-lie.raw", 1, &bad, &enc); check("a setup that says clear for encrypted voice: stopped by the encryption sync", n <= 28 && enc);
	printf("p25p2_test: %d failed\n", fails); return fails != 0;
}
