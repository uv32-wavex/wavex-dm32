// the signalling bursts of P25 Phase 2 (p25p2sig.c): made here, with errors, and read back
#include <stdio.h>
#include <string.h>
#include "../src/p25p2.h"
// the encoder, for the test: the PDU (its CRC put in) with its Reed-Solomon parity as a burst's symbols
static uint32_t mul(uint32_t a, uint32_t b) { uint32_t r = 0; for (; b; b >>= 1) { if (b & 1) r ^= a; a <<= 1; if (a & 64) a ^= 0x43; } return r; }
static void p25p2_sig_make(uint8_t *d, int facch, uint8_t *b)
{
	uint8_t w[58] = { 0 }, g[29] = { 1 }, par[29] = { 0 }; int k = facch ? 26 : 30, info = 6 * k - 12, i = 0; uint32_t c = 0, x = 1;
	for (int j = 0; j < info; j++) { uint32_t f = (c >> 11 ^ b[j >> 3] >> (7 - (j & 7))) & 1; c = (c << 1 & 0xFFF) ^ (f ? 0x897 : 0); }
	for (int j = 0; j < 12; j++) { int p = info + j; b[p >> 3] = (uint8_t)((b[p >> 3] & ~(0x80 >> (p & 7))) | ((~c >> (11 - j) & 1) << (7 - (p & 7)))); }
	for (int j = 0; j < 6 * k; j++) w[j / 6] = (uint8_t)(w[j / 6] << 1 | (b[j >> 3] >> (7 - (j & 7)) & 1));
	for (int j = 1; j <= 28; j++) { x = mul(x, 2); for (int q = j; q > 0; q--) g[q] ^= (uint8_t)mul(g[q - 1], x); }		// highest power first
	for (int j = 0; j < k; j++) { uint32_t f = w[j] ^ par[0]; for (int q = 0; q < 28; q++) par[q] = (uint8_t)(par[q + 1] ^ mul(f, g[q + 1])); }
	memcpy(w + k, par, 28);
	for (int s = 11; s <= 168; s++) if (s != 47 && s != 132 && !(facch && s >= 79 && s <= 99)) { d[s] = w[i / 3] >> (4 - 2 * (i % 3)) & 3; i++; }
}
static int fails;
static void check(const char *what, int ok) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); fails += !ok; }
static uint32_t rs = 12345; static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static p2sig_t sg;
static int ask(int facch, const uint8_t *pdu, int nerr, int *crypt)	// nerr: 6-bit symbols spoiled on the air
{
	uint8_t d[170], b[24]; int at[60], n = 0;
	for (int i = 0; i < 170; i++) d[i] = (uint8_t)(rnd() & 3);
	memcpy(b, pdu, 24); p25p2_sig_make(d, facch, b);
	for (int s = 11; s <= 168; s++) if (!(s == 47 || s == 132 || (facch && s >= 79 && s <= 99))) { if (n % 3 == 0) at[n / 3] = s; n++; }
	for (int e = 0; e < nerr; e++) d[at[(e * 7 + 2) % (n / 3)]] ^= 1 + rnd() % 3;
	int op = p25p2_sig(d, facch, &sg); *crypt = sg.crypt; return op;
}
int main(void)
{
	int c;
	uint8_t ptt[24] = { P2_MAC_PTT << 5 | 7 << 2 }; ptt[10] = 0x80; ptt[13] = 0x12; ptt[14] = 0xD6; ptt[15] = 0x87; ptt[16] = 3; ptt[17] = 0xE8;
	uint8_t act[24] = { P2_MAC_ACTIVE << 5, 0x01, 0x04, 3, 0xE8, 0x12, 0xD6, 0x87 };	// group voice channel user: options 04, talk group 1000
	uint8_t end[24] = { P2_MAC_END << 5 };
	for (int f = 0; f < 2; f++) {
		int cap = f ? 9 : 11, bad = 0;
		for (int e = 0; e <= cap; e++) for (int k = 0; k < 50; k++) if (ask(f, ptt, e, &c) != P2_MAC_PTT || c != 1) bad++;
		check(f ? "FACCH: clear, read with up to 9 symbols wrong" : "SACCH: clear, read with up to 11 symbols wrong", !bad);
		ptt[10] = 0x84; check("an encrypted transmission", ask(f, ptt, 2, &c) == P2_MAC_PTT && c == 2); ptt[10] = 0x80;
		check("in a call: its service options say clear", ask(f, act, 2, &c) == P2_MAC_ACTIVE && c == 1);
		check("... its talk group and radio", sg.tg == 1000 && sg.src == 1234567);
		ask(f, ptt, 1, &c); check("a transmission's talk group and radio", sg.tg == 1000 && sg.src == 1234567);
		uint8_t mot[24] = { P2_MAC_ACTIVE << 5, 0x80, 0x90, 0x40, 3, 0xE8, 0x12, 0xD6, 0x87 };
		check("a patch's, protected", ask(f, mot, 0, &c) == P2_MAC_ACTIVE && c == 2 && !sg.tg && sg.src == 1234567);
		act[2] = 0x44; check("... or protected", ask(f, act, 2, &c) == P2_MAC_ACTIVE && c == 2); act[2] = 0x04;
		uint8_t odd[24] = { P2_MAC_ACTIVE << 5, 0x3F, 0x01, 0x04 };
		check("another message: nothing said", ask(f, odd, 0, &c) == P2_MAC_ACTIVE && c == 0);
		check("the end says nothing about encryption", ask(f, end, 0, &c) == P2_MAC_END && c == 0);
	}
	int taken = 0; uint8_t d[170];
	for (int k = 0; k < 300000; k++) { for (int i = 0; i < 170; i++) d[i] = (uint8_t)(rnd() & 3); if (p25p2_sig(d, k & 1, &sg) >= 0 || sg.crypt || sg.tg || sg.src) taken++; }
	check("300,000 bursts of noise: none taken", !taken);
	printf("p25p2sig_test: %d failed\n", fails); return fails != 0;
}
