#pragma once

typedef enum {
    UI_LANG_EN,
    UI_LANG_HU,
    UI_LANG_COUNT
} ui_language_t;

typedef enum {
#define LANG_TEXT(key, value) TXT_##key,
#include "languages/en.inc"
#undef LANG_TEXT
    TXT_COUNT
} ui_text_id_t;

void ui_language_set(ui_language_t language);

ui_language_t ui_language_get(void);

const char *ui_tr(ui_text_id_t id);
const char *ui_tr_english(ui_text_id_t id);

// Localize a firmware diagnostic just before drawing it. Dynamic results are temporary.
const char *ui_tr_radio_notice(const char *message);
