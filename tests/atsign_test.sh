#!/bin/sh
# @ on key 1 in messages and texts (GitHub #279), on the PC (needs build/sim). Key 1 pressed quickly goes 1 @ . , ? ! - /
# and round again, in APRS messages, Text and Chats. Callsigns (- 1) and names (- / 1) keep their own characters.
# "aprsmsgs" prints the APRS messages (call:text), "msgs" the DMR texts.
# The APRS key timer waits while a message is up (as on the radio): t:6000 lets it go before a pause between letters.
sim=${SIM:-build/sim}; fails=0; n=0
python3 - /tmp/atsign_test.bin <<'PY'
import struct, sys
r = bytearray(40); r[0:3] = b'AT1'; struct.pack_into('<II', r, 14, 438000000, 430400000)
r[26] = 2; r[27] = 1; r[28] = 1; struct.pack_into('<I', r, 30, 2141)
img = bytearray(b'\xFF' * (48 * 4096))
e = bytearray(24); e[0:2] = b'AT'; struct.pack_into('<HH', e, 16, 0, 1)
hdr = bytearray(16); hdr[0:4] = b'WXC1'; struct.pack_into('<HH', hdr, 4, 1, 1); img[0:16] = hdr; img[16:40] = e
struct.pack_into('<H', img, 4096, 0); img[3 * 4096:3 * 4096 + 40] = r
open(sys.argv[1], 'wb').write(img)
PY
P="v0=0,v1=4,x254=3"
AT="myid:1234567 open:4 down ok ok t:300"	# the zone list: WaveX, AT -> AT1 (DMR, TG 2141)
TO="open:7 1 * 3 3 6 2 4 4 4 5 5 5 1 2 2 2 2 ok"	# APRS, Messages, to EMAIL-2
AT2="1 1"					# key 1 twice: @
ALL="1 1 1 1 1 1 1 1"				# eight times: its last character, /
run() { SIM_FLASH=/nonexistent SIM_CODEC=1 SIM_CH=/tmp/atsign_test.bin SIM_POKE="$P" $sim "quiet $1" /tmp/atsign_test.rgb565 | tr -d '\n'; }
check() { n=$((n+1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "  got  $2"; echo "  want $3"; fails=$((fails+1)); fi; }

check "APRS message: an email address, to EMAIL-2 (its - from key 1)" "$(run "mycall $TO 2 $AT2 2 2 t:1200 1 1 1 2 2 2 ok aprsmsgs")" "EMAIL-2:A@B.C;|"
check "APRS message: every character of key 1 in order" \
	"$(run "mycall $TO t:6000 1 t:1200 1 1 t:1200 1 1 1 t:1200 1 1 1 1 t:1200 1 1 1 1 1 t:1200 1 1 1 1 1 1 t:1200 1 1 1 1 1 1 1 t:1200 $ALL ok aprsmsgs")" "EMAIL-2:1@.,?!-/;|"
check "APRS message: after / round to 1" "$(run "mycall $TO $ALL 1 ok aprsmsgs")" "EMAIL-2:1;|"
check "Text on a DMR channel" "$(run "$AT open:216 2 $AT2 2 2 ok t:300 msgs")" "1234567>2141s:A@B;|"
check "Chats" "$(run "$AT open:250 ok up ok 2 $AT2 2 2 ok t:300 msgs")" "1234567>2141s:A@B;|"
check "a callsign still takes only - and 1 from key 1" "$(run "mycall open:7 1 * 9 1 1 2 9 1 1 1 2 2 2 2 ok 2 ok aprsmsgs")" "W1AW-2:A;|"
echo "$n checks, $fails failed"; [ $fails = 0 ]
