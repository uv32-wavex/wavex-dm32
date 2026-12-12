// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: D-STAR DV (dstar.h). From the JARL specification; DM32-nxdn-p25's dv_frame.c (GPL-3.0, lyra XE1POC) was
// the reference for the header interleave (24 rows, rows 0-11 one bit longer) and the bit orders.
#include "dstar.h"
#include "fsk4.h"
#include "voice.h"
#include "board.h"
#include "mini.h"
#include "mbe/mbe2400.h"
#include "mbe/mbe_est.h"

dstar_state_t dstar;
int dstar_tx_invert;
static const uint8_t SLOW_MASK[3] = { 0x70, 0x4F, 0x93 }, SLOW_SYNC[3] = { 0x55, 0x2D, 0x16 };
static int gl(const uint8_t *p, int i) { return (p[i >> 3] >> (i & 7)) & 1; }	// LSB first
static void pl(uint8_t *p, int i, int b) { if (b) p[i >> 3] |= (uint8_t)(1 << (i & 7)); else p[i >> 3] &= (uint8_t)~(1 << (i & 7)); }

uint16_t dstar_fcs(const uint8_t *p, int n)
{
	uint16_t f = 0xFFFF;
	for (int i = 0; i < n; i++) { f ^= p[i]; for (int k = 0; k < 8; k++) f = (uint16_t)((f >> 1) ^ ((f & 1) ? 0x8408 : 0)); }
	return (uint16_t)~f;
}
static void field(uint8_t *o, const char *s, int n) { int i = 0; for (; s && s[i] && i < n; i++) o[i] = (uint8_t)(s[i] >= 'a' && s[i] <= 'z' ? s[i] - 32 : s[i]); for (; i < n; i++) o[i] = ' '; }
void dstar_header_make(uint8_t h[41], const char *my, const char *sfx, const char *ur, const char *rpt1, const char *rpt2)
{
	memset(h, 0, 41);
	field(h + 3, rpt2, 8); field(h + 11, rpt1, 8); field(h + 19, ur, 8); field(h + 27, my, 8); field(h + 35, sfx, 4);
	uint16_t f = dstar_fcs(h, 39); h[39] = (uint8_t)f; h[40] = (uint8_t)(f >> 8);
}
static unsigned air_index(unsigned c) { unsigned row = c % 24; return row * 27 + (row < 12 ? row : 12) + c / 24; }
static void scramble(uint8_t *a)
{
	uint8_t st = 0x7F;
	for (int i = 0; i < 660; i++) { uint8_t fb = ((st >> 6) ^ (st >> 3)) & 1; a[i >> 3] ^= (uint8_t)(fb << (i & 7)); st = (uint8_t)((st << 1) | fb); }
}
static uint8_t cv(uint8_t st, uint8_t in) { uint8_t old = st >> 1; return (uint8_t)((in ^ (st & 1) ^ old) | ((in ^ old) << 1)); }
void dstar_header_encode(const uint8_t h[41], uint8_t air[83])
{
	memset(air, 0, 83);
	uint8_t st = 0;
	for (int i = 0; i < 330; i++) {
		uint8_t in = i < 328 ? (uint8_t)gl(h, i) : 0, p = cv(st, in);
		pl(air, (int)air_index(2u * i), p & 1); pl(air, (int)air_index(2u * i + 1), p >> 1);
		st = (uint8_t)(((st << 1) | in) & 3);
	}
	scramble(air);
}
int dstar_header_decode(const uint8_t a0[83], uint8_t h[41])
{
	uint8_t a[83]; static uint8_t surv[330];
	memcpy(a, a0, 83); scramble(a);
	unsigned m[4] = { 0, 9999, 9999, 9999 };
	for (int i = 0; i < 330; i++) {
		uint8_t r = (uint8_t)(gl(a, (int)air_index(2u * i)) | gl(a, (int)air_index(2u * i + 1)) << 1), hi = 0;
		unsigned nm[4];
		for (uint8_t s = 0; s < 4; s++) {
			uint8_t lo = s >> 1, hs = lo | 2, in = s & 1, x = r ^ cv(lo, in), y = r ^ cv(hs, in);
			unsigned da = m[lo] + (x & 1) + (x >> 1), db = m[hs] + (y & 1) + (y >> 1);
			nm[s] = da; if (db < da) { nm[s] = db; hi |= (uint8_t)(1 << s); }
		}
		memcpy(m, nm, sizeof m); surv[i] = hi;
	}
	memset(h, 0, 41);
	uint8_t s = 0;
	for (int i = 329; i >= 0; i--) { if (i < 328) pl(h, i, s & 1); s = (uint8_t)((s >> 1) | (((surv[i] >> s) & 1) << 1)); }
	return dstar_fcs(h, 39) == (uint16_t)(h[39] | h[40] << 8);
}

// ---- the voice codec ----
static mbe2400_state_t ds, es; static mbe_params_t dp, ep; static mbe_state_t ms; static mbe_frame_t fprev, fcur;
static int32_t dbuf[MBE_BUF_WORDS]; static mbe_est_state_t est;
static const mbe2400_mem_t dmem = { &ds, &dp, { &ms, &fprev, &fcur, dbuf } };
static const mbe2400_enc_mem_t emem = { &es, &est, &ep, dbuf };	// the scratch shared: never both at once

// ---- receive: the 4FSK path with two levels; chunks of a third of a superframe (672 bits), the data sync at the
// start of the first ----
static int8_t sync_syms[24];
static uint8_t sfb[252], slow_hdr[41], slow_have, txt_have;	// the superframe's 2016 bits; slow-data header, text
static int chunk; static uint32_t lock_n;
#define VQ3 24
static uint8_t vq[VQ3][9]; static volatile uint32_t vq_h, vq_t;
static uint32_t last_t;
static void slow(const uint8_t *b, int fr)	// the slow data of frame fr (1..20): 5-byte blocks over two frames
{
	static uint8_t blk[6];
	uint8_t d[3]; for (int i = 0; i < 3; i++) d[i] = b[i] ^ SLOW_MASK[i];
	if (fr & 1) { memcpy(blk, d, 3); return; }
	memcpy(blk + 3, d, 3);
	int type = blk[0] >> 4, n = blk[0] & 15;
	if (type == 5 && n <= 5) {		// the radio header, 5 bytes a block, from frame 1
		int off = ((fr - 1) / 2) * 5;
		for (int i = 0; i < n && off + i < 41; i++) slow_hdr[off + i] = blk[1 + i];
		slow_have |= (uint8_t)(1 << ((fr - 1) / 2));
		if ((slow_have & 0xFF) == 0xFF && dstar_fcs(slow_hdr, 39) == (uint16_t)(slow_hdr[39] | slow_hdr[40] << 8)) {
			memcpy(dstar.my, slow_hdr + 27, 8); dstar.my[8] = ' '; memcpy(dstar.my + 9, slow_hdr + 35, 4);
			for (int i = 12; i > 0 && dstar.my[i] == ' '; i--) dstar.my[i] = 0;
			memcpy(dstar.ur, slow_hdr + 19, 8); dstar.ur[8] = 0; memcpy(dstar.rpt1, slow_hdr + 11, 8); dstar.rpt1[8] = 0;
			memcpy(dstar.rpt2, slow_hdr + 3, 8); dstar.rpt2[8] = 0; dstar.flag1 = slow_hdr[0];
			dstar.headers++; slow_have = 0;
		}
	} else if (type == 4 && n < 4) {	// the text message, 5 characters a block
		for (int i = 0; i < 5; i++) dstar.text[5 * n + i] = (char)(blk[1 + i] >= 32 && blk[1 + i] < 127 ? blk[1 + i] : ' ');
		dstar.text[20] = 0; txt_have |= (uint8_t)(1 << n);
	}
}
static void voice_bits(int from)
{
	if (vq_h - vq_t >= VQ3) return;
	uint8_t *v = vq[vq_h % VQ3]; memset(v, 0, 9);
	for (int i = 0; i < 72; i++) pl(v, i, gl(sfb, from + i));
	WX_SYNC(); vq_h++;
}
static int confirmed;
static void frame(const int8_t *s, int n)
{
	if (fsk4_syncs != lock_n) { lock_n = fsk4_syncs; chunk = 0; confirmed = 0; }
	// noise matches the 24-symbol sync now and then: nothing plays until a second sync turns up a superframe later
	if (chunk == 2 && fsk4_next_ok) confirmed = 1;
	for (int i = 0; i < 672; i++) pl(sfb, 672 * chunk + i, s[i] > 0);
	if (chunk == 0 && confirmed) { dstar.active = 1; last_t = board_ticks(); }
	int lo = 672 * chunk, hi = lo + 672;
	for (int f = 1; f <= 21; f++) {		// 21: frame 0's voice of the next superframe, just before its sync
		int at = 24 + 96 * (f - 1);
		if (at >= lo && at < hi && confirmed) voice_bits(at);
		if (f <= 20 && at + 72 >= lo && at + 72 < hi) { uint8_t b[3] = { 0 }; for (int i = 0; i < 24; i++) pl(b, i, gl(sfb, at + 72 + i)); slow(b, f); }
	}
	if (chunk == 2) dstar.superframes++;
	chunk = (chunk + 1) % 3;		// counted from the lock (a pattern like the sync can turn up in voice bits)
	(void)n;
}
static fsk4_cfg_t cfg = { 5, sync_syms, 24, 672, frame, 0, 0, 0 };
void dstar_start(void)
{
	for (int i = 0; i < 24; i++) sync_syms[i] = (int8_t)(gl(SLOW_SYNC, i) ? 3 : -3);
	memset(&dstar, 0, sizeof dstar); vq_h = vq_t = 0; slow_have = txt_have = 0; lock_n = fsk4_syncs;
	mbe2400_dec_init(&dmem);
	fsk4_start(&cfg);
}
void dstar_samples(const int16_t *x, int n) { fsk4_samples(x, n); }
void dstar_poll(void)
{
	while (vq_h != vq_t && voice_room()) {
		static int16_t pcm[MBE_FRAME_LEN];
		uint8_t errs;
		if (mbe2400_dec_frame(&dmem, vq[vq_t % VQ3], &errs, pcm)) dstar.bad_voice++;
		voice_out(pcm); dstar.voice++;
		WX_SYNC(); vq_t++;
	}
	if (dstar.active && board_ticks() - last_t > 600u * TICK_MS) dstar.active = 0;
}

// ---- transmit ----
#include "txq.h"
#define QN TXQ_N
#define q txq		// shared with the other digital transmitters (txq.h)
#define pend txpend
static volatile uint32_t q_head, q_tail, q_last;
static volatile uint32_t p_head, p_tail;
static uint8_t aq[8][9]; static volatile uint32_t a_head, a_tail;
static uint8_t hdr_tx[41]; static char txt_tx[21];
static int seq, tstate, twant_end, cycle;
static void bit(int b) { b ^= dstar_tx_invert; q[q_head % QN] = (uint8_t)(b ? 1 : 3); WX_SYNC(); q_head++; }	// 1: +3 (dibit 01), 0: -3
static void bytes_lsb(const uint8_t *p, int nbits) { for (int i = 0; i < nbits; i++) bit(gl(p, i)); }
void dstartx_start(const char *my, const char *ur, const char *text) { dstartx_start_via(my, ur, 0, 0, text); }
// Through a repeater or a hotspot (Copyright (C) 2026 Manuel - EA7JRS): RPT1 the repeater's callsign and module, RPT2
// its gateway ("EA7JRS B", "EA7JRS G"), and the repeater flag (0x40) in the first byte: MMDVMHost (Pi-Star) drops a
// header without it ("non repeater RF header") or for another RPT1. rpt1 0: DIRECT both, no flag (simplex)
void dstartx_start_via(const char *my, const char *ur, const char *rpt1, const char *rpt2, const char *text)
{
	char m[9] = { 0 }, sfx[5] = { 0 }; int i = 0, j = 0;
	while (my[i] && my[i] != ' ' && i < 8) { m[i] = my[i]; i++; }
	if (my[i] == ' ') { i++; while (my[i] && j < 4) sfx[j++] = my[i++]; }
	dstar_header_make(hdr_tx, m, sfx, ur && ur[0] ? ur : "CQCQCQ", rpt1 ? rpt1 : "DIRECT", rpt2 ? rpt2 : "DIRECT");
	if (rpt1) { hdr_tx[0] = 0x40; uint16_t f = dstar_fcs(hdr_tx, 39); hdr_tx[39] = (uint8_t)f; hdr_tx[40] = (uint8_t)(f >> 8); }
	memset(txt_tx, 0, sizeof txt_tx); if (text) strncpy(txt_tx, text, 20);
	q_head = q_tail = q_last = 0; p_head = p_tail = 0; a_head = a_tail = 0; seq = 0; tstate = 0; twant_end = 0; cycle = 0;
	mbe2400_enc_init(&emem);
	for (int k = 0; k < 64 * 2; k++) bit(!(k & 1));		// preamble 1010... (128 bits: the far end's squelch)
	static const uint16_t fs = 0x7650;			// frame sync, 15 bits
	for (int k = 14; k >= 0; k--) bit((fs >> k) & 1);
	uint8_t air[83]; dstar_header_encode(hdr_tx, air); bytes_lsb(air, 660);
}
void dstartx_pcm(const int16_t *x, int n)
{
	for (int i = 0; i < n; i++) pend[(p_head + (uint32_t)i) & 1023] = x[i];
	WX_SYNC(); p_head += (uint32_t)n;
	if (p_head - p_tail > 1024) p_tail = p_head - 1024;
}
void dstartx_stop(void) { twant_end = 1; }
static void slow_tx(uint8_t out[3])	// the slow data of frame seq (1..20): text blocks in the first superframes, else the header
{
	uint8_t blk[6]; memset(blk, 0x66, 6);
	int slot = (seq - 1) / 2;
	if (txt_tx[0] && cycle % 4 == 0 && slot < 4) { blk[0] = (uint8_t)(0x40 | slot); for (int i = 0; i < 5; i++) blk[1 + i] = (uint8_t)(txt_tx[5 * slot + i] ? txt_tx[5 * slot + i] : ' '); }
	else {
		int off = slot * 5;
		if (off < 41) { int n = 41 - off > 5 ? 5 : 41 - off; blk[0] = (uint8_t)(0x50 | n); memcpy(blk + 1, hdr_tx + off, (size_t)n); }
	}
	const uint8_t *src = (seq & 1) ? blk : blk + 3;
	for (int i = 0; i < 3; i++) out[i] = src[i] ^ SLOW_MASK[i];
}
void dstartx_poll(void)
{
	// 1.4: up to three frames a call when behind (a slow pass of the main loop, e.g. a screen redraw, left the encoder
	// behind for good at one a call: the queue then sent silence in the middle of the voice)
	for (int ne = 0; ne < 3 && tstate == 0 && !twant_end && p_head - p_tail >= MBE_FRAME_LEN && a_head - a_tail < 8; ne++) {	// 1.1.3: none after PTT up (as ysftx.c)
		static int16_t pcm[MBE_FRAME_LEN];
		for (int i = 0; i < MBE_FRAME_LEN; i++) pcm[i] = pend[(p_tail + (uint32_t)i) & 1023];
		WX_SYNC(); p_tail += MBE_FRAME_LEN;
		mbe2400_enc_frame(&emem, pcm, aq[a_head % 8]);
		WX_SYNC(); a_head++;
	}
	if (tstate) return;
	uint32_t queued = q_head - q_tail;
	if (QN - queued > 400 && (a_head != a_tail || queued < 2 * 144 || twant_end)) {
		if (twant_end && a_head == a_tail) {
			static const uint8_t end[6] = { 0x55, 0x55, 0x55, 0x55, 0xC8, 0x7A };
			bytes_lsb(end, 48);
			while (q_head % 144) bit(q_head & 1);
			q_last = q_head; tstate = 1;
			return;
		}
		uint8_t v[9], sd[3];
		if (a_head != a_tail) { memcpy(v, aq[a_tail % 8], 9); WX_SYNC(); a_tail++; }
		else { static const int16_t z[MBE_FRAME_LEN] = { 0 }; mbe2400_enc_frame(&emem, z, v); }
		if (seq == 0) memcpy(sd, SLOW_SYNC, 3); else slow_tx(sd);
		bytes_lsb(v, 72); bytes_lsb(sd, 24);
		if (++seq == 21) { seq = 0; cycle++; }
	}
}
int dstartx_chunk(uint8_t out[36])
{
	if (q_head - q_tail < 144) return 0;
	for (int i = 0; i < 36; i++) {
		uint8_t b = 0;
		for (int j = 0; j < 4; j++) b = (uint8_t)(b << 2 | q[(q_tail + (uint32_t)(4 * i + j)) % QN]);
		out[i] = b;
	}
	WX_SYNC(); q_tail += 144;
	return q_last && q_tail >= q_last ? 2 : 1;
}
