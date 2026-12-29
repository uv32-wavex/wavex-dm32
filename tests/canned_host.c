// Host test of your canned APRS messages (src/canned.c, GitHub #280): WaveX's own without a list, a sector as the PC page
// writes it (tests/canned_web.mjs), over the cable through the real src/port.c (on port_bench.c's UART model), what is
// refused, and which flash addresses src/flash.c lets WaveX write.
// Build: python3 tests/port_bench_gen.py src/port.c build/port_host.c && gcc -O1 -w -Isrc -o build/canned_host
//        tests/canned_host.c build/port_host.c src/canned.c src/waypts.c src/contacts.c && ./build/canned_host [sector.bin]
#define main bench_main
#include "port_bench.c"
#undef main
#include "canned.h"
#include "flash.h"
#include "pcread.h"
// the write guard of the real flash.c (its hardware is never touched here)
#define wait flash_wait			// (the C library has a wait)
#define flash_read real_read
#define flash_save real_save
#define flash_erase real_erase
#define flash_program real_program
#define flash_id real_id
#include "../src/flash.c"
#undef wait
#undef flash_read
#undef flash_save
#undef flash_erase
#undef flash_program
#undef flash_id
// what port.c links against besides port_bench.c's
static char note[40]; void ui_pc_note(const char *w, uint32_t d, uint32_t t, int fin) { strncpy(note, w, sizeof note - 1); }
void chans_cache_clear(void) {} int zone_count(void) { return 0; }
int pcread_area(int a, uint32_t s, int p, uint8_t o[1024]) { return 0; } const char *pcread_area_name(int a) { return ""; } uint32_t pcread_area_used(int a) { return 0; }
int pcread_zones(int f, uint8_t *o) { return 0; } int pcread_crcs(int a, uint8_t *w, uint8_t *o) { return 0; } int pcread_chans(int z, int f, uint8_t *o) { return 0; }
void radio_cat_tune(uint32_t r, uint32_t t) {} int radio_kiss_here(void) { return 0; } int radio_kiss_raw(const uint8_t *f, int n) { return 0; }
void radio_set_rtone(uint16_t t) {} void radio_set_tone(uint16_t t) {} int ui_cat_mode(int v) { return 0; }
void wd_feed(void) {}

static int fails, checks;
#define CHECK(c, what) do { checks++; if (!(c)) { fails++; printf("FAIL %s\n", what); } } while (0)
static uint8_t sec[4096], back[4096];
static uint8_t *const here = flash + FLASH_CANNED;
static void mk(int n)			// n messages: "TO1" "MSG 1" ...
{
	memset(sec, 0xFF, sizeof sec); memset(sec, 0, CAN_HDR); memcpy(sec, "WXQT", 4); sec[4] = (uint8_t)n; sec[5] = 1; sec[6] = CAN_REC;
	for (int i = 0; i < n && i < 51; i++) { uint8_t *r = sec + CAN_HDR + CAN_REC * i; memset(r, 0, CAN_REC); sprintf((char *)r, "TO%d", i + 1); sprintf((char *)r + 10, "MSG %d", i + 1); }
}
static int put(void)			// over the cable as the page does; the answer to the last part
{
	static uint8_t p[1025]; uint8_t a[1100]; int ok = 0;
	for (int k = 0; k < 4; k++) { p[0] = (uint8_t)k; memcpy(p + 1, sec + 1024 * k, 1024); ok = pc('q', p, 1025, a) == 1 && a[0]; if (!ok) return 0; }
	return ok;
}
static int get(void) { for (int k = 0; k < 4; k++) { uint8_t p = (uint8_t)k, a[1100]; if (pc('t', &p, 1, a) != 1024) return 0; memcpy(back + 1024 * k, a, 1024); } return 1; }
int main(int argc, char **argv)
{
	canned_t c; uint8_t a[1100];
	trigger = 4; paced = 1; memset(flash, 0xFF, sizeof flash); saved.magic = 0x12345678; port_init();
	CHECK(canned_count() == 10 && canned_get(0, &c) && !strcmp(c.text, "QSL") && !c.to[0], "nothing stored: WaveX's own, QSL first");
	CHECK(canned_get(9, &c) && !strcmp(c.text, "ALL GOOD") && !canned_get(10, &c) && !canned_get(-1, &c), "ten of them, no more");
	CHECK(pc('N', 0, 0, a) == 16 && (a[13] & 32) && (a[13] & 31) == 31, "'N' says the radio has them, and all it said before");
	mk(20); CHECK(put() && !memcmp(here, sec, 4096), "20 written over the cable"); CHECK(!strcmp(note, "APRS messages written"), "the screen says so");
	CHECK(get() && !memcmp(back, sec, 4096), "read back over the cable: the same");
	CHECK(canned_count() == 20 && canned_get(19, &c) && !strcmp(c.to, "TO20") && !strcmp(c.text, "MSG 20"), "the 20th, with its recipient");
	mk(1); CHECK(put() && canned_count() == 1, "a shorter list replaces it");
	mk(21); CHECK(!put() && canned_count() == 1, "21 refused, the list there kept");
	mk(2); sec[5] = 2; CHECK(!put() && canned_count() == 1, "another version refused");
	mk(2); sec[0] = 'X'; CHECK(!put() && canned_count() == 1, "not a list: refused"); CHECK(!strcmp(note, "APRS messages not written"), "the screen says so");
	mk(0); CHECK(put() && canned_count() == 10, "an empty list: WaveX's own again");
	{ uint8_t p[2] = { 4, 0 }; CHECK(pc('t', p, 1, a) == 1 && !a[0], "part 4 refused"); }
	// something of somebody else's there: never written over
	memset(here, 0xFF, 4096); here[4000] = 0x12; mk(2); CHECK(!put() && here[4000] == 0x12 && here[0] == 0xFF, "a sector with something else in it is left alone");
	CHECK(canned_count() == 10, "and WaveX's own are used");
	// odd bytes: full-length fields without a zero, and what APRS can't carry
	mk(1); memset(sec + 16, 'A', 9); memset(sec + 26, 'B', 68); sec[26] = '{'; sec[27] = 7; memset(here, 0xFF, 4096); CHECK(put(), "a full-length record");
	CHECK(canned_get(0, &c) && strlen(c.to) == 9 && strlen(c.text) == 67 && !strncmp(c.text, "??B", 3), "cut at 9 and 67, bad characters as ?");
	// the real write guard: this sector and nothing after it
	CHECK(ok_area(0xFF0000u) && !ok_area(0xFF1000u) && !ok_area(0xFFF000u) && !ok_area(0x001000u) && !ok_area(0x6FF000u) && ok_area(0xFEF000u), "flash.c: 0xFF0000 can be written, 0xFF1000 and up can't, nor the stock areas");
	if (argc > 1) {
		FILE *f = fopen(argv[1], "rb"); CHECK(f && fread(sec, 1, 4096, f) == 4096, "the PC page's sector"); if (f) fclose(f);
		CHECK(put() && canned_count() == 3, "the PC page's list written over the cable");
		CHECK(canned_get(0, &c) && !strcmp(c.to, "EMAIL-2") && !strcmp(c.text, "me@example.com On the summit"), "its first, with a recipient");
		CHECK(canned_get(1, &c) && !c.to[0] && !strcmp(c.text, " 73, thanks  "), "its second, without; its spaces kept");
		CHECK(canned_get(2, &c) && !strcmp(c.to, "WXYZAB-15") && strlen(c.text) == 67, "its third, both as long as they can be");
	}
	printf("canned_host: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
