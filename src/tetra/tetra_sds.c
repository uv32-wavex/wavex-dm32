// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 EA1NK
// TETRA short data (tetra_sds.h). Clauses and tables are EN 300 392-2 V3.8.1's
#include <string.h>
#include "tetra_sds.h"
#include "tetra_code.h"

#define PID_SIMPLE_TEXT		2u	// table 29.21
#define PID_SIMPLE_NOW		9u	// ... simple immediate text
#define PID_TEXT		130u	// ... text over SDS-TL
#define PID_TEXT_NOW		137u	// ... immediate text over SDS-TL
#define STATUS_TL_FIRST		31744u	// pre-coded status values that are SDS-TL short reports (table 14.72)
#define STATUS_TL_LAST		32767u
#define TCS_GSM7		0u	// text coding scheme (table 29.29)
#define TCS_LATIN1		1u
#define TCS_UCS2		26u
#define TCS_LAST_8BIT		27u

// The 7-bit alphabet (table 29.39) as Latin-1; '?' for the Greek capitals and the escape, which have none
static const uint8_t gsm7[128] = {
	'@', 0xA3, '$', 0xA5, 0xE8, 0xE9, 0xF9, 0xEC, 0xF2, 0xC7, '\n', 0xD8, 0xF8, '\r', 0xC5, 0xE5,
	'?', '_', '?', '?', '?', '?', '?', '?', '?', '?', '?', '?', 0xC6, 0xE6, 0xDF, 0xC9,
	' ', '!', '"', '#', 0xA4, '%', '&', '\'', '(', ')', '*', '+', ',', '-', '.', '/',
	'0', '1', '2', '3', '4', '5', '6', '7', '8', '9', ':', ';', '<', '=', '>', '?',
	0xA1, 'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N', 'O',
	'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z', 0xC4, 0xD6, 0xD1, 0xDC, 0xA7,
	0xBF, 'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm', 'n', 'o',
	'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'y', 'z', 0xE4, 0xF6, 0xF1, 0xFC, 0xE0,
};

typedef struct {
	tetra_sds_t *o;
	unsigned n;
} text_t;

// Octet k of the 7-bit text's n bits from q. The length counts bits, so the last octet may come short (29.3.2.10: 70 bits
// are 10 characters): its padding is the octet's top (table 29.34), and what came are its low bits
static unsigned octet7(const uint8_t *b, unsigned q, unsigned n, unsigned k)
{
	return k * 8u + 8u <= n ? tetra_val(b, q + k * 8u, 8) : tetra_val(b, q + k * 8u, n - k * 8u);
}

// One character as Latin-1: a line break is a space; a control character, and the range the font keeps for its own
// glyphs, show as '?'
static void put(text_t *t, unsigned c)
{
	if (c == '\r' || c == '\n')
		c = ' ';
	else if (c < 0x20u || (c >= 0x7Fu && c < 0xA0u) || c > 0xFFu)
		c = '?';
	if (t->n < TETRA_SDS_TEXT)
		t->o->text[t->n++] = (char)c;
}

// The text from bit q to end in the coding given (29.5.4); false for a coding we can't show
static bool text(tetra_sds_t *o, unsigned tcs, const uint8_t *b, unsigned q, unsigned end)
{
	unsigned octets = (end - q) / 8u, i;
	text_t t = { o, 0 };

	if (tcs == TCS_GSM7) {
		// Packed as in GSM, the first character in the low bits of the first octet (29.5.4.2)
		unsigned n = end - q, chars = n / 7u;
		bool esc = false;

		for (i = 0; i < chars; i++) {
			unsigned bit = i * 7u, k = bit / 8u, s = bit % 8u, c = octet7(b, q, n, k) >> s;

			if (s > 1u)
				c |= octet7(b, q, n, k + 1u) << (8u - s);
			c &= 0x7Fu;
			if (i + 1u == chars && c == 0 && n % 8u == 0 && octets % 7u == 0)
				break;			// seven padding zeros, not an '@'
			if (esc) {
				static const char ext[] = "\x14^\x28{\x29}\x2F\\\x3C[\x3D~\x3E]\x40|";

				unsigned x = c == 0x65u ? 0xA4u : '?';	// the euro sign has no Latin-1 one: the currency sign

				esc = false;
				for (unsigned e = 0; ext[e]; e += 2)
					if ((unsigned char)ext[e] == c)
						x = (unsigned char)ext[e + 1];
				put(&t, x);
				continue;
			}
			if (c == 0x1Bu) {
				esc = true;
				continue;
			}
			put(&t, gsm7[c]);
		}
	} else if (tcs == TCS_UCS2) {
		for (i = 0; i + 1u < octets; i += 2) {
			unsigned c = tetra_val(b, q + i * 8u, 16);

			if (c >= 0xDC00u && c <= 0xDFFFu)
				continue;		// the second half of a pair: the first was shown as '?'
			put(&t, c);
		}
	} else if (tcs <= TCS_LAST_8BIT) {
		// Latin-1 as it is; of the other 8-bit alphabets, the ASCII they share
		for (i = 0; i < octets; i++) {
			unsigned c = tetra_val(b, q + i * 8u, 8);

			put(&t, tcs == TCS_LATIN1 || c < 0x80u ? c : '?');
		}
	} else {
		return false;
	}
	while (t.n && o->text[t.n - 1u] == ' ')
		t.n--;
	o->text[t.n] = 0;
	return t.n != 0;
}

bool tetra_sds_fcs_ok(const uint8_t *b, unsigned q, unsigned end)
{
	uint32_t r = 0;

	for (unsigned i = q; i < end; i++)
		r = (r << 1) ^ ((((r >> 31) ^ tetra_get(b, i) ^ (i - q < 32u)) & 1u) ? 0x04C11DB7u : 0u);
	return ~r == tetra_val(b, end, 32);
}

static bool status(tetra_sds_t *o, const uint8_t *b, unsigned q, unsigned end)
{
	if (q + 16u > end)
		return false;
	o->status = (uint16_t)tetra_val(b, q, 16);
	o->kind = TETRA_SDS_STATUS;
	return o->status < STATUS_TL_FIRST || o->status > STATUS_TL_LAST;	// not an SDS-TL short report
}

// User defined data 4 from its length indicator on (14.8.24, 14.8.52): the protocol identifier, then a text
static bool type4(tetra_sds_t *o, const uint8_t *b, unsigned q, unsigned end)
{
	unsigned pid, li;

	if (q + 11u > end)
		return false;
	li = tetra_val(b, q, 11);
	q += 11;
	if (q + li < end)
		end = q + li;
	if (q + 8u > end)
		return false;
	pid = tetra_val(b, q, 8);
	q += 8;
	if (pid == PID_TEXT || pid == PID_TEXT_NOW) {
		// SDS-TRANSFER (table 29.14); a report or an acknowledgement has no text
		if (q + 16u > end || tetra_val(b, q, 4) != 0)
			return false;
		bool stored = tetra_get(b, q + 7);

		q += 16;				// type, report request, service, storage, message reference
		if (stored) {				// validity period, then the forward address (29.4.3.5)
			if (q + 8u > end)
				return false;
			unsigned type = tetra_val(b, q + 5, 3);

			q += 8;
			if (type == 0)
				q += 8;
			else if (type == 1)
				q += 24;
			else if (type == 2)
				q += 48;
			else if (type == 3) {
				if (q + 8u > end)
					return false;
				unsigned digits = tetra_val(b, q, 8);

				q += 8u + 4u * (digits + (digits & 1u));
			} else if (type != 7)
				return false;
		}
		// Text message transfer SDU (table 29.28): time stamp used, text coding scheme, the time stamp
		if (q + 8u > end)
			return false;
		bool stamp = tetra_get(b, q);
		unsigned tcs = tetra_val(b, q + 1, 7);

		q += stamp ? 32u : 8u;
		o->kind = TETRA_SDS_MESSAGE;
		return q <= end && text(o, tcs, b, q, end);
	}
	if ((pid != PID_SIMPLE_TEXT && pid != PID_SIMPLE_NOW) || q + 8u > end)
		return false;
	// Simple text messaging (table 29.27): a reserved bit, the text coding scheme
	o->kind = TETRA_SDS_MESSAGE;
	return text(o, tetra_val(b, q + 1, 7), b, q + 8, end);
}

bool tetra_sds_decode(const tetra_res_t *r, tetra_sds_t *o)
{
	const uint8_t *b = r->sds;
	unsigned q = r->sds_at, end = r->sds_end;

	memset(o, 0, sizeof *o);
	o->from = r->party;
	o->to = r->ssi;
	if (!b)
		return false;
	if (r->pdu == TETRA_D_STATUS)
		return status(o, b, q, end);
	// D-SDS-DATA with user defined data 4 (table 14.13)
	return r->pdu == TETRA_D_SDS_DATA && q + 2u <= end && tetra_val(b, q, 2) == 3u && type4(o, b, q + 2, end);
}

bool tetra_sds_decode_dm(const uint8_t *b, unsigned q, unsigned end, uint32_t from, uint32_t to, tetra_sds_t *o)
{
	unsigned sdti;
	bool fcs;

	memset(o, 0, sizeof *o);
	o->from = from;
	o->to = to;
	// Message dependent elements (EN 300 396-3 tables 45, 46): time remaining, transaction type, priority, FCS flag
	if (q + 8u > end)
		return false;
	fcs = tetra_get(b, q + 7);
	q += 8;
	if (fcs) {				// over the DM-SDU elements before it (9.7.10, annex B)
		if (end < q + 32u)
			return false;
		end -= 32;
		if (!tetra_sds_fcs_ok(b, q, end))
			return false;
	}
	// Additional addressing (9.7.2 to 9.7.4; through a gateway, EN 300 396-5 table 8 and table 25): the calling party's
	// TSI where layer 2 gave a pseudo address, then a gateway's area selection or external subscriber number (14.7.1,
	// 14.7.6)
	if (q + 1u > end)
		return false;
	if (tetra_get(b, q++)) {
		unsigned type;

		if (q + 4u > end)
			return false;
		type = tetra_val(b, q, 4);
		q += 4;
		if (type < 1u || type > 5u)
			return false;
		if (type & 1u) {		// 1, 3, 5: with the TSI (MNI, then SSI)
			if (q + 48u > end)
				return false;
			o->from = tetra_val(b, q + 24, 24);
			q += 48;
		}
		if (type == 2u || type == 3u) {
			q += 4;			// area selection
		} else if (type >= 4u) {	// external subscriber number: how many digits, then 4 bits each (14.7.6)
			unsigned digits;

			if (q + 5u > end)
				return false;
			digits = tetra_val(b, q, 5);
			q += 5;
			if (digits > 24u || q + 4u * digits > end)
				return false;
			for (unsigned i = 0; i < digits; i++)
				o->to_ext[i] = "0123456789*#+???"[tetra_val(b, q + 4u * i, 4)];
			o->to_ext[digits] = 0;
			q += 4u * digits;
		}
	}
	if (q + 4u > end)
		return false;
	sdti = tetra_val(b, q, 4);		// 9.7.16
	q += 4;
	return sdti == 4u ? status(o, b, q, end) : sdti == 3u && type4(o, b, q, end);
}
