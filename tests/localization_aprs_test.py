#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""APRS bilingual UI, layout and radio state regressions (simulator only)."""
import ast
import os
import re
import subprocess
import tempfile
from pathlib import Path

CASES = []
def cases(name, prefix, suffixes, packet=""):
    for suffix in suffixes:
        CASES.append((name + " " + suffix, prefix + " " + suffix, packet))

cases("APRS", "open:207", ["", "0", "gps 0", "gps 0 up down", "1", "1 ok", "1 *", "*", "2", "2 #", "2 p2", "5", "5 ok", "5 0", "p2", "9"])
cases("Beacon", "mycall gps open:207", ["2", "2 #", "2 p2", "2 auto:b=5 t:1000", "2 auto:b=4 t:1000", "2 auto:b=9 t:1000", "2 auto:e=1 t:1000", "auto:e=1 t:1000", "2 gpslost:60", "2 gps2d"])
for row in range(24):
    cases("Setup row " + str(row), "mycall open:207 9 " + "down " * row, ["", "ok"])
for row, count in [(0, 10), (1, 5), (2, 4), (3, 3), (7, 7), (9, 4), (18, 3), (19, 4), (20, 4), (21, 4), (22, 4), (23, 4)]:
    for i in range(1, count):
        cases("Setup options " + str(row), "mycall open:207 9 " + "down " * row, ["ok " * i])
for i in range(15):
    cases("Symbol picker", "open:207 9 down down down down ok", ["p2 " * i])
cases("Emergency", "mycall gps open:207 9 " + "down " * 17, ["ok", "ok ok", "ok ok ok"])
cases("Received", "mycall gps open:207 aprsdemo t:6000", ["", "1", "1 p2", "1 p2 p2", "1 *", "5", "0", "0 p2", "0 ok", "ok", "ok 0", "ok *", "ok 9", "ok #", "ok 1"])
for i in range(1, 6):
    cases("Station card", "mycall gps open:207 aprsdemo t:6000 ok", ["down " * i])
cases("Incoming emergency", "mycall gps open:207", ["aprsemerg", "aprsemerg t:9000 ok"])
cases("Incoming emergency no fix", "mycall open:207", ["aprsemerg", "aprsemerg t:9000 ok"])
for typ in range(3):
    cases("M17", f"gps open:207 m17gps:N0TEST,40.42,-74.00,{typ}", ["", "ok"])
cases("C4FM", "gps open:207 c4fm:N0TEST,40.42,-74.00", ["", "ok"])
for packet in [
    "N0TEST>TRSP0W:`c0ol!O[/>",
    "N0TEST>363200:`c0ol!O[/>",
    "N0TEST>APRS:!4042.00N/07400.00W>Off duty",
    "N0TEST>APRS:!4042.00N/07400.00W>145.500MHz T123 +060",
    "N0TEST>APRS:!4042.00N/07400.00W_090/010g015t068h55b10132",
    "N0TEST>APRS:!4042.00N/07400.00W#PHG5132 digi",
]:
    cases("Station packet " + packet, "mycall gps open:207 aprsenv t:9000", ["", "ok"], packet)

# Exercise every named primary and alternate APRS symbol, plus an unknown code.
symbol_source = Path("src/aprs_fmt.c").read_text().split("const char *aprs_sym_name", 1)[1]
for table, marker in [("/", "prim"), ("\\", "alt")]:
    block = symbol_source.split(marker + "[] = {", 1)[1].split("};", 1)[0]
    for literal, label in re.findall(r"\{ ('(?:\\.|[^'])+'), \"([^\"]+)\" \}", block):
        symbol = ast.literal_eval(literal)
        packet = f"N0TEST>APRS:!4042.00N{table}07400.00W{symbol}TEST"
        cases("Symbol " + label, "gps open:207 aprsenv t:9000", ["ok"], packet)
cases("Unknown symbol", "gps open:207 aprsenv t:9000", ["ok"],
      "N0TEST>APRS:!4042.00N/07400.00W~TEST")

SIM = os.environ.get("SIM", "build/sim")
BASE = os.environ.get("BASE_SIM")
DUMP = "v0,v1,v16,v17,v18,x41,x42,x43,x44,x45,x150"
def run(sim, cmd, lang, root, packet):
    image = root / "screen.rgb565"
    env = dict(os.environ, SIM_FLASH="/nonexistent", SIM_CODEC="1", SIM_APRS=packet,
               SIM_POKE=f"v0=0,v1=4,x254=3,x150={lang << 5}", SIM_DUMP=DUMP)
    ret = subprocess.run([sim, cmd + " rfhz hz autotx fmtx", str(image)], env=env,
                         capture_output=True, text=True, check=True)
    pixels = image.read_bytes()
    assert len(pixels) == 240*320*2
    m = re.search(r"^x150=(\d+)$", ret.stdout, re.M)
    assert m and int(m[1]) >> 5 == lang, ret.stdout
    state = ret.stdout[:m.start()] + f"x150={int(m[1]) & 31}" + ret.stdout[m.end():]
    return state, pixels, ret.stderr

def fits(s):
    return {l for l in s.splitlines() if l.startswith("FIT ")}

if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as work:
        root = Path(work)
        n = 0
        for name, cmd, packet in CASES:
            en = run(SIM, cmd, 0, root, packet)
            hu = run(SIM, cmd, 1, root, packet)
            errors = []
            if en[0] != hu[0]: errors.append(("state", en[0], hu[0]))
            if en[1] == hu[1]: errors.append(("same image",))
            if BASE:
                old = run(BASE, cmd, 0, root, packet)
                if old[:2] != en[:2]: errors.append(("English regression",))
            if fits(hu[2]) - fits(en[2]): errors.append(("fit", sorted(fits(hu[2])-fits(en[2]))))
            if errors: print("FAIL", name, repr(errors), flush=True); n += 1
        print(f"{len(CASES)} bilingual cases, {n} failures")
        assert not n
