#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Run after make sim. Compare receiver screen states and radio behavior
in both languages. Optional BASE_SIM is the old simulator compiled with
the same test-only RDS and frequency-counter fixtures."""
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile

SIM = os.environ.get("SIM", "build/sim")
BASE = os.environ.get("BASE_SIM")
POKE = "v0=0,v1=4,x254=3"
DUMP = "x45,x136,x140,x141,x142,x143,x144,x145,x146,x147,x148,x149,x150,x156,x169,x170,x171,x172,x173,x174,x175,x176,x177,x226,v0,v1"
CASES = []
def case(name, cmd, poke="", **env):
    CASES.append((name, cmd, poke, env))

case("key test", "open:218")
case("key test pressed", "open:218 up down p1")
case("scan channel idle", "quiet open:202")
case("scan channel running", "quiet open:202 ok t:240")
case("scan carrier held", "open:202 ok t:200")
case("scan stop", "quiet open:202 ok t:240 ok")
case("scan direction", "quiet open:202 ok down t:240")
case("scan VFO", "quiet vfo:145500000 open:202")
case("scan VFO running", "quiet vfo:145500000 open:202 ok t:240")
case("scan memories", "zone:1 open:202", ",m0=145500000")
case("dual disabled", "open:213")
case("dual enabled", "open:213 ok")
case("dual other channel", "open:213 down")
case("dual VFO", "vfo:145500000 tap:* t:100 open:213")
case("dual VFO step", "vfo:145500000 tap:* t:100 open:213 up")
case("dual other zone", "open:213 p2", ",m0=145500000")
case("side swap to B", "open:-1 tap:* t:100")
case("side swap to A", "open:-1 tap:* t:100 tap:* t:100")
case("repeaters empty", "open:210")
case("repeaters no GPS", "open:210", SIM_RPT="fixture")
case("repeaters with last fix", "gpsat:47.50,19.04 gpslost:5 open:210", SIM_RPT="fixture")
case("repeaters GPS", "gpsat:47.50,19.04 open:210", SIM_RPT="fixture")
case("repeaters selected", "gpsat:47.50,19.04 open:210 down", SIM_RPT="fixture")
case("repeaters tune", "gpsat:47.50,19.04 open:210 ok", SIM_RPT="fixture")
case("scope", "open:201 t:1200")
case("scope marker", "open:201 t:1200 # #")
case("scope paused", "open:201 t:1200 0")
case("scope span", "open:201 3 3 t:1400")
case("scope center shifted", "open:201 up 5 t:1200")
case("scope signal selection", "open:201 t:1200 p2")
case("scope tune", "open:201 t:1200 # ok")
case("hunt initial", "open:221")
case("hunt coarse scan", "open:221 t:6000")
case("hunt attenuator", "open:221 0 t:500")
case("hunt fine scan", "open:221 t:30000")
case("hunt found", "open:221 t:40000")
case("hunt fox", "open:221 # t:500")
case("hunt fox attenuator", "open:221 # 0 t:500")
case("hunt fox reset peak", "open:221 # t:500 *")
case("hunt mode detection", "open:221 t:40000 ok t:6200")
case("signal graph", "open:223 t:1000")
case("signal graph auto", "open:223 ok t:1000")
case("signal graph window", "open:223 up up t:1000")
case("S-meter", "open:231 t:500")
case("S-meter antenna test", "open:231 t:500 #")
case("S-meter reset antenna", "open:231 t:500 # #")
case("tone no signal", "quiet open:224 t:400")
case("tone listening", "open:224 t:400")
case("tone CTCSS", "open:224 tone:885")
case("tone DCS", "open:224 dcs:023")
case("tone DCS flip", "open:224 #")
case("tone keep empty", "quiet open:224 ok")
case("tone keep CTCSS", "open:224 tone:885 ok")
case("tone keep DCS", "open:224 dcs:023 ok")
case("VOR no position", "open:238")
case("VOR tuned without position", "vfo:113200000 open:238")
case("VOR nearby list", "gpsat:47.5,19.04 open:238")
case("VOR selected", "gpsat:47.5,19.04 open:238 ok")
case("VOR heard", "gpsat:47.5,19.04 open:238 ok heard:TEST")
case("VOR next", "gpsat:47.5,19.04 open:238 ok down")
case("counter waiting", "open:239")
case("counter reading", "open:239 t:900", SIM_FCOUNT_HZ="145512500")
case("counter tune", "open:239 t:900 ok", SIM_FCOUNT_HZ="145512500")
case("FM idle", "open:211")
case("FM playing", "open:211 ok t:500")
case("FM entry", "open:211 1 0")
case("FM invalid", "open:211 5 0 0")
case("FM tuned", "open:211 1 0 1 1")
case("FM preset empty", "open:211 *")
case("FM save preset", "open:211 #")
case("FM duplicate", "open:211 # #")
case("FM preset list", "open:211 # p2 # *")
case("FM preset selected", "open:211 # p2 # * down ok")
case("FM preset delete", "open:211 # p2 # * *")
case("FM presets full", "open:211 #" + " p2 #" * 8)
case("FM chip error", "open:211 ok", SIM_FM_FAIL="1")
case("FM no RDS", "open:211 ok t:1000", SIM_RDS_EMPTY="1")
case("FM weak RDS", "open:211 ok t:1000", SIM_RDS_EMPTY="2")
case("RDS traffic", "open:211 ok rdspty:1,1")
case("RDS alarm", "open:211 ok rdspty:31,0")
case("CB AM", "open:229", ",x226=0")
case("CB FM", "open:229 #", ",x226=0")
case("CB UK", "open:229", ",x226=4")
case("CB channel 9", "open:229" + " up" * 10, ",x226=1")
case("DTMF empty", "open:233")
case("DTMF entry", "open:233 1 2 # p1")
case("DTMF FM requirement", "vfo:438500000 vfomode:1 open:233 1 ok")
case("DTMF sent in simulator", "vfo:145500000 open:233 1 ok")
case("Tools reverse unavailable", "vfo:145500000 open:215 down down ok")
case("Tools reverse active", "open:210 ok open:215 down down ok", SIM_RPT="fixture")
case("Tools talkaround active", "open:210 ok open:215 down down down ok", SIM_RPT="fixture")
case("Tools save VFO error", "zone:0 open:215" + " down" * 15 + " ok")
case("Tools save VFO", "vfo:145500000 open:215" + " down" * 15 + " ok")
for n in (0, 4, 9, 14, 18):
    case(f"Tools menu row {n}", "open:215" + " down" * n)
for n in range(4):
    case(f"Digital menu row {n}", "open:249" + " down" * n)
for n in range(2):
    case(f"Images menu row {n}", "open:251" + " down" * n)
# All RDS / RBDS programme types (including the unused types and alert flags).
for region in (1, 2):
    for pty in range(32):
        case(f"FM region {region} PTY {pty}", f"open:211 ok rdspty:{pty},0 t:200", f",x156={region}")

def fixture(path):
    img = bytearray(b"\xff" * (4096 + 2 * 32))
    img[:4] = b"WXRP"
    img[4:9] = bytes([2, 0, 0, 0, 32])
    for i, record in enumerate(((438500000, 430900000, 885, 4750000, 1904000, b"TEST1 TOWN"), (145650000, 145050000, 0x8000 | 0o23, 4755000, 1900000, b"TEST2 TOWN"))):
        rx, tx, tone, la, lo, name = record
        off = 4096 + i * 32
        struct.pack_into("<IIHii", img, off, rx, tx, tone, la, lo)
        img[off+18:off+31] = name.ljust(13, b"\0")
        img[off+31] = 1
    path.write_bytes(img)

def run(sim, cmd, poke, extra, lang, root):
    image = root / "screen.rgb565"
    env = dict(os.environ, SIM_FLASH="/nonexistent", SIM_POKE=f"{POKE},x150={lang << 5}{poke}", SIM_DUMP=DUMP, SIM_CODEC="1")
    for key in ("SIM_RPT", "SIM_FM_FAIL", "SIM_RDS_EMPTY", "SIM_FCOUNT_HZ"):
        env.pop(key, None)
    env.update({k: str(root / "rpt.bin") if v == "fixture" else v for k,v in extra.items()})
    p = subprocess.run([sim, cmd + " who hz rvab rfhz fmp cbmod receiverstate", str(image)], env=env,
                       text=True, capture_output=True, check=True)
    pixels = image.read_bytes()
    assert len(pixels) == 240 * 320 * 2
    m = re.search(r"^x150=(\d+)$", p.stdout, re.M)
    assert m and int(m[1]) >> 5 == lang, p.stdout
    state = p.stdout[:m.start()] + f"x150={int(m[1]) & 31}" + p.stdout[m.end():]
    return state, pixels, p.stderr

with tempfile.TemporaryDirectory() as work:
    root = Path(work)
    fixture(root / "rpt.bin")
    for name, cmd, poke, extra in CASES:
        en = run(SIM, cmd, poke, extra, 0, root)
        hu = run(SIM, cmd, poke, extra, 1, root)
        assert en[0] == hu[0], (name, "radio behavior or saved settings changed", en[0], hu[0])
        assert en[1] != hu[1], (name, "screen did not change")
        if BASE:
            old = run(BASE, cmd, poke, extra, 0, root)
            assert en[0] == old[0], (name, "English state regression")
            # Intentional existing bug fix: graph numbers now fit left of the graph.
            if not name.startswith("signal graph"):
                assert en[1] == old[1], (name, "English pixel regression")
        if "rdspty:" in cmd:
            pty, ta = re.search(r"rdspty:(\d+),(\d+)", cmd).groups()
            assert f"pty={pty} ta={ta}" in hu[0], (name, "RDS fixture failed", hu[0])
        assert "FIT " not in hu[2], (name, "clipped text", hu[2])
        if hu[2]:
            print(name, hu[2].strip())
        print("ok", name)
print(f"{len(CASES)} bilingual receiver cases passed")
