#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Bilingual UI and gateway regression test. BASE_SIM is optional."""
import os
import re
import subprocess
import tempfile
from pathlib import Path
C = []
def case(n, c, p='', **e):
    C.append((n, c, p, e))
for m in [0,1,2,3,4,5,6,7,8]:
    case(f'GW mode {m}',f'mycall vfo:438500000 vfomode:{m} open:245')
case('P25 off','open:200')
for c in ['', 'ok', 'ok * 6 5 5 3 5', 'ok * 6 5 5 3 5 ok', 'ok #','ok 0','ok 0 t:5000','ok 1','ok 1 1','ok 1 1 1','ok 2','ok 3','ok 4','ok 5','ok p25call:12345 t:1200','ok p25call:12345 p25enc:132 t:1200','ok p25call:65535 t:1200 PTT']:
    case('P25 '+c,'vfo:156000000 open:200 '+c)
for c in ['', 'heard:TEST', '*']:
    case('Signals '+c,'open:220 '+c)
for c in ['', 'ok', '1 2 3', '1 2 3 #', '1 2 3 4 5', '1 2 3 4 5 #', '*', 'p1', 'p1 t:21000', 'p1 wxlist:0,0 t:400', 'p1 wxlist:0,0,1 t:400', 'p1 wxlist:7,50 t:400', 'p1 wxlist:7,50,1 t:400','p1 wxlist:7,50 t:400 ok','p2','up','up 2 3 4 ok','up ok']:
    case('WX '+c,'mycall vfo:438500000 vfomode:6 open:234 '+c)
for c in ['', 'ok','ok 4 3 7 0','ok 3 9 9 9 ok','down ok','down down ok','down down down ok','down down down down ok','down down down down ok 9 5 0 ok','down down down down down ok','up ok']:
    case('DMR GW '+c,'vfo:438500000 vfomode:1 open:245 '+c)
for c in ['', 'ok','down ok','down ok 0 3 0 ok','down ok 0 3 0 ok ok','down down ok','down down down ok']:
    case('M17 GW '+c,'mycall vfo:438500000 vfomode:7 open:245 '+c)
for c in ['','ok','ok down ok','ok down down down down ok','ok down down down down ok 0 3 0 ok','ok down down down down ok 0 3 0 ok ok','ok down down down down down ok','ok down down down down down down ok']:
    case('DS GW '+c,'mycall vfo:438500000 vfomode:8 open:245 '+c)
for c in ['','ok','ok 1 2 3 ok','down ok','down down ok']:
    case('NXDN GW '+c,'mycall vfo:438500000 vfomode:2 open:245 '+c)
for c in ['','0','dmrcap 0','dmrcap 0 ok','1','3','5','5 5','5 5 5','7','9','9 9','9 9 9','9 9 9 9','9 9 9 9 9']:
    case('DMR check '+c,'vfo:438500000 vfomode:1 open:244 '+c,SIM_RFB='1')
case('DMR check A','vfo:438500000 vfomode:1 open:244 9')
case('DMR check no mode','open:244')
case('Radio check','open:219')
case('Radio check DS dev','open:219 8')
case('Radio check tone','tone:885 open:219')
case('Radio check codec','open:219 ok')
case('GW channel YSF', 'ysfch:TEST,438500000,23 open:245')
case('WX wrong mode', 'open:234 ok')
case('WX missing callsign', 'vfo:438500000 vfomode:6 open:234 ok')

for state in range(4):
    case(f"WX node status {state}", f"mycall vfo:438500000 vfomode:6 open:234 wxstatus:{state}")
for state in range(3):
    case(f"MDC status {state}", f"open:220 mdcstatus:{state}")
    case(f"P25 private status {state}", f"vfo:156000000 vfomode:3 open:200 p25state:{state}")
for state in range(3, 6):
    case(f"P25 trunk status {state}", f"vfo:156000000 vfomode:3 open:200 0 p25state:{state}")
for state in range(1, 4):
    case(f"DMR packet status {state}", f"vfomode:1 open:244 dmrcap 0 dmrcapstatus:{state}")
for status in (
    "not loaded", "not installed: reinstall with your Baofeng file",
    "codec slot damaged", "codec signature wrong",
    "installed (OK here runs a test)", "ready, self-test passed", "ran, but encoded nothing",
):
    case(f"Codec: {status}", "open:219", SIM_CODEC_STATUS=status)

SIM = os.environ.get("SIM", "build/sim")
BASE = os.environ.get("BASE_SIM")
DUMP = "v0,v1,v20,v21,v22,v23," + ",".join(f"x{i}" for i in [*range(4,20),*range(28,40),40,150])
def run(sim, cmd, poke, extra, lang, root):
    image = root / "screen.rgb565"
    env = dict(os.environ, SIM_FLASH="/nonexistent", SIM_CODEC="1",
               SIM_POKE=f"v0=0,v1=4,x254=3,x150={lang << 5}{poke}", SIM_DUMP=DUMP)
    env.pop("SIM_RFB", None)
    env.pop("SIM_CODEC_STATUS", None)
    env.update(extra)
    ret = subprocess.run([sim, cmd + " who hz gwtx dstartx dgid", str(image)],
                         env=env, capture_output=True, text=True, check=True)
    pixels = image.read_bytes()
    assert len(pixels) == 240*320*2
    m = re.search(r"^x150=(\d+)$", ret.stdout, re.M)
    assert m and int(m[1]) >> 5 == lang, ret.stdout
    state = ret.stdout[:m.start()] + f"x150={int(m[1]) & 31}" + ret.stdout[m.end():]
    return state, pixels, ret.stderr

with tempfile.TemporaryDirectory() as work:
    root = Path(work)
    for name, cmd, poke, extra in C:
        en = run(SIM, cmd, poke, extra, 0, root)
        hu = run(SIM, cmd, poke, extra, 1, root)
        assert en[0] == hu[0], (name, "radio state or transmitted destination changed", en[0], hu[0])
        assert en[1] != hu[1], (name, "screen did not change")
        if BASE:
            old = run(BASE, cmd, poke, extra, 0, root)
            assert en[:2] == old[:2], (name, "English regression")
        assert "FIT " not in hu[2], (name, "clipped text", hu[2])
        print("ok", name)
print(f"{len(C)} bilingual digital cases passed")
