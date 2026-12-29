// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: decoded digital voice to the speaker, through the modem's prompt FIFO (DMR, NXDN, P25)
#pragma once
#include <stdint.h>
// Decoded voice waits this long before it plays. The voice comes in bursts (DMR 60 ms, P25 180 ms) and the main loop
// decodes it: started at once, the queue ran dry whenever the next burst's frames were a little late (a screen redraw)
#define VOICE_LEAD_MS 60
void voice_init(void);			// the 2 ms feeder timer (once)
int voice_room_frames(int frames);	// room for all frames in a decoded burst
int voice_room(void);			// room for another 160-sample frame
void voice_out(const int16_t *pcm);	// one 20 ms frame of decoded voice; playing starts VOICE_LEAD_MS after a call's first
void voice_beep(const int16_t *pcm);	// one 20 ms frame of a beep; playing starts after two are queued
void voice_idle_check(void);		// starts a call whose lead time is over; stops the speaker 200 ms after the last frame
void voice_stop(void);
void voice_agc(int on);			// Settings > Digital level: automatic gain on
void voice_gain_db(int db);		// EA7JRS (#76): the fixed gain with the AGC off, -6 .. +12 dB in steps of 3
// 1.7: the channel's receive filters (radio.c): 0 = the call now on the air doesn't play there (another NAC, RAN,
// DG-ID or CAN, or another talk group on a selective channel). Weak, so a decoder built on its own plays everything
extern int (*voice_gate)(void) __attribute__((weak));
static inline int voice_gated(void) { return &voice_gate && voice_gate && !voice_gate(); }
