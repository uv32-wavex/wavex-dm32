#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Bilingual message/call regression tests; run after make sim.
BASE_SIM optionally checks English pixels against the old simulator
(with the same pager/inbox test fixture commands).
"""
import os
from pathlib import Path
import subprocess
import tempfile

SIM = os.environ.get("SIM", "build/sim")
BASE = os.environ.get("BASE_SIM")
DMR = "myid:3136001 vfo:438500000 vfomode:1 t:300 "
DIAL = "open:226 3 1 8 7 6 5 4"
RING = "open:227 t:300 sig:R t:500"
HEARD = "dmrmsg:2431111,3136001,0,HI_THERE dmrmsg:7654321,214,1,QRV_ON_214 "
CASES = [
    ("dial no ID", "open:226", ""),
    ("dial with ID", DMR + "open:226", ""),
    ("dial typed", DMR + DIAL, ""),
    ("no number", DMR + "open:226 ok", ""),
    ("own number", DMR + "open:226 3 1 3 6 0 0 1 ok", ""),
    ("DMR ID limit", DMR + "open:226 9 9 9 9 9 9 9 9", ""),
    ("empty calls", "open:226 p1", ""),
    ("empty contacts", "open:226 p1 p1", ""),
    ("redial empty", "open:226 p2", ""),
    ("check no ID", DMR + "open:226 *", ""),
    ("alert no ID", DMR + "open:226 #", ""),
    ("check sent", DMR + DIAL + " *", ""),
    ("check timeout", DMR + DIAL + " * t:6200", ""),
    ("alert sent", DMR + DIAL + " #", ""),
    ("private needs DMR", "myid:3136001 vfo:145500000 t:300 " + DIAL + " p2", ""),
    ("group channel", DMR + "open:226 9 1 p1", ""),
    ("private direct", DMR + DIAL + " p2", ""),
    ("outgoing", DMR + DIAL + " ok t:500", ""),
    ("no answer", DMR + DIAL + " ok t:32500", ""),
    ("incoming", RING, ""),
    ("declined", RING + " back", ""),
    ("accepted", RING + " ok t:300", ""),
    ("muted", RING + " ok t:300 p1", ""),
    ("handsfree", RING + " ok t:300 p2 t:300", ""),
    ("remote hangup", RING + " ok t:300 sig:E t:300", ""),
    ("missed", RING + " t:9500", ""),
    ("alert banner", "open:227 t:300 sig:L t:300", ""),
    ("recent signals empty", "open:206", ""),
    ("messages", "open:247", ""),
    ("inbox empty", "open:248", "layout"),
    ("text FM", "open:216", ""),
    ("text DMR", DMR + "open:216", ""),
    ("text DMR received", DMR + HEARD + "open:216", ""),
    ("text DMR private", DMR + DIAL + " p2 open:216", ""),
    ("text quick reply", DMR + "open:216 p2 p2", ""),
    ("chat empty", DMR + "open:250", ""),
    ("chat choose recipient", DMR + "open:250 ok", ""),
    ("chat recipient ID", DMR + "open:250 ok 2 4 3 1 1 1 1", ""),
    ("chat list", DMR + HEARD + "open:250", ""),
    ("group chat", DMR + HEARD + "open:250 down ok", ""),
    ("private chat", DMR + HEARD + "open:250 down down ok", ""),
    ("private chat send", DMR + HEARD + "open:250 down down ok 2 ok t:500", ""),
    ("group chat send", DMR + HEARD + "open:250 down ok 2 ok t:500", ""),
    ("non-DMR chat send", "vfo:145500000 t:300 open:250 ok 9 1 ok 2 ok", ""),
    ("inbox multiple unread", "inbox:0,N0CALL,TEST inbox:3,2431111,HELLO open:248", ""),
    ("inbox opens chat", DMR + HEARD + "open:248 ok #", ""),
    ("pager empty", "open:212", ""),
    ("pager own frequency", "open:212 p1", ""),
    ("pager DAPNET", "open:212 p1 p1", ""),
    ("pager FLEX", "open:212 p1 p1 p1", ""),
    ("pager prefix filter", "open:212 1 2 3 4 5 6 7", ""),
    ("pager filter clear", "open:212 1 2 3 #", ""),
    ("pager list", "pagedemo open:212", ""),
    ("pager long FLEX", "pagedemo open:212 down ok", "layout"),
    ("pager numeric", "page:1234567,1,5,1234567 open:212 ok", "layout"),
    ("pager text", "page:1234567,0,24,TEST_PAGE_MESSAGE open:212 ok", "layout"),
    ("pager UTF8 wrap", "page:1234567,0,12,Árvíztűrő_tükörfúrógép_ŐŐŐŐŐŐŐŐŐŐŐŐŐŐŐŐŐŐ open:212 ok", "utf8"),
    ("text UTF8 wrap", DMR + "dmrmsg:2431111,3136001,0,Árvíztűrő_tükörfúrógép open:216", "utf8"),
    ("inbox existing ASCII sanitization", "inbox:0,N0CALL,Árvíztűrő_tükörfúrógép open:248 ok", ""),
]
for typ in range(7):
    sender = "2431111" if typ == 3 else "N0CALL"
    CASES.append((f"inbox type {typ}", f"inbox:{typ},{sender},TEST_MESSAGE open:248 ok", ""))


def run(sim, cmd, lang, root):
    image = root / "screen.rgb565"
    env = dict(os.environ, SIM_FLASH="/nonexistent", SIM_CODEC="1",
               SIM_POKE=f"v0=0,v1=4,x254=3,x150={lang << 5}")
    p = subprocess.run([sim, cmd + " callst hz tg txst gwtx msgs pages inboxstate", str(image)],
                       env=env, text=True, capture_output=True, check=True)
    pixels = image.read_bytes()
    assert len(pixels) == 240 * 320 * 2
    return p.stdout, pixels, p.stderr


with tempfile.TemporaryDirectory() as work:
    root = Path(work)
    for name, cmd, exception in CASES:
        en = run(SIM, cmd, 0, root)
        hu = run(SIM, cmd, 1, root)
        assert en[0] == hu[0], (name, "behavior or stored message changed", en[0], hu[0])
        assert en[1] != hu[1], (name, "screen did not change")
        if BASE:
            old = run(BASE, cmd, 0, root)
            assert en[0] == old[0], (name, "English behavior regression")
            if not exception:
                assert en[1] == old[1], (name, "English pixel regression")
        if hu[2]:
            print(name, hu[2].strip())
        print("ok", name)

    # Common replies translate, but Q codes and ASCII-only radio payloads remain valid.
    for presses, en_text, hu_text in ((2, "YES", "IGEN"), (4, "73", "73"), (10, "QRZ?", "QRZ?")):
        cmd = DMR + "open:216" + " p2" * presses + " ok t:500"
        en = run(SIM, cmd, 0, root)[0]
        hu = run(SIM, cmd, 1, root)[0]
        assert f":{en_text};" in en and f":{hu_text};" in hu, (en, hu)
        assert en.replace(f":{en_text};", f":{hu_text};") == hu
        print("ok quick reply", en_text, hu_text)
print(f"{len(CASES)} bilingual screen/state cases and 3 quick-reply payload checks passed")
