// SPDX-License-Identifier: GPL-3.0-or-later
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include "card.h"
#include "qr.h"
#include "flash.h"

static uint8_t fake_flash[4096];
int flash_read(uint32_t addr, void *buf, uint32_t len)
{
	if (addr != FLASH_CARD || len > sizeof fake_flash) return 0;
	memcpy(buf, fake_flash, len);
	return 1;
}
int flash_save(uint32_t addr, const void *buf, uint32_t len)
{
	if (addr != FLASH_CARD || len > sizeof fake_flash) return 0;
	memcpy(fake_flash, buf, len);
	return 1;
}

int main(void)
{
	memset(fake_flash, 0xFF, sizeof fake_flash);
	card_t c;
	assert(card_load(&c) == 0);		// empty flash -> defaults
	assert(c.ice_on_lock == 1);
	assert(card_has_contact(&c, "") == 0);
	assert(card_has_ice(&c) == 0);

	strcpy(c.name, "Srinivasan");
	strcpy(c.phone, "+919876543210");
	strcpy(c.email, "vu2abc@example.com");
	strcpy(c.qth, "Bengaluru MK82");
	strcpy(c.ice_name, "Ravi");
	strcpy(c.ice_phone, "+919800011122");
	strcpy(c.blood, "O+");
	strcpy(c.medical, "No allergies");
	assert(card_save(&c) == 1);

	card_t c2;
	memset(&c2, 0, sizeof c2);
	assert(card_load(&c2) == 1);
	assert(strcmp(c2.name, "Srinivasan") == 0);
	assert(strcmp(c2.email, "vu2abc@example.com") == 0);
	assert(strcmp(c2.ice_phone, "+919800011122") == 0);
	assert(c2.ice_on_lock == 1);

	char buf[QR_MAX_BYTES + 1];
	qr_t q;
	int n1 = card_format_contact(&c2, "VU2ABC", buf, sizeof buf);
	assert(n1 > 0 && n1 <= QR_MAX_BYTES);
	assert(strstr(buf, "MECARD:N:Srinivasan;") != NULL);
	assert(strstr(buf, "TEL:+919876543210;") != NULL);
	assert(strstr(buf, "EMAIL:vu2abc@example.com;") != NULL);
	assert(qr_encode(&q, buf) > 0);

	int n2 = card_format_ice(&c2, "VU2ABC", buf, sizeof buf);
	assert(n2 > 0 && n2 <= QR_MAX_BYTES);
	assert(strstr(buf, "MECARD:N:ICE Ravi;") != NULL);
	assert(strstr(buf, "TEL:+919800011122;") != NULL);
	assert(strstr(buf, "Blood:O+") != NULL);
	assert(qr_encode(&q, buf) > 0);

	printf("card_test: OK (storage, MECARD contact & ICE, QR encode verified)\n");
	return 0;
}
