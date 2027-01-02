#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# DMR on the home screen: who was heard last, in place of My ID when the call is over ("LH N0CALL Joe  3m"); My ID again
# after half an hour, on another channel and on another talk group. Needs build/sim. "dmrcall" is a call heard, "callend"
# ends it, "lh" prints the line. Zone LH: DMR channels LH1 (TG 91) and LH2 (TG 9), LH3 is FM.
sim=${SIM:-build/sim}; fails=0; n=0; tmp=/tmp/lastheard_test.$$
trap 'rm -f $tmp.*' EXIT
python3 - $tmp.bin <<'PY'
import struct, sys
def rec(name, rx, tg):
    r = bytearray(40); r[0:len(name)] = name.encode(); struct.pack_into('<II', r, 14, rx, rx)
    r[26] = 2; r[27] = 1 if tg else 0; r[28] = 1; struct.pack_into('<I', r, 30, tg); return bytes(r)
chs = [('LH1', 438000000, 91), ('LH2', 438100000, 9), ('LH3', 438200000, 0)]
img = bytearray(b'\xFF' * (48 * 4096))
e = bytearray(24); e[0:2] = b'LH'; struct.pack_into('<HH', e, 16, 0, len(chs))
hdr = bytearray(16); hdr[0:4] = b'WXC1'; struct.pack_into('<HH', hdr, 4, 1, len(chs)); img[0:16] = hdr; img[16:40] = e
for i in range(len(chs)): struct.pack_into('<H', img, 4096 + 2 * i, i); img[3 * 4096 + 40 * i:3 * 4096 + 40 * i + 40] = rec(*chs[i])
open(sys.argv[1], 'wb').write(img)
PY
run() { SIM_CODEC=1 SIM_FLASH=/nonexistent SIM_CH=$tmp.bin $sim "t:200 myid:2041152 $1" $tmp.rgb565 2>/dev/null | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }
CH="sel:0,0 t:300"; VFO="vfo:438000000 vfomode:1 t:300"
JOE="dmrcall:2329999,91,N0CALL_Joe t:2000 callend t:500"
check "nobody heard yet: My ID" "$(run "$CH lh")" "|"
check "during the call: no last heard line" "$(run "$CH dmrcall:2329999,91,N0CALL_Joe t:2000 lh")" "|"
check "the call over: the talker alias, no time yet" "$(run "$CH $JOE lh")" "LH N0CALL Joe|"
check "  and after 1, 3 and 29 minutes" "$(run "$CH $JOE t:60000 lh t:120000 lh t:1560000 lh")" "LH N0CALL Joe  1m|LH N0CALL Joe  3m|LH N0CALL Joe  29m|"
check "  gone after half an hour" "$(run "$CH $JOE t:1799000 lh t:1000 lh")" "LH N0CALL Joe  29m||"
check "no alias, not in the ID list: the ID and the country" "$(run "$CH dmrcall:3106789,91 t:2000 callend t:500 lh")" "LH 3106789  USA|"
check "the next call: its caller, and the time from there" "$(run "$CH $JOE t:180000 lh dmrcall:3106789,91 t:1000 callend t:500 lh t:60000 lh")" "LH N0CALL Joe  3m|LH 3106789  USA|LH 3106789  USA  1m|"
check "the same caller again: the time starts again" "$(run "$CH $JOE t:180000 $JOE lh")" "LH N0CALL Joe|"
check "a long alias: cut, the time stays" "$(run "$CH dmrcall:2329999,91,N0CALL_Alexander_the_Great_Lo t:2000 callend t:800000 lh")" "LH N0CALL Alexan..  13m|"
check "another channel: gone, and not back on the first" "$(run "$CH $JOE who lh sel:0,1 t:300 who lh sel:0,0 t:300 who lh")" "LH1|LH N0CALL Joe|LH2||LH1||"
check "  changed during the call: nothing kept" "$(run "$CH dmrcall:2329999,91,N0CALL_Joe t:1000 sel:0,1 callend t:500 who lh")" "LH2||"
check "  to an FM channel and back" "$(run "$CH $JOE sel:0,2 t:300 who lh sel:0,0 t:300 who lh")" "LH3||LH1||"
check "another talk group on the channel: gone" "$(run "$CH $JOE lh dst:204 t:300 lh")" "LH N0CALL Joe||"
check "the VFO: kept on its frequency, gone on another" "$(run "$VFO $JOE t:60000 lh vfo:439000000 t:300 lh")" "LH N0CALL Joe  1m||"
check "an app opened and left: still there, the time went on" "$(run "$CH $JOE open:18 t:120000 open:-1 t:300 lh")" "LH N0CALL Joe  2m|"
check "your own PTT: still there" "$(run "$CH $JOE PTT t:2000 PTTUP t:500 lh")" "LH N0CALL Joe|"
echo "$n checks, $fails failed"; [ $fails = 0 ]
