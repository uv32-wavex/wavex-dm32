// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: Cospas-Sarsat 406 MHz distress beacons, first generation (EPIRB, ELT, PLB), from the flat discriminator
// audio. The signal: 160 ms of carrier, then 400 bit/s biphase-L, phase modulation of +-1.1 rad (bit 1: +1.1 rad then
// -1.1 rad); 15 bits of 1, frame sync 000101111 (011010000 in self-test), a short (112 bits) or long (144 bits) message
// with BCH(82,61) over bits 25-85 and, in the long one, BCH(38,26) over bits 107-132. Signal, layout, protocol codes and
// the modified Baudot table after ITU-R M.633 Annex II; the location protocols (standard, national, user-location) as
// the Cospas-Sarsat specification C/S T.001 lays them out, the same reading as the APRS LoRa+ app's Beacon406 (to be
// checked against a real beacon's self-test).
//
// Receiving: an FM discriminator turns each phase step into a short pulse (its area the step, 2.2 rad), so the samples
// are summed back into the phase (a leaky sum, the carrier's offset taken out first). A bit is the first half's phase
// minus the second's, at the 20 sample phases of a bit; each phase keeps its last 24 decisions and the bit sync and
// frame sync are looked for in either polarity. From a sync the bits are read with the timing kept on the transition
// that every biphase bit has at its middle (the beacon's clock may be 1 % off: a bit and a half over a message). The
// least sure bits are tried both ways (Chase) when a BCH fails: up to two of them in each code.
#include "b406.h"
#include "mini.h"

b406_beacon_t b406_list[NB406];
int nb406;
uint32_t b406_syncs, b406_bad;
static uint32_t now_s;
static int8_t fresh = -1;

// ---------------------------------------------------------------- the message

#define SYNC_NORMAL 0x02F		// 000101111
#define SYNC_SELF 0x0D0			// 011010000
static const uint64_t BCH1 = 0x26D9E3ull;	// (x^7+x^3+1)(x^7+x^3+x^2+x+1)(x^7+x^4+x^3+x^2+1), degree 21
static const uint64_t BCH2 = 0x1539ull;		// x^12+x^10+x^8+x^5+x^4+x^3+1

static int bit(const uint8_t *b, int n) { return b[n - 1] & 1; }
static uint64_t field(const uint8_t *b, int from, int to) { uint64_t v = 0; for (int n = from; n <= to; n++) v = v << 1 | (uint64_t)bit(b, n); return v; }
static uint64_t parity(const uint8_t *b, int from, int to, uint64_t gen, int deg)
{
	uint64_t r = 0, top = 1ull << deg;
	for (int n = from; n <= to; n++) {
		int fb = (int)((r >> (deg - 1)) & 1) ^ bit(b, n);
		r = (r << 1) & (top - 1);
		if (fb) r ^= gen & (top - 1);
	}
	return r;
}
static int bch1_ok(const uint8_t *b) { return parity(b, 25, 85, BCH1, 21) == field(b, 86, 106); }
static int bch2_ok(const uint8_t *b) { return parity(b, 107, 132, BCH2, 12) == field(b, 133, 144); }

// the modified Baudot code (M.633 Table XI): 6 bits to a character
static const uint8_t bd_code[39] = { 070, 063, 056, 062, 060, 066, 053, 045, 054, 072, 076, 051, 047, 046, 043, 055, 075, 052,
	064, 041, 074, 057, 071, 067, 065, 061, 015, 035, 031, 020, 012, 001, 025, 034, 014, 003, 030, 027, 044 };
static const char bd_char[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-/ ";
static char baudot(uint32_t v) { for (int i = 0; i < 39; i++) if (bd_code[i] == v) return bd_char[i]; return '?'; }

static char *ps(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char *pu(char *p, uint32_t v, int digits)	// decimal, at least digits wide (zeros)
{
	char t[12]; int n = 0;
	do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v || n < digits);
	while (n) *p++ = t[--n];
	*p = 0; return p;
}
static char *px(char *p, uint32_t v, int digits) { while (digits--) *p++ = "0123456789ABCDEF"[(v >> (4 * digits)) & 15]; *p = 0; return p; }
static void hex_of(const uint8_t *b, int from, int to, char *out)
{
	char *p = out;
	for (int n = from; n <= to; n += 4) { int e = n + 3 > to ? to : n + 3; uint32_t v = (uint32_t)field(b, n, e) << (3 - (e - n)); *p++ = "0123456789ABCDEF"[v]; }
	*p = 0;
}

static const char *loc_name(int c)
{
	switch (c) {
	case 2: return "Standard location, EPIRB (MMSI)"; case 3: return "Standard location, ELT (24-bit)"; case 4: return "Standard location, ELT (serial)";
	case 5: return "Standard location, ELT (operator)"; case 6: return "Standard location, EPIRB (serial)"; case 7: return "Standard location, PLB (serial)";
	case 12: return "Standard location, SSAS"; case 8: return "National location, ELT"; case 9: return "ELT(DT) location";
	case 10: return "National location, EPIRB"; case 11: return "National location, PLB"; case 13: return "RLS location";
	case 14: return "Standard location, test"; case 15: return "National location, test";
	}
	return "Location protocol";
}
static const char *loc_type(int c)
{
	switch (c) { case 2: case 6: case 10: return "EPIRB"; case 3: case 4: case 5: case 8: case 9: return "ELT"; case 7: case 11: return "PLB"; case 12: return "SSAS"; }
	return "";
}
static const char *user_name(int c)
{
	switch (c) { case 0: return "Orbitography"; case 1: return "User, aviation"; case 2: return "User, maritime"; case 3: return "User, serial";
	case 4: return "User, national"; case 6: return "User, radio call sign"; case 7: return "User, test"; }
	return "User protocol";
}
// degrees x 100000 from whole degrees, minutes and seconds (and a sign bit)
static int32_t e5(uint32_t deg, uint32_t min, uint32_t sec) { return (int32_t)(deg * 100000u + min * 100000u / 60u + sec * 100000u / 3600u); }

void b406_parse(const uint8_t *src, int nbits, b406_msg_t *m)
{
	memset(m, 0, sizeof *m);
	uint8_t b[144], hb[144];
	memset(b, 0, sizeof b); memcpy(b, src, nbits > 144 ? 144 : (size_t)nbits);
	memcpy(hb, b, sizeof hb);
	for (int n = 0; n < 144; n++) if (b[n] & 1) m->packed[n >> 3] |= (uint8_t)(0x80 >> (n & 7));
	m->type = "";		// the identification's bits, coarse position at its default
	m->selftest = field(b, 16, 24) == SYNC_SELF;
	m->longmsg = bit(b, 25) && nbits >= 144;
	m->user = (uint8_t)bit(b, 26);
	m->country = (uint16_t)field(b, 27, 36);
	m->bch1 = (uint8_t)bch1_ok(b);
	m->bch2 = m->longmsg ? (uint8_t)bch2_ok(b) : 2;
	char *p = m->id;
	if (m->user) {
		int c = (int)field(b, 37, 39); m->code = (uint16_t)c;
		m->proto = user_name(c);
		m->test = c == 7;
		if (c == 2 || c == 6 || c == 1) {
			int n = c == 1 ? 7 : 6;
			for (int k = 0; k < n; k++) *p++ = baudot((uint32_t)field(b, 40 + 6 * k, 45 + 6 * k));
			*p = 0; while (p > m->id && p[-1] == ' ') *--p = 0;
			m->type = c == 1 ? "ELT" : "EPIRB";
		} else if (c == 3) {
			int t = (int)field(b, 40, 42);
			m->type = t == 0 || t == 1 || t == 3 ? "ELT" : t == 2 || t == 4 ? "EPIRB" : t == 6 ? "PLB" : "";
			p = ps(p, "serial "); pu(p, (uint32_t)field(b, 44, 63), 1);
		}
		if (m->longmsg) {
			m->src = bit(b, 107) ? 1 : 2;
			uint32_t la = (uint32_t)field(b, 109, 115), lam = (uint32_t)field(b, 116, 119) * 4, lo = (uint32_t)field(b, 121, 128), lom = (uint32_t)field(b, 129, 132) * 4;
			if (la <= 90 && lo <= 180 && !(field(b, 108, 119) == 0xFFF && field(b, 120, 132) == 0x1FFF)) {
				m->has_pos = 1; m->lat_e5 = e5(la, lam, 0); m->lon_e5 = e5(lo, lom, 0);
				if (bit(b, 108)) m->lat_e5 = -m->lat_e5;
				if (bit(b, 120)) m->lon_e5 = -m->lon_e5;
			}
		}
	} else {
		int c = (int)field(b, 37, 40); m->code = (uint16_t)c;
		m->proto = loc_name(c); m->type = loc_type(c);
		m->test = c == 14 || c == 15;
		int national = c == 8 || c == 10 || c == 11 || c == 15;
		if (national) {
			p = ps(p, "national "); pu(p, (uint32_t)field(b, 41, 58), 1);
			uint32_t la = (uint32_t)field(b, 60, 66), lam = (uint32_t)field(b, 67, 71) * 2, lo = (uint32_t)field(b, 73, 80), lom = (uint32_t)field(b, 81, 85) * 2;
			int def = field(b, 59, 71) == 0x0FE0 && field(b, 72, 85) == 0x1FE0;
			int32_t dla = 0, dlo = 0;
			if (m->longmsg && bit(b, 107) && bit(b, 108) && !bit(b, 109)) {
				m->src = bit(b, 110) ? 1 : 2; m->homing = (uint8_t)(1 + bit(b, 111));
				dla = e5(0, (uint32_t)field(b, 113, 114), (uint32_t)field(b, 115, 118) * 4); if (!bit(b, 112)) dla = -dla;
				dlo = e5(0, (uint32_t)field(b, 120, 121), (uint32_t)field(b, 122, 125) * 4); if (!bit(b, 119)) dlo = -dlo;
			}
			if (!def && la <= 90 && lo <= 180) {
				m->has_pos = 1; m->lat_e5 = e5(la, lam, 0) + dla; m->lon_e5 = e5(lo, lom, 0) + dlo;
				if (bit(b, 59)) m->lat_e5 = -m->lat_e5;
				if (bit(b, 72)) m->lon_e5 = -m->lon_e5;
			}
			for (int n = 59; n <= 71; n++) hb[n - 1] = (uint8_t)((0x0FE0 >> (71 - n)) & 1);
			for (int n = 72; n <= 85; n++) hb[n - 1] = (uint8_t)((0x1FE0 >> (85 - n)) & 1);
		} else {
			if (c == 2 || c == 12) { p = ps(p, "MMSI ..."); p = pu(p, (uint32_t)field(b, 41, 60), 6); if (field(b, 61, 64)) { p = ps(p, " #"); pu(p, (uint32_t)field(b, 61, 64), 1); } }
			else if (c == 3) { p = ps(p, "aircraft "); px(p, (uint32_t)field(b, 41, 64), 6); }
			else if (c == 4 || c == 6 || c == 7) { p = ps(p, "TAC "); p = pu(p, (uint32_t)field(b, 41, 50), 1); p = ps(p, " #"); pu(p, (uint32_t)field(b, 51, 64), 1); }
			else px(p, (uint32_t)field(b, 41, 64), 6);
			if (c != 13 && c != 9) {
				uint32_t laq = (uint32_t)field(b, 66, 74), loq = (uint32_t)field(b, 76, 85);	// quarter degrees
				int def = field(b, 65, 74) == 0x1FF && field(b, 75, 85) == 0x3FF;
				int32_t dla = 0, dlo = 0;
				if (m->longmsg && field(b, 107, 110) == 0xD) {
					m->src = bit(b, 111) ? 1 : 2; m->homing = (uint8_t)(1 + bit(b, 112));
					dla = e5(0, (uint32_t)field(b, 114, 118), (uint32_t)field(b, 119, 122) * 4); if (!bit(b, 113)) dla = -dla;
					dlo = e5(0, (uint32_t)field(b, 124, 128), (uint32_t)field(b, 129, 132) * 4); if (!bit(b, 123)) dlo = -dlo;
				}
				if (!def && laq <= 360 && loq <= 720) {
					m->has_pos = 1; m->lat_e5 = (int32_t)laq * 25000 + dla; m->lon_e5 = (int32_t)loq * 25000 + dlo;
					if (bit(b, 65)) m->lat_e5 = -m->lat_e5;
					if (bit(b, 75)) m->lon_e5 = -m->lon_e5;
				}
				for (int n = 65; n <= 74; n++) hb[n - 1] = (uint8_t)((0x1FF >> (74 - n)) & 1);
				for (int n = 75; n <= 85; n++) hb[n - 1] = (uint8_t)((0x3FF >> (85 - n)) & 1);
			}
		}
	}
	hex_of(hb, 26, 85, m->hexid);
	hex_of(b, 25, m->longmsg ? 144 : 112, m->hex);
}
int b406_valid(const b406_msg_t *m) { return m->bch1 && m->bch2 != 0; }
int b406_distress(const b406_msg_t *m) { return b406_valid(m) && !m->selftest && !m->test; }

// ---------------------------------------------------------------- building (tests)

static void put(uint8_t *b, int from, int to, uint64_t v) { for (int n = from; n <= to; n++) b[n - 1] = (uint8_t)((v >> (to - n)) & 1); }
void b406_build_mmsi(uint8_t *b, int country, uint32_t mmsi6, int32_t lat_e5, int32_t lon_e5, int has_pos, int selftest)
{
	memset(b, 0, 144);
	put(b, 1, 15, 0x7FFF); put(b, 16, 24, selftest ? SYNC_SELF : SYNC_NORMAL);
	put(b, 25, 25, 1); put(b, 26, 26, 0); put(b, 27, 36, (uint64_t)country); put(b, 37, 40, 2);
	put(b, 41, 60, mmsi6); put(b, 61, 64, 0);
	put(b, 107, 110, 0xD); put(b, 111, 111, 1); put(b, 112, 112, 1);
	if (!has_pos) { put(b, 65, 74, 0x1FF); put(b, 75, 85, 0x3FF); put(b, 113, 122, 0x20F); put(b, 123, 132, 0x20F); }
	else {
		int32_t v[2] = { lat_e5, lon_e5 }; const int flag[2] = { 65, 75 }, from[2] = { 66, 76 }, to[2] = { 74, 85 }, off[2] = { 113, 123 };
		for (int k = 0; k < 2; k++) {
			uint32_t a = (uint32_t)(v[k] < 0 ? -v[k] : v[k]), q = a / 25000u;
			uint32_t sec = ((a - q * 25000u) * 36u + 500u) / 1000u;	// seconds (x 3600 / 100000)
			if (sec > 14 * 60 + 56) sec = 14 * 60 + 56;
			put(b, flag[k], flag[k], v[k] < 0); put(b, from[k], to[k], q);
			put(b, off[k], off[k], 1); put(b, off[k] + 1, off[k] + 5, sec / 60); put(b, off[k] + 6, off[k] + 9, (sec % 60) / 4);
		}
	}
	put(b, 86, 106, parity(b, 25, 85, BCH1, 21));
	put(b, 133, 144, parity(b, 107, 132, BCH2, 12));
}

// ---------------------------------------------------------------- the beacons heard

void b406_tick_s(uint32_t s) { now_s = s; }
void b406_reset(void) { nb406 = 0; fresh = -1; }
int b406_new(void) { int f = fresh; fresh = -1; return f; }
static void heard(const b406_msg_t *m);
void b406_inject(const uint8_t *bits, int nbits) { b406_msg_t m; b406_parse(bits, nbits, &m); if (b406_valid(&m)) heard(&m); }
static void heard(const b406_msg_t *m)
{
	int i;
	for (i = 0; i < nb406; i++) if (!strcmp(b406_list[i].m.hexid, m->hexid)) break;
	if (i == nb406) {
		if (nb406 < NB406) nb406++;
		else { int o = 0; for (int k = 1; k < NB406; k++) if (b406_list[k].last_s < b406_list[o].last_s) o = k; i = o; }	// the oldest goes
		b406_list[i].bursts = 0; b406_list[i].first_s = now_s;
	}
	b406_list[i].m = *m; b406_list[i].bursts++; b406_list[i].last_s = now_s;
	if (fresh < 0 || b406_distress(m)) fresh = (int8_t)i;
}

// ---------------------------------------------------------------- the receiver

#define SPB 20				// 8000 / 400
#define RING 64
static int32_t ph[RING];		// the phase (leaky sum of the offset-free discriminator)
static uint32_t wr;
static int32_t dc;			// the carrier's offset, x 256
static uint32_t reg[SPB], weak[SPB];	// each sample phase's last 32 decisions, and which of them were weak
static int32_t lvl[SPB];		// and its mean |bit| (x 1), for the sync's level
typedef struct { uint8_t on, pol, n; int16_t pos_err; uint32_t at; int32_t mag; uint8_t b[144]; uint8_t rel[144]; } col_t;
#define NCOL 3			// at once: a sync half a bit off (inverted) can look right until it isn't
static col_t col[NCOL];

static inline int32_t P(uint32_t i) { return ph[i & (RING - 1)]; }
static int32_t bitval(uint32_t end)	// the bit that ended at sample end: first half's phase minus the second's
{
	int32_t a = 0, c = 0;
	for (int k = 0; k < SPB / 2; k++) { a += P(end - SPB + 1 + k); c += P(end - SPB / 2 + 1 + k); }
	return a - c;
}
static int pop(uint32_t v) { int n = 0; while (v) { n += v & 1; v >>= 1; } return n; }

static void chase(uint8_t *b, const uint8_t *rel, int from, int to, int (*ok)(const uint8_t *), int *fixed)	// the 5 least sure bits
{
	if (ok(b)) return;
	int lr[5] = { -1, -1, -1, -1, -1 };
	for (int n = from; n <= to; n++) {
		int r = rel[n - 1], k = 5;
		while (k > 0 && (lr[k - 1] < 0 || rel[lr[k - 1] - 1] > r)) k--;
		if (k < 5) { for (int j = 4; j > k; j--) lr[j] = lr[j - 1]; lr[k] = n; }
	}
	for (int pat = 1; pat < 32; pat++) {
		if (pop((uint32_t)pat) > 2) continue;
		for (int k = 0; k < 5; k++) if (pat >> k & 1 && lr[k] > 0) b[lr[k] - 1] ^= 1;
		if (ok(b)) { *fixed += pop((uint32_t)pat); return; }
		for (int k = 0; k < 5; k++) if (pat >> k & 1 && lr[k] > 0) b[lr[k] - 1] ^= 1;
	}
}
static void finish(col_t *c)
{
	int fixed = 0;
	chase(c->b, c->rel, 25, 106, bch1_ok, &fixed);
	int lng = c->b[24] && c->n >= 144;
	if (lng) chase(c->b, c->rel, 107, 144, bch2_ok, &fixed);
	b406_msg_t m;
	b406_parse(c->b, lng ? 144 : 112, &m);
	m.fixed = (uint8_t)fixed;
	static uint32_t last_at; static char last_id[16];	// the same burst read at two timings counts once
	if (!b406_valid(&m)) b406_bad++;
	else if (!(wr - last_at < 4000u && !strcmp(last_id, m.hexid))) { heard(&m); last_at = wr; strcpy(last_id, m.hexid); }
	c->on = 0;
}

void b406_samples(const int16_t *x, int n)
{
	for (int i = 0; i < n; i++) {
		dc += ((int32_t)x[i] * 256 - dc) >> 9;		// the offset (64 ms)
		int32_t prev = P(wr - 1);
		ph[wr & (RING - 1)] = prev - (prev >> 6) + (((int32_t)x[i] * 256 - dc) >> 8);	// the phase (8 ms leak)
		uint32_t now = wr++;
		// the collectors: a bit ends every SPB samples. The timing follows the transition every biphase bit has at its
		// middle: halfway between its two halves' levels it should fall between the 10th and 11th samples; still nearer
		// the first half's level there means the bit is later than counted
		for (int k = 0; k < NCOL; k++) {
			col_t *c = &col[k];
			if (!c->on || now != c->at) continue;
			int32_t A = 0, C = 0;
			for (int j = 0; j < SPB / 2; j++) { A += P(now - SPB + 1 + j); C += P(now - SPB / 2 + 1 + j); }
			int32_t v = A - C, s = c->pol ? -v : v, a = s < 0 ? -s : s;
			int32_t rl = c->mag ? a * 64 / c->mag : 0;
			c->b[c->n] = s > 0; c->rel[c->n] = (uint8_t)(rl > 255 ? 255 : rl);
			c->n++;
			int32_t mid = P(now - SPB / 2) + P(now - SPB / 2 + 1), lvl2 = (A + C) / (SPB / 2);	// both x 2
			int32_t half = v / (SPB / 2);			// (A - C) / 10: the swing, signed
			if (half > 2 || half < -2) {
				int32_t e = (mid - lvl2) * 32 / half;	// +32: the middle still at the first half's level
				if (e > 32) e = 32; else if (e < -32) e = -32;
				c->pos_err += e;
			}
			c->at += SPB;
			if (c->pos_err >= 48) { c->at++; c->pos_err = 0; } else if (c->pos_err <= -48) { c->at--; c->pos_err = 0; }
			if (c->n == 112 && !c->b[24]) finish(c);	// a short message
			else if (c->n >= 144) finish(c);
		}
		// the hunt: this sample phase's latest decision
		int sp = (int)(now % SPB);
		int32_t v = bitval(now), a = v < 0 ? -v : v;
		reg[sp] = reg[sp] << 1 | (v > 0);
		weak[sp] = weak[sp] << 1 | (a < lvl[sp] / 3);	// half a bit off, a 1 next to a 0 reads as nothing
		lvl[sp] += (a - lvl[sp]) >> 3;
		if (now < 24u * SPB) continue;
		uint32_t r = reg[sp] & 0xFFFFFF;
		for (int pol = 0; pol < 2; pol++) {
			uint32_t q = pol ? ~r & 0xFFFFFF : r;
			uint32_t sync = q & 0x1FF, pre = q >> 9;
			if ((sync != SYNC_NORMAL && sync != SYNC_SELF) || pop(pre ^ 0x7FFF) > 1 || pop(weak[sp] & 0xFFFFFF) > 1) continue;
			int busy = 0;
			for (int k = 0; k < NCOL; k++) if (col[k].on) { uint32_t d = (col[k].at - now) % SPB; if (d <= 6 || d >= SPB - 6) busy = 1; }	// already reading it (a few samples apart)
			if (busy) break;
			for (int k = 0; k < NCOL; k++) {
				col_t *c = &col[k];
				if (c->on) continue;
				c->on = 1; c->pol = (uint8_t)pol; c->n = 24; c->at = now + SPB; c->pos_err = 0; c->mag = lvl[sp] ? lvl[sp] : 1;
				for (int j = 0; j < 24; j++) { c->b[j] = (uint8_t)((q >> (23 - j)) & 1); c->rel[j] = 255; }
				b406_syncs++;
				break;
			}
			break;
		}
	}
}
