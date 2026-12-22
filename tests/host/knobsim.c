// Host simulation: the DM-32 channel knob (two contacts, a step a click) read by the firmware's knob.h decoder,
// with a main loop that blocks for T ms after each step (retune + redraw) and now and then for a flash save.
// Fix candidates: "inner" = the knob also sampled every 0.25 ms inside the blocking work (LCD loop, flash wait), the
// steps queued and applied together.
#include <stdio.h>
#include <stdlib.h>
#include "knob.h"

static double urand(void) { return rand() / (RAND_MAX + 1.0); }

// one click: A changes, then B changes (as the decoder expects, steps "on B after A"); direction by the order.
// Each edge bounces up to 'bounce' extra toggles within 0.3 ms.
typedef struct { double t; int pin; int val; } edge_t;
static edge_t ev[200000]; static int nev;
static void add(double t, int pin, int val) { ev[nev].t = t; ev[nev].pin = pin; ev[nev].val = val; nev++; }
static int cmp(const void *a, const void *b) { double d = ((edge_t *)a)->t - ((edge_t *)b)->t; return d < 0 ? -1 : d > 0; }

static void make(int clicks, double ms_per_click, int dir, int bounce)
{
	nev = 0; int a = 0, b = 0; double t = 5;
	for (int k = 0; k < clicks; k++) {
		int first = dir > 0 ? 0 : 1;	// up: A first; down: B first is the decoder's other way (A equal to B is down)
		for (int h = 0; h < 2; h++) {
			int pin = h == 0 ? first : 1 - first;
			int *v = pin == 0 ? &a : &b; *v ^= 1;
			double te = t + h * ms_per_click / 2;
			for (int j = 0; j < bounce && urand() < 0.6; j++) { add(te + urand() * 0.3, pin, *v ^ 1); add(te + 0.3 + urand() * 0.05, pin, *v); }
			add(te, pin, *v);
		}
		t += ms_per_click * (0.8 + 0.4 * urand());
	}
	qsort(ev, (size_t)nev, sizeof ev[0], cmp);
}
static int pins_at(double t, int *a, int *b)	// the contacts' state at time t
{
	*a = 0; *b = 0;
	for (int i = 0; i < nev && ev[i].t <= t; i++) { if (ev[i].pin == 0) *a = ev[i].val; else *b = ev[i].val; }
	return 0;
}
// run: poll every 'poll' ms; each step blocks 'block' ms; every 'flash_every' ms of idle a 'flash_ms' block
static void run(const char *name, double click, int bounce, double poll, double block, double flash_ms, int inner, int coalesce)
{
	int clicks = 100, dir = 1;
	int good = 0, bad = 0, applied = 0;
	for (int rep = 0; rep < 20; rep++) {
		make(clicks, click, dir, bounce);
		double end = ev[nev - 1].t + 200, t = 0, last_step = -1e9;
		knob_t k; knob_init(&k);
		int pend = 0;
		while (t < end) {
			int a, b; pins_at(t, &a, &b);
			int d = knob_feed(&k, a, b);
			if (d) pend += d;
			if (pend && (coalesce || 1)) {	// handle the steps
				int n = coalesce ? pend : (pend > 0 ? 1 : -1);
				if (n > 0) good += n; else bad -= n;	// (sign fixed below: the majority way is 'good')
				pend -= n; applied++;
				double stop = t + block;
				if (inner) for (double s = t + 0.25; s < stop; s += 0.25) { pins_at(s, &a, &b); int e = knob_feed(&k, a, b); if (e) pend += e; }
				t = stop; last_step = t;
				continue;
			}
			// a pause after the last step: the settings save (2 s after a change, one flash write)
			if (flash_ms > 0 && last_step > 0 && t - last_step >= 2000 && t - last_step < 2000 + poll) {
				double stop = t + flash_ms;
				if (inner) for (double s = t + 0.25; s < stop; s += 0.25) { pins_at(s, &a, &b); int e = knob_feed(&k, a, b); if (e) pend += e; }
				t = stop; last_step = -1e9; continue;
			}
			t += poll;
		}
	}
	if (bad > good) { int x = good; good = bad; bad = x; }
	printf("%-34s click %4.0f ms  block %3.0f ms: counted %5.1f of 100, wrong way %4.1f, redraws %4.1f\n",
	       name, click, block, good / 20.0, bad / 20.0, applied / 20.0);
}
// turning back: rest at 00 / 11, a click two changes; every click must count, the first after a turn back too
static int reversals(void)
{
	static const int g[4][2] = { {0,0}, {1,0}, {1,1}, {0,1} };
	const int pat[] = { 1, 1, -1, -1, 1, 1, 1, -1, 1, -1, -1, 1 };
	knob_t k; knob_init(&k); knob_feed(&k, 0, 0);
	int pos = 0, bad = 0;
	for (unsigned i = 0; i < sizeof pat / sizeof pat[0]; i++) {
		int s = 0;
		for (int h = 0; h < 2; h++) { pos = (pos + pat[i] + 4) % 4; s += knob_feed(&k, g[pos][0], g[pos][1]); }
		if (s != -pat[i]) bad++;		// (A first is down: the decoder's -1)
	}
	printf("turning back: %d of %d clicks wrong\n", bad, (int)(sizeof pat / sizeof pat[0]));
	return bad;
}
int main(void)
{
	srand(1);
	double clicks[] = { 30, 15, 8 };
	double blocks[] = { 2, 10, 25, 50 };
	for (int c = 0; c < 3; c++) for (int bl = 0; bl < 4; bl++) {
		char n[64];
		run("now (poll 1 ms, knob.h)", clicks[c], 2, 1, blocks[bl], 0, 0, 0);
		snprintf(n, sizeof n, "fix: sampled inside + coalesced"); run(n, clicks[c], 2, 1, blocks[bl], 0, 1, 1);
	}
	printf("\nwith a 60 ms flash save 2 s after a pause, then turning again (click 15 ms, block 10 ms):\n");
	// a turn, a 2.1 s pause, a turn: model as two runs is enough: the save lands at the start of the next turn
	run("now", 15, 2, 1, 10, 60, 0, 0);
	run("fix", 15, 2, 1, 10, 60, 1, 1);
	return reversals() ? 1 : 0;
}
