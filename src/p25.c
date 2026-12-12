// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: P25 Phase 1. A frame opens with the 24-symbol sync (5575F5FF77FF) and the NID (NAC 12 bits, DUID 4);
// voice comes in LDU1 / LDU2 (DUID 5 / A), 864 symbols, 180 ms, nine IMBE code words of 144 bits each. A code word:
// four Golay (23,12) words (the last three scrambled from the first's data), three Hamming (15,11) words (scrambled),
// seven plain bits; the 88 data bits go to the IMBE decoder.
#include "p25.h"
#include "board.h"
#include "p25_bits.h"
#include "fsk4.h"
#include "rf.h"
#include "voice.h"
#include "imbe/imbe_state.h"
#include "mini.h"
#include "p25fec.h"
#include "conceal.h"

p25_state_t p25;
static const int8_t fs[24] = { 3,3,3,3,3,-3,3,3,-3,-3,3,3,-3,-3,-3,-3,3,-3,3,-3,-3,-3,-3,-3 };	// 5575F5FF77FF

#define NVF 27			// three LDUs
static int16_t vf[NVF][8];
static uint8_t vf_e0[NVF], vf_et[NVF];	// 1.4: the errors corrected in u0, and in the whole code word
conceal_t p25_conceal;
uint32_t p25_vf_drop, p25_dec_us;	// 1.1.2 diag: frames dropped (decoder behind), slowest decode in us		// IMBE parameter vectors waiting for the decoder
static volatile uint32_t vf_head, vf_tail;

static uint32_t par23(uint32_t d)
{
	uint32_t r = (d & 0xFFF) << 11;
	for (int b = 22; b >= 11; b--) if (r & (1u << b)) r ^= 0xC75u << (b - 11);
	return r & 0x7FF;
}
static int ones(uint32_t v) { int n = 0; while (v) { v &= v - 1; n++; } return n; }
// 1.4: Golay (23,12) is a perfect code: every word is within three bits of one code word, so a word with four or more
// errors "decodes" to a wrong one without a sign. What tells a damaged frame is how many bits were corrected (ne gets
// them): the frame repeat rules (conceal.c) work on those counts, as the standard's decoders do
static int g3;		// Golay words corrected by three bits in the code word being decoded (see cw_decode)
static uint32_t golay23(uint32_t cw, int *ne)	// up to three errors corrected; the data (12 bits)
{
	uint32_t d = (cw >> 11) & 0xFFF, syn = (cw & 0x7FF) ^ par23(d);
	int w = ones(syn);
	if (w <= 3) { *ne += w; if (w == 3) g3++; return d; }
	for (int i = 0; i < 12; i++) { uint32_t s = syn ^ par23(1u << i); if (ones(s) <= 2) { *ne += 1 + ones(s); if (ones(s) == 2) g3++; return d ^ (1u << i); } }
	for (int i = 0; i < 12; i++) for (int j = i + 1; j < 12; j++) { uint32_t s = syn ^ par23(1u << i) ^ par23(1u << j); if (ones(s) <= 1) { *ne += 2 + ones(s); if (ones(s) == 1) g3++; return d ^ (1u << i) ^ (1u << j); } }
	for (int i = 0; i < 12; i++) for (int j = i + 1; j < 12; j++) for (int k = j + 1; k < 12; k++)
		if (!(syn ^ par23(1u << i) ^ par23(1u << j) ^ par23(1u << k))) { *ne += 3; g3++; return d ^ (1u << i) ^ (1u << j) ^ (1u << k); }
	*ne += 4;				// (not reached: the code is perfect)
	return d;
}
static uint32_t pn(uint32_t *p, int n)	// the scrambling sequence, n bits
{
	uint32_t v = 0;
	for (int i = 0; i < n; i++) { *p = (173u * *p + 13849u) & 0xFFFF; v = v << 1 | (*p >> 15); }
	return v;
}
// Hamming (15,11): data in bits 14..4, parity in 3..0; each parity bit covers the data bits of its row
static const uint16_t hgen[4] = { 0x7F08, 0x78E4, 0x66D2, 0x55B1 };
static int ham_votes;		// > 0: syndromes agree with clean Golay words, so correcting is safe (see codeword())
static uint32_t ham_syn(uint32_t w)
{
	uint32_t s = 0;
	for (int r = 0; r < 4; r++) s = s << 1 | (uint32_t)(ones(w & hgen[r]) & 1);
	return s;
}
static uint32_t ham_fix(uint32_t w, int *ne)	// one bit corrected: the bit whose column matches the syndrome
{
	uint32_t s = ham_syn(w);
	if (s) (*ne)++;
	if (!s || ham_votes <= 0) return w >> 4;
	for (int b = 0; b < 15; b++) {
		uint32_t col = 0;
		for (int r = 0; r < 4; r++) col = col << 1 | ((hgen[r] >> b) & 1);
		if (col == s) { w ^= 1u << b; break; }
	}
	return w >> 4;
}
static uint32_t take(const uint8_t *cw, int a, int b) { uint32_t v = 0; for (int i = a; i < b; i++) v = v << 1 | cw[i]; return v; }

// One IMBE code word (144 bits in order: u0 Golay, u1-u3 Golay scrambled, u4-u6 Hamming scrambled, u7 plain) to the
// vocoder's u0..u7; e0 gets the errors corrected in u0, et all of them. YSF VW (ysf.c) uses it too.
static void cw_decode(const uint8_t *cw, int16_t *v, int *e0, int *et)
{
	int n0 = 0, n = 0;
	g3 = 0;
	uint32_t u0 = golay23(take(cw, 0, 23), &n0);
	uint32_t p = u0 << 4;
	uint32_t u1 = golay23(take(cw, 23, 46) ^ pn(&p, 23), &n);
	uint32_t u2 = golay23(take(cw, 46, 69) ^ pn(&p, 23), &n);
	uint32_t u3 = golay23(take(cw, 69, 92) ^ pn(&p, 23), &n);
	uint32_t h4 = take(cw, 92, 107) ^ pn(&p, 15), h5 = take(cw, 107, 122) ^ pn(&p, 15), h6 = take(cw, 122, 137) ^ pn(&p, 15);
	// A safety net for the parity table: on code words whose Golay words were clean (a good signal), the Hamming
	// syndromes should be zero too. If they mostly aren't, the table doesn't match the air and correcting would add
	// errors, so it stays off; votes go up and down with what clean code words show.
	if (!n0 && !n) {
		int z = !ham_syn(h4) + !ham_syn(h5) + !ham_syn(h6);
		if (z == 3 && ham_votes < 20) ham_votes++;
		else if (z == 0 && ham_votes > -20) ham_votes -= 2;
	}
	int nh = 0;
	v[0] = (int16_t)u0; v[1] = (int16_t)u1; v[2] = (int16_t)u2; v[3] = (int16_t)u3;
	v[4] = (int16_t)ham_fix(h4, &nh); v[5] = (int16_t)ham_fix(h5, &nh); v[6] = (int16_t)ham_fix(h6, &nh);
	v[7] = (int16_t)take(cw, 137, 144);
	if (ham_votes <= 0) nh = 0;		// (the table unproven: its syndromes say nothing)
	// 1.4: four or more errors in a Golay word come out as a wrong word "corrected" by three (or fewer) bits; a word
	// corrected by three is taken as damaged, so the frame repeats (with a good signal that is rare: ~1 frame in 30 at
	// 2 % bit errors). Reported as e0 2, the standard's repeat test
	*e0 = g3 && n0 < 2 ? 2 : n0; *et = n0 + n + nh;
}
int p25_codeword_vector(const uint8_t *cw, int16_t *v, int *e0) { int a = 0, t = 0; cw_decode(cw, v, &a, &t); if (e0) *e0 = a; return t; }
static void codeword(const uint8_t *cw)
{
	int e0 = 0, et = 0;
	int16_t t[8];
	cw_decode(cw, t, &e0, &et);
	if (e0 >= 2 || et >= 10) p25.bad++;
	if (vf_head - vf_tail >= NVF) { p25_vf_drop++; return; }	// diag: the decoder fell behind
	memcpy(vf[vf_head % NVF], t, sizeof t);
	vf_e0[vf_head % NVF] = (uint8_t)e0; vf_et[vf_head % NVF] = (uint8_t)et;
	WX_SYNC(); vf_head++;
	p25.voice++;
}

// The LDU bits that are neither the sync / NID, status symbols nor voice: 240 bits of 24 hex words (each a Hamming
// (10,6) word: 6 data bits, then 4 parity), then 32 bits of low-speed data. The hex words are an RS (24,12,13) code
// (LDU1) or RS (24,16,9) (LDU2) over GF(64). Only clean blocks are taken: the RS syndromes must all be zero (data bits
// as received, Hamming not used), so a noisy LC shows nothing rather than a wrong talkgroup.
static uint16_t lc_pos[240];
static uint8_t gexp[126], glog[64];
static void lc_init(void)
{
	static uint8_t used[1728];
	memset(used, 0, sizeof used);
	for (int i = 0; i < 114; i++) used[i] = 1;
	for (int i = 70; i < 1728; i += 72) used[i] = used[i + 1] = 1;
	for (int v = 0; v < 9; v++) for (int i = 0; i < 144; i++) used[voice_codeword_bits[v][i]] = 1;
	int n = 0;
	for (int i = 0; i < 1728 && n < 240; i++) if (!used[i]) lc_pos[n++] = (uint16_t)i;
	int x = 1;					// GF(64), x^6 + x + 1
	for (int i = 0; i < 63; i++) { gexp[i] = gexp[i + 63] = (uint8_t)x; glog[x] = (uint8_t)i; x <<= 1; if (x & 64) x ^= 0x43; }
}
static int rs_clean(const uint8_t *w, int nroots)	// all syndromes zero, w[0] the highest power
{
	for (int r = 1; r <= nroots; r++) {
		int acc = 0;
		for (int j = 0; j < 24; j++) {		// Horner: acc = acc * a^r + w[j]
			if (acc) acc = gexp[(glog[acc] + r) % 63];
			acc ^= w[j];
		}
		if (acc) return 0;
	}
	return 1;
}
static void link_data(const uint8_t *bits, int ldu1)
{
	uint8_t w[24];
	for (int j = 0; j < 24; j++) { uint8_t v = 0; for (int b = 0; b < 6; b++) v = (uint8_t)(v << 1 | bits[lc_pos[10 * j + b]]); w[j] = v; }
	if (!rs_clean(w, ldu1 ? 12 : 8)) {	// either power order (the data words are sent first both ways)
		uint8_t r[24];
		for (int j = 0; j < 24; j++) r[j] = w[23 - j];
		if (!rs_clean(r, ldu1 ? 12 : 8)) { p25.lc_bad++; return; }
	}
	uint8_t d[12];					// the data words' bits as bytes
	int nd = ldu1 ? 12 : 16;
	uint32_t acc = 0; int nb = 0, k = 0;
	for (int j = 0; j < nd && k < 12; j++) { acc = acc << 6 | w[j]; nb += 6; while (nb >= 8 && k < 12) { d[k++] = (uint8_t)(acc >> (nb - 8)); nb -= 8; } }
	if (ldu1) {
		uint8_t lcf = d[0];
		if (lcf == 0x00) {			// group voice: LCF, MFID, options, reserved, talkgroup (16), source (24)
			p25.tg = (uint16_t)(d[4] << 8 | d[5]); p25.src = (uint32_t)d[6] << 16 | d[7] << 8 | d[8]; p25.group = 1;
		} else if (lcf == 0x03) {		// unit to unit: LCF, MFID, options, target (24), source (24)
			p25.tg = 0; p25.dst = (uint32_t)d[3] << 16 | d[4] << 8 | d[5]; p25.src = (uint32_t)d[6] << 16 | d[7] << 8 | d[8]; p25.group = 0;
		}
		p25.lc_ok++;
	} else {					// MI (72), algorithm (8), key (16): 0x80 is clear
		p25.alg = d[9]; p25.key = (uint16_t)(d[10] << 8 | d[11]);
		p25.es_ok++;
	}
}

static uint8_t dibit(int8_t s) { return s == 3 ? 1 : s == 1 ? 0 : s == -1 ? 2 : 3; }
static void frame(const int8_t *s, int n)
{
	static uint8_t bits[1728];
#ifdef P25_DEBUG
	{ extern int printf(const char *, ...); for (int k = 0; k < 60; k++) printf("%d,", s[k]); printf("\n"); }
#endif
	for (int k = 0; k < 864; k++) { uint8_t d = dibit(s[k]); bits[2 * k] = d >> 1; bits[2 * k + 1] = d & 1; }
	p25.frames++;
#ifdef P25_DEBUG
	{ extern int printf(const char *, ...); uint64_t v = 0; for (int i = 0; i < 64; i++) v = v << 1 | bits[i]; printf("frame head %016llx\n", (unsigned long long)v); }
#endif
	uint16_t nac = (uint16_t)take(bits, 48, 60);
	uint8_t duid = (uint8_t)take(bits, 60, 64);
	// Mid-call, the frame type alternates LDU1 / LDU2. One bit off the expected one, with the NAC no more than two
	// bits off, is a noisy LDU (the NID's own BCH code isn't decoded); a clean terminator still ends the call.
	if (!p25.active && fsk4_next_ok && duid != 0x5 && duid != 0xA) {	// 864 symbols to the next sync: an LDU
		if (ones((uint32_t)(duid ^ 0x5)) <= 1 && duid != 0x7) duid = 0x5;
		else if (ones((uint32_t)(duid ^ 0xA)) <= 1) duid = 0xA;
	}
	if (p25.active && duid != 0x3 && duid != 0xF) {
		uint8_t want = p25.duid == 0x5 ? 0xA : 0x5;
		if (ones((uint32_t)(duid ^ want)) <= 1 && ones((uint32_t)(nac ^ p25.nac)) <= 2) { duid = want; nac = p25.nac; }
	}
	p25.nac = nac;
	p25.duid = duid;
	if (p25.duid != 0x5 && p25.duid != 0xA) {	// a header, a terminator, signalling: the head step handled it
		if (p25.duid == 0x3 || p25.duid == 0xF) p25.active = 0;
		return;
	}
	p25.ldus++; p25.active = 1;
	link_data(bits, p25.duid == 0x5);
	static uint8_t cw[144];
	for (int v = 0; v < 9; v++) {
		for (int i = 0; i < 144; i++) cw[i] = bits[voice_codeword_bits[v][i]];
		codeword(cw);
	}
	(void)n;
}

// ---- the frame's head: its type and length; a control channel's blocks ----
p25_trunk_t p25t;
void p25t_grant(uint32_t ch, uint16_t tg, uint32_t src, int full, uint8_t svc);
static uint16_t info_air(uint16_t i) { uint16_t k = i >> 1; return (uint16_t)(2 * (k + k / 35) + (i & 1)); }
static void tsbk(const uint8_t *b)
{
	p25t.tsbks++;
	int op = b[0] & 0x3F;
	if (b[1] > 1 || (b[0] & 0x40)) return;		// a manufacturer's own, or protected
	uint32_t a[8];
	for (int i = 0; i < 8; i++) a[i] = b[2 + i];
	uint64_t v = 0;
	for (int i = 0; i < 8; i++) v = v << 8 | a[i];	// the 64 argument bits
#define ARG(at, n) ((uint32_t)((v >> (64 - (at) - (n))) & ((1ULL << (n)) - 1)))
	switch (op) {
	case 0x00:					// group voice grant: options, channel, group, source
		p25t_grant(ARG(8, 16), (uint16_t)ARG(24, 16), ARG(40, 24), 1, (uint8_t)ARG(0, 8));
		break;
	case 0x02:					// group voice grant update: two channels and groups
		p25t_grant(ARG(0, 16), (uint16_t)ARG(16, 16), 0, 0, 0);
		p25t_grant(ARG(32, 16), (uint16_t)ARG(48, 16), 0, 0, 0);
		break;
	case 0x03:					// the explicit form: the site's transmit channel
		p25t_grant(ARG(16, 16), (uint16_t)ARG(48, 16), 0, 0, (uint8_t)ARG(0, 8));
		break;
	case 0x33: case 0x34: case 0x3D: {		// channel identifier: base (5 Hz), spacing (125 Hz)
		int id = (int)ARG(0, 4);
		p25t.base[id] = ARG(32, 32) * 5u;
		p25t.spacing[id] = ARG(22, 10) * 125u;
		p25t.idens |= (uint16_t)(1u << id);
		// the TDMA form's channel type: 0-2 are FDMA (Phase 1, 12.5 / 6.25 kHz), 3-5 TDMA (Phase 2), which this
		// radio can't receive. (Types 0 and 2 used to count as Phase 2 here: their grants were never followed)
		if (op == 0x33 && ARG(4, 4) >= 3) p25t.tdma |= (uint16_t)(1u << id); else p25t.tdma &= (uint16_t)~(1u << id);
		break;
	}
	case 0x3B:					// network status: WACN, system, the control channel
		p25t.wacn = ARG(8, 20); p25t.sysid = (uint16_t)ARG(28, 12);
		break;
	case 0x39: {					// secondary control channels: up to two, kept to try if this one goes
		uint32_t h1 = p25t_hz(ARG(16, 16)), h2 = p25t_hz(ARG(40, 16));
		if (h1) p25t.alt[0] = h1;
		if (h2 && h2 != h1) p25t.alt[1] = h2;
		break;
	}
	case 0x3A:					// RFSS status: system, RFSS, site
		p25t.sysid = (uint16_t)ARG(12, 12); p25t.rfss = (uint8_t)ARG(24, 8); p25t.site = (uint8_t)ARG(32, 8);
		break;
	}
#undef ARG
	p25t.seen = 1;
}
uint32_t p25t_hz(uint32_t ch)		// a channel number (identifier 4 bits, channel 12) to Hz, 0 if not known yet
{
	int id = (int)(ch >> 12) & 15;
	if (!(p25t.idens & (1u << id)) || !p25t.base[id]) return 0;
	return p25t.base[id] + (ch & 0xFFF) * p25t.spacing[id];
}
void p25t_grant(uint32_t ch, uint16_t tg, uint32_t src, int full, uint8_t svc)
{
	if (!tg) return;
	p25t.grants++;
	if (svc & 0x40) { p25t.enc++; return; }			// an encrypted call: nothing to hear, the receiver stays here
	if (p25t.tdma & (1u << ((ch >> 12) & 15))) { p25t.phase2++; p25t.phase2_tg = tg; return; }	// Phase 2: can't follow
	uint32_t hz = p25t_hz(ch);
	if (!hz) return;
	if (hz > rf_rx_max()) { p25t.oob++; p25t.oob_hz = hz; return; }	// 700 / 800 MHz: beyond this receiver (unless Wide receive)
	if (p25t.g_head - p25t.g_tail < 8) {
		p25t.g[p25t.g_head % 8].hz = hz; p25t.g[p25t.g_head % 8].tg = tg; p25t.g[p25t.g_head % 8].src = full ? src : 0;
		p25t.g_head++;
	}
}

static int head(const int8_t *sy, int n)
{
	static uint8_t hb[720];
	for (int k = 0; k < n && k < 360; k++) { uint8_t d = dibit(sy[k]); hb[2 * k] = d >> 1; hb[2 * k + 1] = d & 1; }
	// The NID through its BCH code: the nearest code word of the received NAC or the last good one with each frame
	// type (the code corrects 11 bits, so a nearest word that close is the one sent)
	uint64_t rx = 0;
	for (int i = 48; i < 112; i++) rx = rx << 1 | hb[info_air((uint16_t)i)];
	static const uint8_t duids[7] = { 0x0, 0x3, 0x5, 0x7, 0xA, 0xC, 0xF };
	uint16_t nacs[2] = { (uint16_t)(rx >> 52), p25.nac };
	int best = 99; uint8_t duid = 0xFF; uint16_t nac = nacs[0];
	for (int a = 0; a < 2; a++) for (int d = 0; d < 7; d++) {
		uint64_t x = rx ^ fec_nid(nacs[a], duids[d]);
		int n = 0; while (x) { x &= x - 1; n++; }
		if (n < best) { best = n; duid = duids[d]; nac = nacs[a]; }
	}
	if (best > 11) return 0;			// not a P25 frame after all: hunt again
	p25.nid_fixed += best;
	if (best <= 6) p25.nac = nac;
	switch (duid) {
	case 0x5: case 0xA: return 864;
	case 0x0: return 396;
	case 0x3: p25.active = 0; return 72;
	case 0xF: p25.active = 0; return 216;
	case 0x7: {					// a trunking signalling unit: up to three blocks
		int nb = 0;
		for (int k = 0; k < 3; k++) {
			uint8_t in[98], out[48], blk[12];
			uint16_t at = (uint16_t)(112 + 196 * k);
			for (int i = 0; i < 98; i++) in[i] = (uint8_t)(hb[info_air((uint16_t)(at + 2 * i))] << 1 | hb[info_air((uint16_t)(at + 2 * i + 1))]);
			tr_decode(in, out);
			for (int i = 0; i < 12; i++) blk[i] = (uint8_t)(out[4 * i] << 6 | out[4 * i + 1] << 4 | out[4 * i + 2] << 2 | out[4 * i + 3]);
			if (fec_crc_ccitt(blk, 10) != (uint16_t)(blk[10] << 8 | blk[11])) { p25t.bad++; break; }
			nb = k + 1;
			tsbk(blk);
			if (blk[0] & 0x80) break;		// the last block
		}
		if (!nb) return 0;
		return (56 + 98 * nb + 34) / 35 * 36;	// a unit is a whole number of 36-symbol groups
	}
	default: return 0;				// a data unit or noise: hunt for the next sync
	}
}

static const fsk4_cfg_t cfg = { 5, fs, 24, 864, frame, head, 360, 0 };
void p25_start(void) { memset(&p25, 0, sizeof p25); fec_init(); p25.alg = 0x80; ham_votes = 0; lc_init(); vf_head = vf_tail = 0; conceal_reset(&p25_conceal); imbe_init(); fsk4_start(&cfg); }
void p25_rx_reset(void) { fsk4_start(&cfg); p25.active = 0; p25.alg = 0x80; vf_tail = vf_head; conceal_reset(&p25_conceal); }	// (the last call's encryption forgotten)	// a new frequency
void p25_samples(const int16_t *x, int n) { fsk4_samples(x, n); }
void p25_poll(void)
{
	for (int k = 0; k < 2 && vf_head != vf_tail && voice_room(); k++) {	// at most two 20 ms frames a call
		static int16_t pcm[160];
		uint32_t t0 = board_ticks();
		// 1.4: a damaged frame is not decoded (it squawks): the last good one plays again, up to three in a row, then
		// the voice mutes until good frames come (TIA-102.BABA's frame repeat and mute, conceal.c). Until 1.3.1 this
		// looked for Golay words "beyond correction", which a perfect code never shows, so bad frames played as noise
		int16_t *f = vf[vf_tail % NVF];
		int what = conceal_imbe(&p25_conceal, f, vf_e0[vf_tail % NVF], vf_et[vf_tail % NVF]);
		if (what == CONCEAL_MUTE) memset(pcm, 0, sizeof pcm); else imbe_decode(f, pcm);
		{ uint32_t us = (board_ticks() - t0) / 84u; if (us > p25_dec_us) p25_dec_us = us; }
		voice_out(pcm);
		WX_SYNC(); vf_tail++;
	}
	voice_idle_check();
	if (!fsk4_locked()) p25.active = 0;
}
