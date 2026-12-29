// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 (GitHub #280): your canned APRS messages (P1 / P2 under APRS > Messages), up to CAN_MAX, written by the PC
// over the cable and kept in one sector of the data flash (FLASH_CANNED):
//   byte 0 "WXQT", 4 the count, 5 the version (1), 6 a record's size (80), 7-15 zero (7: kept for a second list, the TEXT app's)
//   then 80-byte records from byte 16: the recipient (10 bytes, a callsign with its SSID, zero padded; empty: whoever is
//   chosen on the screen), the text (68 bytes, ASCII 32-126 without { | ~, which APRS messages can't carry, zero
//   padded), 2 zero. The rest of the sector is FF.
// No list, or a count of 0: WaveX's own (canned.c). Over the cable (port.c): 't' reads a part 0-3 (1024 bytes), 'q' writes
// one, the sector being saved after part 3 (answer 1 saved, 0 not); bit 5 of byte 13 of the 'N' answer says a radio has them.
#pragma once
#include <stdint.h>
#define CAN_MAX 20
#define CAN_TO 9
#define CAN_TEXT 67
#define CAN_HDR 16
#define CAN_REC 80
typedef struct { char to[CAN_TO + 1], text[CAN_TEXT + 1]; } canned_t;
int canned_count(void);				// yours, or WaveX's own when there are none
int canned_get(int i, canned_t *o);		// 1 read
int canned_store(const uint8_t *sector);	// the 4096 bytes from the PC: 1 saved, 0 not (not a list, or the sector holds something else)
