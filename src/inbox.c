// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32, APRS+: the inbox (inbox.h).
#include "inbox.h"
#include <string.h>

inbox_t inbox[NINBOX];
int ninbox;
uint32_t inbox_seq;
static uint8_t c_hour, c_min;
static uint32_t c_mins;			// minutes since power on (for the ten-minute check)
void inbox_clock(int hour, int minute, uint32_t minutes) { c_hour = (uint8_t)hour; c_min = (uint8_t)minute; c_mins = minutes; }

static void copy(char *d, const char *s, int n)	// printable ASCII only, trailing spaces off
{
	int k = 0;
	for (; s && s[k] && k < n - 1; k++) d[k] = s[k] >= 32 && s[k] < 127 ? s[k] : ' ';
	while (k > 0 && d[k - 1] == ' ') k--;
	d[k] = 0;
}
void inbox_add(int type, const char *from, const char *text)
{
	char f[12], t[54];
	copy(f, from, sizeof f); copy(t, text, sizeof t);
	if (!t[0]) return;
	for (int i = 0; i < ninbox; i++)		// the same one again lately: once
		if (inbox[i].at_min != INBOX_PREVIOUS_BOOT && inbox[i].type == type && !strcmp(inbox[i].from, f) && !strcmp(inbox[i].text, t) && c_mins - inbox[i].at_min < 10) return;
	memmove(&inbox[1], &inbox[0], sizeof inbox[0] * (NINBOX - 1));
	inbox_t *m = &inbox[0];
	m->type = (uint8_t)type; m->hour = c_hour; m->minute = c_min; m->unread = 1; m->at_min = c_mins;
	strcpy(m->from, f); strcpy(m->text, t);
	if (ninbox < NINBOX) ninbox++;
	inbox_seq++;
}
static void del(int i) { memmove(&inbox[i], &inbox[i + 1], sizeof inbox[0] * (size_t)(NINBOX - 1 - i)); ninbox--; }
void inbox_del(int type, const char *from, const char *text, int hour, int minute)
{
	char f[12], t[54]; int at = -1;
	copy(f, from, sizeof f); copy(t, text, sizeof t);
	for (int i = 0; i < ninbox; i++) {
		if (inbox[i].type != type || strcmp(inbox[i].from, f) || strcmp(inbox[i].text, t)) continue;
		if (inbox[i].hour == hour && inbox[i].minute == minute) { at = i; break; }
		if (at < 0) at = i;
	}
	if (at >= 0) del(at);
}
void inbox_clear_type(int type) { for (int i = ninbox - 1; i >= 0; i--) if (inbox[i].type == type) del(i); }
int inbox_unread(void) { int n = 0; for (int i = 0; i < ninbox; i++) n += inbox[i].unread; return n; }
void inbox_read(int i) { if (i >= 0 && i < ninbox) inbox[i].unread = 0; }
const char *inbox_type_name(int type)
{
	static const char *const n[IN_NTYPES] = { "APRS", "POCSAG", "FLEX", "DMR", "WaveX", "D-STAR", "M17" };
	return type >= 0 && type < IN_NTYPES ? n[type] : "?";
}
