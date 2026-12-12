#!/usr/bin/env python3
# Copyright (C) 2026 Manuel - EA7JRS. SPDX-License-Identifier: GPL-3.0-or-later
# The world's coastline for the APRS map (src/coast_tab.h), from Natural Earth's 1:50m coastline (public domain,
# naturalearthdata.com; ne_50m_coastline.geojson of github.com/nvkelso/natural-earth-vector), simplified
# (Douglas-Peucker, TOL degrees) and stored as 0.01 degree steps: each line its start and bounding box, then a signed
# byte pair (latitude, longitude) per step; a longer step is cut in pieces.
# Islands under MIN degrees across are left out.
# Usage: gen_coast.py ne_50m_coastline.geojson > src/coast_tab.h
import json, sys
TOL = 0.04
MIN = 0.2			# islands smaller than this (degrees across) are left out
def dp(pts, tol):
    if len(pts) < 3: return pts
    keep = [False] * len(pts); keep[0] = keep[-1] = True
    st = [(0, len(pts) - 1)]
    while st:
        a, b = st.pop()
        (x1, y1), (x2, y2) = pts[a], pts[b]; dx, dy = x2 - x1, y2 - y1; L = (dx * dx + dy * dy) ** 0.5
        best, bi = -1, -1
        for i in range(a + 1, b):
            x, y = pts[i]
            d = abs(dy * x - dx * y + x2 * y1 - y2 * x1) / L if L else ((x - x1) ** 2 + (y - y1) ** 2) ** 0.5
            if d > best: best, bi = d, i
        if best > tol: keep[bi] = True; st += [(a, bi), (bi, b)]
    return [p for p, k in zip(pts, keep) if k]
d = json.load(open(sys.argv[1]))
lines = []
for f in d['features']:
    g = f['geometry']; parts = [g['coordinates']] if g['type'] == 'LineString' else g['coordinates']
    for c in parts:
        s = dp([(p[0], p[1]) for p in c], TOL)
        q = []
        for lon, lat in s:
            v = (round(lat * 100), round(lon * 100))
            if not q or v != q[-1]: q.append(v)
        if len(q) >= 2 and max(max(p[0] for p in q) - min(p[0] for p in q), max(p[1] for p in q) - min(p[1] for p in q)) >= MIN * 100: lines.append(q)
heads, data = [], []
for q in lines:
    off = len(data) // 2
    la0, lo0 = q[0]; n = 0; pla, plo = la0, lo0
    for la, lo in q[1:]:
        while (la, lo) != (pla, plo):
            sla = max(-127, min(127, la - pla)); slo = max(-127, min(127, lo - plo))
            data += [sla, slo]; pla += sla; plo += slo; n += 1
    las = [p[0] for p in q]; los = [p[1] for p in q]
    heads.append((la0, lo0, min(las), max(las), min(los), max(los), n, off))
print('// SPDX-License-Identifier: GPL-3.0-or-later')
print('// Made by tools/gen_coast.py from Natural Earth 1:50m coastline (public domain), simplified to %.3f degrees,' % TOL)
print('// islands under %.2f degrees left out.' % MIN)
print('// %d lines, %d steps of 0.01 degree.' % (len(heads), len(data) // 2))
print('#pragma once\n#include <stdint.h>')
print('typedef struct { int16_t la0, lo0, la_min, la_max, lo_min, lo_max; uint16_t n; uint32_t off; } coast_line_t;')
print('#define NCOAST %d' % len(heads))
print('static const coast_line_t coast_lines[NCOAST] = {')
for h in heads: print('\t{ %d, %d, %d, %d, %d, %d, %d, %d },' % h)
print('};')
print('static const int8_t coast_steps[%d] = {' % len(data))
for i in range(0, len(data), 32): print('\t' + ', '.join(str(v) for v in data[i:i + 32]) + ',')
print('};')
