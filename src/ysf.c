// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: Yaesu System Fusion (C4FM) receive: DN (V/D mode 2, AMBE+2 through the codec) and VW (full-rate IMBE
// through the P25 vocoder). Format facts (Yaesu "Amateur Radio Digital Standards" 1.02, as MMDVMHost and
// DM32-nxdn-p25 implement them):
//  - 480 symbols / 100 ms at 4800 symbols/s: sync D471C9634D (20 symbols), FICH (200 bits), payload 5 x 144 bits.
//  - FICH: interleaved (100 pairs, position 40 (i mod 5) + 2 (i div 5)), K=5 rate 1/2 (G1 1+D3+D4, G2 1+D+D2+D4),
//    4 Golay (24,12) words, 6 bytes with a CRC-16 (CCITT, inverted).
//  - DCH (callsigns): whitened PN(9,5) seed 0x1C9, CRC-16 over the whitened bytes, convolution, interleave
//    (9 x 20 for DCH1, 5 x 20 for DCH2). Header: two DCH1 (9 + 9 bytes a block): destination + source.
//    DN: a DCH2 (5 bytes a block); frame 0 the destination, frame 1 the source.
//  - DN voice: 13 bytes a block after the DCH2: interleaved 26 x 4, whitened; the first 27 parameters three times,
//    then 22 once.
//  - VW voice: 18 bytes a block, the IMBE code words (P25's 144 bits) under a fixed interleave.
#include "conceal.h"
#include "ysf.h"
#include "fsk4.h"
#include "ambe.h"
#include "codec.h"
#include "voice.h"
#include "imbe/imbe_state.h"
#include "mini.h"

ysf_state_t ysf;
static const int8_t sync[20] = { -3, 3, 3, 1, 3, -3, 1, 3, -3, 1, -1, 3, 3, -1, 1, -3, 3, 1, -3, 3 };	// D471C9634D
static uint8_t dibit(int8_t s) { return s == 3 ? 1 : s == 1 ? 0 : s == -1 ? 2 : 3; }
static int gb(const uint8_t *p, unsigned i) { return (p[i >> 3] >> (7 - (i & 7))) & 1; }
static void pb(uint8_t *p, unsigned i, int b) { if (b) p[i >> 3] |= (uint8_t)(0x80u >> (i & 7)); else p[i >> 3] &= (uint8_t)~(0x80u >> (i & 7)); }

static uint16_t crc16(const uint8_t *d, int n)
{
	uint16_t c = 0;
	for (int i = 0; i < n; i++) { c ^= (uint16_t)(d[i] << 8); for (int k = 0; k < 8; k++) c = (uint16_t)(c & 0x8000 ? (c << 1) ^ 0x1021 : c << 1); }
	return (uint16_t)~c;
}
static void whitening(uint8_t out[20])		// PN(9,5) from 0x1C9: shift right, output bit 0, feedback bit 0 ^ bit 4
{
	uint16_t r = 0x1C9;
	for (int i = 0; i < 160; i++) {
		int o = r & 1;
		r = (uint16_t)((r >> 1) | (((r ^ (r >> 4)) & 1) << 8));
		pb(out, (unsigned)i, o);
	}
}

// ---- EA7JRS: how sure each received bit is (fsk4.c), for soft decision. The frame's packed bits (b in frame()) are
// two a symbol in order, so bit j of the frame is half of symbol j / 2: the sign bit (high nibble) or the size bit ----
static const uint8_t *cur_b, *cur_sr;
static uint8_t relp(const uint8_t *p, unsigned q)	// bit q of the bytes at p, which lie in the frame
{
	if (!cur_sr) return 15;
	unsigned j = (unsigned)(p - cur_b) * 8u + q; uint8_t r = cur_sr[j >> 1];
	return (uint8_t)(j & 1 ? r & 15 : r >> 4);
}
static uint8_t wbuf[360];		// the weights of the block being decoded (fich, dch)
static uint8_t wt(uint8_t r) { return (uint8_t)((r > 4 ? 4 : r) + 1); }	// a bit's weight, 1..5 (as M17's and NXDN's)

// ---- Viterbi, K = 5 (16 states). EA7JRS: soft decision: a disagreeing bit costs its weight (rin: the weights of
// in's bits by position; null: hard, 1 each) ----
#ifndef YSF_SOFT
#define YSF_SOFT 1	// (0: hard decision, for the PC test's comparison)
#endif
static uint8_t par5(unsigned x) { x &= 0x1F; x ^= x >> 4; x ^= x >> 2; x ^= x >> 1; return x & 1; }
static int viterbi(const uint8_t *in, const uint8_t *rin, uint16_t (*pos)(int), int pairs, uint8_t *out, int nbits)
{
	static uint32_t surv[180];
	uint16_t m[16], nm[16];
	for (int s = 0; s < 16; s++) m[s] = s ? 0x3FFF : 0;
	for (int i = 0; i < pairs; i++) {
		int n = pos(i), r0 = gb(in, (unsigned)n), r1 = gb(in, (unsigned)n + 1);
		int w0 = rin ? rin[n] : 1, w1 = rin ? rin[n + 1] : 1;
		uint32_t sv = 0;
		for (int s = 0; s < 16; s++) {
			uint16_t best = 0xFFFF; int pick = 0;
			for (int h = 0; h < 2; h++) {
				int ps = (s >> 1) | (h << 3);
				unsigned reg = (unsigned)(ps << 1 | (s & 1)) & 0x1F;
				int g1 = par5(reg & 0x19), g2 = par5(reg & 0x17);
				uint16_t d = (uint16_t)(m[ps] + (g1 != r0 ? w0 : 0) + (g2 != r1 ? w1 : 0));
				if (d < best) { best = d; pick = h; }
			}
			nm[s] = best;
			if (pick) sv |= 1u << s;
		}
		for (int s = 0; s < 16; s++) m[s] = nm[s];
		surv[i] = sv;
	}
	int s = 0;
	for (int i = pairs - 1; i >= 0; i--) {
		if (i < nbits) pb(out, (unsigned)i, s & 1);
		int h = (surv[i] >> s) & 1;
		s = (s >> 1) | (h << 3);
	}
	return m[0];
}
static uint16_t pos5(int i) { return (uint16_t)(40 * (i % 5) + 2 * (i / 5)); }
static uint16_t pos9(int i) { return (uint16_t)(40 * (i % 9) + 2 * (i / 9)); }

static uint32_t par23(uint32_t d) { uint32_t r = (d & 0xFFF) << 11; for (int b = 22; b >= 11; b--) if (r & (1u << b)) r ^= 0xC75u << (b - 11); return r & 0x7FF; }
static int ones(uint32_t v) { int n = 0; while (v) { v &= v - 1; n++; } return n; }
static int golay24(uint32_t cw, uint32_t *d)	// up to three errors; 0 if not correctable
{
	uint32_t data = (cw >> 12) & 0xFFF, syn = ((cw >> 1) & 0x7FF) ^ par23(data);
	if (ones(syn) <= 3) { *d = data; return 1; }
	for (int i = 0; i < 12; i++) { uint32_t s = syn ^ par23(1u << i); if (ones(s) <= 2) { *d = data ^ (1u << i); return 1; } }
	for (int i = 0; i < 12; i++) for (int j = i + 1; j < 12; j++) { uint32_t s = syn ^ par23(1u << i) ^ par23(1u << j); if (ones(s) <= 1) { *d = data ^ (1u << i) ^ (1u << j); return 1; } }
	for (int i = 0; i < 12; i++) for (int j = i + 1; j < 12; j++) for (int k = j + 1; k < 12; k++)
		if (!(syn ^ par23(1u << i) ^ par23(1u << j) ^ par23(1u << k))) { *d = data ^ (1u << i) ^ (1u << j) ^ (1u << k); return 1; }
	return 0;
}

static int fich(const uint8_t *in)
{
	uint8_t o[13] = { 0 };
	for (unsigned i = 0; i < 200; i++) wbuf[i] = wt(relp(in, i));
	viterbi(in, YSF_SOFT ? wbuf : 0, pos5, 100, o, 96);
	uint32_t b[4];
	for (int w = 0; w < 4; w++) {
		uint32_t v = (uint32_t)o[3 * w] << 16 | (uint32_t)o[3 * w + 1] << 8 | o[3 * w + 2];
		if (!golay24(v, &b[w])) return 0;
	}
	uint8_t f[6] = { (uint8_t)(b[0] >> 4), (uint8_t)(b[0] << 4 | b[1] >> 8), (uint8_t)b[1], (uint8_t)(b[2] >> 4), (uint8_t)(b[2] << 4 | b[3] >> 8), (uint8_t)b[3] };
	uint16_t c = crc16(f, 4);
	if (f[4] != (uint8_t)(c >> 8) || f[5] != (uint8_t)c) return 0;
	ysf.fi = f[0] >> 6; ysf.fn = (f[1] >> 3) & 7; ysf.ft = f[1] & 7; ysf.dt = f[2] & 3; ysf.dgid = f[3] & 0x7F;
	return 1;
}
static int dch(const uint8_t *in, const uint8_t *wts, int len, int nine, uint8_t *data)
{
	uint8_t o[23] = { 0 };
	viterbi(in, YSF_SOFT ? wts : 0, nine ? pos9 : pos5, nine ? 180 : 100, o, (len + 2) * 8);
	uint16_t c = crc16(o, len);
	if (o[len] != (uint8_t)(c >> 8) || o[len + 1] != (uint8_t)c) return 0;
	uint8_t w[20]; whitening(w);
	for (int i = 0; i < len; i++) data[i] = o[i] ^ w[i];
	return 1;
}
static void wx_frame(const uint8_t *pl);
static void callsign(char *dst, const uint8_t *src)
{
	int n = 0;
	for (int i = 0; i < 10; i++) { char ch = (char)src[i]; dst[n++] = ch >= 32 && ch < 127 ? ch : ' '; }
	while (n && dst[n - 1] == ' ') n--;
	dst[n] = 0;
}

// ---- voice queues: DN as DMR AMBE frames (codec), VW as IMBE parameter vectors (P25's vocoder) ----
#define NQ 20
static uint8_t aq[NQ][9]; static volatile uint32_t aq_h, aq_t;
static int16_t iq[NQ][8]; static volatile uint32_t iq_h, iq_t;

static void dn_voice(const uint8_t *field)
{
	uint8_t vch[13] = { 0 }, w[20], params[49], vr[104];
	for (unsigned i = 0; i < 104; i++) { unsigned q = 4 * (i % 26) + i / 26; pb(vch, i, gb(field, q)); vr[i] = wt(relp(field, q)); }
	whitening(w);
	for (int i = 0; i < 13; i++) vch[i] ^= w[i];
	// the first 27 parameters, sent three times: by majority. EA7JRS: soft, each copy voting by its weight (two
	// doubtful copies no longer outvote a sure one)
	for (int k = 0; k < 27; k++) {
		int v = 0;
		for (int c = 0; c < 3; c++) { unsigned i = (unsigned)(3 * k + c); v += (gb(vch, i) ? 1 : -1) * (YSF_SOFT ? vr[i] : 1); }
		params[k] = (uint8_t)(v > 0);
	}
	for (int k = 27; k < 49; k++) params[k] = (uint8_t)gb(vch, (unsigned)(k + 54));
	if (aq_h - aq_t >= NQ) return;
	ambe_encode(params, aq[aq_h % NQ]);
	WX_SYNC(); aq_h++;
	ysf.voice++;
}
static const uint8_t vw_il[144] = {
	0, 7, 12, 19, 24, 31, 36, 43, 48, 55, 60, 67, 72, 79, 84, 91, 96, 103, 108, 115, 120, 127, 132, 139,
	1, 6, 13, 18, 25, 30, 37, 42, 49, 54, 61, 66, 73, 78, 85, 90, 97, 102, 109, 114, 121, 126, 133, 138,
	2, 9, 14, 21, 26, 33, 38, 45, 50, 57, 62, 69, 74, 81, 86, 93, 98, 105, 110, 117, 122, 129, 134, 141,
	3, 8, 15, 20, 27, 32, 39, 44, 51, 56, 63, 68, 75, 80, 87, 92, 99, 104, 111, 116, 123, 128, 135, 140,
	4, 11, 16, 23, 28, 35, 40, 47, 52, 59, 64, 71, 76, 83, 88, 95, 100, 107, 112, 119, 124, 131, 136, 143,
	5, 10, 17, 22, 29, 34, 41, 46, 53, 58, 65, 70, 77, 82, 89, 94, 101, 106, 113, 118, 125, 130, 137, 142,
};
int p25_codeword_vector(const uint8_t *cw, int16_t *v, int *e0);	// p25.c: one IMBE code word (144 bits, in order) to u0..u7; the errors
int p25_codeword_vector_soft(const uint8_t *cw, const uint8_t *rel, int16_t *v, int *e0);	// EA7JRS: the same by soft decision
static uint8_t iq_e0[NQ], iq_et[NQ];
static conceal_t ysf_cv, ysf_ca;	// 1.4: frame repeat and mute (conceal.c), VW and DN
static void vw_voice(const uint8_t *field)
{
	static uint8_t cw[144], cr[144];
	for (int k = 0; k < 144; k++) { cw[k] = (uint8_t)gb(field, vw_il[k]); cr[k] = relp(field, vw_il[k]); }
	if (iq_h - iq_t >= NQ) return;
	{ int e0 = 0, et = YSF_SOFT && cur_sr ? p25_codeword_vector_soft(cw, cr, iq[iq_h % NQ], &e0) : p25_codeword_vector(cw, iq[iq_h % NQ], &e0); iq_e0[iq_h % NQ] = (uint8_t)e0; iq_et[iq_h % NQ] = (uint8_t)et; }
	WX_SYNC(); iq_h++;
	ysf.voice++;
}

static void frame(const int8_t *s, int n)
{
	static uint8_t b[120];
	memset(b, 0, sizeof b);
	for (int k = 0; k < 480 && k < n; k++) b[k >> 2] |= (uint8_t)(dibit(s[k]) << (6 - 2 * (k & 3)));
	cur_b = b; cur_sr = fsk4_rel_of(s);		// (EA7JRS: soft decision)
	ysf.frames++;
	if (!fich(b + 5)) { ysf.bad++; return; }
	const uint8_t *pl = b + 30;
	if (ysf.fi == 0 || ysf.fi == 2) {		// header / terminator: CSD1 (destination, source) in the first DCH1
		uint8_t c1[45] = { 0 }, d[20];
		for (int i = 0; i < 5; i++) { memcpy(c1 + 9 * i, pl + 18 * i, 9); for (unsigned q = 0; q < 72; q++) wbuf[72 * i + q] = wt(relp(pl + 18 * i, q)); }
		if (dch(c1, wbuf, 20, 1, d)) { callsign(ysf.dst, d); callsign(ysf.src, d + 10); ysf.ids++; }
		ysf.active = ysf.fi == 0;
		return;
	}
	if (ysf.fi != 1) return;
	if (ysf.dt == 1) { wx_frame(pl); return; }	// Data FR: a WIRES-X reply
	ysf.active = 1;
	if (ysf.dt == 2) {				// DN: DCH2 pieces, then the voice
		uint8_t c2[25], d[10];
		for (int i = 0; i < 5; i++) { memcpy(c2 + 5 * i, pl + 18 * i, 5); for (unsigned q = 0; q < 40; q++) wbuf[40 * i + q] = wt(relp(pl + 18 * i, q)); }
		if (dch(c2, wbuf, 10, 0, d)) {
			if (ysf.fn == 0) callsign(ysf.dst, d);
			else if (ysf.fn == 1) { callsign(ysf.src, d); ysf.ids++; }
		}
		for (int i = 0; i < 5; i++) dn_voice(pl + 18 * i + 5);
	} else if (ysf.dt == 3) {			// VW: full-rate IMBE (the first frame has a sub-header in blocks 0-2)
		int first = (ysf.fn == 0 && ysf.ft == 1) ? 3 : 0;
		for (int i = first; i < 5; i++) vw_voice(pl + 18 * i);
	}
}

// WIRES-X replies (layout as YSFGateway's WiresX.cpp writes them, and DM32-nxdn-p25 reads them): Data FR frames
// FN 1..FT; frame 1's DCH2 and both DCHs of the frames after it are the data; "5D 51/41 5F 26", node ID (5 digits),
// node name (10), ..., status digit at 35; linked: room ID at 36, its name at 41; ETX 03 then a checksum
static uint8_t wx_buf[260]; static int wx_next, wx_count;
static int wx_id(const uint8_t *in, uint32_t *o) { uint32_t v = 0; for (int i = 0; i < 5; i++) { if (in[i] < '0' || in[i] > '9') return 0; v = v * 10 + (uint32_t)(in[i] - '0'); } *o = v; return 1; }
static void wx_text(char *o, const uint8_t *in, int n) { while (n && in[n - 1] == ' ') n--; for (int i = 0; i < n; i++) o[i] = in[i] >= ' ' && in[i] <= '~' ? (char)in[i] : '?'; o[n] = 0; }
static void wx_reply(const uint8_t *d, int len)
{
	int end = len - 2;
	for (; end >= 36; end--) {
		uint8_t s = 0; for (int i = 0; i <= end; i++) s += d[i];
		if (d[end] == 3 && s == d[end + 1]) break;
	}
	if (end < 36 || d[1] != 0x5D || d[3] != 0x5F || d[4] != 0x26 || (d[2] != 0x51 && d[2] != 0x41) || d[35] < '0' || d[35] > '3') return;
	if (!wx_id(d + 5, &ysf.wx_node_id)) return;
	ysf.wx_cmd = d[2] == 0x51 ? 1 : 2; ysf.wx_status = (uint8_t)(d[35] - '0');
	wx_text(ysf.wx_node, d + 10, 10);
	ysf.wx_room = 0; ysf.wx_name[0] = 0;
	if (ysf.wx_status == 3 && end >= 57 && wx_id(d + 36, &ysf.wx_room)) wx_text(ysf.wx_name, d + 41, 16);
	ysf.wx_seq++;
}
static void wx_frame(const uint8_t *pl)
{
	if (ysf.fn == 0 || ysf.ft < 2 || ysf.fn > ysf.ft) { if (ysf.fn != 0) wx_next = 0; return; }
	uint8_t c1[45], c2[45], d1[20], d2[20];
	for (int i = 0; i < 5; i++) { memcpy(c1 + 9 * i, pl + 18 * i, 9); for (unsigned q = 0; q < 72; q++) wbuf[72 * i + q] = wt(relp(pl + 18 * i, q)); }
	int ok1 = dch(c1, wbuf, 20, 1, d1);
	for (int i = 0; i < 5; i++) { memcpy(c2 + 9 * i, pl + 18 * i + 9, 9); for (unsigned q = 0; q < 72; q++) wbuf[72 * i + q] = wt(relp(pl + 18 * i + 9, q)); }
	int ok2 = dch(c2, wbuf, 20, 1, d2);
	if (ysf.fn == 1) { if (!ok2) { wx_next = 0; return; } wx_count = ysf.ft; wx_next = 2; memcpy(wx_buf, d2, 20); return; }
	if (ysf.fn != wx_next || ysf.ft != wx_count || !ok1 || !ok2) { wx_next = 0; return; }
	int at = (2 * ysf.fn - 3) * 20;
	if (at + 40 > (int)sizeof wx_buf) { wx_next = 0; return; }
	memcpy(wx_buf + at, d1, 20); memcpy(wx_buf + at + 20, d2, 20);
	wx_next++;
	if (ysf.fn == ysf.ft) { wx_next = 0; wx_reply(wx_buf, at + 40); }
}
static const fsk4_cfg_t cfg = { 5, sync, 20, 480, frame, 0, 0, 0, 0 };
void ysf_start(void) { memset(&ysf, 0, sizeof ysf); aq_h = aq_t = iq_h = iq_t = 0; conceal_reset(&ysf_cv); conceal_reset(&ysf_ca); imbe_init(); fsk4_start(&cfg); }
void ysf_samples(const int16_t *x, int n) { fsk4_samples(x, n); }
void ysf_poll(void)
{
	for (int k = 0; k < 2 && voice_room(); k++) {
		static int16_t pcm[160];
		if (aq_h != aq_t) {
			static uint8_t bits[49];
			int e0 = 0, r = ambe_decode_e0(aq[aq_t % NQ], bits, &e0);
#ifdef YSF_TEST
			{ extern void nxdn_test_voice(const uint8_t *b, int r, int e0); nxdn_test_voice(bits, r, e0); }	// tests/dig_air_test.c
#endif
			if (conceal_ambe(&ysf_ca, bits, r, e0) == CONCEAL_MUTE) memset(pcm, 0, sizeof pcm); else codec_decode(bits, pcm);
			voice_out(pcm);
			WX_SYNC(); aq_t++;
		} else if (iq_h != iq_t) {
			int16_t *f = iq[iq_t % NQ];
			if (conceal_imbe(&ysf_cv, f, iq_e0[iq_t % NQ], iq_et[iq_t % NQ]) == CONCEAL_MUTE) memset(pcm, 0, sizeof pcm); else imbe_decode(f, pcm);
			voice_out(pcm);
			WX_SYNC(); iq_t++;
		} else break;
	}
	voice_idle_check();
	if (!fsk4_locked()) ysf.active = 0;
}
