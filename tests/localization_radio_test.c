// SPDX-License-Identifier: GPL-3.0-or-later
// Host-side test: gcc -Isrc tests/localization_radio_test.c src/ui/language.c src/bandplan.c -o build/localization_radio_test
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "settings.h"
#include "bandplan.h"
#include "ui/language.h"

saved_t saved;
void settings_dirty(void) {}

static unsigned fixed_count, band_count;
static void check_fixed(ui_text_id_t id)
{
    const char *en = ui_tr_english(id);
    ui_language_set(UI_LANG_EN);
    assert(!strcmp(ui_tr_radio_notice(en), en));
    ui_language_set(UI_LANG_HU);
    assert(!strcmp(ui_tr_radio_notice(en), ui_tr(id)));
    assert(strlen(ui_tr(id)) < 80);
    fixed_count++;
}

static void check_band(int r, uint32_t hz, int kind, int wide)
{
    const char *n = bandplan_note(r, hz, kind, wide);
    if (!n) return;
    ui_language_set(UI_LANG_EN);
    assert(!strcmp(ui_tr_radio_notice(n), n));
    ui_language_set(UI_LANG_HU);
    const char *s = ui_tr_radio_notice(n);
    assert(strcmp(s, n));
    assert(strchr(s, '\n'));
    assert(s[strlen(s) - 1] == '0' + r);
    // The notification buffer stores 79 UTF-8 bytes plus the terminator.
    assert(strlen(s) < 80);
    band_count++;
}

int main(void)
{
    saved.x[150] = 0x15;
    for (int id = TXT_RADIO_NXDN_PLAN; id <= TXT_RADIO_BOOT_ZONE; id++)
        check_fixed((ui_text_id_t)id);
    check_fixed(TXT_UI_TRANSMITTING);
    check_fixed(TXT_UI_NO_VOICE_CODEC);
    for (int id = TXT_CLONE_NEED_PC; id <= TXT_CLONE_SAVE_FAILED; id++) check_fixed((ui_text_id_t)id);

    // Check a generated status and verify that the original channel name is unchanged.
    assert(!strcmp(ui_tr_radio_notice("Roamed: Test-Ő"), "Átjátszóváltás: Test-Ő"));
    assert(!strcmp(ui_tr_radio_notice("unknown future status"), "unknown future status"));
    assert(!strcmp(ui_tr_radio_notice(""), ""));
    assert(ui_tr_radio_notice(NULL) == NULL);

    for (int r = 1; r <= 3; r++) {
        for (int kind = BP_FM; kind <= BP_TONE; kind <<= 1)
            for (int wide = 0; wide <= 1; wide++) {
                for (uint32_t hz = 144000000; hz <= 148000000; hz += 2500)
                    check_band(r, hz, kind, wide);
                for (uint32_t hz = 420000000; hz <= 450000000; hz += 2500)
                    check_band(r, hz, kind, wide);
            }
    }
    assert((saved.x[150] & 31) == 0x15);
    printf("%u fixed diagnostics and %u generated band-plan notices passed\n", fixed_count, band_count);
    return 0;
}
