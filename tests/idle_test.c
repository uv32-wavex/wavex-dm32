// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: the screen's sleep and wake (idle.h, #281), stepped 10 ms at a time as the main loop does
#include <stdio.h>
#include <string.h>
#include "../src/idle.h"
static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static idle_t s; static idle_in_t in; static int wakes, sleeps;
static void run(int ms)
{
	for (int i = 0; i < ms; i += 10) {
		int d = idle_step(&s, &in, 10);
		if (d == IDLE_WAKE) { in.lit = 1; wakes++; }
		if (d == IDLE_SLEEP) { in.lit = 0; sleeps++; }
	}
}
static void start(int on_rx, int lit) { memset(&s, 0, sizeof s); memset(&in, 0, sizeof in); in.limit = 10000; in.on_rx = (uint8_t)on_rx; in.lit = (uint8_t)lit; wakes = sleeps = 0; }
int main(void)
{
	start(1, 1); run(9900); CHECK(in.lit, "lit until the time is up"); run(200); CHECK(!in.lit && sleeps == 1, "then asleep");
	in.rx = 1; run(20); CHECK(in.lit && wakes == 1, "a signal wakes it at once");
	run(9900); CHECK(in.lit, "and it stays for the Backlight time");
	run(50000); CHECK(!in.lit && wakes == 1 && sleeps == 2, "a long signal wakes it once: %d wakes, %d sleeps", wakes, sleeps);
	in.rx = 0; run(1000); CHECK(!in.lit, "its end does not"); in.rx = 1; run(20); CHECK(in.lit && wakes == 2, "the next one does");
	start(0, 0); in.rx = 1; run(1000); CHECK(!in.lit && !wakes, "without + signal: stays asleep");
	in.on_rx = 1; run(1000); CHECK(!in.lit, "turned on in the middle of a signal: from the next one");
	start(1, 1); run(9000); in.rx = 1; run(9000); CHECK(in.lit && !sleeps, "a new signal while lit starts the time again"); run(2000); CHECK(!in.lit, "then asleep");
	start(1, 0); in.scan_hz = 146520000; in.rx = 1; run(12000); CHECK(!in.lit && wakes == 1, "a scan, one busy channel");
	in.scan_hz = 146940000; run(20); CHECK(in.lit && wakes == 2, "on to the next busy one with no gap: wakes");
	run(12000); in.scan_hz = 0; run(20); CHECK(!in.lit && wakes == 2, "the scan stopped there: the same signal");
	start(1, 0); in.scan_hz = 1; for (int i = 0; i < 50; i++) { in.scan_hz += 25000; run(80); } CHECK(!wakes, "scanning quiet channels does not");
	start(0, 0); in.wake = 1; run(20); CHECK(in.lit && wakes == 1, "a page or the PC wakes it in any mode"); run(60000); CHECK(in.lit, "and holds it"); in.wake = 0; run(10100); CHECK(!in.lit, "until it ends");
	start(0, 1); in.held = 1; run(60000); CHECK(in.lit, "a key or PTT held"); in.held = 0; run(10100); CHECK(!in.lit, "let go");
	start(1, 1); in.limit = 0; run(600000); CHECK(in.lit, "Backlight Always");
	printf("%d checks, %d failed\n", checks, fails);
	return fails != 0;
}
