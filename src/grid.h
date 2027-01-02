// SPDX-License-Identifier: GPL-3.0-or-later
// WGS84 latitude / longitude (1e-5 degree) to UTM and MGRS, and back. Polar latitudes stay in Lat/Lon.
#pragma once
#include <stdint.h>

typedef struct {
	int zone;		// 1..60
	char hemi;		// 'N' or 'S'
	int32_t east_m;
	int32_t north_m;
} grid_utm_t;

int grid_utm_ok(int32_t lat_e5);	// 0 beyond 84 N or 80 S
int grid_to_utm(int32_t lat_e5, int32_t lon_e5, grid_utm_t *out);
int grid_from_utm(const grid_utm_t *in, int32_t *lat_e5, int32_t *lon_e5);
int grid_to_mgrs(int32_t lat_e5, int32_t lon_e5, char *out, int n);	// "33T TG 91762 40609"
int grid_from_mgrs(const char *s, int32_t *lat_e5, int32_t *lon_e5);
// 8 or 10 digits read on the air: the 100 km square nearest to the reference position
int grid_from_digits(const char *digits, int32_t near_lat, int32_t near_lon, int32_t *lat_e5, int32_t *lon_e5);
char *grid_put_utm(char *p, const grid_utm_t *u);			// "33N 291763 4640610"
