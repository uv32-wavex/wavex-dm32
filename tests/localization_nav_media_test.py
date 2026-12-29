#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Bilingual navigation, weather, clock, Morse, image and game UI regressions."""
import os
import re
import subprocess
import tempfile
from pathlib import Path

CASES = []
def cases(name, prefix, suffixes):
    for suffix in suffixes:
        CASES.append((name + " " + suffix, prefix + " " + suffix))

cases("GPS", "open:217", ["", "gps", "gps2d", "gps gpsmove", "gps gpslost:60", "gps p1", "gps ok", "gps ok ok", "gps #", "*"])
cases("GPS enabled", "open:217 *", ["", "gps", "gps2d", "gps gpsmove p1", "gps gpslost:120", "gps gpslost:7200", "gps gpsmove p1 0", "gps gpsmove p1 #"])
cases("Waypoints", "open:232", ["", "ok", "down ok", "down ok 4 7 * 5 ok 1 9 * 0 ok", "gps ok", "gps ok ok", "gps ok ok #", "gps ok ok 0", "gps ok ok *", "gps ok * *"])
cases("Track", "open:240", ["", "gps", "gps ok", "gps *", "gps * *"])
cases("Satellite", "open:208", ["", "ok", "gps", "gps t:2000", "gps t:2000 ok", "gps t:2000 ok down", "gps t:2000 ok down down"])
cases("Satellite pass", "gpsat:45.00,-10.00 utc:261214180500 t:2000 open:208 t:2000 down down ok t:500", ["", "down", "down down", "ok", "ok *", "ok #", "0"])
cases("Weather", "open:209", ["", "p2", "p2 p2", "p1", "p1 0 3 6 0 4 7", "p1 #"])
cases("Clock", "open:214", ["", "gps", "gps up", "up", "down", "down 1 2 3 4", "down 2 9 9 9 ok", "down 1 2 3 4 ok", "gps #", "gps # #", "# 1 ok t:1000", "# 0 0 1 ok t:61000", "ok t:5000", "*"])
for month in range(1, 13):
    cases("Clock month", f"utc:26{month:02}15120000 open:214", ["", "up"])
cases("Morse", "open:225", ["", "*", "* *", "2 2 3 p1", "down", "down #", "down ok", "down ok ok", "down ok ok ok", "down ok ok ok #", "down ok down ok", "down down down ok", "down down down down down ok"])
cases("SSTV", "open:243", ["", "1 4 5 * 8 ok", "9 9 9 ok", "#", "# down", "# *", "# * *", "# ok", "# down ok"])
for mode in range(6):
    cases("SSTV mode", "open:243 # " + "down " * mode, [""])
cases("SSDV", "open:246", ["", "p1", "p2", "*", "0"])
cases("Games", "open:222", ["", "1", "2", "3", "4", "1 t:20000", "3 t:20000", "4 t:20000"])
# All supported SAME event types, plus an unrecognized event and all origins.
codes = re.findall(r'\{ "([A-Z]{3})", \d, "[^"]+" \}', Path("src/same.c").read_text())
assert len(codes) == 64
for code in codes + ["ZZW"]:
    header = f"same:ZCZC-WXR-{code}-036047+0030-3401405-KWO35___-"
    cases("SAME " + code, "open:209 " + header, ["", "back open:209 p2", "back open:209 p2 ok"])
for org in ["CIV", "EAS", "PEP", "ZZZ"]:
    cases("SAME origin " + org, f"open:209 same:ZCZC-{org}-TOR-036047-036048-036049-036050+0030-3401405-KWO35___-", ["", "back open:209 p2 ok"])

SIM = os.environ.get("SIM", "build/sim")
BASE = os.environ.get("BASE_SIM")
DUMP = "v0,v1,v16,v17,v18,x41,x42,x43,x44,x45,x134,x135,x150,x178,x179,x180,x181,x182,x183,x184,x185,x186,x187"
def run(sim, cmd, lang, root):
    image = root / "screen.rgb565"
    env = dict(os.environ, SIM_FLASH="/nonexistent", SIM_CODEC="1",
               SIM_POKE=f"v0=0,v1=4,x254=3,x150={lang << 5}", SIM_DUMP=DUMP)
    ret = subprocess.run([sim, cmd + " rfhz hz", str(image)], env=env,
                         capture_output=True, text=True, check=True)
    pixels = image.read_bytes()
    assert len(pixels) == 240*320*2
    m = re.search(r"^x150=(\d+)$", ret.stdout, re.M)
    assert m and int(m[1]) >> 5 == lang, ret.stdout
    state = ret.stdout[:m.start()] + f"x150={int(m[1]) & 31}" + ret.stdout[m.end():]
    return state, pixels, ret.stderr

# Ignore only fit warnings already present in English (not new Hungarian overflows).
def fits(s):
    return {l for l in s.splitlines() if l.startswith("FIT ")}

if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as work:
        root = Path(work)
        n = 0
        for name, cmd in CASES:
            en = run(SIM, cmd, 0, root)
            hu = run(SIM, cmd, 1, root)
            errors = []
            if en[0] != hu[0]: errors.append(("state", en[0], hu[0]))
            if en[1] == hu[1] and name != "Games 4": errors.append(("same image",))  # Pac-Man: proper name and numeric score only
            if BASE:
                old = run(BASE, cmd, 0, root)
                if old[:2] != en[:2]: errors.append(("English regression",))
            if fits(hu[2]) - fits(en[2]): errors.append(("fit", sorted(fits(hu[2])-fits(en[2]))))
            if errors: print("FAIL", name, repr(errors), flush=True); n += 1
        print(f"{len(CASES)} bilingual cases, {n} failures")
        assert not n
