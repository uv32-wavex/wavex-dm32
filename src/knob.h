// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 1.7.1: the channel knob's two contacts (A, B) as a quadrature decoder. Until now every change of B was a
// step, its way told by A: a bounce of B (B there and back while A stays) gave a step and one back, and a change of A
// missed in a slow pass gave a step the wrong way. Here each change of one contact counts +1 or -1 by the other one's
// state, and a step comes with a change of B only once A has gone the same way first: a bounce cancels out (B there
// and back is +1 -1), and two contacts changed at once (a pass too slow) go on the way the knob was going. A step still comes where it
// did (on B), one a click
#pragma once
typedef struct { signed char a, b, acc; } knob_t;	// a < 0: not read yet
static inline void knob_init(knob_t *k) { k->a = k->b = -1; k->acc = 0; }
// a, b: the contacts now (0 / 1). Returns +1 or -1 for a step, 0 for none
static inline int knob_feed(knob_t *k, int a, int b)
{
	if (k->a < 0) { k->a = (signed char)a; k->b = (signed char)b; return 0; }
	int da = a != k->a, db = b != k->b;
	k->a = (signed char)a; k->b = (signed char)b;
	if (!da && !db) return 0;
	if (da && db) {				// both at once (a pass too slow for the knob): the same way on, if known
		if (!k->acc) return 0;
		return k->acc > 0 ? 1 : -1;		// (B's change ends this click, A's starts the next: acc stays)
	}
	int d = db ? (a == b ? -1 : 1) : (a == b ? 1 : -1);	// (the same way as before for B: A equal to B is down)
	if ((k->acc > 0 && d < 0) || (k->acc < 0 && d > 0)) k->acc = 0;	// turned back (or a bounce): count afresh
	k->acc = (signed char)(k->acc + d);
	if (db && (k->acc >= 2 || k->acc <= -2)) { k->acc = 0; return d; }
	if (k->acc > 2) k->acc = 2; else if (k->acc < -2) k->acc = -2;
	return 0;
}
