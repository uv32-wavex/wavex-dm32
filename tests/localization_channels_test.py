#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Run after make sim. Exercise zone, channel and contact UI in both languages.

Optionally set BASE_SIM to a pre-localization simulator for English pixel checks.
The flash channel-area byte dump and reported radio/settings state must match
across locales; names, frequencies and configuration must not be translated.
"""
import os
import re
from pathlib import Path
import struct
import subprocess
import tempfile

SIM = os.environ.get("SIM", "build/sim")
POKE = "v0=0,v1=4,x254=3"
FIELDS = "x26,x27,v0,v1,x64,x65,x66,x67,x40,x150"
Z = "open:4 down ok"
EDIT = Z + " #"
CONTACT = "open:203"
CASES = [
    ("zones", "open:4", ""),
    ("memories zone", "open:4 down ok", ",m0=146520000"),
    ("zone tick", "open:4 down 0 who", ""),
    ("zone rename", "open:4 down 7", ""),
    ("zone confirm delete", "open:4 down *", ""),
    ("zone delete", "open:4 down * *", ""),
    ("new zone", "open:4 #", ""),
    ("built-in channels", "zone:0 open:5", ""),
    ("channel list", Z, ""),
    ("skip channel", Z + " 4", ""),
    ("priority channel", Z + " 7", ""),
    ("find", Z + " 1", ""),
    ("find not found", Z + " 1 9 9 9 9", ""),
    ("channel delete confirmation", Z + " *", ""),
    ("channel deleted", Z + " * *", ""),
    ("new channel editor", Z + " 5", ""),
    ("edit FM channel", EDIT, ""),
    ("FM editor lower rows", EDIT + " down" * 6, ""),
    ("edit frequency", EDIT + " down 1 4 5", ""),
    ("invalid frequency", EDIT + " down 1 ok", ""),
    ("save changed frequency", EDIT + " down 1 4 6 5 2 ok back", ""),
    ("cancel channel edits", EDIT + " *", ""),
    ("edit DMR channel", Z + " down # down", ""),
    ("DMR editor lower rows", Z + " down # " + "down " * 7, ""),
    ("DMR contact list", CONTACT, ""),
    ("DMR settings", CONTACT + " up ok", ""),
    ("DMR ID entry", CONTACT + " up ok ok", ""),
    ("new contact editor", CONTACT + " ok", ""),
    ("contact ID validation", CONTACT + " ok down 9 9 9 9 9 9 9 9", ""),
    ("contact saved", CONTACT + " ok 2 6 6 2 down 2 1 4 ok back", ""),
    ("missing contact ID", CONTACT + " ok back", ""),
    ("contact delete confirmation", CONTACT + " down *", ""),
    ("P25 contacts", CONTACT + " p2", ""),
    ("P25 ID entry", CONTACT + " p2 up ok ok", ""),
    ("P25 talk group entry", CONTACT + " p2 ok", ""),
    ("NXDN contacts", CONTACT + " p2 p2", ""),
    ("dPMR contacts", CONTACT + " p2 p2 p2", ""),
    ("YSF rooms", CONTACT + " p2 p2 p2 p2", ""),
    ("YSF room entry", CONTACT + " p2 p2 p2 p2 ok", ""),
    ("FM IDs", CONTACT + " p2 p2 p2 p2 p2", ""),
    ("RX lists", CONTACT + " p1", ""),
    ("empty RX list", CONTACT + " p1 ok", ""),
    ("RX list name", CONTACT + " p1 ok 0", ""),
    ("add RX group", CONTACT + " p1 ok #", ""),
    ("save RX group", CONTACT + " p1 ok # 9 ok", ""),
]

# Exercise mode-specific rows well beyond the first editor page.
for index, mode in enumerate(("NXDN", "P25", "NXDN96", "dPMR", "YSF", "M17", "D-STAR"), 2):
    entry = Z + " down" * index + " #"
    for row in (0, 5, 9):
        CASES.append((f"{mode} editor row {row}", entry + " down" * row, ""))

def fixture(file):
    image = bytearray(b"\xff" * (48 * 4096))
    head = bytearray(16)
    head[:4] = b"WXC1"
    records = [(b"TEST FM", 145500000, 145500000, 0), (b"TEST DMR", 438500000, 430900000, 1)]
    records += [(name, 438500000, 438500000, mode) for name, mode in ((b"TEST NXDN", 2), (b"TEST P25", 3), (b"TEST NX96", 4), (b"TEST DPMR", 5), (b"TEST YSF", 6), (b"TEST M17", 7), (b"TEST DSTAR", 8))]
    struct.pack_into("<HH", head, 4, 1, len(records))
    image[:16] = head
    zone = bytearray(24)
    zone[:4] = b"TEST"
    struct.pack_into("<HH", zone, 16, 0, len(records))
    image[16:40] = zone
    for i, (name, rx, tx, mode) in enumerate(records):
        struct.pack_into("<H", image, 4096 + i * 2, i)
        record = bytearray(40)
        record[:len(name)] = name
        struct.pack_into("<II", record, 14, rx, tx)
        record[26] = 1 if not mode else 2
        record[27] = mode
        record[28] = 1
        struct.pack_into("<I", record, 30, 9)
        off = 3 * 4096 + i * 40
        image[off:off+40] = record
    file.write_bytes(image)

def run(sim, cmd, extra, lang, root):
    image, flash, out = root / "screen.rgb565", root / "fixture.bin", root / "channel-area.bin"
    env = dict(os.environ, SIM_FLASH="/nonexistent", SIM_CH=str(flash),
               SIM_POKE=f"{POKE},x150={lang << 5}{extra}",
               SIM_DUMP=FIELDS, SIM_CRC=str(out))
    p = subprocess.run([sim, cmd + " who hz tg", str(image)], env=env,
                       text=True, capture_output=True, check=True)
    m = re.search(r"^x150=(\d+)$", p.stdout, re.M)
    assert m and int(m[1]) >> 5 == lang, p.stdout
    state = p.stdout[:m.start()] + f"x150={int(m[1]) & 31}" + p.stdout[m.end():]
    return state, out.read_bytes(), image.read_bytes(), p.stderr

with tempfile.TemporaryDirectory() as work:
    root = Path(work)
    fixture(root / "fixture.bin")
    for name, cmd, extra in CASES:
        en = run(SIM, cmd, extra, 0, root)
        hu = run(SIM, cmd, extra, 1, root)
        assert en[:2] == hu[:2], (name, "state or channel area changed by language")
        assert en[2] != hu[2], (name, "screen did not change")
        if os.environ.get("BASE_SIM"):
            old = run(os.environ["BASE_SIM"], cmd, extra, 0, root)
            assert en[:3] == old[:3], (name, "English regression")
        # A fit-check build reports overflowing text. Collect for manual review.
        if hu[3]:
            print(name, hu[3].strip())
        print("ok", name)
print(f"{len(CASES)} bilingual channel/zone/contact cases passed")
