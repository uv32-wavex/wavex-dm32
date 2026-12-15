// SPDX-License-Identifier: GPL-3.0-or-later
#include "card.h"
#include "flash.h"
#include "mini.h"

static uint32_t card_sum(const card_t *c)
{
	const uint8_t *p = (const uint8_t *)c;
	uint32_t h = 2166136261u;
	for (uint32_t i = 0; i < sizeof *c - 4; i++) h = (h ^ p[i]) * 16777619u;
	return h;
}

int card_load(card_t *c)
{
	if (flash_read(FLASH_CARD, c, sizeof *c) &&
	    c->magic == CARD_MAGIC && c->check == card_sum(c)) {
		c->name[sizeof c->name - 1] = 0;
		c->phone[sizeof c->phone - 1] = 0;
		c->email[sizeof c->email - 1] = 0;
		c->qth[sizeof c->qth - 1] = 0;
		c->ice_name[sizeof c->ice_name - 1] = 0;
		c->ice_phone[sizeof c->ice_phone - 1] = 0;
		c->blood[sizeof c->blood - 1] = 0;
		c->medical[sizeof c->medical - 1] = 0;
		return 1;
	}
	memset(c, 0, sizeof *c);
	c->magic = CARD_MAGIC;
	c->ice_on_lock = 1;
	return 0;
}

int card_save(const card_t *c)
{
	card_t tmp = *c;
	tmp.magic = CARD_MAGIC;
	tmp.check = card_sum(&tmp);
	return flash_save(FLASH_CARD, &tmp, sizeof tmp);
}

int card_has_contact(const card_t *c, const char *call)
{
	return c->name[0] || c->phone[0] || c->email[0] || c->qth[0] || (call && call[0]);
}

int card_has_ice(const card_t *c)
{
	return c->ice_name[0] || c->ice_phone[0] || c->blood[0] || c->medical[0];
}

static int app_str(char *out, int pos, int max, const char *s)
{
	while (s && *s && pos < max) out[pos++] = *s++;
	return pos;
}

// Append a MECARD field value, skipping ';' and ':' so they don't break parsing
static int app_me(char *out, int pos, int max, const char *s)
{
	while (s && *s && pos < max) {
		char ch = *s++;
		if (ch == ';' || ch == ':') ch = ' ';
		out[pos++] = ch;
	}
	return pos;
}

int card_format_contact(const card_t *c, const char *call, char *out, int out_sz)
{
	if (!card_has_contact(c, call) || out_sz < 16) { if (out_sz > 0) out[0] = 0; return 0; }
	int max = out_sz - 3;	// reserve ";;\0"
	int p = app_str(out, 0, max, "MECARD:");
	const char *nm = c->name[0] ? c->name : (call && call[0] ? call : "");
	if (nm[0]) {
		p = app_str(out, p, max, "N:");
		p = app_me(out, p, max, nm);
		p = app_str(out, p, max, ";");
	}
	if (c->phone[0]) {
		p = app_str(out, p, max, "TEL:");
		p = app_me(out, p, max, c->phone);
		p = app_str(out, p, max, ";");
	}
	if (c->email[0]) {
		p = app_str(out, p, max, "EMAIL:");
		p = app_me(out, p, max, c->email);
		p = app_str(out, p, max, ";");
	}
	if ((call && call[0]) || c->qth[0]) {
		p = app_str(out, p, max, "NOTE:");
		if (call && call[0]) p = app_me(out, p, max, call);
		if (call && call[0] && c->qth[0]) p = app_str(out, p, max, " ");
		if (c->qth[0]) p = app_me(out, p, max, c->qth);
		p = app_str(out, p, max, ";");
	}
	out[p++] = ';';
	out[p] = 0;
	return p;
}

int card_format_ice(const card_t *c, const char *call, char *out, int out_sz)
{
	if (!card_has_ice(c) || out_sz < 16) { if (out_sz > 0) out[0] = 0; return 0; }
	int max = out_sz - 3;
	int p = app_str(out, 0, max, "MECARD:");
	p = app_str(out, p, max, "N:ICE ");
	p = app_me(out, p, max, c->ice_name[0] ? c->ice_name : "Contact");
	p = app_str(out, p, max, ";");
	if (c->ice_phone[0]) {
		p = app_str(out, p, max, "TEL:");
		p = app_me(out, p, max, c->ice_phone);
		p = app_str(out, p, max, ";");
	}
	if (c->blood[0] || c->medical[0] || (call && call[0]) || c->name[0]) {
		p = app_str(out, p, max, "NOTE:");
		if (c->name[0]) { p = app_me(out, p, max, c->name); p = app_str(out, p, max, " "); }
		if (call && call[0]) { p = app_me(out, p, max, call); p = app_str(out, p, max, " "); }
		if (c->blood[0]) { p = app_str(out, p, max, "Blood:"); p = app_me(out, p, max, c->blood); p = app_str(out, p, max, " "); }
		if (c->medical[0]) p = app_me(out, p, max, c->medical);
		p = app_str(out, p, max, ";");
	}
	out[p++] = ';';
	out[p] = 0;
	return p;
}
