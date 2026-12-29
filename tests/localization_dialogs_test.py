#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Run after make sim. Exercise number entry, PIN and PC screens in both locales."""
import os
from pathlib import Path
import subprocess
import tempfile

SIM = os.environ.get("SIM", "build/sim")
POKE = "v0=0,v1=4,x254=5,v4=12,v9=11,x137=0,x138=0"
FIELDS = "x150,v4,v9,x126,x127,x128,x129,x130,x131,x132,x133,x137,x138,x102,x103,x190,x200,x201,x202,x203,x204"
OFFSET = "open:998 ok" + " down" * 4 + " ok t:100"
TG = "open:998 down down ok down down ok t:100"
UTC = "open:998 down down down ok" + " down" * 6 + " # t:100"
APRS = "open:998" + " down" * 7 + " ok" + " down" * 4 + " # t:100"
PIN = "open:998" + " down" * 4 + " ok down ok"
LOCKED = ",x190=1,x200=165,x201=49,x202=50,x203=51,x204=52"

# Saved values are identical across languages except the language bits.
cases = [
    ("custom offset", OFFSET, "", {}),
    ("offset saved", OFFSET + " 7 6 0 0 # ok t:100", "", dict(x126=128,x127=8,x128=140,x129=255)),
    ("talk group", TG, "", {}),
    ("talk group saved", TG + " 9 1 ok t:100", "", dict(x130=91,x131=0,x132=0,x133=0)),
    ("UTC offset", UTC, "", {}),
    ("UTC offset with GPS time", "gpsstill:1 " + UTC, "", {}),
    ("invalid UTC minutes", UTC + " 5 6 9 ok", "", dict(x137=0,x138=0)),
    ("time zone saved", UTC + " 5 4 5 ok t:100", "", dict(x137=89,x138=1)),
    ("APRS frequency", APRS, "", {}),
    ("APRS frequency invalid", APRS + " 1 4 8 0 0 1 ok", "", dict(x102=0,x103=0)),
    ("APRS frequency saved", APRS + " 1 4 4 6 3 0 ok t:100", "", dict(x102=119,x103=2)),
    ("choose PIN", PIN, "", {}),
    ("repeat PIN", PIN + " 1 2 3 4", "", {}),
    ("PIN mismatch", PIN + " 1 2 3 4 4 3 2 1", "", dict(x200=0)),
    ("PIN saved", PIN + " 1 2 3 4 1 2 3 4 t:100", "", dict(x190=1,x200=165,x201=49,x202=50,x203=51,x204=52)),
    ("PIN unlock", "", LOCKED, {}),
    ("wrong PIN", "4 3 2 1", LOCKED, {}),
    ("PC reading channels", "pcnote:r5", "", {}),
    ("PC writing channels", "pcnote:w12", "", {}),
    ("PC writing settings", "pcnote:s", "", {}),
    ("PC channels written", "pcnote:f", "", {}),
    ("PC settings saved", "pcnote:c", "", {}),
]

def run(cmd, extra, language, image, simulator=SIM):
    env = dict(os.environ, SIM_FLASH="/nonexistent",
               SIM_POKE=f"{POKE},x150={language << 5}{extra}", SIM_DUMP=FIELDS)
    output = subprocess.check_output([simulator, cmd, str(image)], env=env, text=True)
    state = {}
    for ln in output.splitlines():
        if "=" in ln:
            key, value = ln.split("=", 1)
            if key in FIELDS.split(","):
                state[key] = int(value)
    assert len(state) == len(FIELDS.split(",")), (cmd, state)
    assert state["x150"] >> 5 == language, state
    state["x150"] &= 31
    return state, image.read_bytes()

with tempfile.TemporaryDirectory() as work:
    image = Path(work) / "screen.rgb565"
    for name, cmd, extra, expected in cases:
        en, en_screen = run(cmd, extra, 0, image)
        hu, hu_screen = run(cmd, extra, 1, image)
        assert en == hu, (name, en, hu)
        assert all(hu[k] == v for k, v in expected.items()), (name, hu, expected)
        assert en_screen != hu_screen, name + ": screen did not change with locale"
        # A previous build may be passed in for pixel-for-pixel English regression checking.
        if os.environ.get("BASE_SIM"):
            old, old_screen = run(cmd, extra, 0, image, os.environ["BASE_SIM"])
            assert en == old and en_screen == old_screen, name + ": English changed"
        print("ok", name)
    # A PC operation is not allowed to replace a locked PIN screen.
    for lang in (0, 1):
        a, screen = run("", LOCKED, lang, image)
        b, pc_screen = run("pcnote:w12", LOCKED, lang, image)
        assert a == b and screen == pc_screen, "PC note replaced PIN screen"
print(f"{len(cases)} bilingual dialog cases and 2 PIN protection checks passed")
