#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Final catalog, diagnostics, font and utility-screen audit (host simulator)."""
import ast
import os
import re
import subprocess
import tempfile
from pathlib import Path

def source(path):
    return Path(path).read_text(encoding="utf-8")

def catalog(lang):
    s = source(f"src/ui/languages/{lang}.inc")
    rows = re.findall(r'^LANG_TEXT\(\s*(\w+)\s*,\s*("(?:\\.|[^"\\])*")\s*\)', s, re.M)
    assert len(rows) == sum(line.startswith("LANG_TEXT") for line in s.splitlines())
    result = {k: ast.literal_eval(v) for k, v in rows}
    assert len(result) == len(rows), f"Duplicate {lang} keys"
    # Empty labels are intentional for some keys; compare both catalogs below.
    return result

en, hu = catalog("en"), catalog("hu")
assert list(en) == list(hu), "Missing, extra or reordered translation keys"
assert {k for k in hu if not hu[k]} <= {"UI_EMPTY", "APRS_IN"}
chars = {ord(c) for s in hu.values() for c in s if c != "\n"}
for font in ("tiny", "small", "pill", "med", "big"):
    block = re.search(rf'f_{font}_glyphs\[\d+\]\s*=\s*\{{(.*?)\}};', source("src/fonts.h"), re.S)[1]
    glyphs = {int(c) for c in re.findall(r'\{\s*(\d+)\s*,', block)}
    assert chars <= glyphs, (font, [chr(c) for c in chars - glyphs])
for path in list(Path("src/ui").glob("*.c")) + [Path("src/main.c")]:
    for k in re.findall(r'\bTXT_(\w+)\b', source(path)):
        if k not in ("COUNT",):
            assert k in en, (path, k)

# Compare the actual hardware's English messages with the lookup tables;
# this catches a later backend change that would otherwise fall back to English.
quoted = r'"(?:\\.|[^"\\])*"'
def literals(s):
    return {ast.literal_eval(x) for x in re.findall(quoted, s)} - {""}
def block(path, start):
    return source(path).split(start, 1)[1].split("\n}", 1)[0]

notice = block("src/ui/language.c", "const char *ui_tr_radio_notice(").split("};", 1)[0]
mapped = {en[k] for k in re.findall(r'TXT_(\w+)', notice)}
radio = source("src/radio.c")
# Include ternary outcomes in assignments to why; remove trailing comments first.
actual = set()
for stmt in re.findall(r'\b(?:why|boot_note)\s*=\s*([^;]+);', radio):
    actual |= literals(stmt)
for path, name in [("src/radio.c", "const char *radio_beacon("), ("src/rf.c", "const char *rf_tx_why("), ("src/port.c", "const char *port_clone(")]:
    # radio_beacon's implementation may have a different name; its return literals
    # are included below independently of the exact API signature.
    s = source(path)
    if name in s:
        actual |= literals("\n".join(re.findall(r'return\s+([^;]+);', block(path, name))))
actual |= literals("\n".join(re.findall(r'return\s+(' + quoted + r')\s*;', radio)))
assert actual <= mapped, ("Unmapped notifications", actual - mapped)
pc = block("src/ui/pc_progress.c", "static const char *pc_title_text(")
pc_titles = {en[k] for k in re.findall(r'TXT_(\w+)', pc)}
pc_actual = literals("\n".join(re.findall(r'ui_pc_note\(([^;]+);', source("src/port.c"))))
pc_actual |= literals(block("src/pcread.c", "const char *pcread_area_name("))
pc_actual = {s[0].upper() + s[1:] for s in pc_actual}
assert pc_actual <= pc_titles, ("Unmapped PC progress", pc_actual - pc_titles)
print(f"{len(en)} paired keys, five font tables, {len(actual)} backend notices, {len(pc_actual)} PC statuses verified")

SIM = os.environ.get("SIM", "build/sim")
BASE = os.environ.get("BASE_SIM")
cases = []
def add(name, cmd, same=False, baseline=True, pcstatus=""):
    cases.append((name, cmd, same, baseline, pcstatus))

for i in range(8):
    for suffix in ("", "down down down down", "down down up"):
        add(f"Reference {i+1} {suffix}", "open:227 " + "p2 "*i + suffix)
for name, cmd in [
    ("Tools", "open:215"), ("Clone", "open:230"), ("Clone failure", "open:230 ok"),
    ("Network", "open:235"), ("CB", "open:229"), ("CB FM", "open:229 #"),
    ("DTMF", "open:233"), ("DTMF digits", "open:233 1 2 3"),
    ("About", "open:999"), ("Crash screen", "crash"),
    ("Settings", "open:998"), ("Radio check", "open:219"),
]:
    add(name, cmd)
add("Network waiting", "open:235 ok", baseline=False)
add("Network connected", "open:235 ok netdemo", baseline=False)
add("Startup stack warning", "bootwarn:stack", baseline=False)
add("Startup crash warning", "bootwarn:crash", baseline=False)
add("Flashlight", "open:228", same=True)
for status in sorted(pc_actual):
    add("PC: " + status, "pcstatus", baseline=False, pcstatus=status)
for group, n in enumerate((10, 9, 16, 14, 8, 13, 6, 7)):
    cmd = "open:998 " + "down "*group + "ok "
    for row in range(n):
        add(f"Settings {group}/{row}", cmd + "down "*row)
add("Network mode setting", "open:998 " + "down "*5 + "ok " + "down "*11 + "p1", baseline=False)

def run(sim, cmd, lang, root, pcstatus):
    image = root / "screen.rgb565"
    env = dict(os.environ, SIM_FLASH="/nonexistent", SIM_CODEC="1",
               SIM_POKE=f"v0=0,v1=4,x254=3,x150={lang << 5}", SIM_PC_STATUS=pcstatus,
               SIM_DUMP="v0,v1,x101,x150")
    p = subprocess.run([sim, cmd + " rfhz hz", str(image)], env=env,
                       capture_output=True, text=True, check=True)
    pixels = image.read_bytes()
    assert len(pixels) == 240*320*2
    m = re.search(r"^x150=(\d+)$", p.stdout, re.M)
    assert m and int(m[1]) >> 5 == lang, p.stdout
    state = p.stdout[:m.start()] + f"x150={int(m[1]) & 31}" + p.stdout[m.end():]
    return state, pixels, {s for s in p.stderr.splitlines() if s.startswith("FIT ")}

errors = []
with tempfile.TemporaryDirectory() as work:
    for name, cmd, same, baseline, pcstatus in cases:
        a, b = [run(SIM, cmd, lang, Path(work), pcstatus) for lang in (0, 1)]
        if a[0] != b[0]: errors.append((name, "State differs"))
        if (a[1] == b[1]) != same: errors.append((name, "Unexpected identical/different screenshots"))
        if b[2] - a[2]: errors.append((name, "New Hungarian clipping", b[2] - a[2]))
        if BASE and baseline:
            old = run(BASE, cmd, 0, Path(work), pcstatus)
            if old[:2] != a[:2]: errors.append((name, "English regression"))
for error in errors:
    print("FAIL", error)
print(f"{len(cases)} bilingual utility/settings/PC cases, {len(errors)} failures")
assert not errors
