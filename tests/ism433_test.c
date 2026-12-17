// SPDX-License-Identifier: GPL-3.0-or-later
// Host PC unit tests for WaveX DM-32 narrowband ism433 (OOK/ASK/2-FSK) and 400-406 MHz Radiosonde (RS41-SG / M10).
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <math.h>
#include "ism/ism433.h"
#include "ism/ism433_bits.h"
#include "sonde/sonde.h"
#include "sonde/sonde_int.h"
#include "rs8.h"
#include "fmath.h"

// Minimal stubs for standalone linking without radio.c / rf.c / board.c
void radio_ism433(int on, uint32_t hz, int is_fsk) { (void)on; (void)hz; (void)is_fsk; }
void radio_sonde(int on, uint32_t hz, int wide_25k) { (void)on; (void)hz; (void)wide_25k; }
int  rf_ism_tx_begin(uint32_t hz, int is_fsk, int power, uint16_t dev_hz) { (void)hz; (void)is_fsk; (void)power; (void)dev_hz; return 0; }
void rf_ism_tx_ook(int mark) { (void)mark; }
void rf_ism_tx_fsk(int high) { (void)high; }
void rf_ism_tx_end(void) {}
int  rf_ism_rssi_dbm(void) { return -85; }
uint16_t rf_ism_rssi_raw(void) { return 150; }
uint32_t rf_rx_max(void) { return 1300000000u; }
static uint32_t test_now_ms = 1000;
uint32_t millis(void) { return test_now_ms; }
void c7_audio_flush(void) {}

static void syms_to_pulses(const ism_sym_t *syms, int n_syms, int repeats, int jitter_pct, ism_pulse_data_t *pd)
{
	pd->num_pulses = 0;
	for (int rep = 0; rep < repeats; rep++) {
		for (int i = 0; i + 1 < n_syms; i += 2) {
			if (pd->num_pulses >= ISM_MAX_PULSES) break;
			int32_t m = syms[i].duration_us;
			int32_t g = syms[i + 1].duration_us;
			if (jitter_pct) {
				int sign = ((i + rep) & 1) ? 1 : -1;
				m += sign * (m * jitter_pct / 100);
				g -= sign * (g * jitter_pct / 100);
			}
			uint16_t idx = pd->num_pulses++;
			pd->pulse[idx] = (uint16_t)m;
			pd->gap[idx] = (uint16_t)g;
		}
	}
	if (pd->num_pulses > 0 && pd->gap[pd->num_pulses - 1] < 10000u) {
		pd->gap[pd->num_pulses - 1] = 10500u;
	}
}

static void test_433_roundtrips(void)
{
	ism_sym_t syms[ISM_MAX_SYMS];
	ism_pulse_data_t pd;
	ism_result_t res;

	// 1. Nexus (36-bit OOK_PPM)
	{
		uint8_t raw[5] = { 0x42, 0x80, 0xE1, 0xF3, 0x20 }; // ID=0x42, bat=1, CH1, temp=22.5C, hum=50%
		int n = ism433_encode_frame(ISM_DEC_NEXUS, raw, 36, 1000, syms, ISM_MAX_SYMS);
		assert(n > 0);
		syms_to_pulses(syms, n, 2, 8, &pd);
		assert(ism433_decode_pulses(&pd, ISM_DEC_ALL, 0x7Fu, 1000, -78, &res));
		assert(res.dec_id == ISM_DEC_NEXUS);
		assert(res.id == 0x42);
		assert(res.channel == 1);
		assert(res.temp_c_x10 == 225);
		assert(res.humidity == 50);
		assert(res.crc_ok == 1);
	}

	// 2. Acurite 606TX (32-bit OOK_PPM)
	{
		uint8_t raw[4] = { 0xA5, 0x80, 0xE1, 0x00 };
		int n = ism433_encode_frame(ISM_DEC_ACURITE_606TX, raw, 32, 2500, syms, ISM_MAX_SYMS);
		assert(n > 0);
		syms_to_pulses(syms, n, 1, 5, &pd);
		assert(ism433_decode_pulses(&pd, ISM_DEC_ALL, 0x7Fu, 2500, -82, &res));
		assert(res.dec_id == ISM_DEC_ACURITE_606TX);
		assert(res.id == 0xA5);
		assert(res.temp_c_x10 == 225);
		assert(res.crc_ok == 1);
		// Corrupt 1 bit and verify rejection
		pd.gap[5] = (pd.gap[5] > 3000) ? 2000 : 4000;
		assert(!ism433_decode_pulses(&pd, ISM_DEC_ACURITE_606TX, 0x7Fu, 2500, -82, &res));
	}

	// 3. Acurite 592TXR (56-bit OOK_PWM)
	{
		// CH1 (00), ID=0x123, bat=1, hum=50%, temp=22.5C -> 1225 = (9<<7)|73
		uint8_t raw[7] = { 0x01, 0x23, 0x40, 50, 9, 73, 0 };
		int n = ism433_encode_frame(ISM_DEC_ACURITE_592TXR, raw, 56, 2500, syms, ISM_MAX_SYMS);
		assert(n > 0);
		syms_to_pulses(syms, n, 1, 5, &pd);
		assert(ism433_decode_pulses(&pd, ISM_DEC_ACURITE_592TXR, 0x7Fu, 2500, -80, &res));
		assert(res.id == 0x0123);
		assert(res.temp_c_x10 == 225);
		assert(res.humidity == 50);
		assert(res.crc_ok == 1);
	}

	// 4. LaCrosse TX141 (40-bit OOK_PWM)
	{
		// ID=0x55, bat=1 (bit7=0), CH1, temp=22.5C -> 725 = 0x2D5, hum=55
		uint8_t raw[5] = { 0x55, 0x02, 0xD5, 55, 0 };
		int n = ism433_encode_frame(ISM_DEC_LACROSSE_TX141, raw, 40, 2400, syms, ISM_MAX_SYMS);
		assert(n > 0);
		syms_to_pulses(syms, n, 1, 5, &pd);
		assert(ism433_decode_pulses(&pd, ISM_DEC_LACROSSE_TX141, 0x7Fu, 2400, -84, &res));
		assert(res.id == 0x55);
		assert(res.temp_c_x10 == 225);
		assert(res.humidity == 55);
		assert(res.crc_ok == 1);
	}

	// 5. EV1527 (24-bit ASK PWM) + glitch resilience test
	{
		uint8_t raw[3] = { 0xA5, 0x5A, 0x03 };
		int n = ism433_encode_frame(ISM_DEC_EV1527, raw, 24, 1500, syms, ISM_MAX_SYMS);
		assert(n > 0);
		syms_to_pulses(syms, n, 2, 5, &pd);
		// Inject a 160 us noise spike at pulse 0 to verify robust percentile T_short estimation
		memmove(&pd.pulse[1], &pd.pulse[0], (size_t)pd.num_pulses * sizeof(uint16_t));
		memmove(&pd.gap[1], &pd.gap[0], (size_t)pd.num_pulses * sizeof(uint16_t));
		pd.pulse[0] = 160; pd.gap[0] = 5000; pd.num_pulses++;
		assert(ism433_decode_pulses(&pd, ISM_DEC_EV1527, 0xFFu, 1500, -75, &res));
		assert(res.id == 0xA55A0u);
		assert(strcmp(res.state, "KEY 0x3") == 0);
	}

	// 6. Oregon Scientific v2.1 (Manchester, with 8% jitter)
	{
		// THGR122N: 0x1D 0x20, ch=1, id=0xA4, bat=1(0), temp=22.5C -> 5,2,2, sign=0, hum=50 -> 0,5
		uint8_t raw[9] = { 0x1D, 0x20, 0x10, 0xA4, 0x05, 0x22, 0x00, 0x50, 0x00 };
		int n = ism433_encode_frame(ISM_DEC_OREGON_V21, raw, 72, 1024, syms, ISM_MAX_SYMS);
		assert(n > 0);
		syms_to_pulses(syms, n, 1, 8, &pd);
		assert(ism433_decode_pulses(&pd, ISM_DEC_OREGON_V21, 0xFFu, 1024, -79, &res));
		assert(res.dec_id == ISM_DEC_OREGON_V21);
		assert(res.temp_c_x10 == 225);
		assert(res.humidity == 50);
		assert(res.crc_ok == 1);
	}

	// 7. Narrowband 2-FSK 4800 bps
	{
		uint8_t raw[4] = { 0x42, 0x80, 0xE1, 50 };
		int n = ism433_encode_frame(ISM_DEC_FSK_NB, raw, 32, 4800, syms, ISM_MAX_SYMS);
		assert(n > 0);
		pd.num_pulses = 0;
		for (int i = 0; i < n; ) {
			uint16_t m = (syms[i].level == 1) ? syms[i++].duration_us : 0;
			uint16_t g = (i < n && syms[i].level == 0) ? syms[i++].duration_us : 208;
			if (!m && i < n) continue;
			uint16_t idx = pd.num_pulses++;
			pd.pulse[idx] = m;
			pd.gap[idx] = g;
		}
		assert(ism433_decode_pulses(&pd, ISM_DEC_FSK_NB, 0xFFu, 4800, -88, &res));
		assert(res.id == 0x42);
		assert(res.temp_c_x10 == 225);
		assert(res.humidity == 50);
		assert(res.crc_ok == 1);
	}

	// 8. Prologue (36-bit OOK_PPM)
	{
		uint8_t raw[5] = { 0x95, 0x28, 0x0E, 0x13, 0x20 }; // type=9, ID=0x52, bat=1, CH1, temp=22.5C, hum=50%
		int n = ism433_encode_frame(ISM_DEC_PROLOGUE, raw, 36, 1000, syms, ISM_MAX_SYMS);
		assert(n > 0);
		syms_to_pulses(syms, n, 2, 5, &pd);
		assert(ism433_decode_pulses(&pd, ISM_DEC_ALL, 0xFFu, 1000, -80, &res));
		assert(res.dec_id == ISM_DEC_PROLOGUE);
		assert(res.id == 0x52);
		assert(res.channel == 1);
		assert(res.temp_c_x10 == 225);
		assert(res.humidity == 50);
		assert(res.crc_ok == 1);
	}
}

static void test_channel_table_bw(void)
{
	assert(ism_chan_count == 10);
	for (int i = 0; i < ism_chan_count; i++) {
		const ism_chan_t *ch = &ism_channels[i];
		assert(ch->freq_hz >= 400000000u && ch->freq_hz <= 470000000u);
		assert(ch->dev_hz <= 12000u);
		assert(ch->baud_bps <= 19200u);
	}
}

static void test_sonde_rs41(void)
{
	static const uint8_t mask[64] = {
		0x96,0x83,0x3E,0x51,0xB1,0x49,0x08,0x98, 0x32,0x05,0x59,0x0E,0xF9,0x44,0xC6,0x26,
		0x21,0x60,0xC2,0xEA,0x79,0x5D,0x6D,0xA1, 0x54,0x69,0x47,0x0C,0xDC,0xE8,0x5C,0xF1,
		0xF7,0x76,0x82,0x7F,0x07,0x99,0xA2,0x2C, 0x93,0x7C,0x30,0x63,0xF5,0x10,0x2E,0x61,
		0xD0,0xBC,0xB4,0xB6,0x06,0xAA,0xF4,0x23, 0x78,0x6E,0x3B,0xAE,0xBF,0x7B,0x4C,0xC1,
	};
	uint8_t frame[320];
	memset(frame, 0, sizeof(frame));

	// Build 0x79 STATUS subframe at 0x38
	int p = 0x38;
	frame[p++] = 0x79; frame[p++] = 12;
	uint8_t st_pl[12] = { 0x34, 0x12, 'S','4','3','1','0','5','1','2', 29, 0 }; // frame 0x1234, ID S4310512, 2.9V
	memcpy(&frame[p], st_pl, 12); p += 12;
	uint16_t c1 = ism_crc16_ccitt(st_pl, 12, 0xFFFFu);
	frame[p++] = (uint8_t)(c1 & 0xFFu); frame[p++] = (uint8_t)(c1 >> 8);

	// Build 0x7B GPSPOS subframe (ECEF for ~44.4268 N, 26.1025 E, 1000 m: X=4101285m, Y=2010200m, Z=4443200m)
	frame[p++] = 0x7B; frame[p++] = 19;
	uint8_t gps_pl[19];
	memset(gps_pl, 0, sizeof(gps_pl));
	int32_t x = 410128500, y = 201020000, z = 444320000;
	memcpy(&gps_pl[0], &x, 4); memcpy(&gps_pl[4], &y, 4); memcpy(&gps_pl[8], &z, 4);
	gps_pl[18] = 9; // 9 sats
	memcpy(&frame[p], gps_pl, 19); p += 19;
	uint16_t c2 = ism_crc16_ccitt(gps_pl, 19, 0xFFFFu);
	frame[p++] = (uint8_t)(c2 & 0xFFu); frame[p++] = (uint8_t)(c2 >> 8);

	for (int i = 0; i < 320; i++) frame[i] ^= mask[i & 63];

	sonde_data_t out;
	assert(sonde_decode_rs41_frame(frame, -98, &out) == 1);
	assert(strcmp(out.id, "S4310512") == 0);
	assert(out.frame_num == 0x1234);
	assert(out.sats == 9);
	assert(out.fix_ok == 1);
	assert(out.crc_ok == 1);
	assert(out.lat_e5 > 4400000 && out.lat_e5 < 4500000);
	assert(out.lon_e5 > 2500000 && out.lon_e5 < 2700000);
}

static uint16_t test_m10_crc(const uint8_t *bytes, int len)
{
	uint16_t cs = 0;
	for (int i = 0; i < len; i++) {
		uint8_t b = bytes[i];
		uint8_t c1 = (uint8_t)(cs & 0xFFu);
		b = (uint8_t)((b >> 1) | ((b & 1u) << 7));
		b ^= (uint8_t)(b >> 2);
		uint8_t t6 = (uint8_t)((b & 1u) ^ ((b >> 2) & 1u) ^ ((b >> 4) & 1u));
		uint8_t t7 = (uint8_t)(((b >> 1) & 1u) ^ ((b >> 3) & 1u) ^ ((b >> 5) & 1u));
		uint8_t t = (uint8_t)((b & 0x3Fu) | (t6 << 6) | (t7 << 7));
		uint8_t s_hi = (uint8_t)((cs >> 8) << 1);
		if (c1 & 0x80u) s_hi |= 1u;
		uint8_t s_lo = (uint8_t)((c1 << 1) ^ t);
		if (cs & 0x8000u) s_lo ^= 1u;
		cs = (uint16_t)(((uint16_t)s_hi << 8) | s_lo);
	}
	return cs;
}

static void test_sonde_m10(void)
{
	uint8_t f[101];
	memset(f, 0, sizeof(f));
	f[0] = 0x64u; f[1] = 0x9Fu; f[2] = 0x20u;
	// Lat = 45.0 deg -> 45 * 2^32 / 360 = 0x20000000
	f[14] = 0x20; f[15] = 0x00; f[16] = 0x00; f[17] = 0x00;
	// Lon = 22.5 deg -> 22.5 * 2^32 / 360 = 0x10000000
	f[18] = 0x10; f[19] = 0x00; f[20] = 0x00; f[21] = 0x00;
	// Alt = 12345 m -> 12345000 mm = 0x00BC614E + 170? 0x00BC5FB8
	int32_t alt_mm = 12345000;
	f[22] = (uint8_t)(alt_mm >> 24); f[23] = (uint8_t)(alt_mm >> 16);
	f[24] = (uint8_t)(alt_mm >> 8);  f[25] = (uint8_t)alt_mm;
	f[28] = 0x01; f[29] = 0x2C; // frame 300
	f[30] = 10;                 // 10 sats
	f[95] = 0x01; f[96] = 0xE2; f[97] = 0x40; // serial 123456

	uint16_t c = test_m10_crc(f + 1, 98);
	f[99] = (uint8_t)(c >> 8);
	f[100] = (uint8_t)(c & 0xFFu);

	sonde_data_t out;
	assert(sonde_decode_m10_frame(f, -94, &out) == 1);
	assert(strcmp(out.id, "M10-123456") == 0);
	assert(out.lat_e5 == 4500000);
	assert(out.lon_e5 == 2250000);
	assert(out.alt_m == 12345);
	assert(out.sats == 10);
	assert(out.crc_ok == 1);

	// Corrupt 1 bit -> CRC must fail
	f[50] ^= 0x01u;
	assert(sonde_decode_m10_frame(f, -94, &out) == 0);
}

static void test_sonde_profiles_audit(void)
{
	for (int i = 0; i < SONDE_COUNT; i++) {
		assert(sonde_profiles[i].def_hz >= 400000000u && sonde_profiles[i].def_hz <= 406000000u);
		if (i == SONDE_M10 || i == SONDE_M20) assert(sonde_profiles[i].wide_25k == 1);
		else assert(sonde_profiles[i].wide_25k == 0);
	}
}

static uint8_t dfm_hamming_enc(uint8_t nib)
{
	static const uint8_t g_par[4] = { 0x0E, 0x0D, 0x0B, 0x07 };
	uint8_t d = (uint8_t)(nib & 0x0Fu), p = 0;
	for (int c = 0; c < 4; c++) {
		uint8_t v = (uint8_t)(d & g_par[c]), bit = 0;
		for (int b = 0; b < 4; b++) bit ^= (uint8_t)((v >> b) & 1u);
		p = (uint8_t)((p << 1) | bit);
	}
	return (uint8_t)((d << 4) | p);
}

static void dfm_interleave(const uint8_t *nib, int n_cw, uint8_t *out, int flip_cw)
{
	memset(out, 0, (size_t)n_cw);
	for (int c = 0; c < n_cw; c++) {
		uint8_t cw = dfm_hamming_enc(nib[c]);
		if (c == flip_cw) cw ^= 0x04u; // inject 1-bit error
		for (int b = 0; b < 8; b++) {
			int bit_idx = b * n_cw + c;
			if ((cw >> (7 - b)) & 1u) out[bit_idx >> 3] |= (uint8_t)(0x80u >> (bit_idx & 7));
		}
	}
}

static void test_sonde_dfm_and_all(void)
{
	sonde_data_t out;

	// 1. Graw DFM17 (with 1-bit FEC correction)
	{
		uint8_t frame[33];
		uint8_t conf[7] = { 0x0, 0x1, 0x2, 0x3, 0x4, 0x5, 0xD }; // DFM17, serial 0x12345
		uint8_t dat1[13] = { 0x1, 0xA, 0x9, 0x3, 0x0, 0xD, 0x0, 0x0, 0x0, 0x5, 0xD, 0xC, 0x2 }; // lat
		uint8_t dat2[13] = { 0x0, 0x0, 0x0, 0x1, 0xE, 0x2, 0x4, 0x0, 0x0, 0x1, 0xF, 0x4, 0x4 }; // alt = 0x1E240/100 = 1234 m
		dfm_interleave(conf, 7, &frame[0], 2);
		dfm_interleave(dat1, 13, &frame[7], 5);
		dfm_interleave(dat2, 13, &frame[20], -1);
		assert(sonde_decode_dfm_frame(frame, -92, &out) == 1);
		assert(strcmp(out.subtype, "DFM17") == 0);
		assert(out.alt_m == 1234);
		assert(out.crc_ok == 1);
	}

	// 2. Meteomodem M20
	{
		uint8_t m20[70];
		memset(m20, 0, sizeof(m20));
		m20[0] = 0x45u; m20[1] = 0x20u;
		m20[2] = 0x2Au; m20[3] = 0x00u; // frame 42
		int32_t lat = 44500000, lon = 26100000, alt = 8500000;
		memcpy(&m20[28], &lat, 4); memcpy(&m20[32], &lon, 4); memcpy(&m20[36], &alt, 4);
		m20[46] = 8;
		m20[65] = 0x01; m20[66] = 0x86; m20[67] = 0xA0; // 100000
		uint16_t c = test_m10_crc(m20 + 1, 67);
		m20[68] = (uint8_t)(c >> 8); m20[69] = (uint8_t)(c & 0xFFu);
		assert(sonde_decode_m20_frame(m20, -90, &out) == 1);
		assert(strcmp(out.subtype, "M20") == 0);
		assert(out.lat_e5 == 4450000);
		assert(out.alt_m == 8500);
		assert(out.crc_ok == 1);
	}

	// 3. InterMet iMet-4 (PTU packet)
	{
		uint8_t ptu[17];
		memset(ptu, 0, sizeof(ptu));
		ptu[0] = 0x01u; ptu[1] = 0x01u;
		ptu[2] = 10; ptu[3] = 0; // frame 10
		ptu[4] = 0x50; ptu[5] = 0xC3; ptu[6] = 0x00; // 50000 Pa = 500.0 hPa
		int16_t tc = -1520; memcpy(&ptu[7], &tc, 2); // -15.2 C
		uint16_t rh = 4500; memcpy(&ptu[9], &rh, 2); // 45 %
		uint16_t c = ism_crc16_ccitt(ptu, 15, 0xFFFFu);
		ptu[15] = (uint8_t)(c >> 8); ptu[16] = (uint8_t)(c & 0xFFu);
		assert(sonde_decode_imet4_pkt(ptu, 17, -95, &out) == 1);
		assert(out.temp_c_x10 == -152);
		assert(out.humidity == 45);
		assert(out.pressure_x10 == 5000);
	}

	// 4. Lockheed Martin LMS6-403 (RS(255,223) with 4 byte errors injected)
	{
		uint8_t blk[255];
		memset(blk, 0, sizeof(blk));
		blk[4] = 0x00; blk[5] = 0x7Bu; // frame 123
		blk[9] = 99;
		blk[10] = 0x1A; blk[11] = 0x6F; blk[12] = 0x3C; blk[13] = 0x80; // lat
		blk[18] = 0x00; blk[19] = 0x4C; blk[20] = 0x4B; blk[21] = 0x40; // 5000 m
		uint16_t c = ism_crc16_ccitt(&blk[4], 217, 0xFFFFu);
		blk[221] = (uint8_t)(c >> 8); blk[222] = (uint8_t)(c & 0xFFu);
		encode_rs_8(blk, &blk[223], 0);
		blk[10] ^= 0xAAu; blk[50] ^= 0x55u; blk[100] ^= 0x33u; blk[200] ^= 0x77u;
		assert(sonde_decode_lms6_frame(blk, -96, &out) == 1);
		assert(strcmp(out.subtype, "LMS6-403") == 0);
		assert(out.frame_num == 123);
		assert(out.alt_m == 5000);
		assert(out.crc_ok == 1);
	}

	// 5. MRZ, WxR-301, MTS01, CF-06, SRS-C50, iMet-54, RS92 CRC verification
	{
		uint8_t f64[64]; memset(f64, 0, sizeof(f64));
		f64[0] = 0x24; f64[1] = 0x24; f64[2] = 5;
		uint16_t c = ism_crc16_ccitt(f64, 62, 0xFFFFu);
		f64[62] = (uint8_t)(c >> 8); f64[63] = (uint8_t)(c & 0xFFu);
		assert(sonde_decode_imet54_frame(f64, -93, &out) == 1);

		uint8_t f47[47]; memset(f47, 0, sizeof(f47));
		c = ism_crc16_ccitt(f47, 45, 0xFFFFu);
		f47[45] = (uint8_t)(c >> 8); f47[46] = (uint8_t)(c & 0xFFu);
		assert(sonde_decode_mrz_frame(f47, -93, &out) == 1);

		uint8_t f48[48]; memset(f48, 0, sizeof(f48));
		c = ism_crc16_ccitt(f48, 46, 0xFFFFu);
		f48[46] = (uint8_t)(c >> 8); f48[47] = (uint8_t)(c & 0xFFu);
		assert(sonde_decode_wxr301_frame(f48, -93, &out) == 1);
		assert(sonde_decode_cf06_frame(f48, -93, &out) == 1);

		uint8_t f42[42]; memset(f42, 0, sizeof(f42));
		c = ism_crc16_ccitt(f42, 40, 0xFFFFu);
		f42[40] = (uint8_t)(c >> 8); f42[41] = (uint8_t)(c & 0xFFu);
		assert(sonde_decode_mts01_frame(f42, -93, &out) == 1);

		uint8_t f44[44]; memset(f44, 0, sizeof(f44));
		c = ism_crc16_ccitt(f44, 42, 0xFFFFu);
		f44[42] = (uint8_t)(c >> 8); f44[43] = (uint8_t)(c & 0xFFu);
		assert(sonde_decode_srsc50_frame(f44, -93, &out) == 1);
	}
}

static void feed_ism_syms_pcm(const ism_sym_t *syms, int n_syms, int reps, int is_fsk)
{
	int16_t blk[80]; int nblk = 0;
	int16_t lo = is_fsk ? -4000 : 0, hi = 4000;
	for (int i = 0; i < 16; i++) {
		blk[nblk++] = lo;
		if (nblk == 80) { ism433_rx_samples(blk, nblk); nblk = 0; ism433_tick(10); }
	}
	int32_t rem_us = 0;
	for (int rep = 0; rep < reps; rep++) {
		for (int s = 0; s < n_syms; s++) {
			int32_t dur = (int32_t)syms[s].duration_us + rem_us;
			int16_t val = syms[s].level ? hi : lo;
			while (dur >= 125) {
				blk[nblk++] = val;
				if (nblk == 80) { ism433_rx_samples(blk, nblk); nblk = 0; ism433_tick(10); }
				dur -= 125;
			}
			rem_us = dur;
		}
	}
	for (int i = 0; i < 160; i++) {
		blk[nblk++] = lo;
		if (nblk == 80) { ism433_rx_samples(blk, nblk); nblk = 0; ism433_tick(10); }
	}
	if (nblk) ism433_rx_samples(blk, nblk);
	ism433_tick(100);
}

static void test_ism433_pcm_e2e(void)
{
	ism_sym_t syms[ISM_MAX_SYMS];
	ism433_enter(0); // OOK ALL @ 433.9200 MHz
	ism433_clear_history();

	// 1. Nexus via 8 kHz PCM + duplicate burst deduplication
	{
		uint8_t raw[5] = { 0x42, 0x80, 0xE1, 0xF3, 0x20 };
		int n = ism433_encode_frame(ISM_DEC_NEXUS, raw, 36, 1000, syms, ISM_MAX_SYMS);
		test_now_ms = 2000;
		feed_ism_syms_pcm(syms, n, 3, 0);
		assert(ism_st.hist_n == 1);
		assert(ism_st.hist[0].dec_id == ISM_DEC_NEXUS);
		assert(ism_st.hist[0].temp_c_x10 == 225);
		assert(ism_st.hist[0].rx_count == 1);
		// Second identical burst within 2000 ms increments rx_count without duplicating slot
		test_now_ms = 2500;
		feed_ism_syms_pcm(syms, n, 3, 0);
		assert(ism_st.hist_n == 1);
		assert(ism_st.hist[0].rx_count == 2);
	}

	// 2. Oregon v2.1 via 8 kHz PCM
	{
		uint8_t raw[9] = { 0x1D, 0x20, 0x10, 0xA4, 0x05, 0x22, 0x00, 0x50, 0x00 };
		int n = ism433_encode_frame(ISM_DEC_OREGON_V21, raw, 72, 1024, syms, ISM_MAX_SYMS);
		test_now_ms = 6000;
		feed_ism_syms_pcm(syms, n, 2, 0);
		assert(ism_st.hist[0].dec_id == ISM_DEC_OREGON_V21);
		assert(ism_st.hist[0].temp_c_x10 == 225);
		assert(ism_st.hist[0].humidity == 50);
	}

	// 3. Prologue via 8 kHz PCM
	{
		uint8_t raw[5] = { 0x95, 0x28, 0x0E, 0x13, 0x20 };
		int n = ism433_encode_frame(ISM_DEC_PROLOGUE, raw, 36, 1000, syms, ISM_MAX_SYMS);
		test_now_ms = 9000;
		feed_ism_syms_pcm(syms, n, 3, 0);
		assert(ism_st.hist[0].dec_id == ISM_DEC_PROLOGUE);
		assert(ism_st.hist[0].id == 0x52);
	}

	// 4. Acurite 592TXR (fast_cap=1 channel must work on host PCM path!)
	{
		ism433_select_channel(4);
		uint8_t raw[7] = { 0x01, 0x23, 0x40, 50, 9, 73, 0 };
		int n = ism433_encode_frame(ISM_DEC_ACURITE_592TXR, raw, 56, 2500, syms, ISM_MAX_SYMS);
		test_now_ms = 12000;
		feed_ism_syms_pcm(syms, n, 2, 0);
		assert(ism_st.hist[0].dec_id == ISM_DEC_ACURITE_592TXR);
		assert(ism_st.hist[0].id == 0x0123);
	}

	// 5. Unknown OOK burst -> RAW-OOK fallback
	{
		ism433_select_channel(0);
		int n = 0;
		for (int i = 0; i < 20; i++) {
			syms[n++] = (ism_sym_t){ (i & 1) ? 750 : 250, 1 };
			syms[n++] = (ism_sym_t){ 750, 0 };
		}
		test_now_ms = 15000;
		feed_ism_syms_pcm(syms, n, 1, 0);
		assert(ism_st.hist[0].dec_id == ISM_DEC_RAW);
		assert(strcmp(ism_st.hist[0].model, "RAW-OOK") == 0);
	}

	// 6. 2-FSK 4800 bps via 8 kHz PCM
	{
		ism433_select_channel(8); // 2-FSK 4k8
		uint8_t raw[4] = { 0x42, 0x80, 0xE1, 50 };
		int n = ism433_encode_frame(ISM_DEC_FSK_NB, raw, 32, 4800, syms, ISM_MAX_SYMS);
		test_now_ms = 18000;
		feed_ism_syms_pcm(syms, n, 1, 1);
		assert(ism_st.hist[0].dec_id == ISM_DEC_FSK_NB);
		assert(ism_st.hist[0].id == 0x42);
		assert(ism_st.hist[0].temp_c_x10 == 225);
	}

	ism433_clear_history();
	assert(ism_st.hist_n == 0);
	ism433_leave();
}

static void feed_sonde_96k(const float *a, int n96, double rate_scale)
{
	int16_t blk[80]; int nblk = 0;
	for (double pos = 0.0; pos < (double)n96; pos += 12.0 * rate_scale) {
		int idx = (int)pos;
		if (idx >= n96) break;
		blk[nblk++] = (int16_t)a[idx];
		if (nblk == 80) { sonde_rx_samples(blk, nblk); nblk = 0; sonde_tick(10); }
	}
	if (nblk) sonde_rx_samples(blk, nblk);
	sonde_tick(100);
}

static void test_sonde_pcm_e2e(void)
{
	static float a[120000], c[120000];
	// 1. RS41 @ 403.000 MHz (nominal + +300 ppm clock offset + partial-frame GPS persistence)
	{
		static const uint8_t mask[64] = {
			0x96,0x83,0x3E,0x51,0xB1,0x49,0x08,0x98, 0x32,0x05,0x59,0x0E,0xF9,0x44,0xC6,0x26,
			0x21,0x60,0xC2,0xEA,0x79,0x5D,0x6D,0xA1, 0x54,0x69,0x47,0x0C,0xDC,0xE8,0x5C,0xF1,
			0xF7,0x76,0x82,0x7F,0x07,0x99,0xA2,0x2C, 0x93,0x7C,0x30,0x63,0xF5,0x10,0x2E,0x61,
			0xD0,0xBC,0xB4,0xB6,0x06,0xAA,0xF4,0x23, 0x78,0x6E,0x3B,0xAE,0xBF,0x7B,0x4C,0xC1,
		};
		static const uint8_t sync[8] = { 0x10,0xB6,0xCA,0x11,0x22,0x96,0x12,0xF8 };
		uint8_t frame[320]; memset(frame, 0, sizeof(frame));
		int p = 0x38;
		frame[p++] = 0x79; frame[p++] = 12;
		uint8_t st[12] = { 0x34, 0x12, 'S','4','3','1','0','5','1','2', 29, 0 };
		memcpy(&frame[p], st, 12); p += 12;
		uint16_t c1 = ism_crc16_ccitt(st, 12, 0xFFFFu);
		frame[p++] = (uint8_t)(c1 & 0xFFu); frame[p++] = (uint8_t)(c1 >> 8);
		frame[p++] = 0x7B; frame[p++] = 19;
		uint8_t gp[19]; memset(gp, 0, sizeof(gp));
		int32_t x = 410128500, y = 201020000, z = 444320000;
		memcpy(&gp[0], &x, 4); memcpy(&gp[4], &y, 4); memcpy(&gp[8], &z, 4);
		gp[18] = 9;
		memcpy(&frame[p], gp, 19); p += 19;
		uint16_t c2 = ism_crc16_ccitt(gp, 19, 0xFFFFu);
		frame[p++] = (uint8_t)(c2 & 0xFFu); frame[p++] = (uint8_t)(c2 >> 8);
		for (int i = 0; i < 320; i++) frame[i] ^= mask[i & 63];
		memcpy(frame, sync, 8);

		uint8_t bits[320 * 8 + 200]; int nb = 0;
		for (int i = 0; i < 120; i++) bits[nb++] = (uint8_t)(i & 1);
		for (int i = 0; i < 320; i++) for (int b = 0; b < 8; b++) bits[nb++] = (frame[i] >> b) & 1u;
		for (int i = 0; i < 40; i++) bits[nb++] = (uint8_t)(i & 1);
		int up = 20, n96 = nb * up;
		for (int i = 0; i < n96; i++) a[i] = bits[i / up] ? 4000.0f : -4000.0f;
		for (int pass = 0; pass < 3; pass++) {
			float acc = 0;
			for (int i = 0; i < n96; i++) { acc += a[i]; if (i >= up) acc -= a[i - up]; c[i] = acc / up; }
			memcpy(a, c, sizeof(float) * (size_t)n96);
		}
		sonde_enter(SONDE_RS41, 403000000u);
		sonde_set_type(SONDE_RS41);
		feed_sonde_96k(a, n96, 1.0003); // +300 ppm clock offset
		assert(sonde_st.frames_ok >= 1);
		assert(strcmp(sonde_st.cur.id, "S4310512") == 0);
		assert(sonde_st.cur.fix_ok == 1);
		int32_t saved_lat = sonde_st.cur.lat_e5;

		// Feed partial frame (corrupt 0x7B CRC) and verify GPS fix persists
		frame[p - 1] ^= 0xFFu;
		nb = 0;
		for (int i = 0; i < 120; i++) bits[nb++] = (uint8_t)(i & 1);
		for (int i = 0; i < 320; i++) for (int b = 0; b < 8; b++) bits[nb++] = (frame[i] >> b) & 1u;
		for (int i = 0; i < 40; i++) bits[nb++] = (uint8_t)(i & 1);
		for (int i = 0; i < n96; i++) a[i] = bits[i / up] ? 4000.0f : -4000.0f;
		for (int pass = 0; pass < 3; pass++) {
			float acc = 0;
			for (int i = 0; i < n96; i++) { acc += a[i]; if (i >= up) acc -= a[i - up]; c[i] = acc / up; }
			memcpy(a, c, sizeof(float) * (size_t)n96);
		}
		feed_sonde_96k(a, n96, 1.0);
		assert(sonde_st.frames_ok >= 2);
		assert(sonde_st.cur.fix_ok == 1);
		assert(sonde_st.cur.lat_e5 == saved_lat);
	}

	// 2. M10 @ 403.000 MHz via 8 kHz PCM
	{
		uint8_t f[101]; memset(f, 0, sizeof(f));
		f[0] = 0x64u; f[1] = 0x9Fu; f[2] = 0x20u;
		f[14] = 0x20; f[18] = 0x10;
		int32_t alt_mm = 12345000;
		f[22] = (uint8_t)(alt_mm >> 24); f[23] = (uint8_t)(alt_mm >> 16);
		f[24] = (uint8_t)(alt_mm >> 8);  f[25] = (uint8_t)alt_mm;
		f[28] = 0x01; f[29] = 0x2C; f[30] = 10;
		f[95] = 0x01; f[96] = 0xE2; f[97] = 0x40;
		uint16_t cs = test_m10_crc(f + 1, 98);
		f[99] = (uint8_t)(cs >> 8); f[100] = (uint8_t)(cs & 0xFFu);

		int n96 = 0;
		for (int i = 0; i < 64; i++) {
			for (int k = 0; k < 10; k++) a[n96++] = (i & 1) ? 4000.0f : -4000.0f;
			for (int k = 0; k < 10; k++) a[n96++] = (i & 1) ? -4000.0f : 4000.0f;
		}
		for (int i = 0; i < 101; i++) for (int b = 7; b >= 0; b--) {
			int bit = (f[i] >> b) & 1;
			for (int k = 0; k < 10; k++) a[n96++] = bit ? 4000.0f : -4000.0f;
			for (int k = 0; k < 10; k++) a[n96++] = bit ? -4000.0f : 4000.0f;
		}
		for (int k = 0; k < 400; k++) a[n96++] = 0.0f;
		for (int pass = 0; pass < 2; pass++) {
			float acc = 0;
			for (int i = 0; i < n96; i++) { acc += a[i]; if (i >= 8) acc -= a[i - 8]; c[i] = acc / 8.0f; }
			memcpy(a, c, sizeof(float) * (size_t)n96);
		}
		sonde_set_type(SONDE_M10);
		{
			// 9600 chips/s Manchester has 4800 Hz fundamental (> 4 kHz Nyquist of 8 kHz),
			// so exercise sonde_modem_push directly at 24 kHz (i += 4 from 96 kHz).
			sonde_ws_t *ws = sonde_ws();
			int cnt = 0;
			for (int i = 0; i < n96; i += 4) {
				ws->ring[ws->wr & (SONDE_RING_N - 1u)] = (int16_t)a[i];
				ws->wr++;
				sonde_modem_push(ws);
				if (++cnt >= 240) { cnt = 0; sonde_tick(10); }
			}
			sonde_tick(100);
		}
		assert(sonde_st.frames_ok >= 1);
		assert(strcmp(sonde_st.cur.id, "M10-123456") == 0);
		assert(sonde_st.cur.alt_m == 12345);
	}

	// 3. DFM17 @ 403.000 MHz via 8 kHz PCM
	{
		uint8_t fr[2][33];
		uint8_t conf[7] = { 0x0, 0x1, 0x2, 0x3, 0x4, 0x5, 0xD };
		uint8_t d_lat[13] = { 0x1,0xA,0x7,0xA,0xF,0xD,0xE,0x0, 0x0,0x5,0xD,0xC, 0x2 };
		uint8_t d_lon[13] = { 0x0,0xF,0x8,0xE,0xE,0xC,0xE,0x8, 0x0,0x0,0x0,0x0, 0x3 };
		uint8_t d_alt[13] = { 0x0,0x0,0x0,0xE,0xF,0x4,0x2,0x0, 0x0,0x1,0xC,0x2, 0x4 };
		dfm_interleave(conf, 7, &fr[0][0], -1); dfm_interleave(d_lat, 13, &fr[0][7], -1); dfm_interleave(d_alt, 13, &fr[0][20], -1);
		dfm_interleave(conf, 7, &fr[1][0], -1); dfm_interleave(d_lon, 13, &fr[1][7], -1); dfm_interleave(d_alt, 13, &fr[1][20], -1);
		int n96 = 0; double pos = 0.0;
		for (int fi = 0; fi < 2; fi++) {
			uint8_t pkt[35]; pkt[0] = 0x45u; pkt[1] = 0xCFu; memcpy(&pkt[2], fr[fi], 33);
			for (int i = 0; i < 32; i++) {
				int bit = i & 1;
				for (int h = 0; h < 2; h++) {
					pos += 19.2; int cnt = (int)pos; pos -= cnt;
					float v = (bit ^ h) ? 4000.0f : -4000.0f;
					for (int k = 0; k < cnt; k++) a[n96++] = v;
				}
			}
			for (int i = 0; i < 35; i++) for (int b = 7; b >= 0; b--) {
				int bit = (pkt[i] >> b) & 1;
				for (int h = 0; h < 2; h++) {
					pos += 19.2; int cnt = (int)pos; pos -= cnt;
					float v = (bit ^ h) ? 4000.0f : -4000.0f;
					for (int k = 0; k < cnt; k++) a[n96++] = v;
				}
			}
		}
		for (int k = 0; k < 400; k++) a[n96++] = 0.0f;
		for (int pass = 0; pass < 2; pass++) {
			float acc = 0;
			for (int i = 0; i < n96; i++) { acc += a[i]; if (i >= 12) acc -= a[i - 12]; c[i] = acc / 12.0f; }
			memcpy(a, c, sizeof(float) * (size_t)n96);
		}
		sonde_set_type(SONDE_DFM);
		feed_sonde_96k(a, n96, 1.0);
		assert(sonde_st.frames_ok >= 2);
		assert(strcmp(sonde_st.cur.subtype, "DFM17") == 0);
		assert(sonde_st.cur.fix_ok == 1);
		assert(sonde_st.cur.frame_num >= 2);
	}

	// 4. iMet-4 @ 403.000 MHz via 8 kHz Bell 202 AFSK (GPS + PTU persistence)
	{
		uint8_t gps_p[19]; memset(gps_p, 0, sizeof(gps_p));
		gps_p[0] = 0x01; gps_p[1] = 0x02;
		float fla = 44.42680f, flo = 26.10250f;
		memcpy(&gps_p[2], &fla, 4); memcpy(&gps_p[6], &flo, 4);
		uint16_t alt_u = 5500 + 5000; memcpy(&gps_p[10], &alt_u, 2);
		gps_p[12] = 9;
		uint16_t cg = ism_crc16_ccitt(gps_p, 17, 0xFFFFu);
		gps_p[17] = (uint8_t)(cg >> 8); gps_p[18] = (uint8_t)(cg & 0xFFu);

		uint8_t ptu_p[17]; memset(ptu_p, 0, sizeof(ptu_p));
		ptu_p[0] = 0x01; ptu_p[1] = 0x01; ptu_p[2] = 10; ptu_p[3] = 0;
		ptu_p[4] = 0x50; ptu_p[5] = 0xC3; ptu_p[6] = 0x00;
		int16_t tc = -1520; memcpy(&ptu_p[7], &tc, 2);
		uint16_t rh = 4500; memcpy(&ptu_p[9], &rh, 2);
		uint16_t cp = ism_crc16_ccitt(ptu_p, 15, 0xFFFFu);
		ptu_p[15] = (uint8_t)(cp >> 8); ptu_p[16] = (uint8_t)(cp & 0xFFu);

		uint8_t stream[36]; memcpy(stream, gps_p, 19); memcpy(stream + 19, ptu_p, 17);
		sonde_set_type(SONDE_IMET4);
		double ph = 0.0, spb = 8000.0 / 1200.0, acc = 0.0;
		int16_t blk[80]; int nblk = 0;
		for (int i = 0; i < 160; i++) {
			ph += 2.0 * M_PI_D * 1200.0 / 8000.0;
			blk[nblk++] = (int16_t)(8000.0 * sin(ph));
			if (nblk == 80) { sonde_rx_samples(blk, nblk); nblk = 0; sonde_tick(10); }
		}
		for (int bi = 0; bi < 36; bi++) {
			uint8_t b = stream[bi];
			for (int k = 0; k < 10; k++) {
				int bit = (k == 0) ? 0 : (k == 9) ? 1 : ((b >> (k - 1)) & 1);
				double f_hz = bit ? 1200.0 : 2200.0;
				acc += spb; int ns = (int)acc; acc -= ns;
				for (int s = 0; s < ns; s++) {
					ph += 2.0 * M_PI_D * f_hz / 8000.0;
					blk[nblk++] = (int16_t)(8000.0 * sin(ph));
					if (nblk == 80) { sonde_rx_samples(blk, nblk); nblk = 0; sonde_tick(10); }
				}
			}
		}
		if (nblk) sonde_rx_samples(blk, nblk);
		sonde_tick(100);
		assert(sonde_st.frames_ok >= 2);
		assert(sonde_st.cur.fix_ok == 1);
		assert(sonde_st.cur.alt_m == 5500);
		assert(sonde_st.cur.temp_c_x10 == -152);
		assert(sonde_st.cur.humidity == 45);
		assert(sonde_st.cur.pressure_x10 == 5000);
	}
	sonde_leave();
}

static void test_ism_history_ring(void)
{
	ism_sym_t syms[ISM_MAX_SYMS];
	ism433_enter(1); // Nexus
	ism433_clear_history();
	assert(ism_st.hist_n == 0);

	// 12 distinct Nexus IDs spaced 3000ms apart -> ring holds 10, newest at [0], oldest 2 evicted
	test_now_ms = 10000;
	for (uint8_t id = 1; id <= 12; id++) {
		uint8_t raw[5] = { id, 0x80, 0xE1, 0xF3, 0x20 };
		int n = ism433_encode_frame(ISM_DEC_NEXUS, raw, 36, 1000, syms, ISM_MAX_SYMS);
		assert(n > 0);
		test_now_ms += 3000;
		feed_ism_syms_pcm(syms, n, 2, 0);
	}
	assert(ism_st.hist_n == 10);
	assert(ism_st.hist[0].id == 12);
	assert(ism_st.hist[9].id == 3);
	assert(ism_st.hist[0].freq_hz == 433920000u);

	// Duplicate within 2000ms increments rx_count without growing hist_n
	uint8_t raw12[5] = { 12, 0x80, 0xE1, 0xF3, 0x20 };
	int n12 = ism433_encode_frame(ISM_DEC_NEXUS, raw12, 36, 1000, syms, ISM_MAX_SYMS);
	test_now_ms += 500;
	feed_ism_syms_pcm(syms, n12, 2, 0);
	assert(ism_st.hist_n == 10);
	assert(ism_st.hist[0].id == 12);
	assert(ism_st.hist[0].rx_count == 2);

	ism433_clear_history();
	assert(ism_st.hist_n == 0);
	ism433_leave();
}

static void test_sonde_history_ring(void)
{
	static float a[120000], c[120000];
	static const uint8_t mask[64] = {
		0x96,0x83,0x3E,0x51,0xB1,0x49,0x08,0x98, 0x32,0x05,0x59,0x0E,0xF9,0x44,0xC6,0x26,
		0x21,0x60,0xC2,0xEA,0x79,0x5D,0x6D,0xA1, 0x54,0x69,0x47,0x0C,0xDC,0xE8,0x5C,0xF1,
		0xF7,0x76,0x82,0x7F,0x07,0x99,0xA2,0x2C, 0x93,0x7C,0x30,0x63,0xF5,0x10,0x2E,0x61,
		0xD0,0xBC,0xB4,0xB6,0x06,0xAA,0xF4,0x23, 0x78,0x6E,0x3B,0xAE,0xBF,0x7B,0x4C,0xC1,
	};
	static const uint8_t sync[8] = { 0x10,0xB6,0xCA,0x11,0x22,0x96,0x12,0xF8 };

	sonde_clear_history();
	assert(sonde_st.hist_n == 0);
	sonde_enter(SONDE_RS41, 403000000u);
	test_now_ms = 20000;

	// Inject 12 distinct RS41 sonde serials spaced 6000ms apart
	for (int s = 1; s <= 12; s++) {
		uint8_t frame[320]; memset(frame, 0, sizeof(frame));
		int p = 0x38;
		frame[p++] = 0x79; frame[p++] = 12;
		uint8_t st[12] = { (uint8_t)s, 0, 'S','4','3','1','0','5','0','0', 29, 0 };
		st[8] = (uint8_t)('0' + (s / 10));
		st[9] = (uint8_t)('0' + (s % 10));
		memcpy(&frame[p], st, 12); p += 12;
		uint16_t c1 = ism_crc16_ccitt(st, 12, 0xFFFFu);
		frame[p++] = (uint8_t)(c1 & 0xFFu); frame[p++] = (uint8_t)(c1 >> 8);
		for (int i = 0; i < 320; i++) frame[i] ^= mask[i & 63];
		memcpy(frame, sync, 8);

		uint8_t bits[320 * 8 + 200]; int nb = 0;
		for (int i = 0; i < 120; i++) bits[nb++] = (uint8_t)(i & 1);
		for (int i = 0; i < 320; i++) for (int b = 0; b < 8; b++) bits[nb++] = (frame[i] >> b) & 1u;
		for (int i = 0; i < 40; i++) bits[nb++] = (uint8_t)(i & 1);
		int up = 20, n96 = nb * up;
		for (int i = 0; i < n96; i++) a[i] = bits[i / up] ? 4000.0f : -4000.0f;
		for (int pass = 0; pass < 3; pass++) {
			float acc = 0;
			for (int i = 0; i < n96; i++) { acc += a[i]; if (i >= 18) acc -= a[i - 18]; c[i] = acc / 18.0f; }
			memcpy(a, c, sizeof(float) * (size_t)n96);
		}
		test_now_ms += 6000;
		feed_sonde_96k(a, n96, 1.0);
	}
	assert(sonde_st.hist_n == 10);
	assert(strcmp(sonde_st.hist[0].id, "S4310512") == 0);
	assert(strcmp(sonde_st.hist[9].id, "S4310503") == 0);
	assert(sonde_st.hist[0].freq_hz == 403000000u);

	// Rapid frame within 5000ms merges into hist[0] and increments rx_count
	test_now_ms += 1000;
	feed_sonde_96k(a, (320 * 8 + 160) * 20, 1.0);
	assert(sonde_st.hist_n == 10);
	assert(strcmp(sonde_st.hist[0].id, "S4310512") == 0);
	assert(sonde_st.hist[0].rx_count == 2);

	// Switching sonde type preserves history
	sonde_set_type(SONDE_M10);
	assert(sonde_st.hist_n == 10);

	sonde_clear_history();
	assert(sonde_st.hist_n == 0);
	sonde_leave();
}

static void test_audit_regressions(void)
{
	// 1. Bounded raw state formatting: 512 pulses with 10000 us pulses must not overflow out->state[16]
	ism_pulse_data_t pd;
	memset(&pd, 0, sizeof(pd));
	pd.num_pulses = 512;
	for (int i = 0; i < 512; i++) {
		pd.pulse[i] = 10000;
		pd.gap[i] = (i == 511) ? 15000 : 1000;
	}
	ism_result_t res;
	memset(&res, 0xAA, sizeof(res));
	assert(ism433_decode_raw_pulses(&pd, -75, &res) == 1);
	assert(strlen(res.state) < sizeof(res.state));

	// 2. iMet-4 float decoder must reject NaN, Inf, and out-of-range exponents without UB/overflow
	uint8_t pkt[19];
	memset(pkt, 0, sizeof(pkt));
	pkt[0] = 0x01; pkt[1] = 0x02;
	uint32_t bad_nan = 0x7FC00000u, bad_inf = 0x7F800000u;
	memcpy(&pkt[2], &bad_nan, 4);
	memcpy(&pkt[6], &bad_inf, 4);
	uint16_t c = ism_crc16_ccitt(pkt, 17, 0xFFFFu);
	pkt[17] = (uint8_t)(c >> 8); pkt[18] = (uint8_t)(c & 0xFFu);
	sonde_data_t sd;
	assert(sonde_decode_imet4_pkt(pkt, 19, -90, &sd) == 1);
	assert(sd.lat_e5 == 0 && sd.lon_e5 == 0 && sd.fix_ok == 0);

	float huge_f = 1e7f;
	memcpy(&pkt[2], &huge_f, 4);
	memcpy(&pkt[6], &huge_f, 4);
	c = ism_crc16_ccitt(pkt, 17, 0xFFFFu);
	pkt[17] = (uint8_t)(c >> 8); pkt[18] = (uint8_t)(c & 0xFFu);
	assert(sonde_decode_imet4_pkt(pkt, 19, -90, &sd) == 1);
	assert(sd.lat_e5 == 0 && sd.lon_e5 == 0 && sd.fix_ok == 0);

	// 3. Mutual exclusion between ISM433 and RSonde
	ism433_enter(0);
	assert(ism_st.active == 1 && dvmem_owner == DV_ISM433);
	sonde_enter(SONDE_RS41, 403000000u);
	assert(sonde_st.active == 1 && ism_st.active == 0 && dvmem_owner == DV_SONDE);
	ism433_enter(0);
	assert(ism_st.active == 1 && sonde_st.active == 0 && dvmem_owner == DV_ISM433);
	ism433_leave();
	assert(ism_st.active == 0 && dvmem_owner == DV_NONE);
}

int main(void)
{
	test_channel_table_bw();
	test_433_roundtrips();
	test_sonde_profiles_audit();
	test_sonde_rs41();
	test_sonde_m10();
	test_sonde_dfm_and_all();
	test_ism433_pcm_e2e();
	test_sonde_pcm_e2e();
	test_ism_history_ring();
	test_sonde_history_ring();
	test_audit_regressions();
	printf("ism433_test: all 433 ISM & 13-profile 400-406 MHz Radiosonde unit + 8kHz PCM E2E tests passed!\n");
	return 0;
}
