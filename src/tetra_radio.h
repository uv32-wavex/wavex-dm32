// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 PD2EMC
// WaveX DM-32: TETRA receive: the cells of a band, or one cell with its calls. A clear call plays when ETSI's speech
// tables are in the image (tools/tetra_tables.py; never in the repository or a published image). The decoder is src/tetra/ (M17Forge
// contributors, EA1NK, lyra XE1POC: see src/tetra/THIRD_PARTY). It runs in the voice codec's memory, so there is no
// digital voice while it is on, and nothing transmits. An encrypted cell is shown as encrypted; nothing here opens it
#pragma once
#include <stdint.h>
#include "tetra/tetra_scan.h"

int radio_tetra(int on);		// radio.c: the receiver to TETRA and back; 0 if it can't
uint32_t radio_tetra_vfo(void);		// radio.c: the channel's or VFO's receive frequency
int radio_tetra_channel(uint32_t *hz, int *direct);	// radio.c: 1 on a TETRA channel (chmode.h): it runs without the app too

int tetra_start(void);			// (radio_tetra's: the memory, the RF chip and the tap)
void tetra_stop(void);
void tetra_poll(void);			// every main loop pass while it is on

int tetra_band(void);			// tetra_bands[]
void tetra_set_band(int band);
void tetra_find(void);			// list the cells of the band
void tetra_listen(uint32_t hz);		// stay on a network's carrier
void tetra_direct(uint32_t hz);		// stay on a direct mode channel: radios that talk without a network
int tetra_stays(uint32_t hz, int direct);	// already told to stay there
void tetra_bursts(uint32_t *bursts, uint32_t *good, uint32_t *bad);	// direct mode: transmissions seen, blocks right and wrong
int tetra_found(int i, tetra_scan_cell_t *c);	// the cells listed, the strongest first; 0 past the end
int tetra_view(tetra_view_t *v);	// 0: not running
int tetra_load(void);			// the decoder's share of the CPU in the last second, percent
uint32_t tetra_lost(void);		// samples lost since the start, in blocks of 8 ms
int tetra_flip(int change);		// the discriminator upside down, as a test; returns how it is

uint32_t tetra_heard(void);		// speech frames decoded since the start (30 ms each)
// The talkgroups: marked ones first, then the latest heard; 0 past the end. The marks stay when TETRA is closed
int tetra_group(int i, tetra_heard_t *g);
int tetra_mark(uint32_t ssi, int on);	// 0: no room for another
int tetra_marks(uint32_t *ssi, int max);	// how many there are, up to max of them in ssi
void tetra_marks_keep(void);		// the first four and the choice below, over power-off
int tetra_only(int on);			// 1 hear only the marked ones, 0 all, -1 just ask; returns how it is now
// The sound test: a tone of 1 kHz through the speaker while the tap runs; 0 if a call is playing. Then the samples a
// second the speaker took: 8000 when its clock isn't changed by the tap's
int tetra_tone(void);
int tetra_tone_rate(void);		// 0: not measured
// Text and status messages heard in clear, the newest first; in memory only (other people's: never saved). They stay
// when TETRA is closed, until power-off
typedef struct {
	uint32_t from, to, ms;		// from 0: not sent; to 0: through a gateway, outside
	uint16_t status;
	uint8_t kind;			// TETRA_SDS_STATUS, TETRA_SDS_MESSAGE
	uint8_t unread;
	char text[TETRA_SDS_TEXT + 1];	// plain ASCII
} tetra_msg_t;
int tetra_msgs(void);			// how many
int tetra_msgs_new(void);		// not shown yet
const tetra_msg_t *tetra_msg(int i);	// 0 past the end
void tetra_msgs_read(void);		// all shown
void tetra_msgs_clear(void);
void tetra_signals(uint32_t *signals, uint32_t *data);	// the cell's signaling to somebody, and the short data in it
