// SPDX-License-Identifier: GPL-3.0-or-later
// Stand-ins for what the code reaches through a weak reference, for the tests that leave out the file that has it.
// GNU ld makes a missing weak symbol NULL (the call is skipped), but Apple's ld64 refuses it, so these tests did not
// link on macOS. Each stand-in does what the NULL did, and is weak itself: a test that links the real file gets that.
#include "inbox.h"
#include "voice.h"

__attribute__((weak)) void inbox_add(int type, const char *from, const char *text) { (void)type; (void)from; (void)text; }	// aprs.c, dstar.c, dmr.c, pocsag.c, wxtext.c (src/inbox.c)
__attribute__((weak)) int (*voice_gate)(void);	// voice.h: NULL = every call plays (src/radio.c)
