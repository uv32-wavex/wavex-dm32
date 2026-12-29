// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: your canned APRS messages (canned.h). Read from the flash as they are asked for: no RAM kept
#include "canned.h"
#include "flash.h"
#include "mini.h"

static const char *const own[] = { "QSL", "73", "OK", "YES", "NO", "QRV?", "ON MY WAY", "CALL ME", "WHERE ARE YOU?", "ALL GOOD" };
#define NOWN ((int)(sizeof own / sizeof own[0]))

static int hdr_ok(const uint8_t *h) { return !memcmp(h, "WXQT", 4) && h[4] <= CAN_MAX && h[5] == 1 && h[6] == CAN_REC; }
static int stored(void)
{
	uint8_t h[CAN_HDR];
	return flash_read(FLASH_CANNED, h, sizeof h) && hdr_ok(h) ? h[4] : 0;
}
int canned_count(void) { int n = stored(); return n ? n : NOWN; }
static void take(char *o, const uint8_t *r, int max)
{
	int n = 0;
	for (; n < max && r[n] && r[n] != 0xFF; n++) o[n] = r[n] >= ' ' && r[n] <= '}' && r[n] != '{' && r[n] != '|' ? (char)r[n] : '?';
	o[n] = 0;
}
int canned_get(int i, canned_t *o)
{
	int n = stored();
	memset(o, 0, sizeof *o);
	if (i < 0 || i >= (n ? n : NOWN)) return 0;
	if (!n) { memcpy(o->text, own[i], strlen(own[i])); return 1; }
	uint8_t r[CAN_REC];
	if (!flash_read(FLASH_CANNED + CAN_HDR + CAN_REC * (uint32_t)i, r, sizeof r)) return 0;
	take(o->to, r, CAN_TO); take(o->text, r + CAN_TO + 1, CAN_TEXT);
	return 1;
}
int canned_store(const uint8_t *s)
{
	uint8_t b[64];
	if (!hdr_ok(s)) return 0;
	// WaveX never used this sector before: if it isn't erased and isn't a list of ours, it's somebody else's, left alone.
	// (A save cut short by the power leaves it erased, or with our name at its start: that is written first)
	if (!flash_read(FLASH_CANNED, b, 4)) return 0;
	if (memcmp(b, "WXQT", 4))
		for (uint32_t a = 0; a < 4096; a += sizeof b) {
			if (!flash_read(FLASH_CANNED + a, b, sizeof b)) return 0;
			for (unsigned k = 0; k < sizeof b; k++) if (b[k] != 0xFF) return 0;
		}
	if (!flash_save(FLASH_CANNED, s, 4096)) return 0;
	for (uint32_t a = 0; a < 4096; a += sizeof b)	// read back
		if (!flash_read(FLASH_CANNED + a, b, sizeof b) || memcmp(b, s + a, sizeof b)) return 0;
	return 1;
}
