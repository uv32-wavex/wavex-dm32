// SPDX-License-Identifier: GPL-3.0-or-later
#include "grid.h"
#include "fmath.h"

#define GRID_A 6378137.0
#define GRID_F (1.0 / 298.257223563)
#define GRID_K0 0.9996

static double grid_e2(void) { return GRID_F * (2.0 - GRID_F); }
static double grid_ep2(void) { double e2 = grid_e2(); return e2 / (1.0 - e2); }
static double grid_tan(double x) { double c = m_cos(x); return c == 0 ? 0 : m_sin(x) / c; }
static double grid_rad(int32_t e5) { return (e5 / 1e5) * M_PI_D / 180.0; }
static int32_t grid_e5(double rad) { double d = rad * 180.0 / M_PI_D * 1e5; return (int32_t)(d < 0 ? d - 0.5 : d + 0.5); }
static int32_t grid_m(double m) { return (int32_t)m; }	// MGRS digits truncate toward the south-west

int grid_utm_ok(int32_t lat_e5) { return lat_e5 <= 8400000 && lat_e5 >= -8000000; }

static int grid_zone_of(int32_t lat_e5, int32_t lon_e5)
{
	double lat = lat_e5 / 1e5, lon = lon_e5 / 1e5;
	int z = (int)((lon + 180.0) / 6.0) + 1;
	if (z < 1) z = 1;
	if (z > 60) z = 60;
	if (lat >= 56.0 && lat < 64.0 && lon >= 3.0 && lon < 12.0) z = 32;	// Norway
	if (lat >= 72.0 && lat < 84.0) {					// Svalbard
		if (lon >= 0.0 && lon < 9.0) z = 31;
		else if (lon >= 9.0 && lon < 21.0) z = 33;
		else if (lon >= 21.0 && lon < 33.0) z = 35;
		else if (lon >= 33.0 && lon < 42.0) z = 37;
	}
	return z;
}

static double grid_meridian(double lat)
{
	double e2 = grid_e2();
	return GRID_A * ((1 - e2 / 4 - 3 * e2 * e2 / 64 - 5 * e2 * e2 * e2 / 256) * lat
		- (3 * e2 / 8 + 3 * e2 * e2 / 32 + 45 * e2 * e2 * e2 / 1024) * m_sin(2 * lat)
		+ (15 * e2 * e2 / 256 + 45 * e2 * e2 * e2 / 1024) * m_sin(4 * lat)
		- (35 * e2 * e2 * e2 / 3072) * m_sin(6 * lat));
}

int grid_to_utm(int32_t lat_e5, int32_t lon_e5, grid_utm_t *out)
{
	if (!out || !grid_utm_ok(lat_e5)) return 0;
	int z = grid_zone_of(lat_e5, lon_e5);
	double lat = grid_rad(lat_e5), lon = grid_rad(lon_e5);
	double lon0 = ((z - 1) * 6 - 180 + 3) * M_PI_D / 180.0;
	double e2 = grid_e2(), ep2 = grid_ep2();
	double sl = m_sin(lat), cl = m_cos(lat);
	double N = GRID_A / m_sqrt(1 - e2 * sl * sl);
	double T = grid_tan(lat); T *= T;
	double C = ep2 * cl * cl;
	double A = (lon - lon0) * cl;
	double M = grid_meridian(lat);
	double east = GRID_K0 * N * (A + (1 - T + C) * A * A * A / 6
		+ (5 - 18 * T + T * T + 72 * C - 58 * ep2) * A * A * A * A * A / 120) + 500000.0;
	double north = GRID_K0 * (M + N * grid_tan(lat) * (A * A / 2
		+ (5 - T + 9 * C + 4 * C * C) * A * A * A * A / 24
		+ (61 - 58 * T + T * T + 600 * C - 330 * ep2) * A * A * A * A * A * A / 720));
	if (lat_e5 < 0) north += 10000000.0;
	out->zone = z;
	out->hemi = lat_e5 < 0 ? 'S' : 'N';
	out->east_m = grid_m(east);
	out->north_m = grid_m(north);
	return 1;
}

int grid_from_utm(const grid_utm_t *in, int32_t *lat_e5, int32_t *lon_e5)
{
	if (!in || in->zone < 1 || in->zone > 60 || !lat_e5 || !lon_e5) return 0;
	double e2 = grid_e2(), ep2 = grid_ep2();
	double x = in->east_m + 0.5 - 500000.0;	// the middle of that metre: grid_to_utm cuts to the metre below, so it reads back as it was typed
	double y = in->north_m + 0.5;
	if (in->hemi == 'S') y -= 10000000.0;
	double M = y / GRID_K0;
	double mu = M / (GRID_A * (1 - e2 / 4 - 3 * e2 * e2 / 64 - 5 * e2 * e2 * e2 / 256));
	double e1 = (1 - m_sqrt(1 - e2)) / (1 + m_sqrt(1 - e2));
	double fp = mu + (3 * e1 / 2 - 27 * e1 * e1 * e1 / 32) * m_sin(2 * mu)
		+ (21 * e1 * e1 / 16 - 55 * e1 * e1 * e1 * e1 / 32) * m_sin(4 * mu)
		+ (151 * e1 * e1 * e1 / 96) * m_sin(6 * mu)
		+ (1097 * e1 * e1 * e1 * e1 / 512) * m_sin(8 * mu);
	double sf = m_sin(fp), cf = m_cos(fp), tf = grid_tan(fp);
	double C1 = ep2 * cf * cf;
	double T1 = tf * tf;
	double N1 = GRID_A / m_sqrt(1 - e2 * sf * sf);
	double R1 = GRID_A * (1 - e2) / (1 - e2 * sf * sf) / m_sqrt(1 - e2 * sf * sf);
	double D = x / (N1 * GRID_K0);
	double lat = fp - (N1 * tf / R1) * (D * D / 2
		- (5 + 3 * T1 + 10 * C1 - 4 * C1 * C1 - 9 * ep2) * D * D * D * D / 24
		+ (61 + 90 * T1 + 298 * C1 + 45 * T1 * T1 - 252 * ep2 - 3 * C1 * C1) * D * D * D * D * D * D / 720);
	double lon0 = ((in->zone - 1) * 6 - 180 + 3) * M_PI_D / 180.0;
	double lon = lon0 + (D - (1 + 2 * T1 + C1) * D * D * D / 6
		+ (5 - 2 * C1 + 28 * T1 - 3 * C1 * C1 + 8 * ep2 + 24 * T1 * T1) * D * D * D * D * D / 120) / cf;
	*lat_e5 = grid_e5(lat);
	*lon_e5 = grid_e5(lon);
	return grid_utm_ok(*lat_e5);
}

static const char grid_bands[] = "CDEFGHJKLMNPQRSTUVWX";
static const char grid_cols[3][9] = { "ABCDEFGH", "JKLMNPQR", "STUVWXYZ" };
static const char grid_rows_odd[] = "ABCDEFGHJKLMNPQRSTUV";
static const char grid_rows_even[] = "FGHJKLMNPQRSTUVABCDE";

static char grid_band(int32_t lat_e5)
{
	if (lat_e5 >= 7200000) return 'X';
	int i = (int)((lat_e5 + 8000000) / 800000);
	if (i < 0) i = 0;
	if (i > 19) i = 19;
	return grid_bands[i];
}

static int grid_index(const char *s, char c)
{
	for (int i = 0; s[i]; i++) if (s[i] == c) return i;
	return -1;
}

char *grid_put_utm(char *p, const grid_utm_t *u)
{
	if (u->zone >= 10) { *p++ = (char)('0' + u->zone / 10); }
	*p++ = (char)('0' + u->zone % 10);
	*p++ = u->hemi;
	*p++ = ' ';
	{
		uint32_t e = (uint32_t)u->east_m, n = (uint32_t)u->north_m;
		char tmp[8];
		for (int i = 5; i >= 0; i--) { tmp[i] = (char)('0' + e % 10); e /= 10; }
		for (int i = 0; i < 6; i++) *p++ = tmp[i];
		*p++ = ' ';
		int nd = n >= 1000000 ? 7 : 6;
		for (int i = nd - 1; i >= 0; i--) { tmp[i] = (char)('0' + n % 10); n /= 10; }
		for (int i = 0; i < nd; i++) *p++ = tmp[i];
	}
	*p = 0;
	return p;
}

int grid_to_mgrs(int32_t lat_e5, int32_t lon_e5, char *out, int n)
{
	grid_utm_t u;
	if (!out || n < 20 || !grid_to_utm(lat_e5, lon_e5, &u)) return 0;
	int set = (u.zone - 1) % 3;
	int ci = u.east_m / 100000 - 1;
	if (ci < 0) ci = 0;
	if (ci > 7) ci = 7;
	int ri = (u.north_m % 2000000) / 100000;
	if (ri < 0) ri = 0;
	if (ri > 19) ri = 19;
	char *p = out;
	if (u.zone >= 10) *p++ = (char)('0' + u.zone / 10);
	*p++ = (char)('0' + u.zone % 10);
	*p++ = grid_band(lat_e5);
	*p++ = ' ';
	*p++ = grid_cols[set][ci];
	*p++ = (u.zone & 1) ? grid_rows_odd[ri] : grid_rows_even[ri];
	*p++ = ' ';
	uint32_t e = (uint32_t)(u.east_m % 100000), nn = (uint32_t)(u.north_m % 100000);
	char tmp[5];
	for (int i = 4; i >= 0; i--) { tmp[i] = (char)('0' + e % 10); e /= 10; }
	for (int i = 0; i < 5; i++) *p++ = tmp[i];
	*p++ = ' ';
	for (int i = 4; i >= 0; i--) { tmp[i] = (char)('0' + nn % 10); nn /= 10; }
	for (int i = 0; i < 5; i++) *p++ = tmp[i];
	*p = 0;
	return 1;
}

static const char *grid_skip(const char *s)
{
	while (*s == ' ') s++;
	return s;
}

int grid_from_mgrs(const char *s, int32_t *lat_e5, int32_t *lon_e5)
{
	if (!s || !lat_e5 || !lon_e5) return 0;
	s = grid_skip(s);
	int z = 0, nd = 0;
	while (*s >= '0' && *s <= '9' && nd < 2) { z = z * 10 + (*s - '0'); s++; nd++; }
	if (nd < 1 || z < 1 || z > 60) return 0;
	s = grid_skip(s);
	char band = *s++;
	if (band >= 'a' && band <= 'z') band = (char)(band - 32);
	int bi = grid_index(grid_bands, band);
	if (bi < 0) return 0;
	s = grid_skip(s);
	char c1 = *s++, c2 = *s++;
	if (c1 >= 'a' && c1 <= 'z') c1 = (char)(c1 - 32);
	if (c2 >= 'a' && c2 <= 'z') c2 = (char)(c2 - 32);
	int set = (z - 1) % 3;
	int ci = grid_index(grid_cols[set], c1);
	int ri = grid_index((z & 1) ? grid_rows_odd : grid_rows_even, c2);
	if (ci < 0 || ri < 0) return 0;
	s = grid_skip(s);
	char dig[12];
	int n = 0;
	while (*s && n < 10) {
		if (*s >= '0' && *s <= '9') dig[n++] = *s;
		else if (*s != ' ') return 0;
		s++;
	}
	if (n != 2 && n != 4 && n != 6 && n != 8 && n != 10) return 0;
	int half = n / 2, scale = 1;
	for (int i = half; i < 5; i++) scale *= 10;
	int32_t ev = 0, nv = 0;
	for (int i = 0; i < half; i++) { ev = ev * 10 + (dig[i] - '0'); nv = nv * 10 + (dig[half + i] - '0'); }
	ev *= scale; nv *= scale;
	grid_utm_t u;
	u.zone = z;
	u.hemi = band >= 'N' ? 'N' : 'S';
	u.east_m = (ci + 1) * 100000 + ev;
	int32_t base = ri * 100000 + nv;
	for (int k = 0; k < 6; k++) {
		u.north_m = base + k * 2000000;
		if (u.hemi == 'S' && u.north_m < 1000000) continue;
		int32_t la, lo;
		if (!grid_from_utm(&u, &la, &lo)) continue;
		if (grid_band(la) == band) { *lat_e5 = la; *lon_e5 = lo; return 1; }
	}
	return 0;
}

int grid_from_digits(const char *digits, int32_t near_lat, int32_t near_lon, int32_t *lat_e5, int32_t *lon_e5)
{
	grid_utm_t here;
	if (!digits || !grid_to_utm(near_lat, near_lon, &here)) return 0;
	int n = 0;
	while (digits[n]) n++;
	if (n != 8 && n != 10) return 0;
	int half = n / 2, scale = 1;
	for (int i = half; i < 5; i++) scale *= 10;
	int32_t ev = 0, nv = 0;
	for (int i = 0; i < half; i++) {
		if (digits[i] < '0' || digits[i] > '9' || digits[half + i] < '0' || digits[half + i] > '9') return 0;
		ev = ev * 10 + (digits[i] - '0');
		nv = nv * 10 + (digits[half + i] - '0');
	}
	ev *= scale; nv *= scale;
	int64_t best_d = 0, bla = 0, blo = 0;
	int found = 0;
	int e0 = here.east_m / 100000, n0 = here.north_m / 100000;
	for (int de = -1; de <= 1; de++) for (int dn = -2; dn <= 2; dn++) {
		grid_utm_t u = here;
		u.east_m = (e0 + de) * 100000 + ev;
		u.north_m = (n0 + dn) * 100000 + nv;
		if (u.east_m < 100000 || u.east_m > 900000) continue;
		int32_t la, lo;
		if (!grid_from_utm(&u, &la, &lo)) continue;
		int32_t dla = la - near_lat, dlo = lo - near_lon;
		int64_t d = (int64_t)dla * dla + (int64_t)dlo * dlo;	// enough to pick the nearest square
		if (!found || d < best_d) { found = 1; best_d = d; bla = la; blo = lo; }
	}
	if (!found) return 0;
	*lat_e5 = (int32_t)bla; *lon_e5 = (int32_t)blo;
	return 1;
}
