// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 EA1NK
// TETRA short data heard on a network (EN 300 392-2) or in direct mode (EN 300 396-3): a pre-coded status (14.7.1.11,
// 9.5.15) and a text message (type 4 with simple text, 29.5.2, or text over SDS-TL, 29.5.3), as words to show. Receive
// only: nothing is acknowledged, and an encrypted message never gets here
#ifndef TETRA_SDS_H
#define TETRA_SDS_H

#include <stdbool.h>
#include <stdint.h>
#include "tetra_dl.h"

#define TETRA_SDS_TEXT	80		// characters kept; the Messages list holds 81

enum { TETRA_SDS_STATUS = 1, TETRA_SDS_MESSAGE };

typedef struct {
	uint32_t from, to;		// the sender's SSI (0 not sent) and the address it went to
	uint16_t status;		// with TETRA_SDS_STATUS: 0 is an emergency
	uint8_t kind;
	char to_ext[25];		// through a gateway: the external subscriber number it went to, "" none
	char text[TETRA_SDS_TEXT + 1];	// with TETRA_SDS_MESSAGE: Latin-1, a line break as a space
} tetra_sds_t;

// A status or text message heard, for whoever shows it
typedef void (*tetra_sds_fn)(void *ctx, const tetra_sds_t *sds);

// A resource with a D-STATUS or D-SDS-DATA (r->pdu) read as one of the two kinds; false for anything else (data
// for an application, a delivery report, a coding we can't show)
bool tetra_sds_decode(const tetra_res_t *r, tetra_sds_t *out);
// A DM-SDS UDATA or DM-SDS DATA (EN 300 396-3 9.5.15, 9.5.16) from its message dependent elements at bit q to end,
// from and to the layer 2 addresses; its FCS, when it has one, checked
bool tetra_sds_decode_dm(const uint8_t *b, unsigned q, unsigned end, uint32_t from, uint32_t to, tetra_sds_t *out);
// The frame check sequence (EN 300 392-2 annex C, EN 300 396-3 annex B) over bits q to end, against the 32 at end
bool tetra_sds_fcs_ok(const uint8_t *b, unsigned q, unsigned end);

#endif
