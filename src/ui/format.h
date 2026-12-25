// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

char *put_u(char *p, uint32_t v, int digits, char pad);
char *put_s(char *p, const char *s);
char *put_freq(char *p, uint32_t hz, int decimals);
char *put_fix(char *p, int32_t v, int decimals);
const char *mode_name(int mode);
char *put_tone(char *p, uint16_t tone);
char *put_hex3(char *p, int value);
uint32_t ui_parse_mhz(const char *digits);
char *put_caller(char *p, uint32_t id, int with_where);
char *put_who(char *p, uint32_t id);
char *put_tg(char *p, int kind, uint32_t tg);
const char *tg_name(uint32_t id);
const char *dmr_country(uint32_t id);
const char *dmr_country_code(uint32_t id);	// its ISO 3166 code ("NL"), 0 if not known
int iddb_has(uint32_t id);
int alias_call(const char *alias, char *call, int size, const char **name);	// a talker alias that starts with a callsign: 1, the callsign and the name after it
int call_is(const char *station, const char *source);
void ui_seed_contacts(void);
int ui_units(void);
extern const char *const unit_dist[3];
char *put_dist10(char *p, uint32_t km10);
char *put_speed(char *p, uint32_t kmh10);
char *put_coord(char *p, int32_t e5, int lon);
int wp_bearing(int32_t lat, int32_t lon);
extern const char *const taps[10];
uint32_t miles10(int32_t lat, int32_t lon);
