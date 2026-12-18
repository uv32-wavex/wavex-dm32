// SPDX-License-Identifier: GPL-3.0-or-later
#include "name_entry.h"
#include "mini.h"
#include "ui.h"

// ---- multi-tap letters (names, Find) ----
static int mt_tap = -1, mt_i; static uint32_t mt_ms;
void ui_name_multitap(char *s, int max, int k)
{
	static const char *const nt[10] = { " 0", "-/1", "ABC2", "DEF3", "GHI4", "JKL5", "MNO6", "PQRS7", "TUV8", "WXYZ9" };
	int n = (int)strlen(s), d = k - K_0, m = (int)strlen(nt[d]);
	if (d == mt_tap && mt_ms < 1000 && n) { mt_i = (mt_i + 1) % m; s[n - 1] = nt[d][mt_i]; }
	else if (n < max) { mt_i = 0; s[n] = nt[d][0]; s[n + 1] = 0; }
	mt_tap = d; mt_ms = 0;
}


void ui_name_multitap_reset(void) { mt_tap = -1; }
void ui_name_entry_tick(uint32_t ms) { mt_ms += ms; }
int ui_name_entry_repeat(int digit) { return digit == mt_tap && mt_ms < 1000; }
void ui_name_entry_note(int digit) { mt_tap = digit; mt_ms = 0; }

char ui_name_entry_cycle(int digit, const char *choices)
{
	int count = (int)strlen(choices);
	mt_i = ui_name_entry_repeat(digit) ? (mt_i + 1) % count : 0;
	ui_name_entry_note(digit);
	return choices[mt_i];
}
