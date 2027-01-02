// SPDX-License-Identifier: GPL-3.0-or-later
// TETRA direct mode (DMO, EN 300 396-3 to -5): who talks to whom on a channel without a network, directly or through a
// repeater or gateway, and its traffic timeslots, and the short data sent in clear (DM-SDS). Receive only. Nothing is
// decrypted.
// Ported from portapack-tetra (pyopower), checked there against libtetra
#ifndef TETRA_DMO_H
#define TETRA_DMO_H

#include "tetra_burst.h"
#include "tetra_code.h"
#include "tetra_dl.h"
#include "tetra_sds.h"

typedef struct {
	tetra_slot_fn on_slot;		// with ctx; the usage marker is always 1. NULL: none
	void *ctx;
	tetra_sds_fn on_sds;		// with ctx, set after tetra_dmo_init. NULL: none
	// The call on the channel
	bool in_call;			// set up, or the channel kept for it
	bool talking;			// traffic now
	bool group, enc;		// enc: end to end, or on the air
	uint8_t comm;			// 0 direct, 1 repeater, 2 gateway, 3 both
	uint16_t relay;			// the repeater's or gateway's address
	uint32_t dst, talker;		// talker 0: nobody now
	uint16_t mcc, mnc;		// the talker's, 0 not sent
	uint32_t overs;			// counts: someone starts to talk
	uint32_t hidden;		// counts: signaling that is encrypted whole, addresses too
	uint32_t networks;		// counts: a network's synchronization bursts, so this is no direct mode channel
	uint32_t syncs, crc_good, crc_bad, traffic, sds;
	uint32_t gw_setups, gw_caller;	// calls asked of a gateway (DM-GSETUP), and who asked for the last one
	uint16_t gw_age;		// timeslots the request has waited for the gateway
	bool gw_call;			// the call came from a gateway's messages: given up when no voice follows
	bool via_gw;			// the call's own signaling comes through a gateway (communication type 2 or 3)

	// Private from here on
	bool timed, coded;
	uint8_t idx;			// the timeslot received, 0 to 71: timeslot and frame
	uint8_t traffic_fn;
	uint16_t repeater;		// timeslots since a repeater showed
	uint8_t ceased;			// timeslots since the last one talking stopped
	uint32_t master;		// whose synchronization the channel has
	uint8_t pdu[36];
	// A fragmented DM-SDU (8.5.4): its start in a DMAC-SYNC, the rest in timeslot 1 of the frames after it
	bool frag_on;
	uint8_t frag_left, frag_got;	// SCH/F slots still to come, and come
	uint16_t frag_len, frag_age;	// bits so far; timeslots since the DMAC-SYNC (its last copy)
	uint32_t frag_dst, frag_src;
	uint8_t frag_msg, frag_comm;	// its message type, and the channel's communication type
	uint8_t frag[304];		// a whole one: 29 bits in the DMAC-SYNC and nine slots of 264
	uint8_t seq0[27], seq[54];	// scrambling: synchronization bursts', and the call's
	uint16_t surv[TETRA_CODE_SURV];	// free while on_slot runs
} tetra_dmo_t;

void tetra_dmo_init(tetra_dmo_t *m, tetra_slot_fn on_slot, void *ctx);
// slots: since the burst before (tetra_burst_slots)
void tetra_dmo_rx(tetra_dmo_t *m, const tetra_burst_t *b, int32_t slots);
// The channel went quiet: the call is over
void tetra_dmo_quiet(tetra_dmo_t *m);

#endif
