// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 EA1NK (from DM32-NK)
// TETRA short data (src/tetra/tetra_sds.c): statuses and text messages written field by field from EN 300 392-2's
// tables (14.13, 14.14, 29.14, 29.27, 29.28, 29.29), then read back; random bits must never be read past their end
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tetra/tetra_sds.h"

static int checks, failures;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define FROM	2141144u
#define TO	9001u

static uint8_t b[300];
static unsigned at;

static void put(uint32_t v, unsigned n)
{
	for (unsigned i = 0; i < n; i++, at++) {
		unsigned bit = (v >> (n - 1u - i)) & 1u;

		b[at / 8] = (uint8_t)((b[at / 8] & ~(0x80u >> (at % 8))) | (bit << (7u - at % 8)));
	}
}

static void bytes(const char *s, size_t n)
{
	for (size_t i = 0; i < n; i++)
		put((uint8_t)s[i], 8);
}

static tetra_res_t res(unsigned pdu, unsigned start)
{
	tetra_res_t r = { .ssi = TO, .party = FROM, .pdu = (uint8_t)pdu, .sds = b };

	r.sds_at = (uint16_t)start;
	r.sds_end = (uint16_t)at;
	return r;
}

// D-SDS-DATA from the short data type identifier on: type 4 of len bits (the length indicator), its protocol identifier
static unsigned sds4(unsigned len, unsigned pid)
{
	memset(b, 0, sizeof b);
	at = 0;
	put(3, 2);
	put(len, 11);
	put(pid, 8);
	return 0;
}

static void testStatus(void)
{
	tetra_sds_t o;
	tetra_res_t r;

	memset(b, 0, sizeof b);
	at = 0;
	put(32770, 16);
	r = res(TETRA_D_STATUS, 0);
	CHECK(tetra_sds_decode(&r, &o) && o.kind == TETRA_SDS_STATUS && o.status == 32770 && o.from == FROM && o.to == TO,
	      "status %u kind %u", o.status, o.kind);
	at = 0;
	put(0, 16);
	r = res(TETRA_D_STATUS, 0);
	CHECK(tetra_sds_decode(&r, &o) && o.status == 0, "emergency");
	at = 0;
	put(31744u | 2u << 8 | 77u, 16);		// SDS-SHORT REPORT (table 29.13): not a status to show
	r = res(TETRA_D_STATUS, 0);
	CHECK(!tetra_sds_decode(&r, &o), "a short report is no status");
	at = 15;
	r = res(TETRA_D_STATUS, 0);
	CHECK(!tetra_sds_decode(&r, &o), "cut short");
}

static void testSimpleText(void)
{
	tetra_sds_t o;
	tetra_res_t r;
	const char *t = "Hola EA1NK";

	sds4(8 + 8 + 8 * (unsigned)strlen(t), 2);
	put(0, 1);
	put(1, 7);				// Latin 1
	bytes(t, strlen(t));
	put(0x5A, 8);				// bits past the length indicator: not text
	r = res(TETRA_D_SDS_DATA, 0);
	CHECK(tetra_sds_decode(&r, &o) && o.kind == TETRA_SDS_MESSAGE && strcmp(o.text, t) == 0, "simple: '%s'", o.text);

	sds4(8 + 8 + 32, 9);			// immediate; Latin 1 letters and a line break
	put(0, 1);
	put(1, 7);
	bytes("\xF1" "a\r\n", 4);
	r = res(TETRA_D_SDS_DATA, 0);
	CHECK(tetra_sds_decode(&r, &o) && strcmp(o.text, "\xF1" "a") == 0, "immediate: '%s'", o.text);

	sds4(8 + 8 + 16, 2);			// another 8-bit alphabet: its ASCII only
	put(0, 1);
	put(5, 7);
	bytes("A\xC0", 2);
	r = res(TETRA_D_SDS_DATA, 0);
	CHECK(tetra_sds_decode(&r, &o) && strcmp(o.text, "A?") == 0, "Cyrillic: '%s'", o.text);

	sds4(8 + 8 + 16, 2);			// a coding scheme not defined
	put(0, 1);
	put(40, 7);
	bytes("AB", 2);
	r = res(TETRA_D_SDS_DATA, 0);
	CHECK(!tetra_sds_decode(&r, &o), "unknown coding");

	sds4(8 + 8, 2);				// no text at all
	put(0, 1);
	put(1, 7);
	r = res(TETRA_D_SDS_DATA, 0);
	CHECK(!tetra_sds_decode(&r, &o), "empty");
}

// The 7-bit alphabet packed as GSM does (29.5.4.2): character i from bit 7 i, low bits first, octets sent MSB first
static void gsm7(const uint8_t *c, unsigned n)
{
	uint8_t o[64] = { 0 };
	unsigned octets = (n * 7u + 7u) / 8u;

	for (unsigned i = 0; i < n; i++)
		for (unsigned k = 0; k < 7; k++)
			if (c[i] >> k & 1u)
				o[(i * 7u + k) / 8u] |= (uint8_t)(1u << ((i * 7u + k) % 8u));
	for (unsigned i = 0; i < octets; i++)
		put(o[i], 8);
}

// The same with exactly 7 bits a character: the last octet's low bits only (29.3.2.10)
static void gsm7_bits(const uint8_t *c, unsigned n)
{
	uint8_t o[64] = { 0 };
	unsigned bits = n * 7u;

	for (unsigned i = 0; i < n; i++)
		for (unsigned k = 0; k < 7; k++)
			if (c[i] >> k & 1u)
				o[(i * 7u + k) / 8u] |= (uint8_t)(1u << ((i * 7u + k) % 8u));
	for (unsigned i = 0; i < bits / 8u; i++)
		put(o[i], 8);
	if (bits % 8u)
		put(o[bits / 8u], bits % 8u);
}

static void testSdsTl(void)
{
	tetra_sds_t o;
	tetra_res_t r;
	// "¿Qué?" "ñ" "@" in the 7-bit alphabet (table 29.39), then the escape with '€' (its extension table)
	static const uint8_t g[] = { 0x60, 'Q', 'u', 0x05, '?', ' ', 0x7D, 0x00, 0x1B, 0x65, 0x1B, 0x3C };
	static const char want[] = "\xBFQu\xE9? \xF1@\xA4[";

	// SDS-TRANSFER, no storage: message type, report request, service selection, storage control, reference
	sds4(8 + 16 + 8 + (sizeof g * 7u + 7u) / 8u * 8u, 130);
	put(0, 4);
	put(1, 2);
	put(0, 1);
	put(0, 1);
	put(42, 8);
	put(0, 1);
	put(0, 7);
	gsm7(g, sizeof g);
	r = res(TETRA_D_SDS_DATA, 0);
	CHECK(tetra_sds_decode(&r, &o) && strcmp(o.text, want) == 0, "7-bit: '%s'", o.text);

	// 29.3.2.10's example: a length of 86 bits, simple text in the 7-bit alphabet, is 70 bits, 10 characters
	sds4(86, 2);
	put(0, 1);
	put(0, 7);
	gsm7_bits((const uint8_t *)"Diez letra", 10);
	r = res(TETRA_D_SDS_DATA, 0);
	CHECK(at == 13 + 86 && tetra_sds_decode(&r, &o) && strcmp(o.text, "Diez letra") == 0, "70 bits: '%s'", o.text);

	// Seven characters in seven octets end with seven zero bits: no '@' after them
	sds4(8 + 16 + 8 + 56, 130);
	put(0, 16);
	put(0, 8);
	gsm7((const uint8_t *)"ABCDEFG", 7);
	r = res(TETRA_D_SDS_DATA, 0);
	CHECK(tetra_sds_decode(&r, &o) && strcmp(o.text, "ABCDEFG") == 0, "padding: '%s'", o.text);

	// Stored and forwarded to an SSI, with a time stamp, UCS-2 (with a pair beyond the BMP)
	sds4(8 + 16 + 8 + 24 + 8 + 24 + 64, 137);
	put(0, 4);
	put(0, 2);
	put(1, 1);
	put(1, 1);				// storage: validity period, forward address type
	put(7, 8);
	put(3, 5);
	put(1, 3);
	put(1234567, 24);
	put(1, 1);
	put(26, 7);
	put(1u << 22 | 12u << 18 | 24u << 13 | 21u << 8 | 30u, 24);
	put('O', 16);
	put(0xF1, 16);
	put(0xD83D, 16);
	put(0xDE00, 16);
	r = res(TETRA_D_SDS_DATA, 0);
	CHECK(tetra_sds_decode(&r, &o) && strcmp(o.text, "O\xF1?") == 0, "UCS-2, forwarded: '%s'", o.text);

	// Forwarded to an external number of three digits (and the dummy digit)
	sds4(8 + 16 + 8 + 8 + 16 + 8 + 16, 130);
	put(0, 7);
	put(1, 1);
	put(0, 8);
	put(0, 5);
	put(3, 3);
	put(3, 8);
	put(0x1230, 16);
	put(0, 1);
	put(1, 7);
	bytes("ok", 2);
	r = res(TETRA_D_SDS_DATA, 0);
	CHECK(tetra_sds_decode(&r, &o) && strcmp(o.text, "ok") == 0, "external number: '%s'", o.text);

	// A delivery report (table 29.12) has no text
	sds4(8 + 32, 130);
	put(1, 4);
	put(0, 4);
	put(0, 8);
	put(42, 8);
	r = res(TETRA_D_SDS_DATA, 0);
	CHECK(!tetra_sds_decode(&r, &o), "report");

	// Another application's data (location, table 29.21), and user defined data 1
	sds4(8 + 16, 131);
	put(0xABCD, 16);
	r = res(TETRA_D_SDS_DATA, 0);
	CHECK(!tetra_sds_decode(&r, &o), "location");
	memset(b, 0, sizeof b);
	at = 0;
	put(0, 2);
	put(0x1234, 16);
	r = res(TETRA_D_SDS_DATA, 0);
	CHECK(!tetra_sds_decode(&r, &o), "user defined data 1");
}

static void testLong(void)
{
	tetra_sds_t o;
	tetra_res_t r;
	char t[120];

	for (unsigned i = 0; i < sizeof t; i++)
		t[i] = (char)('a' + i % 26);
	sds4(16 + 8 * sizeof t, 2);
	put(0, 1);
	put(1, 7);
	bytes(t, sizeof t);
	r = res(TETRA_D_SDS_DATA, 0);
	CHECK(tetra_sds_decode(&r, &o) && strlen(o.text) == TETRA_SDS_TEXT && memcmp(o.text, t, TETRA_SDS_TEXT) == 0,
	      "kept to %u characters: %zu", TETRA_SDS_TEXT, strlen(o.text));
}

// Random bits of every length: whatever comes out is a string inside the text, nothing read past the end
static void testRandom(void)
{
	tetra_sds_t o;
	static const unsigned pids[] = { 2, 9, 130, 137 };
	unsigned shown = 0;

	srand(7);
	for (unsigned k = 0; k < 200000; k++) {
		unsigned n = (unsigned)rand() % 400u, start = (unsigned)rand() % 8u;
		uint8_t *heap = malloc((start + n + 7u) / 8u);
		tetra_res_t r = { .ssi = TO, .party = FROM };

		for (unsigned i = 0; i < (start + n + 7u) / 8u; i++)
			heap[i] = (uint8_t)rand();
		if ((k & 1u) && n >= 21u) {		// type 4 with a protocol that has text, often
			unsigned q = start;

			for (unsigned i = 0; i < 2; i++, q++)
				heap[q / 8] |= (uint8_t)(0x80u >> (q % 8));
			for (unsigned i = 0; i < 8; i++)
				if (((pids[k / 2 % 4] >> (7 - i)) & 1u) != ((heap[(q + 11 + i) / 8] >> (7 - (q + 11 + i) % 8)) & 1u))
					heap[(q + 11 + i) / 8] ^= (uint8_t)(0x80u >> ((q + 11 + i) % 8));
		}
		r.pdu = (k & 3u) == 2 ? TETRA_D_STATUS : TETRA_D_SDS_DATA;
		r.sds = heap;
		r.sds_at = (uint16_t)start;
		r.sds_end = (uint16_t)(start + n);
		if (tetra_sds_decode(&r, &o)) {
			shown++;
			CHECK(o.kind == TETRA_SDS_STATUS || (strlen(o.text) > 0 && strlen(o.text) <= TETRA_SDS_TEXT),
			      "random %u: kind %u", k, o.kind);
		}
		free(heap);
	}
	CHECK(shown > 1000, "random: %u shown", shown);
}

// The frame check sequence as CRC-32/MPEG-2 computes it, complemented (annex B)
static uint32_t fcs(unsigned from, unsigned to)
{
	uint32_t c = 0xFFFFFFFFu;

	for (unsigned i = from; i < to; i++)
		c = (c << 1) ^ ((((c >> 31) ^ (b[i / 8] >> (7 - i % 8))) & 1u) ? 0x04C11DB7u : 0u);
	return ~c;
}

// DM-SDS UDATA from its message dependent elements (EN 300 396-3 table 45)
static void testDirect(void)
{
	tetra_sds_t o;
	unsigned dmsdu;
	const char *t = "Directo";

	// A status, no FCS, no additional address
	memset(b, 0, sizeof b);
	at = 0;
	put(0, 4);
	put(0, 1);
	put(0, 2);
	put(0, 1);
	put(0, 1);
	put(4, 4);
	put(32771, 16);
	CHECK(tetra_sds_decode_dm(b, 0, at, FROM, TO, &o) && o.kind == TETRA_SDS_STATUS && o.status == 32771 &&
	      o.from == FROM && o.to == TO, "DM status %u", o.status);

	// A simple text with an FCS and the calling party's TSI (a pseudo address at layer 2)
	memset(b, 0, sizeof b);
	at = 0;
	put(3, 4);
	put(0, 1);
	put(0, 2);
	put(1, 1);
	dmsdu = at;
	put(1, 1);
	put(1, 4);
	put(0x901ABCu, 24);
	put(4242424, 24);
	put(3, 4);
	put(16 + 8 * (unsigned)strlen(t), 11);
	put(2, 8);
	put(0, 1);
	put(1, 7);
	bytes(t, strlen(t));
	put(fcs(dmsdu, at), 32);
	CHECK(tetra_sds_decode_dm(b, 0, at, 0xABCDEu, TO, &o) && o.kind == TETRA_SDS_MESSAGE && strcmp(o.text, t) == 0 &&
	      o.from == 4242424, "DM text '%s' from %u", o.text, o.from);
	b[(at - 1) / 8] ^= (uint8_t)(0x80u >> ((at - 1) % 8));
	CHECK(!tetra_sds_decode_dm(b, 0, at, 0xABCDEu, TO, &o), "DM text with a wrong FCS");

	// Through a gateway (EN 300 396-5 tables 8 and 25): an area selection, a status
	memset(b, 0, sizeof b);
	at = 0;
	put(0, 8);
	put(1, 1);
	put(2, 4);
	put(15, 4);				// all areas
	put(4, 4);
	put(5, 16);
	CHECK(tetra_sds_decode_dm(b, 0, at, FROM, TO, &o) && o.kind == TETRA_SDS_STATUS && o.status == 5 && o.from == FROM,
	      "DM area selection: status %u", o.status);

	// ... the calling party's TSI and an external number of three digits, a text
	memset(b, 0, sizeof b);
	at = 0;
	put(0, 8);
	put(1, 1);
	put(5, 4);
	put(0x901ABCu, 24);
	put(3030303, 24);
	put(3, 5);
	put(0x123, 12);
	put(3, 4);
	put(16 + 16, 11);
	put(2, 8);
	put(0, 1);
	put(1, 7);
	bytes("ok", 2);
	CHECK(tetra_sds_decode_dm(b, 0, at, FROM, TO, &o) && strcmp(o.text, "ok") == 0 && o.from == 3030303 &&
	      strcmp(o.to_ext, "123") == 0, "DM external number and TSI: '%s' from %u to '%s'", o.text, o.from, o.to_ext);

	// ... a type not defined
	memset(b, 0, sizeof b);
	at = 0;
	put(0, 8);
	put(1, 1);
	put(6, 4);
	put(4, 4);
	put(5, 16);
	CHECK(!tetra_sds_decode_dm(b, 0, at, FROM, TO, &o), "DM reserved addressing type");
}

int main(void)
{
	testDirect();
	testStatus();
	testSimpleText();
	testSdsTl();
	testLong();
	testRandom();
	printf("tetraSdsTest: %d checks, %d failures\n", checks, failures);
	return failures != 0;
}
