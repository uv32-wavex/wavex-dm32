// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 PD2EMC
// WaveX DM-32: TETRA receive on the radio (tetra_radio.h). The 2 ms timer collects the discriminator's 32 kHz samples
// (c7000.c), the main loop decodes them and tunes. The search and the order of the work follow M17Forge's
// radio_tetra.c (Copyright (c) 2026 M17Forge contributors, lyra XE1POC), without its tasks
#include "tetra_radio.h"
#include "board.h"
#include "c7000.h"
#include "codec.h"
#include "mini.h"
#include "rf.h"
#include "settings.h"
#include "voice.h"

#define RATE		32000u
#define COUNTS_KHZ	1200u		// the discriminator's samples, a kHz of deviation (FM_DEV_COEF 0x40A25)
#define RING		16384u		// half a second: a screen redraw holds the main loop
#define BLOCK		128
#define PASS		16		// blocks a pass at most (64 ms of signal), so the keys and the screen get their turn
#define SCAN_MS		20u		// the search and the level
#define PCMN		4096u		// speech at 8 kHz: half a second
#define PRIME		960u		// queued before a call starts to play: one frame in 18 carries no speech, a redraw takes time
#define PCM_END_MS	200u		// no speech for so long: the call paused or ended
#define TONE_MS		1400u		// the sound test
#define MARKS		16

typedef struct {
	tetra_rx_t rx;
	tetra_scan_t scan;
	int16_t ring[RING];
	int16_t pcm[PCMN];
} work_t;

static work_t *mem;			// in the codec's memory; 0: off
static uint32_t want_hz, tuned_hz, ticked, span, work;
static uint8_t load, flip;
static uint8_t band = 4;		// 420-430 MHz

// The receive chain's inverse up to 9 kHz (the IF filter and the tap's own low-pass), 16 taps at 32 kHz: M17Forge's,
// fitted on TETRA carriers' own symbols
static const int16_t wide_eq[16] = { 691, -2510, 4512, -4832, 2921, 3821, -13069, 17,
	3362, -3634, 3119, -1440, 297, 285, -305, 128 };

// Speech: the decoder gives 240 samples twice in 57 ms (none in a control frame), the speaker's queue (voice.c) takes 160
static uint32_t pcm_w, pcm_r, pcm_ms, heard;
static uint8_t primed;
static uint32_t tone_ms, tone_t, tone_n;	// the sound test: since when (0 off), and its measurement's start
static uint8_t tone_at;
static uint16_t tone_rate;
// The talkgroups marked: here, so they stay when TETRA is closed
static uint32_t marks[MARKS];
static uint8_t marks_n, only;
static uint32_t stay_hz;			// told to stay there (0: not), and direct mode or not
static uint8_t stay_direct;

static void on_pcm(void *ctx, const int16_t x[TETRA_PCM_SAMPLES])
{
	work_t *m = ctx;
	if (m->scan.phase != TETRA_SCAN_OFF) return;		// (a search passes cells: no snippets of them)
	heard++;
	pcm_ms = millis();
	if (tone_ms || PCMN - (pcm_w - pcm_r) < TETRA_PCM_SAMPLES) return;
	for (uint32_t i = 0; i < TETRA_PCM_SAMPLES; i++) m->pcm[(pcm_w + i) & (PCMN - 1)] = x[i];
	pcm_w += TETRA_PCM_SAMPLES;
}
static void hush(void) { pcm_r = pcm_w; primed = 0; tone_ms = 0; voice_stop(); }
static void tone(uint32_t now)			// 1 kHz, and how many samples a second the speaker really takes
{
	static const int16_t sine[8] = { 0, 5657, 8000, 5657, 0, -5657, -8000, -5657 };
	int16_t x[160];
	uint32_t ms = now - tone_ms, t = board_ticks(), n = voice_pushed();
	for (int i = 0; i < 160; i++) x[i] = sine[i & 7];
	if (ms < TONE_MS) for (int k = 0; k < 13 && voice_room(); k++) voice_out(x);
	if (!tone_at && ms >= 300u) { tone_at = 1; tone_t = t; tone_n = n; }
	if (tone_at == 1 && ms >= 1300u) {
		uint32_t dt = (t - tone_t) / 1000u;
		tone_at = 2; tone_rate = dt ? (uint16_t)((n - tone_n) * TICK_MS / dt) : 0;
	}
	if (ms >= TONE_MS) { tone_ms = 0; pcm_r = pcm_w; primed = 0; }
}
static void speak(uint32_t now)
{
	int16_t x[160];
	uint32_t n = pcm_w - pcm_r;
	int over = now - pcm_ms > PCM_END_MS;
	if (tone_ms) { tone(now); return; }
	if (n >= PRIME || (n && over)) primed = 1;
	while (primed && voice_room()) {
		n = pcm_w - pcm_r;
		if (!n && over) { primed = 0; break; }
		if (n < 160) { if (!over) break; } else n = 160;
		for (uint32_t i = 0; i < 160; i++) x[i] = i < n ? mem->pcm[(pcm_r + i) & (PCMN - 1)] : 0;
		pcm_r += n;
		voice_out(x);
	}
	voice_idle_check();
}
// Messages: the same one again within MSG_SAME_MS is a repeat (a network sends each a few times)
#define MSGS		10
#define MSG_SAME_MS	15000u
static tetra_msg_t msg[MSGS];
static uint8_t msg_n;
static char plain(uint8_t c)			// Latin-1 to what the fonts have
{
	static const char fold[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
	return c >= 0xC0 ? fold[c - 0xC0] : c >= ' ' && c <= '~' ? (char)c : c == 0xA0 ? ' ' : '?';
}
static void on_sds(void *ctx, const tetra_sds_t *s)
{
	work_t *m = ctx;
	tetra_msg_t x;
	int i = 0, k;
	if (m->scan.phase != TETRA_SCAN_OFF) return;
	memset(&x, 0, sizeof x);
	x.from = s->from; x.to = s->to; x.ms = millis(); x.kind = s->kind; x.unread = 1;
	if (s->kind == TETRA_SDS_STATUS) x.status = s->status;
	else for (int j = 0; j < TETRA_SDS_TEXT && s->text[j]; j++) x.text[j] = plain((uint8_t)s->text[j]);
	for (i = 0; i < msg_n; i++)
		if (msg[i].from == x.from && msg[i].to == x.to && msg[i].kind == x.kind && msg[i].status == x.status &&
		    x.ms - msg[i].ms < MSG_SAME_MS && !strcmp(msg[i].text, x.text)) return;
	if (msg_n < MSGS) msg_n++;
	for (k = msg_n - 1; k > 0; k--) msg[k] = msg[k - 1];
	msg[0] = x;
}
int tetra_msgs(void) { return msg_n; }
int tetra_msgs_new(void) { int n = 0; for (int i = 0; i < msg_n; i++) n += msg[i].unread; return n; }
const tetra_msg_t *tetra_msg(int i) { return i >= 0 && i < msg_n ? &msg[i] : 0; }
void tetra_msgs_read(void) { for (int i = 0; i < msg_n; i++) msg[i].unread = 0; }
void tetra_msgs_clear(void) { msg_n = 0; }
void tetra_signals(uint32_t *signals, uint32_t *data)
{
	*signals = mem ? mem->rx.signals : 0;
	*data = mem ? mem->rx.data : 0;
}

static void marks_set(tetra_rx_t *rx)		// a new cell: its own talkgroups, and the marks
{
	memset(rx->heard, 0, sizeof rx->heard);
	rx->last_ssi = 0;			// (nor the last call of another cell)
	for (int i = 0; i < marks_n; i++) (void)tetra_rx_mark(rx, marks[i], true);
	tetra_rx_filter(rx, only);
}

static void on_tune(void *ctx, uint32_t hz) { (void)ctx; want_hz = hz; }

static void retune(void)
{
	if (!want_hz || want_hz == tuned_hz) return;
	tuned_hz = want_hz;
	rf_quick_tune(tuned_hz);
	c7_wide_flush();
}

// The first four marked talkgroups and "only the marked ones" are kept over power-off, in the 16 bytes of the first two
// points of WaveX 1.6 (waypts.c brought those over in 1.7): x[230 + 0, 4, 8, 12] 3 bytes each, x[237] the choice,
// x[233] and x[241] 0x7F, which makes them no valid latitude
#define KEEPG 230
void tetra_marks_keep(void)
{
	uint8_t b[16] = { 0 };
	for (int i = 0; i < 4 && i < marks_n; i++) for (int k = 0; k < 3; k++) b[4 * i + k] = (uint8_t)(marks[i] >> (8 * k));
	b[3] = b[11] = 0x7F; b[7] = only;
	if (memcmp(b, &saved.x[KEEPG], 16)) { memcpy(&saved.x[KEEPG], b, 16); settings_dirty(); }
}
static void marks_kept(void)			// once after power-on
{
	static uint8_t done;
	const uint8_t *b = &saved.x[KEEPG];
	if (done) return;
	done = 1;
	if (b[3] != 0x7F || b[11] != 0x7F) return;
	for (int i = 0; i < 4; i++) (void)tetra_mark((uint32_t)b[4 * i] | (uint32_t)b[4 * i + 1] << 8 | (uint32_t)b[4 * i + 2] << 16, 1);
	(void)tetra_only(b[7] == 1);
}

int tetra_start(void)
{
	uint32_t size = 0;
	if (mem) return 1;
	marks_kept();
	stay_hz = 0;
	work_t *m = codec_lend(&size);
	if (size < sizeof *m) { codec_start(); return 0; }
	memset(m, 0, sizeof *m);
	want_hz = tuned_hz = tetra_bands[band].lo_hz;
	if (!tetra_rx_open(&m->rx, RATE, COUNTS_KHZ, wide_eq, 16, on_tune, 0)) { codec_start(); return 0; }
	(void)tetra_rx_voice(&m->rx, tetra_tables_room(), on_pcm, m);	// (without ETSI's tables: calls are only shown)
	tetra_rx_sds(&m->rx, on_sds, m);
	marks_set(&m->rx);
	pcm_w = pcm_r = 0; pcm_ms = 0; heard = 0; primed = 0; tone_ms = 0; tone_rate = 0;
	(void)tetra_scan_set_band(&m->scan, tetra_bands[band].lo_hz, tetra_bands[band].hi_hz);
	rf_wide(tuned_hz);
	if (!c7_wide_start(m->ring, RING)) { codec_start(); return 0; }
	ticked = millis(); span = board_ticks(); work = 0; load = 0;
	mem = m;
	return 1;
}

void tetra_stop(void)
{
	if (!mem) return;
	hush();
	c7_wide_stop();			// (first: the interrupt writes into this memory)
	mem = 0;
	codec_start();
}

void tetra_poll(void)
{
	int16_t x[BLOCK];
	if (!mem) return;
	uint32_t t0 = board_ticks();
	for (int k = 0; k < PASS && c7_wide_take(x, BLOCK); k++) {
		if (flip) for (int i = 0; i < BLOCK; i++) x[i] = (int16_t)(x[i] == -32768 ? 32767 : -x[i]);
		tetra_rx_samples(&mem->rx, x, BLOCK);
		if (want_hz != tuned_hz) break;		// the rest is the old carrier's
	}
	retune();
	uint32_t now = millis();
	if (now - ticked >= SCAN_MS) {
		ticked = now;
		tetra_scan_tick(&mem->scan, &mem->rx, now, (int16_t)rf_level());
		retune();
	}
	speak(now);
	uint32_t t1 = board_ticks();
	work += t1 - t0;
	if (t1 - span >= 1000u * TICK_MS) {
		load = (uint8_t)(work / ((t1 - span) / 100u));
		span = t1; work = 0;
	}
}

int tetra_band(void) { return band; }
void tetra_set_band(int b)
{
	band = (uint8_t)(b < 0 || b >= (int)TETRA_BANDS ? 4 : b);
	if (mem) (void)tetra_scan_set_band(&mem->scan, tetra_bands[band].lo_hz, tetra_bands[band].hi_hz);
}
void tetra_find(void) { if (mem) { stay_hz = 0; hush(); tetra_scan_cells(&mem->scan, &mem->rx, millis()); retune(); } }
static void listen(uint32_t hz, int direct)
{
	if (!mem || !hz) return;
	stay_hz = hz; stay_direct = (uint8_t)direct;
	hush();
	marks_set(&mem->rx);
	tetra_scan_stop(&mem->scan);
	mem->scan.stay = true;		// no search by itself when nothing is there
	if (!direct || !tetra_rx_start_direct(&mem->rx, hz, millis())) tetra_rx_start(&mem->rx, hz, millis());
	retune();
}
void tetra_listen(uint32_t hz) { listen(hz, 0); }
void tetra_direct(uint32_t hz) { listen(hz, 1); }
int tetra_stays(uint32_t hz, int direct) { return mem && stay_hz == hz && stay_direct == (direct != 0); }
void tetra_bursts(uint32_t *bursts, uint32_t *good, uint32_t *bad)
{
	int d = mem && mem->rx.direct;
	*bursts = d ? mem->rx.d.burst.bursts : 0;
	*good = d ? mem->rx.d.dmo.crc_good : 0;
	*bad = d ? mem->rx.d.dmo.crc_bad : 0;
}
int tetra_found(int i, tetra_scan_cell_t *c)
{
	if (!mem || i < 0 || i >= mem->scan.found_n) return 0;
	*c = mem->scan.found[i];
	return 1;
}
int tetra_view(tetra_view_t *v)
{
	if (!mem) { memset(v, 0, sizeof *v); return 0; }
	tetra_rx_view(&mem->rx, v);
	v->scan = mem->scan.phase;
	v->scan_percent = mem->scan.percent;
	v->listing = mem->scan.listing;
	v->band = band;
	return 1;
}
int tetra_load(void) { return load; }
uint32_t tetra_lost(void) { return c7_wide_lost; }
int tetra_flip(int change) { if (change) flip ^= 1; return flip; }
uint32_t tetra_heard(void) { return heard; }
int tetra_group(int i, tetra_heard_t *g) { return mem && i >= 0 && i < TETRA_HEARD_MAX && tetra_rx_group(&mem->rx, (uint8_t)i, g); }
int tetra_mark(uint32_t ssi, int on)
{
	int i = 0;
	if (!ssi) return 0;
	while (i < marks_n && marks[i] != ssi) i++;
	if (on && i == marks_n) {
		if (marks_n == MARKS) return 0;
		marks[marks_n++] = ssi;
	} else if (!on && i < marks_n) {
		marks_n--;
		for (; i < marks_n; i++) marks[i] = marks[i + 1];
		if (!marks_n) only = 0;
	}
	if (mem) (void)tetra_rx_mark(&mem->rx, ssi, on != 0);
	return 1;
}
int tetra_marks(uint32_t *ssi, int max)
{
	for (int i = 0; i < marks_n && i < max; i++) ssi[i] = marks[i];
	return marks_n;
}
int tetra_only(int on)
{
	if (on >= 0) { only = on && marks_n; if (mem) tetra_rx_filter(&mem->rx, only); }
	return only;
}
int tetra_tone(void)
{
	if (!mem || tone_ms || pcm_w != pcm_r || primed) return 0;
	voice_stop();
	tone_at = 0; tone_rate = 0;
	tone_ms = millis(); if (!tone_ms) tone_ms = 1;
	return 1;
}
int tetra_tone_rate(void) { return tone_rate; }
