#!/bin/sh
# A trunked P25 channel and its receive list (needs build/sim): the calls the radio goes to are the ones the speaker plays.
# "call" prints the talk group followed and + (played) or - (kept silent), 0 when none is. Zone AT, control channel
# 406.5 MHz: LIST only the list 605 700 (Hear: My calls), OWN 601 and the list, EVERY the same with Hear: Every call,
# FULL twelve groups 101-112, ONE 601 and no list, NONE neither (the radio's own talk group, 1,
# then), HAND as OWN without the Trunk setting: trunking turned on in Settings (row 24)
sim=${SIM:-build/sim}; fails=0; n=0
python3 - /tmp/rxlist_test.bin <<'PY'
import struct, sys
def rec(name, tg, lst, only, hand=2):
    r = bytearray(40); r[0:len(name)] = name.encode(); struct.pack_into('<II', r, 14, 406500000, 0)
    r[26] = 3; r[27] = 3; r[28] = 0x80; r[34] = lst; r[38] = hand | only; struct.pack_into('<I', r, 30, tg); return r
chs = [rec('LIST', 0, 1, 1), rec('OWN', 601, 1, 1), rec('EVERY', 601, 1, 0), rec('FULL', 0, 2, 1), rec('ONE', 601, 0, 1), rec('NONE', 0, 0, 1), rec('HAND', 601, 1, 1, 0)]
img = bytearray(b'\xFF' * (48 * 4096))
e = bytearray(24); e[0:2] = b'AT'; struct.pack_into('<HH', e, 16, 0, len(chs))
hdr = bytearray(16); hdr[0:4] = b'WXC1'; struct.pack_into('<HH', hdr, 4, 1, len(chs)); img[0:16] = hdr; img[16:40] = e
for i, r in enumerate(chs): struct.pack_into('<H', img, 4096 + 2 * i, i); img[3 * 4096 + 40 * i:3 * 4096 + 40 * i + 40] = r
for k, l in enumerate(([605, 700], list(range(101, 113)))):
    at = 0xC20 + 56 * k; img[at:at + 8] = b'LIST%d\0\0\0' % (k + 1); struct.pack_into('<%dI' % len(l), img, at + 8, *l)
open(sys.argv[1], 'wb').write(img)
PY
run() { SIM_FLASH=/nonexistent SIM_CODEC=1 SIM_CH=/tmp/rxlist_test.bin SIM_POKE="v0=0,v1=4,x254=5,x221=16" $sim "quiet sel:0,$1 t:300 $2" /tmp/rxlist_test.rgb565 | tr -d '\n'; }
ask() { out=""; for g in $2; do out="$out$(run $1 "grant:$g talk call")"; done; echo "$out"; }	# each grant by itself
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }
check "only a list: its groups, no others" "$(ask 0 "605 700 601 999")" "605+|700+|0|0|"
check "its own group and the list" "$(ask 1 "601 605 700 999")" "601+|605+|700+|0|"
check "Hear Every call: all of them" "$(ask 2 "601 605 999")" "601+|605+|999+|"
check "a full list: the first, the last, not the next" "$(ask 3 "101 112 113 100")" "101+|112+|0|0|"
check "no list: its own only" "$(ask 4 "601 605")" "601+|0|"
check "neither: nothing followed only to be kept silent" "$(ask 5 "605 1")" "0|1+|"
check "a call to every group (65535)" "$(ask 0 "65535")" "65535+|"
check "a wanted call right after an unwanted grant isn't missed" "$(run 0 "grant:999 talk grant:605 talk call")" "605+|"
check "one call after the other" "$(run 0 "grant:605 talk call over call grant:700 talk call over grant:999 talk call")" "605+|0|700+|0|"
check "another channel, another list, and back" "$(run 0 "grant:101 talk call sel:0,3 t:300 grant:605 talk call grant:101 talk call sel:0,0 t:300 grant:101 talk call grant:605 talk call")" "0|0|101+|0|605+|"
check "a talk group picked for now (Contacts, Quick settings) is followed, the channel's isn't" "$(run 1 "dst:777 grant:601 talk call grant:777 talk call")" "0|777+|"
check "trunking turned on by hand: the same" "$(for g in 601 605 999; do run 6 "set:24,1 t:200 grant:$g talk call"; done)" "601+|605+|0|"
check "the list edited while on the channel: at once" "$(run 0 "rxlist:1,777 grant:605 talk call grant:777 talk call")" "0|777+|"
check "a call cut off by another P25 channel: its frames are right in the list of calls" "$(run 0 "grant:605 talk talk sel:0,3 t:300 last")" "605/18|"
echo "$n checks, $fails failed"; [ $fails = 0 ]
