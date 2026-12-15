// SPDX-License-Identifier: GPL-3.0-or-later
// Contact QR & ICE (In Case of Emergency) card storage and MECARD formatting.
#pragma once
#include <stdint.h>

#define CARD_MAGIC 0x57584331u	// "WXC1"

typedef struct {
	uint32_t magic;
	char name[25];		// Owner name
	char phone[19];		// Owner phone
	char email[33];		// Owner email
	char qth[21];		// Owner QTH / city / grid
	char ice_name[25];	// Emergency contact name
	char ice_phone[19];	// Emergency contact phone
	char blood[7];		// Blood group (e.g. O+, AB-)
	char medical[33];	// Short medical / allergy note
	uint8_t ice_on_lock;	// 1 = allow viewing ICE card even while keypad is locked
	uint8_t pad[3];
	uint32_t check;
} card_t;

// Load card from FLASH_CARD into c (zeroed defaults with ice_on_lock=1 if empty/corrupt).
// Returns 1 if loaded from flash, 0 if defaulted.
int card_load(card_t *c);

// Save card to FLASH_CARD. Returns 1 on success.
int card_save(const card_t *c);

// Returns 1 if the contact or ICE section has at least one non-empty field.
int card_has_contact(const card_t *c, const char *call);
int card_has_ice(const card_t *c);

// Format MECARD payload into out (max out_sz bytes, <= QR_MAX_BYTES + 1).
// Returns length of formatted string (0 if nothing to encode).
int card_format_contact(const card_t *c, const char *call, char *out, int out_sz);
int card_format_ice(const card_t *c, const char *call, char *out, int out_sz);
