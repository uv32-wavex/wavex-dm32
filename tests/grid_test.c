// SPDX-License-Identifier: GPL-3.0-or-later
// UTM / MGRS: known points, zone exceptions, poles, and a round trip within 2 m.
#include <stdio.h>
#include <string.h>
#include "../src/grid.h"

static int checks, fails;
#define CHECK(c, what) do { checks++; if (!(c)) { fails++; printf("FAIL %s\n", what); } } while (0)
#define NEAR(v, want, tol, what) do { checks++; int32_t _d = (v) - (want); if (_d < 0) _d = -_d; if (_d > (tol)) { fails++; printf("FAIL %s: %d, want %d\n", what, (int)(v), (int)(want)); } } while (0)

static void one(const char *name, int32_t lat, int32_t lon, int zone, char hemi, int32_t east, int32_t north, const char *mgrs)
{
	grid_utm_t u;
	char m[24];
	CHECK(grid_to_utm(lat, lon, &u), name);
	CHECK(u.zone == zone && u.hemi == hemi, name);
	NEAR(u.east_m, east, 2, name);
	NEAR(u.north_m, north, 2, name);
	CHECK(grid_to_mgrs(lat, lon, m, sizeof m) && !strcmp(m, mgrs), name);
	int32_t la, lo;
	CHECK(grid_from_utm(&u, &la, &lo), name);
	NEAR(la, lat, 3, name);
	NEAR(lo, lon, 3, name);
	CHECK(grid_from_mgrs(m, &la, &lo), name);
	NEAR(la, lat, 3, name);
	NEAR(lo, lon, 4, name);
}

int main(void)
{
	one("Rome", 4189000, 1249000, 33, 'N', 291762, 4640609, "33T TG 91762 40609");
	one("Equator", 0, 0, 31, 'N', 166021, 0, "31N AA 66021 00000");
	one("Greenwich", 5147780, 0, 31, 'N', 291681, 5707228, "31U BT 91681 07228");
	one("NYC", 4071280, -7400600, 18, 'N', 583959, 4507350, "18T WL 83959 07350");
	one("Sydney", -3386880, 15120930, 56, 'S', 334368, 6250948, "56H LH 34368 50948");
	one("Norway", 6000000, 500000, 32, 'N', 276979, 6658157, "32V KM 76979 58157");
	one("Svalbard", 7800000, 1500000, 33, 'N', 500000, 8658369, "33X WG 00000 58369");
	one("Zone border", 4500000, 1200000, 33, 'N', 263553, 4987329, "33T TK 63553 87329");
	one("South", -3392490, 1842410, 34, 'S', 261881, 6243182, "34H BH 61881 43182");
	one("Near north", 8390000, 1000000, 33, 'N', 440754, 9319502, "33X VP 40754 19502");
	one("Near south", -7990000, 0, 31, 'S', 441292, 1128062, "31C DM 41292 28062");

	grid_utm_t u;
	CHECK(!grid_utm_ok(8500000) && !grid_to_utm(8500000, 0, &u), "north pole stays out of UTM");
	CHECK(!grid_utm_ok(-8100000) && !grid_to_utm(-8100000, 0, &u), "south pole stays out of UTM");
	CHECK(grid_to_utm(7800000, 800000, &u) && u.zone == 31, "Svalbard 8E is zone 31");

	int32_t la, lo;
	CHECK(grid_from_digits("9176240609", 4189000, 1249000, &la, &lo), "digits near Rome");
	NEAR(la, 4189000, 20, "digits lat");
	NEAR(lo, 1249000, 20, "digits lon");

	printf("%d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
