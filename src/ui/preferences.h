// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "gfx.h"

typedef struct { const char *name; uint8_t icon; color_t color; uint8_t n; const char *const *values; uint8_t v; } setting_t;

enum { SET_MODE, SET_SQ, SET_STEP, SET_BW, SET_OFFS, SET_TONE, SET_DCS, SET_CC, SET_TS, SET_TG, SET_POWER, SET_TOT, SET_ROGER, SET_BUSY, SET_MIC,
       SET_LIGHT, SET_GPS, SET_TZ, SET_HOURS, SET_VOX, SET_DECODE, SET_MDC, SET_PERMIT, SET_PORT, SET_TRUNK, SET_ROAM, SET_TEXTBG, SET_BOOTSND, SET_THEME, SET_AUTOLOCK, SET_PIN, SET_DLEVEL, SET_APO, SET_LATCH, SET_CALLCH, SET_SCANRES, SET_SCANBOOT, SET_BTRIM, SET_AUTOOFS, SET_WIDERX, SET_SHAREPOS, SET_SK2, SET_TRIM, SET_BRIGHT, SET_DIM, SET_ENDBEEP,
       SET_SCANALL, SET_PRIOW, SET_SAVER, SET_SLEEP, SET_WXALERT, SET_TRACK, SET_SATALARM, SET_TALIAS, SET_SK1K, SET_SK1L, SET_SK2L, SET_P1L, SET_P2L, SET_WDOG,
       SET_APRSF, SET_CBREG, SET_ZWX, SET_ZOLD, SET_LED, SET_APATH, SET_RTONE, SET_RDCS, SET_CTCSSM, SET_DCSM, SET_REGION, SET_PAGEALERT, SET_PAGERMODE, SET_MICD, SET_DRXG, SET_ROAMLVL, SET_ROAMT, SET_DTMFLEAD, SET_HIPOW, SET_FMRXG, SET_ROGLVL, SET_DREPLY, SET_TXTFMT, SET_ABOUT, SET_BEEPLVL, SET_KISSF, SET_ZCARD, NSET };
extern uint8_t zone_card;	// 1.8 (#212, PR #246): the zone over the channel's name on the home card	// 1.2.1: the two receive rows	// 1.1.3: the four before About (saved at x[225..228])	// 1.3: APRS path and later rows at x[151..]

#define TZ_CUSTOM (NTZ - 1)
#define ACT_PTTB 17		// (PR #204) SK1 / SK2 hold: PTT B, talk on side B while held
#define APRS_CUSTOM 11
#define OFFS_CUSTOM 13
#define TG_CUSTOM 12
#define SK2_MARK 7		// SK2 key only: Mark here, a waypoint at the GPS position
#define TG_OF(v) ((v) == TG_CUSTOM ? custom_tg() : tg_ids[(v)])
#define CB_MOD ((int)xbits(45, 3, 2))
enum { NTZ = 28 };
extern const char *const v_step[5];
extern const uint32_t step_hz[5];
extern const uint16_t ctcss[51];
extern const char *const v_ctcss[51];
extern const char *const v_pow[3];
extern const char *const v_callch[4];
extern const uint32_t callch_hz[4];
extern const int16_t tz_min[NTZ];
extern const uint8_t tz_dst[NTZ];
extern const uint16_t dcs_codes[104];
extern const char *const v_offs[14];
extern const int32_t offs_hz[14];
extern const uint16_t tot_s[6];
extern const uint16_t dtmflead_ms[6];
extern const char *const v_mode[11];
extern const uint32_t tg_ids[13];
int sun_up(void);
int tz_custom(void);
int tz_off(int z);
char *put_utc_off(char *p, int m);
uint32_t aprs_custom_khz(void);
void aprs_custom_set(uint32_t khz);
int32_t custom_offs(void);
uint32_t custom_tg(void);
int ui_region(void);
void region_update(void);
uint8_t *slot(int i);
uint32_t xbits(int at, int b, int n);
void xbits_set(int at, int b, int n, uint32_t v);
int cb_is_fm(void);
void cb_apply(void);
int trim_tenths(void);
void trim_set(int t);
void analog_apply(void);

typedef enum {
	UI_PREF_APPLIED, UI_PREF_EDIT_OFFSET, UI_PREF_EDIT_TG, UI_PREF_EDIT_TIMEZONE, UI_PREF_EDIT_APRS,
	UI_PREF_RETHEME, UI_PREF_CREATE_PIN,
} ui_preference_effect_t;

setting_t *ui_setting(int row);
uint8_t ui_aprs_last_preset(void);
ui_preference_effect_t ui_preferences_apply(int row, int restoring);
void settings_apply(int row);
void settings_restore(void);

int vfo_clean(void);
void vfo_clean_note(int was);
void sleep11_set(int value);
