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
int iddb_has(uint32_t id);
int call_is(const char *station, const char *source);
void ui_seed_contacts(void);
int ui_units(void);
extern const char *const unit_dist[3];
char *put_dist10(char *p, uint32_t km10);
char *put_speed(char *p, uint32_t kmh10);
char *put_coord(char *p, int32_t e5, int lon);
int pos_fmt(void);				// 0 degrees, 1 degrees and minutes, 2 UTM, 3 MGRS
char *put_pos(char *p, int32_t lat_e5, int32_t lon_e5);	// one line in the chosen format; polar latitudes stay Lat/Lon
int wp_bearing(int32_t lat, int32_t lon);
extern const char *const taps[10];
uint32_t miles10(int32_t lat, int32_t lon);
