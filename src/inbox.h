// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32, APRS+: one inbox for everything received as text (the MESSAGES tile): APRS messages and bulletins,
// POCSAG and FLEX pages, DMR texts, WaveX texts, D-STAR's and M17's text messages. Each source adds a copy here as it
// takes one in (its own list stays as it was); newest first, 16 kept, including across power-off. The same sender and text
// twice within ten minutes counts once (D-STAR and M17 send theirs in every transmission).
#pragma once
#include <stdint.h>
enum { IN_APRS, IN_POCSAG, IN_FLEX, IN_DMR, IN_WAVEX, IN_DSTAR, IN_M17, IN_NTYPES };
#define NINBOX 16
#define INBOX_PREVIOUS_BOOT UINT32_MAX	// at_min is not comparable to the current uptime
typedef struct { uint8_t type, hour, minute, unread; uint32_t at_min; char from[12]; char text[54]; } inbox_t;
extern inbox_t inbox[NINBOX];		// [0] the newest
extern int ninbox;
extern uint32_t inbox_seq;		// counts every message added
// A message received: who from (callsign, capcode, ID), the text. Sources call it weakly (host tests link without it)
void inbox_add(int type, const char *from, const char *text);
int inbox_unread(void);
void inbox_del(int type, const char *from, const char *text, int hour, int minute);	// its source deleted it: the copy of that minute, else the newest with this text
void inbox_clear_type(int type);		// every message of this type
void inbox_read(int i);			// shown: no longer new
const char *inbox_type_name(int type);	// "APRS", "POCSAG"...
void inbox_clock(int hour, int minute, uint32_t minutes);	// the UI publishes the radio's clock for stamps and the ten-minute check
