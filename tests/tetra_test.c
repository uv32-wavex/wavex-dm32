// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 EA1NK (the Reed-Muller (30,14) decoder by syndrome, and its test)
// TETRA downlink (src/tetra): a made-up cell is coded, modulated (pi/4-DQPSK, root raised cosine 0.35), turned into
// an FM discriminator's 32 kHz samples and received back; then the parser gets blocks of noise with a right CRC
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tetra/tetra_dl.h"
#include "tetra/tetra_fm.h"
#include "tetra/tetra_sds.h"
#include "tetra_signal.h"

static int checks, failures;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define MCC	901
#define MNC	9999
#define CC	17
#define BURSTS	300
#define GROUP	1234567u
#define TALKER	7654321u
#define MARKER	21

static uint8_t tx[BURSTS * 510];
static uint32_t ntx;

static uint32_t cell_code(void) { return (((uint32_t)MCC << 20 | (uint32_t)MNC << 6 | CC) << 2) | 3u; }

// The access assignment, Reed-Muller (30,14) coded
static void aach(unsigned v, uint8_t *b)
{
	// Rows of 8.2.3.2's generator, first parity bit on top
	static const char *const row[14] = {
		"1001101101100000", "0010110111100000", "1111110000100000", "1110000000111100",
		"1001100000111010", "0101010000110110", "0010110000101110", "1111111111011111",
		"1000001100111001", "0100001010110101", "0010000110101101", "0001001001110011",
		"0000100101101011", "0000010011100111",
	};
	uint8_t p[16] = { 0 };

	for (unsigned i = 0; i < 14; i++) {
		b[i] = (v >> (13 - i)) & 1u;
		for (unsigned j = 0; j < 16; j++)
			p[j] ^= b[i] & (uint8_t)(row[i][j] - '0');
	}
	memcpy(b + 14, p, 16);
	scramble(b, 30, cell_code());
}

static uint8_t *burst_new(void)
{
	uint8_t *b = tx + ntx;

	for (unsigned i = 0; i < 510; i++)
		b[i] = rnd() & 1u;
	ntx += 510;
	return b;
}

static void sync_burst(unsigned tn, unsigned fn, unsigned mn)
{
	static const uint8_t null[124];
	uint8_t *b = burst_new(), d[60] = { 0 };

	bits_put(d, 4, CC, 6);
	bits_put(d, 10, tn - 1, 2);
	bits_put(d, 12, fn, 5);
	bits_put(d, 17, mn, 6);
	bits_put(d, 31, MCC, 10);
	bits_put(d, 41, MNC, 14);
	encode(d, 120, 11, 3, b + 94);
	encode(null, 216, 101, cell_code(), b + 282);	// WaveX: its second half, a null PDU
	train(b + 214, 0x30673A7067ull, 38);
}

static void normal_burst(const uint8_t *full, const uint8_t *h1, const uint8_t *h2, unsigned access)
{
	uint8_t *b = burst_new(), c[432], a[30];

	if (full) {
		encode(full, 432, 103, cell_code(), c);
		memcpy(b + 14, c, 216);
		memcpy(b + 282, c + 216, 216);
	}
	if (h1)
		encode(h1, 216, 101, cell_code(), b + 14);
	if (h2)
		encode(h2, 216, 101, cell_code(), b + 282);
	aach(access, a);
	memcpy(b + 230, a, 14);
	memcpy(b + 266, a + 14, 16);
	train(b + 244, h1 ? 0x1E90DEu : 0x343A74u, 22);
}

static void build(void)
{
	uint8_t si[124] = { 0 }, mr[268] = { 0 }, enc[268] = { 0 };
	unsigned p, t0;

	ntx = 0;
	bits_put(si, 0, 2, 2);			// broadcast, SYSINFO
	bits_put(si, 4, 3621, 12);		// 490.525 MHz: band 4, 12.5 kHz up
	bits_put(si, 16, 4, 4);
	bits_put(si, 20, 3, 2);
	bits_put(si, 82, 4242, 14);

	// MAC-RESOURCE: group + usage marker, channel allocation, D-TX-GRANTED with the talker
	bits_put(mr, 13, 6, 3);
	p = bits_put(mr, 16, GROUP, 24);
	p = bits_put(mr, p, MARKER, 6);
	p = bits_put(mr, p, 0, 2);
	p = bits_put(mr, p, 1, 1);		// allocation: replace, timeslot 2, both ways, no extension
	p = bits_put(mr, p, 0, 2);
	p = bits_put(mr, p, 4, 4);
	p = bits_put(mr, p, 3, 2);
	p = bits_put(mr, p, 0, 2);
	p = bits_put(mr, p, 3621, 12);
	p = bits_put(mr, p, 0, 1);
	p = bits_put(mr, p, 1, 2);
	t0 = p = bits_put(mr, p, 2, 4) - 0;	// monitoring pattern's end is here: BL-UDATA
	p = bits_put(mr, p, 2, 3);
	p = bits_put(mr, p, TETRA_D_TX_GRANTED, 5);
	p = bits_put(mr, p, 777, 14);
	p = bits_put(mr, p, 0, 5);
	p = bits_put(mr, p, 1, 1);
	p = bits_put(mr, p, 0, 1);
	p = bits_put(mr, p, 1, 1);
	p = bits_put(mr, p, 1, 2);
	p = bits_put(mr, p, TALKER, 24);
	(void)t0;
	if (p & 7u) {				// fill bits to the octet
		mr[2] = 1;
		mr[p++] = 1;
		while (p & 7u)
			p++;
	}
	bits_put(mr, 7, p / 8, 6);

	memcpy(enc, mr, sizeof enc);		// the same under air interface encryption
	bits_put(enc, 4, 2, 2);

	for (unsigned i = 0; i < BURSTS; i++) {
		unsigned tn = i % 4 + 1, fn = i / 4 % 18 + 1, mn = i / 72 + 1;

		if (tn == 1 && i % 8 == 0)
			sync_burst(tn, fn, mn);
		else if (tn == 1)
			normal_burst(i % 16 == 4 ? mr : enc, NULL, NULL, 0);
		else if (tn == 2 && fn != 18)	// frame 18 is control on every timeslot
			normal_burst(NULL, NULL, NULL, 1u << 12 | MARKER << 6 | MARKER);
		else if (tn == 3)
			normal_burst(NULL, si, si, 0);
		else
			normal_burst(mr, NULL, NULL, 1u << 12 | 1u << 6);
	}
}

static struct {
	unsigned n, clear, encr, bad;
} seen;

static void on_res(void *ctx, const tetra_res_t *r)
{
	(void)ctx;
	seen.n++;
	if (r->ssi != GROUP || r->usage_marker != MARKER || r->addr_type != 6)
		seen.bad++;
	if (r->enc) {
		seen.encr++;
		if (r->alloc || r->party || r->pdu != TETRA_PDU_NONE)
			seen.bad++;		// ciphertext read as clear
	} else {
		seen.clear++;
		if (!r->alloc || r->timeslots != 4 || r->carrier != 3621 || r->pdu != TETRA_D_TX_GRANTED ||
		    r->call_id != 777 || r->party != TALKER)
			seen.bad++;
	}
}

static void receive(double counts, double off_hz, double noise, bool good)
{
	static int16_t pcm[BURSTS * 510];
	static tetra_fm_t fm;
	static tetra_dl_t dl;
	uint8_t d[64];
	unsigned n = modulate(tx, ntx, NULL, NULL, 0, pcm, counts, off_hz, noise);

	memset(&seen, 0, sizeof seen);
	CHECK(tetra_fm_open(&fm, 32000, 500, NULL, 0), "open");
	tetra_dl_init(&dl, on_res, NULL);
	for (unsigned i = 0; i + 64 <= n; i += 64) {
		unsigned k = tetra_fm_rx(&fm, pcm + i, 64, d);

		for (unsigned j = 0; j < k; j++)
			tetra_dl_rx(&dl, d[j]);
	}
	if (!good) {
		CHECK(seen.bad == 0, "noise: %u wrong resources", seen.bad);
		return;
	}
	CHECK(dl.valid && dl.mcc == MCC && dl.mnc == MNC && dl.cc == CC, "cell %u/%u/%u", dl.mcc, dl.mnc, dl.cc);
	CHECK(dl.sysinfo && dl.main_hz == 490537500u && dl.la == 4242, "sysinfo %u Hz LA %u", dl.main_hz, dl.la);
	CHECK(dl.bursts > BURSTS - 12 && dl.crc_bad == 0 && dl.crc_good > 250, "%u bursts, crc %u good %u bad", dl.bursts,
	      dl.crc_good, dl.crc_bad);
	CHECK(dl.time_ok && dl.slot[0] == 2 && dl.slot[1] == MARKER && dl.slot[2] == 2 && dl.slot[3] == 1,
	      "timeslots %u %u %u %u", dl.slot[0], dl.slot[1], dl.slot[2], dl.slot[3]);
	CHECK(dl.traffic > 50, "%u traffic slots", dl.traffic);
	CHECK(seen.clear > 70 && seen.encr > 10 && seen.bad == 0, "resources: %u clear, %u encrypted, %u wrong", seen.clear,
	      seen.encr, seen.bad);
	CHECK(abs(tetra_fm_off_hz(&fm) - (int)off_hz) < 150, "offset %d for %.0f Hz", tetra_fm_off_hz(&fm), off_hz);
}

static void testNoiseBlocks(void)
{
	static tetra_dl_t dl;
	uint8_t d[268];

	tetra_dl_init(&dl, NULL, NULL);
	for (unsigned k = 0; k < 60; k++) {
		ntx = 0;
		sync_burst(1, 1, 1);
		while (ntx < sizeof tx - 510) {
			for (unsigned i = 0; i < sizeof d; i++)
				d[i] = rnd() & 1u;
			d[0] = 0;			// MAC-RESOURCE, or a fragment
			d[4] = d[5] = 0;		// clear: the parser goes all the way
			d[1] = (rnd() & 3u) == 0;
			if (rnd() & 1u)
				normal_burst(d, NULL, NULL, 0);
			else
				normal_burst(NULL, d, d + 124, 0);
		}
		for (unsigned i = 0; i < ntx / 2; i++)
			tetra_dl_rx(&dl, (uint8_t)(tx[2 * i] * 2 + tx[2 * i + 1]));
	}
	CHECK(dl.crc_good > 15000 && dl.resources > 1500 && dl.nb_n <= TETRA_NB_MAX, "%u blocks, %u resources", dl.crc_good,
	      dl.resources);
}

// Short data (14.7.1.10) on a control timeslot: a text that fits one MAC-RESOURCE, and a longer one in a first fragment
// and a MAC-END (21.4.3.3); the sender comes from the D-SDS-DATA, the address from the MAC header
#define SDS_TO		9001u
#define SDS_FROM	2141144u
static const char sds_short[] = "Hola";
static const char sds_long[] = "Prueba de SDS fragmentado desde EA1NK";
static const char sds_bad[] = "Mala";		// with a wrong frame check sequence: never shown

static struct {
	unsigned short_n, long_n, bad, refused;
} sds_seen;

static void on_sds_res(void *ctx, const tetra_res_t *r)
{
	tetra_sds_t o;

	(void)ctx;
	if (r->pdu != TETRA_D_SDS_DATA)
		return;
	if (!tetra_sds_decode(r, &o))
		sds_seen.refused++;
	else if (o.from != SDS_FROM || o.to != SDS_TO)
		sds_seen.bad++;
	else if (strcmp(o.text, sds_short) == 0)
		sds_seen.short_n++;
	else if (strcmp(o.text, sds_long) == 0)
		sds_seen.long_n++;
	else
		sds_seen.bad++;
}

// The LLC's frame check sequence (annex C) as CRC-32/MPEG-2 computes it (all ones at first, most significant bit first),
// complemented
static uint32_t fcs(const uint8_t *b, unsigned from, unsigned to)
{
	uint32_t c = 0xFFFFFFFFu;

	for (unsigned i = from; i < to; i++)
		c = (c << 1) ^ (((c >> 31) ^ b[i]) & 1u ? 0x04C11DB7u : 0u);
	return ~c;
}

// The TM-SDU: BL-UDATA (with its frame check sequence: llc 6), CMCE, D-SDS-DATA with simple text in Latin 1
static unsigned sds_sdu(uint8_t *b, unsigned p, const char *text, unsigned llc)
{
	unsigned n = (unsigned)strlen(text), at;

	p = bits_put(b, p, llc, 4);
	at = p;
	p = bits_put(b, p, 2, 3);
	p = bits_put(b, p, TETRA_D_SDS_DATA, 5);
	p = bits_put(b, p, 1, 2);
	p = bits_put(b, p, SDS_FROM, 24);
	p = bits_put(b, p, 3, 2);
	p = bits_put(b, p, 16 + 8 * n, 11);
	p = bits_put(b, p, 2, 8);
	p = bits_put(b, p, 1, 8);
	for (unsigned i = 0; i < n; i++)
		p = bits_put(b, p, (uint8_t)text[i], 8);
	if (llc == 6)
		p = bits_put(b, p, fcs(b, at, p) ^ (text == sds_bad), 32);
	return p;
}

// MAC-RESOURCE to SDS_TO alone (no allocation): its header ends at bit 43
static unsigned sds_header(uint8_t *b, unsigned li)
{
	unsigned p;

	bits_put(b, 7, li, 6);
	bits_put(b, 13, 1, 3);
	p = bits_put(b, 16, SDS_TO, 24);
	return bits_put(b, p, 0, 3);
}

static unsigned fill(uint8_t *b, unsigned p, unsigned fill_bit)
{
	if (p & 7u) {
		b[fill_bit] = 1;
		b[p++] = 1;
		while (p & 7u)
			p++;
	}
	return p;
}

static void testSds(void)
{
	static int16_t pcm[BURSTS * 510];
	static tetra_fm_t fm;
	static tetra_dl_t dl;
	uint8_t one[268] = { 0 }, bad[268] = { 0 }, first[268] = { 0 }, end[268] = { 0 }, sdu[600] = { 0 }, si[124] = { 0 };
	uint8_t d[64], check[72];
	unsigned p, n, cut = 268 - 43;

	for (unsigned i = 0; i < 9; i++)
		bits_put(check, i * 8, (uint8_t)"123456789"[i], 8);
	CHECK(~fcs(check, 0, 72) == 0x0376E6E7u, "CRC-32/MPEG-2 check value: %08x", ~fcs(check, 0, 72));
	p = fill(one, sds_sdu(one, sds_header(one, 0), sds_short, 6), 2);
	bits_put(one, 7, p / 8, 6);
	p = fill(bad, sds_sdu(bad, sds_header(bad, 0), sds_bad, 6), 2);
	bits_put(bad, 7, p / 8, 6);
	n = sds_sdu(sdu, 0, sds_long, 2);
	CHECK(n > cut && n - cut + 13 <= 268, "the long text takes two slots: %u bits", n);
	sds_header(first, 63);			// a first fragment fills the slot
	memcpy(first + 43, sdu, cut);
	bits_put(end, 0, 1, 2);			// MAC-END
	bits_put(end, 2, 1, 1);
	p = 13;
	memcpy(end + p, sdu + cut, n - cut);
	p = fill(end, p + n - cut, 3);
	bits_put(end, 5, p / 8, 6);

	bits_put(si, 0, 2, 2);
	bits_put(si, 4, 3621, 12);
	bits_put(si, 16, 4, 4);
	bits_put(si, 20, 3, 2);
	bits_put(si, 82, 4242, 14);
	ntx = 0;
	for (unsigned i = 0; i < BURSTS; i++) {
		unsigned tn = i % 4 + 1, fn = i / 4 % 18 + 1, mn = i / 72 + 1;

		if (tn == 1 && i % 8 == 0)
			sync_burst(tn, fn, mn);
		else if (tn == 3)
			normal_burst(NULL, si, si, 0);
		else if (tn == 4 && i / 4 % 7 == 5) {
			normal_burst(NULL, NULL, NULL, 1u << 12 | 1u << 6);	// a block lost between a start and its end
			if (i / 28 % 2)						// ... every other time not even seen
				for (unsigned k = 0; k < 22; k++)
					tx[ntx - 510 + 244 + k] ^= (uint8_t)(k & 1u);
		}
		else if (tn == 4) {
			uint8_t *const seq[7] = { one, first, end, bad, first, NULL, end };

			normal_burst(seq[i / 4 % 7], NULL, NULL, 1u << 12 | 1u << 6);
		}
		else
			normal_burst(NULL, NULL, NULL, 0);
	}
	n = modulate(tx, ntx, NULL, NULL, 0, pcm, 500, 0, 0);
	memset(&sds_seen, 0, sizeof sds_seen);
	CHECK(tetra_fm_open(&fm, 32000, 500, NULL, 0), "open");
	tetra_dl_init(&dl, on_sds_res, NULL);
	for (unsigned i = 0; i + 64 <= n; i += 64) {
		unsigned k = tetra_fm_rx(&fm, pcm + i, 64, d);

		for (unsigned j = 0; j < k; j++)
			tetra_dl_rx(&dl, d[j]);
	}
	// Each of the seven-burst rounds: the text with its right check sequence, and the long one whose parts all came
	CHECK(sds_seen.short_n > 8 && sds_seen.long_n > 8 && sds_seen.bad == 0, "SDS: %u short, %u long, %u wrong",
	      sds_seen.short_n, sds_seen.long_n, sds_seen.bad);
	CHECK(sds_seen.long_n <= sds_seen.short_n + 1, "a long text after a lost block: %u long for %u rounds",
	      sds_seen.long_n, sds_seen.short_n);
	CHECK(sds_seen.refused + 1 >= sds_seen.short_n && sds_seen.refused <= sds_seen.short_n + 1,
	      "the wrong check sequence refused, nothing else: %u for %u rounds", sds_seen.refused, sds_seen.short_n);
}

// A text longer than the reassembly buffer, in a first fragment, three MAC-FRAGs (21.4.3.2) and a MAC-END: its start is
// shown, as much as Messages keeps
static char long_seen[TETRA_SDS_TEXT + 1];
static unsigned long_n;

static void on_long_res(void *ctx, const tetra_res_t *r)
{
	tetra_sds_t o;

	(void)ctx;
	if (r->pdu == TETRA_D_SDS_DATA && tetra_sds_decode(r, &o)) {
		long_n++;
		strcpy(long_seen, o.text);
	}
}

static void testSdsLong(void)
{
	static int16_t pcm[BURSTS * 510];
	static tetra_fm_t fm;
	static tetra_dl_t dl;
	static uint8_t sdu[1600];
	uint8_t slot[5][268], si[124] = { 0 }, d[64];
	char text[140];
	unsigned n, at, p;

	for (unsigned i = 0; i < sizeof text - 1; i++)
		text[i] = (char)('A' + i % 26);
	text[sizeof text - 1] = 0;
	memset(sdu, 0, sizeof sdu);
	memset(slot, 0, sizeof slot);
	n = sds_sdu(sdu, 0, text, 2);
	sds_header(slot[0], 63);
	memcpy(slot[0] + 43, sdu, 268 - 43);
	at = 268 - 43;
	for (unsigned k = 1; k <= 3; k++) {		// MAC-FRAG: type, subtype 0, fill bit, then the slot's rest
		bits_put(slot[k], 0, 1, 2);
		memcpy(slot[k] + 4, sdu + at, 264);
		at += 264;
	}
	CHECK(n > 1024 && n > at && n - at + 13 <= 268, "past the buffer, three MAC-FRAGs and a MAC-END: %u bits", n);
	bits_put(slot[4], 0, 1, 2);
	bits_put(slot[4], 2, 1, 1);
	memcpy(slot[4] + 13, sdu + at, n - at);
	p = fill(slot[4], 13 + n - at, 3);
	bits_put(slot[4], 5, p / 8, 6);

	bits_put(si, 0, 2, 2);
	bits_put(si, 4, 3621, 12);
	bits_put(si, 16, 4, 4);
	bits_put(si, 20, 3, 2);
	bits_put(si, 82, 4242, 14);
	ntx = 0;
	for (unsigned i = 0; i < BURSTS; i++) {
		unsigned tn = i % 4 + 1, fn = i / 4 % 18 + 1, mn = i / 72 + 1;

		if (tn == 1 && i % 8 == 0)
			sync_burst(tn, fn, mn);
		else if (tn == 3)
			normal_burst(NULL, si, si, 0);
		else if (tn == 4)
			normal_burst(slot[i / 4 % 5], NULL, NULL, 1u << 12 | 1u << 6);
		else
			normal_burst(NULL, NULL, NULL, 0);
	}
	n = modulate(tx, ntx, NULL, NULL, 0, pcm, 500, 0, 0);
	CHECK(tetra_fm_open(&fm, 32000, 500, NULL, 0), "open");
	tetra_dl_init(&dl, on_long_res, NULL);
	for (unsigned i = 0; i + 64 <= n; i += 64) {
		unsigned k = tetra_fm_rx(&fm, pcm + i, 64, d);

		for (unsigned j = 0; j < k; j++)
			tetra_dl_rx(&dl, d[j]);
	}
	CHECK(long_n > 6 && strlen(long_seen) == TETRA_SDS_TEXT && strncmp(long_seen, text, TETRA_SDS_TEXT) == 0,
	      "long text: %u, '%s'", long_n, long_seen);
}

// The access assignment's code corrects any three errors (distance 8): the majority vote it had missed one in five
// single errors
static void testRm3014(void)
{
	static const char *const row[14] = {
		"1001101101100000", "0010110111100000", "1111110000100000", "1110000000111100",
		"1001100000111010", "0101010000110110", "0010110000101110", "1111111111011111",
		"1000001100111001", "0100001010110101", "0010000110101101", "0001001001110011",
		"0000100101101011", "0000010011100111",
	};
	unsigned bad[4] = { 0 }, tried3 = 0;

	for (unsigned v = 0; v < 16384; v += 97) {
		uint32_t w = 0;

		for (unsigned i = 0; i < 14; i++) {
			unsigned b = (v >> (13 - i)) & 1u;

			w |= (uint32_t)b << i;
			for (unsigned j = 0; j < 16 && b; j++)
				w ^= (uint32_t)(row[i][j] - '0') << (14 + j);
		}
		bad[0] += tetra_dl_rm3014(w) != v;
		for (unsigned a = 0; a < 30; a++) {
			bad[1] += tetra_dl_rm3014(w ^ 1u << a) != v;
			for (unsigned b = a + 1; b < 30; b++) {
				bad[2] += tetra_dl_rm3014(w ^ 1u << a ^ 1u << b) != v;
				unsigned c = (a * 7u + b * 13u + v) % 30u;

				if (c != a && c != b) {
					bad[3] += tetra_dl_rm3014(w ^ 1u << a ^ 1u << b ^ 1u << c) != v;
					tried3++;
				}
			}
		}
	}
	CHECK(!bad[0] && !bad[1] && !bad[2] && !bad[3] && tried3 > 50000, "Reed-Muller (30,14): up to three errors corrected");
}

int main(void)
{
	static tetra_fm_t fm;
	static const int16_t eq[1] = { 16384 };

	CHECK(!tetra_fm_open(&fm, 8000, 500, NULL, 0), "8 kHz can't carry 18000 symbols/s");
	CHECK(!tetra_fm_open(&fm, 32000, 0, NULL, 0), "no scale");
	CHECK(!tetra_fm_open(&fm, 32000, 500, eq, TETRA_FM_EQ_MAX + 1), "too many taps");
	build();
	receive(500, 0, 0, true);
	receive(500, 1500, 0, true);
	receive(500, -1500, 0, true);
	receive(500, 2000, 0, true);	// the search finds it there, the tracking has no time to
	receive(460, 0, 0, true);	// the scale 8 % low, and high
	receive(540, 0, 0, true);
	receive(500, 0, 60, false);	// mostly noise: nothing made up
	testSds();
	testSdsLong();
	testNoiseBlocks();
	testRm3014();
	printf("tetraTest: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
