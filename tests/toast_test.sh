#!/bin/sh
# A message at the bottom that replaces one still showing leaves nothing of the old one round it (needs build/sim). The
# picture is compared with the same message drawn alone: where they differ there must be only background.
sim=${SIM:-build/sim}; fails=0; n=0
tmp=$(mktemp -d); trap 'rm -r "$tmp"' EXIT
draw() { SIM_FLASH=/nonexistent SIM_POKE="v0=0,v1=4,x254=3" "$sim" "quiet open:5 t:4000 $1" "$tmp/$2" >/dev/null; }
check()	# name, the keys at once, the same with the first message gone before the last key
{
	n=$((n+1)); draw "$2" a; draw "$3" b
	if python3 - "$tmp/a" "$tmp/b" <<'PY'
import sys
a, b = (open(f, 'rb').read() for f in sys.argv[1:3]); W = 240
px = lambda d, x, y: d[2 * (y * W + x):2 * (y * W + x) + 2]
bg = px(b, 0, 318)
bad = [(x, y) for y in range(274, 320) for x in range(W) if px(a, x, y) not in (px(b, x, y), bg)]
if bad: print('  %d pixels left over, x %d-%d, y %d-%d' % (len(bad), min(p[0] for p in bad), max(p[0] for p in bad), min(p[1] for p in bad), max(p[1] for p in bad)))
sys.exit(bool(bad))
PY
	then echo "ok   $1"; else echo "FAIL $1"; fails=$((fails+1)); fi
}
check "for good, then back in the scans (long to short)" "4 4 4" "4 4 t:4000 4"
check "back in the scans, then until power-off (short to long)" "4 4 4 4" "4 4 4 t:4000 4"
check "all the way round twice" "4 4 4 4 4 4" "4 4 4 4 4 t:4000 4"
check "two lines, then one" "7 4" "7 t:4000 4"
check "one line, then two" "4 7" "4 t:4000 7"
echo "toast_test: $n checks, $fails failed"; exit $((fails > 0))
