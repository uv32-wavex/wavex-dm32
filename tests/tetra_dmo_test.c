// SPDX-License-Identifier: GPL-3.0-or-later
// From DM32-NK (Copyright (c) 2026 M17Forge contributors), with its paths changed; the signal is in tetra_direct_signal.h
// TETRA direct mode (src/tetra: tetra_burst.c, tetra_dmo.c, and their use in tetra_rx.c): made-up calls, each radio with
// its own carrier offset and the channel silent in between, through an FM discriminator and back
#include <stdio.h>
#include "tetra/tetra_rx.h"
#include "tetra_direct_signal.h"

static int checks, failures;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int16_t pcm[SLOTS * 454];

// ---- The bursts and the calls in them ----

static tetra_burst_rx_t rx;
static tetra_dmo_t dmo;
static struct {
	uint32_t last;
	bool any;
	unsigned slots, wrong, talkers, worst_hz;
	uint32_t from[8];
	uint32_t overs;
	unsigned sds_n;
	tetra_sds_t sds[6];
} got;

static void on_sds(void *ctx, const tetra_sds_t *sds)
{
	(void)ctx;
	if (got.sds_n < 6)
		got.sds[got.sds_n] = *sds;
	got.sds_n++;
}

static void on_slot(void *ctx, uint8_t um, const uint8_t slot[54], bool half)
{
	unsigned errs = 0;

	(void)ctx;
	if (um != 1 || half || got.slots >= n_spoken) {
		got.wrong++;
		return;
	}
	for (unsigned i = 0; i < 432; i++)
		errs += tetra_get(slot, i) != spoken[got.slots][i];
	got.slots++;
	got.wrong += errs > 8;
}

static void on_burst(void *ctx, const tetra_burst_t *b)
{
	(void)ctx;
	tetra_dmo_rx(&dmo, b, got.any ? tetra_burst_slots(&rx, got.last, b->at) : 0);
	got.any = true;
	got.last = b->at;
	if (dmo.overs != got.overs && got.talkers < 8) {
		got.overs = dmo.overs;
		got.from[got.talkers++] = dmo.talker;
	}
}

static void receive(double off, double hiss)
{
	unsigned n;

	at += 12;
	n = modulate(bits, at * 510, amp, hz, hiss, pcm, 500, off, 0);
	memset(&got, 0, sizeof got);
	CHECK(tetra_burst_open(&rx, 32000, 500, NULL, 0, on_burst, NULL), "open");
	tetra_dmo_init(&dmo, on_slot, NULL);
	dmo.on_sds = on_sds;
	for (unsigned i = 0; i < n; i += 100)
		tetra_burst_rx(&rx, pcm + i, (uint16_t)(n - i < 100 ? n - i : 100));
}

static const who_t alice = { .msg = SETUP, .dst = GROUP, .src = ALICE, .group = true, .hz = 700 };
static const who_t bob = { .msg = SETUP, .dst = GROUP, .src = BOB, .group = true, .hz = -900 };

static void testCalls(void)
{
	static const double off[] = { 0, 1800, -1800, 3000 };

	clear();
	at = 5;					// not where the receiver starts
	call(alice, 30, TX_CEASED);
	at += 9;
	call(bob, 22, RELEASE);
	for (unsigned i = 0; i < 4; i++) {
		receive(off[i], 0.1);
		CHECK(got.slots == n_spoken && !got.wrong, "%.0f Hz: %u of %u slots, %u wrong", off[i], got.slots, n_spoken,
		      got.wrong);
		CHECK(got.talkers == 2 && got.from[0] == ALICE && got.from[1] == BOB, "%u talkers, %u %u", got.talkers,
		      got.from[0], got.from[1]);
		CHECK(dmo.crc_bad == 0 && dmo.syncs > 16, "%u good %u bad", dmo.crc_good, dmo.crc_bad);
		CHECK(dmo.mcc == 901 && dmo.mnc == 9999 && dmo.group && !dmo.enc && dmo.dst == GROUP, "the call");
		CHECK(!dmo.in_call && !dmo.talking && !dmo.comm, "over");
	}
}

static void testRepeater(void)
{
	who_t a = alice;

	a.comm = VIA_REPEATER;
	clear();
	call(a, 20, TX_CEASED);
	a.msg = OCCUPIED;			// the repeater still says so just after
	sync(at - 1, &a, true);
	receive(0, 0.1);
	CHECK(got.slots == n_spoken && !got.wrong, "once each: %u of %u, %u wrong", got.slots, n_spoken, got.wrong);
	CHECK(dmo.comm == 1 && dmo.relay == REPEATER, "relay %u", dmo.relay);
	CHECK(got.talkers == 1 && dmo.in_call && !dmo.talking, "%u talkers, kept but quiet", got.talkers);
}

static void testLateAndLost(void)
{
	// The set-up not heard: the call's synchronization in a frame 6 gives who it is, and the speech from there on
	clear();
	call(alice, 30, TX_CEASED);
	for (unsigned i = 0; i < 16 * 255; i++)
		amp[i] = 0;
	receive(0, 0.1);
	CHECK(dmo.traffic > 15 && got.talkers == 1 && got.from[0] == ALICE, "%u slots late", dmo.traffic);

	// Cut off in the middle: over after 4 s of nothing
	clear();
	call(alice, 10, TX_CEASED);
	for (unsigned i = (at - 12) * 255; i < at * 255; i++)
		amp[i] = 0;
	receive(0, 0.1);
	CHECK(dmo.talking && rx.locked, "still there");
	at += 300;
	receive(0, 0.1);
	CHECK(!rx.locked, "let go");
	tetra_dmo_quiet(&dmo);
	CHECK(!dmo.in_call && !dmo.talking && !dmo.talker, "and over");
}

static void testNothing(void)
{
	uint8_t s[60] = { 0 }, *b;

	// Static alone
	clear();
	at = SLOTS - 12;
	receive(0, 1);
	CHECK(rx.bursts == 0 && dmo.syncs == 0, "%u bursts in static", rx.bursts);

	// A network's synchronization burst: its system code starts with 0
	clear();
	for (unsigned k = 4; k < 44; k += 8) {
		b = key(k, 0);
		for (unsigned i = 0; i < 80; i++)
			b[14 + i] = i < 8 || i >= 72;
		encode(s, 120, 11, 3, b + 94);
		train(b + 214, 0x30673A7067ull, 38);
		at = k;
	}
	receive(0, 0.1);
	CHECK(dmo.networks == 5 && !dmo.syncs && !dmo.in_call, "%u of a network", dmo.networks);

	// Blocks of noise with a right CRC: the parser stays in its bounds
	tetra_dmo_init(&dmo, NULL, NULL);
	for (unsigned k = 0; k < 20000; k++) {
		uint8_t d[268], c[510] = { 0 };
		tetra_burst_t t = { .type = (uint8_t)(rnd() % 3) };
		uint32_t code = 3;

		for (unsigned i = 0; i < sizeof d; i++)
			d[i] = rnd() & 1u;
		if (t.type == TETRA_BURST_SYNC) {
			d[0] = 1;
			d[4] = d[19] = 0;
			d[5] = k % 16 == 0;
			encode(d, 120, 11, code, c + 34 + 94);
			encode(d + 60, 216, 101, code, c + 34 + 252);
		} else {
			for (unsigned i = 0; i < 432; i++)	// with the call's own scrambling
				c[34 + (i < 216 ? 14 + i : 36 + i)] = tetra_get(dmo.seq, i);
			d[0] = d[8] = 0;
			if (t.type == TETRA_BURST_FULL) {
				uint8_t e[432];

				encode(d, 432, 103, 0, e);
				for (unsigned i = 0; i < 432; i++)
					c[34 + (i < 216 ? 14 + i : 36 + i)] ^= e[i];
			} else {
				uint8_t e[216];

				encode(d, 216, 101, 0, e);
				for (unsigned i = 0; i < 216; i++)
					c[34 + 14 + i] ^= e[i];
			}
		}
		for (unsigned i = 0; i < 510; i++)
			tetra_put(t.bits, i, c[i]);
		tetra_dmo_rx(&dmo, &t, (int32_t)(k % 4));
	}
	CHECK(dmo.crc_good > 8000 && dmo.overs > 100, "%u blocks, %u overs", dmo.crc_good, dmo.overs);
}

// ---- As part of the receiver: what is played, and the view ----

static tetra_rx_t m;
static uint32_t tuned;

static void tune(void *ctx, uint32_t f)
{
	(void)ctx;
	tuned = f;
}

// The signal through the receiver; the view about where the timeslot look is
static void listen(unsigned look, tetra_view_t *v)
{
	unsigned n;

	at += 12;
	n = modulate(bits, at * 510, amp, hz, 0.1, pcm, 500, 0, 0);
	for (unsigned i = 0, now = 1000; i + 640 <= n; i += 640) {
		tetra_rx_samples(&m, pcm + i, 640);
		tetra_rx_tick(&m, now += 20, -90);
		if (i <= look * 453u)
			tetra_rx_view(&m, v);
	}
}

static void testReceiver(void)
{
	who_t w = alice;
	tetra_view_t v;
	tetra_heard_t g;

	CHECK(tetra_rx_open(&m, 48000, 500, NULL, 0, tune, NULL) && !tetra_rx_start_direct(&m, 1, 0), "48 kHz: no direct mode");
	CHECK(tetra_rx_open(&m, 32000, 500, NULL, 0, tune, NULL), "open");
	CHECK(tetra_rx_start_direct(&m, 390500000, 1000) && tuned == 390500000, "tuned %u", tuned);
	clear();
	call(w, 20, TX_CEASED);
	listen(75, &v);
	CHECK(v.direct && !v.network && v.hz == 390500000 && v.mcc == 901 && v.mnc == 9999, "a direct channel");
	CHECK(v.playing && v.ssi == GROUP && v.party == ALICE && !v.held, "heard: %u from %u", v.ssi, v.party);
	CHECK(v.quality == 100 && abs(v.off_hz - 700) < 90, "%u %%, %d Hz", v.quality, v.off_hz);
	tetra_rx_view(&m, &v);
	CHECK(!v.playing && v.held && v.ssi == GROUP && v.last_ssi == GROUP && v.last_party == ALICE, "then kept");
	CHECK(tetra_rx_group(&m, 0, &g) && g.ssi == GROUP && g.party == ALICE && !g.enc, "in the list");

	// Another group marked: shown, not heard. Then this one
	tetra_rx_mark(&m, 5, true);
	tetra_rx_filter(&m, true);
	tetra_rx_start_direct(&m, 390500000, 1000);
	clear();
	call(w, 20, TX_CEASED);
	listen(60, &v);
	CHECK(v.filter && !v.playing && v.ssi == GROUP && !v.enc && !v.held, "not marked");
	tetra_rx_mark(&m, GROUP, true);
	tetra_rx_start_direct(&m, 390500000, 1000);
	at -= 12;
	listen(60, &v);
	CHECK(v.playing && v.ssi == GROUP, "marked");

	// A private call from one who talked in a marked group
	w.group = false;
	w.dst = 42;
	clear();
	call(w, 20, RELEASE);
	listen(60, &v);
	CHECK(v.individual && !v.playing && !v.ssi && !v.party, "a private call: no numbers");
	tetra_rx_private(&m, true);
	at -= 12;
	listen(60, &v);
	CHECK(v.individual && v.playing && v.ssi == 42 && v.party == ALICE, "heard when asked");
	w.src = 43;
	clear();
	call(w, 20, RELEASE);
	listen(60, &v);
	CHECK(v.individual && !v.playing && !v.ssi, "strangers': not");

	// Encrypted end to end, and whole
	tetra_rx_filter(&m, false);
	w = alice;
	w.e2e = true;
	clear();
	call(w, 20, RELEASE);
	listen(60, &v);
	CHECK(v.enc && !v.playing && v.ssi == GROUP, "encrypted");
	w.aie = 1;
	clear();
	call(w, 20, RELEASE);
	listen(40, &v);
	CHECK(v.enc && !v.playing && !v.ssi, "all of it: no group");

	// Back to the network: its receiver starts clean
	tetra_rx_start(&m, 391012500, 5000);
	tetra_rx_view(&m, &v);
	CHECK(!v.direct && tuned == 391012500 && v.hz == 391012500 && !v.cell && m.dl.on_res && !m.dl.bursts, "the network");
	CHECK(v.filter == false && v.marks == 2 && v.private_calls, "the marks stay");
}

// ---- Short data (DM-SDS UDATA, EN 300 396-3 9.5.15, 8.5.4) ----

static uint8_t dsdu[800];		// the message dependent elements and the DM-SDU, one bit a byte

// The CRC-32/MPEG-2 of bits from..to, complemented: the FCS (annex B)
static uint32_t dm_fcs(unsigned from, unsigned to)
{
	uint32_t c = 0xFFFFFFFFu;

	for (unsigned i = from; i < to; i++)
		c = (c << 1) ^ (((c >> 31) ^ dsdu[i]) & 1u ? 0x04C11DB7u : 0u);
	return ~c;
}

// A DMAC-SYNC in timeslot k with the start of the message: n bits of dsdu, the rest in `slots` SCH/F slots after it
static void sds_sync(unsigned k, const who_t *w, unsigned n, unsigned slots, unsigned countdown)
{
	uint8_t s[60] = { 0 }, h[124] = { 0 }, *b = key(k, w->hz);
	unsigned p = 10;

	bits_put(s, 0, 13, 4);
	bits_put(s, 12, k % 4, 2);
	bits_put(s, 14, k / 4 % 18 + 1, 5);
	bits_put(s, 19, w->aie, 2);
	p = bits_put(h, p, 0, 1);		// no fill bits: the slot is full, or the message goes on
	p = bits_put(h, p, slots != 0, 1);
	if (slots)
		p = bits_put(h, p, slots, 4);
	p = bits_put(h, p, countdown, 2);
	p = bits_put(h, p, 0, 2);
	p = bits_put(h, p, w->dst, 24);
	p = bits_put(h, p, 0, 2);
	p = bits_put(h, p, w->src, 24);
	p = bits_put(h, p, MNI, 24);
	p = bits_put(h, p, 22, 5);		// DM-SDS UDATA
	for (unsigned i = 0; i < n && p < 124; i++)
		h[p++] = dsdu[i];
	for (unsigned i = 0; i < 80; i++)
		b[14 + i] = i < 8 || i >= 72;
	encode(s, 120, 11, 3, b + 94);
	train(b + 214, 0x30673A7067ull, 38);
	encode(h, 216, 101, 3, b + 252);
}

// DMAC-FRAG or DMAC-END in timeslot k with bits from..to of dsdu, scrambled for who sent it
static void sds_frag(unsigned k, const who_t *w, unsigned from, unsigned to, bool end)
{
	uint8_t d[268] = { 0 }, c[432], *b = key(k, w->hz);
	unsigned p = bits_put(d, 0, 1, 2);

	p = bits_put(d, p, end, 1);
	p = bits_put(d, p, 0, 1);
	for (unsigned i = from; i < to; i++)
		d[p++] = dsdu[i];
	if (p < 268) {				// fill bits
		d[3] = 1;
		d[p] = 1;
	}
	encode(d, 432, 103, call_code(w), c);
	memcpy(b + 14, c, 216);
	train(b + 230, 0x343A74u, 22);
	memcpy(b + 252, c + 216, 216);
}

// A DMAC-DATA on SCH/F in timeslot k with the whole of dsdu's n bits, scrambled for who sent it
static void sds_data(unsigned k, const who_t *w, unsigned n)
{
	uint8_t d[268] = { 0 }, c[432], *b = key(k, w->hz);
	unsigned p = 8;

	p = bits_put(d, p, 0, 2);
	p = bits_put(d, p, 0, 2);
	p = bits_put(d, p, w->dst, 24);
	p = bits_put(d, p, 0, 2);
	p = bits_put(d, p, w->src, 24);
	p = bits_put(d, p, MNI, 24);
	p = bits_put(d, p, 22, 5);
	for (unsigned i = 0; i < n; i++)
		d[p++] = dsdu[i];
	d[2] = 1;
	d[p] = 1;
	encode(d, 432, 103, call_code(w), c);
	memcpy(b + 14, c, 216);
	train(b + 230, 0x343A74u, 22);
	memcpy(b + 252, c + 216, 216);
}

static unsigned dsdu_status(unsigned st)
{
	unsigned n = bits_put(dsdu, 0, 0, 8);

	n = bits_put(dsdu, n, 0, 1);
	n = bits_put(dsdu, n, 4, 4);
	return bits_put(dsdu, n, st, 16);
}

static unsigned dsdu_text(const char *t)
{
	unsigned p = 0, start, n = (unsigned)strlen(t);

	p = bits_put(dsdu, p, 0, 7);		// time remaining, transaction type, priority
	p = bits_put(dsdu, p, 1, 1);		// with an FCS
	start = p;
	p = bits_put(dsdu, p, 0, 1);
	p = bits_put(dsdu, p, 3, 4);
	p = bits_put(dsdu, p, 16 + 8 * n, 11);
	p = bits_put(dsdu, p, 2, 8);
	p = bits_put(dsdu, p, 1, 8);
	for (unsigned i = 0; i < n; i++)
		p = bits_put(dsdu, p, (uint8_t)t[i], 8);
	return bits_put(dsdu, p, dm_fcs(start, p), 32);
}

static void testSds(void)
{
	static const char text[] = "Mensaje directo EA1NK por DMO";
	const who_t al = { .dst = GROUP, .src = ALICE, .hz = 500 }, bo = { .dst = 9001, .src = BOB, .hz = -700 };
	unsigned n, k;

	clear();
	at = 8;
	// A status in one synchronization burst, sent twice
	n = bits_put(dsdu, 0, 0, 8);
	n = bits_put(dsdu, n, 0, 1);
	n = bits_put(dsdu, n, 4, 4);
	n = bits_put(dsdu, n, 32772, 16);
	sds_sync(at, &al, n, 0, 1);
	sds_sync(at + 4, &al, n, 0, 0);
	at += 16;
	// A text: the synchronization burst twice (frame countdown), then a DMAC-FRAG and a DMAC-END in timeslot 1
	n = dsdu_text(text);
	CHECK(n > 25 + 264 && n <= 25 + 2 * 264, "two SCH/F slots: %u bits", n);	// 25 fit with the slots' count
	k = at;
	sds_sync(k, &bo, 25, 2, 1);
	sds_sync(k + 4, &bo, 25, 2, 0);
	sds_frag(k + 8, &bo, 25, 25 + 264, false);
	sds_frag(k + 12, &bo, 25 + 264, n, true);
	at = k + 24;
	// The same with its DMAC-FRAG never heard: not shown
	k = at;
	sds_sync(k, &bo, 25, 2, 0);
	sds_frag(k + 8, &bo, 25 + 264, n, true);
	at = k + 16;
	// A status encrypted (DM-2-A): its addresses in clear, the rest not to be read
	const who_t enc = { .dst = GROUP, .src = ALICE, .hz = 500, .aie = 2 };
	n = dsdu_status(32773);
	sds_sync(at, &enc, n, 0, 0);
	at += 8;
	// A text begun, then cut short by a DMAC-DATA with a status: the status is taken
	k = at;
	n = dsdu_text(text);
	sds_sync(k, &bo, 25, 2, 0);
	n = dsdu_status(32774);
	sds_data(k + 4, &bo, n);
	at = k + 12;
	// The same sender begins a text whose fragments never come, then another: the second one whole, nothing mixed
	static const char other[] = "Otro mensaje diferente, tambien DMO";
	k = at;
	n = dsdu_text(text);
	sds_sync(k, &bo, 25, 2, 0);
	k += 4;					// (its timeslot 1 bursts not even seen)
	n = dsdu_text(other);
	sds_sync(k + 4, &bo, 25, 2, 0);
	sds_frag(k + 8, &bo, 25, 25 + 264, false);
	sds_frag(k + 12, &bo, 25 + 264, n, true);
	at = k + 20;
	receive(0, 0.1);
	CHECK(dmo.crc_bad == 0, "%u bad blocks", dmo.crc_bad);
	CHECK(got.sds_n >= 2 && got.sds[0].kind == TETRA_SDS_STATUS && got.sds[0].status == 32772 &&
	      got.sds[0].from == ALICE && got.sds[0].to == GROUP, "status: %u heard, %u", got.sds_n, got.sds[0].status);
	unsigned texts = 0, wrong = 0;
	for (unsigned i = 0; i < got.sds_n && i < 6; i++)
		if (got.sds[i].kind == TETRA_SDS_MESSAGE) {
			texts += strcmp(got.sds[i].text, text) == 0;
			wrong += (strcmp(got.sds[i].text, text) != 0 && strcmp(got.sds[i].text, "Otro mensaje diferente, tambien DMO") != 0) || got.sds[i].from != BOB || got.sds[i].to != 9001;
		}
	CHECK(texts == 1 && !wrong, "text: %u heard, %u wrong", texts, wrong);
	bool cut = false, hidden = false;
	for (unsigned i = 0; i < got.sds_n && i < 6; i++) {
		cut |= got.sds[i].kind == TETRA_SDS_STATUS && got.sds[i].status == 32774 && got.sds[i].from == BOB;
		hidden |= got.sds[i].kind == TETRA_SDS_STATUS && got.sds[i].status == 32773;
	}
	CHECK(cut && !hidden && got.sds_n == 5, "the DMAC-DATA taken, the encrypted one not: %u heard", got.sds_n);
	CHECK(got.sds_n == 5 && got.sds[4].kind == TETRA_SDS_MESSAGE && strcmp(got.sds[4].text, "Otro mensaje diferente, tambien DMO") == 0,
	      "the second text: '%s'", got.sds[4].text);
}

// ---- Through a gateway (EN 300 396-5): a call asked for into the network, then ended by the gateway ----

#define GATEWAY	401u

// A DMAC-SYNC in timeslot k on a gateway channel (communication type 2) from src, no destination address at layer 2
// (type 2: the gateway's), with message type 11001 and n bits of dsdu after it; slots: SCH/F slots that follow
static void gw_sync_any(unsigned k, uint32_t src, unsigned n, unsigned slots, unsigned aie)
{
	uint8_t s[60] = { 0 }, h[124] = { 0 }, *b = key(k, 0);
	unsigned p;

	bits_put(s, 0, 13, 4);
	bits_put(s, 6, 2, 2);			// communication type: gateway
	bits_put(s, 19, aie, 2);
	bits_put(s, 12, k % 4, 2);
	bits_put(s, 14, k / 4 % 18 + 1, 5);
	p = bits_put(h, 0, GATEWAY, 10);
	p = bits_put(h, p, 0, 1);
	p = bits_put(h, p, slots != 0, 1);
	if (slots)
		p = bits_put(h, p, slots, 4);
	p = bits_put(h, p, 0, 2);
	p = bits_put(h, p, 2, 2);		// no destination address
	p = bits_put(h, p, 0, 2);
	p = bits_put(h, p, src, 24);
	p = bits_put(h, p, MNI, 24);
	p = bits_put(h, p, 25, 5);		// gateway-specific
	for (unsigned i = 0; i < n && p < 124; i++)
		h[p++] = dsdu[i];
	if (p < 124 && !slots) {
		h[10] = 1;
		h[p] = 1;
	}
	for (unsigned i = 0; i < 80; i++)
		b[14 + i] = i < 8 || i >= 72;
	encode(s, 120, 11, 3, b + 94);
	train(b + 214, 0x30673A7067ull, 38);
	encode(h, 216, 101, 3, b + 252);
}

static void gw_sync_frag(unsigned k, uint32_t src, unsigned n, unsigned slots) { gw_sync_any(k, src, n, slots, 0); }
static void gw_sync_aie(unsigned k, uint32_t src, unsigned n, unsigned aie) { gw_sync_any(k, src, n, 0, aie); }
static void gw_sync(unsigned k, uint32_t src, unsigned n) { gw_sync_frag(k, src, n, 0); }

// The gateway's presence signal in timeslot k (a DPRES-SYNC, EN 300 396-3 9.1.2): SCH/S only is read
static void gw_presence(unsigned k)
{
	uint8_t s[60] = { 0 }, h[124] = { 0 }, *b = key(k, 0);

	bits_put(s, 0, 13, 4);
	bits_put(s, 4, 1, 2);			// DPRES-SYNC
	bits_put(s, 6, 2, 2);			// a gateway
	bits_put(s, 25, k % 4, 2);
	bits_put(s, 27, k / 4 % 18 + 1, 5);
	for (unsigned i = 0; i < 80; i++)
		b[14 + i] = i < 8 || i >= 72;
	encode(s, 120, 11, 3, b + 94);
	train(b + 214, 0x30673A7067ull, 38);
	encode(h, 216, 101, 3, b + 252);
}

// The DMAC-END of a gateway channel's message in timeslot k: bits from..to of dsdu, scrambled with the gateway's address
// in place of the MNI (EN 300 396-5 8.2.4)
static void gw_end(unsigned k, uint32_t src, unsigned from, unsigned to)
{
	uint8_t d[268] = { 0 }, c[432], *b = key(k, 0);
	unsigned p = bits_put(d, 0, 1, 2);

	p = bits_put(d, p, 1, 1);
	p = bits_put(d, p, 0, 1);
	for (unsigned i = from; i < to; i++)
		d[p++] = dsdu[i];
	d[3] = 1;
	d[p] = 1;
	encode(d, 432, 103, ((GATEWAY & 63u) << 24 | src) << 2 | 3u, c);
	memcpy(b + 14, c, 216);
	train(b + 230, 0x343A74u, 22);
	memcpy(b + 252, c + 216, 216);
}

static void testGateway(void)
{
	unsigned n;
	bool asked, ended;

	clear();
	at = 8;
	// DM-GSETUP (table 9): ALICE asks for a group call to 2222222, end to end in clear
	n = bits_put(dsdu, 0, 0, 5);
	n = bits_put(dsdu, n, 0, 4 + 4 + 2);
	n = bits_put(dsdu, n, 0, 1);		// end-to-end encryption flag
	n = bits_put(dsdu, n, 1, 1);		// group call
	n = bits_put(dsdu, n, 0, 2 + 4);
	n = bits_put(dsdu, n, 0, 1);		// the called party's SSI alone
	n = bits_put(dsdu, n, 2222222, 24);
	n = bits_put(dsdu, n, 0, 4);		// area selection
	n = bits_put(dsdu, n, 0, 1);
	gw_sync(at, ALICE, n);
	gw_sync(at + 4, ALICE, n);
	at += 12;
	receive(0, 0.1);
	asked = dmo.gw_setups >= 1 && dmo.in_call && !dmo.talking && dmo.group && !dmo.enc && dmo.dst == 2222222 &&
		dmo.gw_caller == ALICE && dmo.comm == 2 && dmo.relay == GATEWAY;
	CHECK(asked, "the call asked of the gateway: %u, in call %d, to %u from %u", dmo.gw_setups, dmo.in_call, dmo.dst,
	      dmo.gw_caller);
	// DM-GRELEASE (table 12) from the gateway: over
	n = bits_put(dsdu, 0, 3, 5);
	n = bits_put(dsdu, n, 1, 4);		// TMO resource lost
	gw_sync(at, GATEWAY, n);
	at += 8;
	receive(0, 0.1);
	ended = !dmo.in_call && !dmo.gw_caller;
	CHECK(ended, "released by the gateway: in call %d", dmo.in_call);

	// A longer DM-GSETUP in two parts, with the caller's TSI (layer 2 has a pseudo address): its real number shown
	clear();
	at = 8;
	n = bits_put(dsdu, 0, 0, 5 + 10);
	n = bits_put(dsdu, n, 0, 1);
	n = bits_put(dsdu, n, 1, 1);
	n = bits_put(dsdu, n, 0, 6);
	n = bits_put(dsdu, n, 0, 1);
	n = bits_put(dsdu, n, 3333333, 24);
	n = bits_put(dsdu, n, 0, 4);
	n = bits_put(dsdu, n, 1, 1);		// additional addressing: the calling party's TSI
	n = bits_put(dsdu, n, 1, 4);
	n = bits_put(dsdu, n, MNI, 24);
	n = bits_put(dsdu, n, BOB, 24);
	gw_sync_frag(at, 9876543, 49, 1);	// a pseudo address at layer 2
	gw_end(at + 4, 9876543, 49, n);
	at += 12;
	receive(0, 0.1);
	CHECK(dmo.in_call && dmo.dst == 3333333 && dmo.gw_caller == BOB, "in two parts: to %u from %u", dmo.dst,
	      dmo.gw_caller);

	// DM-GCONNECT with its DM-GSETUP never heard: a call, whom for not known
	clear();
	at = 8;
	n = bits_put(dsdu, 0, 1, 5);
	n = bits_put(dsdu, n, 0, 14);
	n = bits_put(dsdu, n, 0, 1);
	n = bits_put(dsdu, n, 1, 1);
	n = bits_put(dsdu, n, 0, 8);
	gw_sync(at, GATEWAY, n);
	at += 8;
	receive(0, 0.1);
	CHECK(dmo.in_call && dmo.group && !dmo.dst && !dmo.gw_caller, "connected, unknown: to %u from %u", dmo.dst,
	      dmo.gw_caller);

	// A request the gateway never answers, its presence signal still on the channel: no call after 4 s
	clear();
	at = 8;
	n = bits_put(dsdu, 0, 0, 5 + 10);
	n = bits_put(dsdu, n, 0, 1);
	n = bits_put(dsdu, n, 1, 1);
	n = bits_put(dsdu, n, 0, 7);
	n = bits_put(dsdu, n, 2222222, 24);
	n = bits_put(dsdu, n, 0, 5);
	gw_sync(at, ALICE, n);
	for (unsigned f = 1; f < 90 && at + 4 * f + 4 < SLOTS; f++)
		gw_presence(at + 4 * f);
	at += 4 * 90 < SLOTS - 12 ? 4 * 90 : SLOTS - 24;
	receive(0, 0.1);
	CHECK(dmo.gw_setups >= 1 && !dmo.in_call && !dmo.gw_caller, "not answered: in call %d", dmo.in_call);

	// An encrypted request (DM-2-A): a call, encrypted, whom for not known
	clear();
	at = 8;
	n = bits_put(dsdu, 0, 0, 5);
	n = bits_put(dsdu, n, 0, 40);
	gw_sync_aie(at, ALICE, n, 2);
	at += 8;
	receive(0, 0.1);
	CHECK(dmo.in_call && dmo.enc && !dmo.dst && dmo.gw_caller == ALICE, "encrypted request: in call %d enc %d",
	      dmo.in_call, dmo.enc);

	// DM-GCONNECT alone, no voice after it, the gateway's presence still there: given up too
	clear();
	at = 8;
	n = bits_put(dsdu, 0, 1, 5);
	n = bits_put(dsdu, n, 0, 14);
	n = bits_put(dsdu, n, 0, 1);
	n = bits_put(dsdu, n, 1, 1);
	n = bits_put(dsdu, n, 0, 8);
	gw_sync(at, GATEWAY, n);
	for (unsigned f = 1; f < 90 && at + 4 * f + 4 < SLOTS; f++)
		gw_presence(at + 4 * f);
	at += 4 * 90 < SLOTS - 12 ? 4 * 90 : SLOTS - 24;
	receive(0, 0.1);
	CHECK(!dmo.in_call, "connected, no voice: in call %d", dmo.in_call);

	// A request the gateway answers with DM-GACK (wait), then connects 3 s later: the call stays
	clear();
	at = 8;
	n = bits_put(dsdu, 0, 0, 5 + 10);
	n = bits_put(dsdu, n, 0, 1);
	n = bits_put(dsdu, n, 1, 1);
	n = bits_put(dsdu, n, 0, 7);
	n = bits_put(dsdu, n, 2222222, 24);
	n = bits_put(dsdu, n, 0, 5);
	gw_sync(at, ALICE, n);
	for (unsigned f = 1; f < 80; f++)
		gw_presence(at + 4 * f);
	n = bits_put(dsdu, 0, 2, 5);		// DM-GACK (table 11): no timing change, no reservation
	n = bits_put(dsdu, n, 0, 1 + 1 + 4 + 2 + 3);
	gw_sync(at + 4 * 40, GATEWAY, n);
	at += 4 * 80;
	receive(0, 0.1);
	CHECK(dmo.in_call && dmo.gw_caller == ALICE && dmo.dst == 2222222, "waiting after DM-GACK: in call %d",
	      dmo.in_call);

	// A DM-GCONNECT heard on a call of the radios' own (held after its over): the call keeps its group
	clear();
	at = 5;
	call(alice, 12, TX_CEASED);
	n = bits_put(dsdu, 0, 1, 5);
	n = bits_put(dsdu, n, 0, 14);
	n = bits_put(dsdu, n, 0, 1);
	n = bits_put(dsdu, n, 0, 1);
	n = bits_put(dsdu, n, 0, 8);
	at += 4 - at % 4;
	gw_sync(at, GATEWAY, n);
	at += 8;
	receive(0, 0.1);
	CHECK(dmo.in_call && dmo.dst == GROUP && dmo.group && !dmo.gw_call, "own call kept: to %u, group %d", dmo.dst,
	      dmo.group);
	n = bits_put(dsdu, 0, 3, 5);		// ... and a DM-GRELEASE: not the gateway's call to end
	n = bits_put(dsdu, n, 1, 4);
	gw_sync(at, GATEWAY, n);
	at += 8;
	receive(0, 0.1);
	CHECK(dmo.in_call && dmo.dst == GROUP, "own call not released by the gateway: in call %d", dmo.in_call);

	// As the receiver shows it: the call asked of the gateway, and who asked
	tetra_view_t v;

	CHECK(tetra_rx_open(&m, 32000, 500, NULL, 0, tune, NULL) && tetra_rx_start_direct(&m, 390500000, 1000), "open");
	clear();
	n = bits_put(dsdu, 0, 0, 5 + 10);
	n = bits_put(dsdu, n, 0, 1);
	n = bits_put(dsdu, n, 1, 1);
	n = bits_put(dsdu, n, 0, 7);
	n = bits_put(dsdu, n, 2222222, 24);
	n = bits_put(dsdu, n, 0, 5);
	gw_sync(at, ALICE, n);
	gw_sync(at + 4, ALICE, n);
	listen(20, &v);
	CHECK(v.asked && v.party == ALICE && v.ssi == 2222222 && v.held && !v.playing, "shown: %u asked for %u (%d)",
	      v.party, v.ssi, v.asked);
}

int main(void)
{
	testCalls();
	testRepeater();
	testLateAndLost();
	testNothing();
	testSds();
	testGateway();
	testReceiver();
	printf("tetraDmoTest: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
