#include "language.h"
#include "settings.h"
#include "mini.h"

#define LANGUAGE_BYTE  150
#define LANGUAGE_SHIFT 5
#define LANGUAGE_MASK  0xE0u

_Static_assert(UI_LANG_COUNT <= 8,
               "Too many languages for saved setting");

// English translations
static const char *const english[TXT_COUNT] = {
#define LANG_TEXT(key, value) [TXT_##key] = value,
#include "languages/en.inc"
#undef LANG_TEXT
};

// Hungarian translations
static const char *const hungarian[TXT_COUNT] = {
#define LANG_TEXT(key, value) [TXT_##key] = value,
#include "languages/hu.inc"
#undef LANG_TEXT
};

void ui_language_set(ui_language_t language)
{
    if ((unsigned)language >= UI_LANG_COUNT)
        language = UI_LANG_EN;

    uint8_t old = saved.x[LANGUAGE_BYTE];

    uint8_t updated = (uint8_t)(
        (old & ~LANGUAGE_MASK) |
        ((unsigned)language << LANGUAGE_SHIFT)
    );

    if (old != updated) {
        saved.x[LANGUAGE_BYTE] = updated;
        settings_dirty();
    }
}

ui_language_t ui_language_get(void)
{
    unsigned language =
        (saved.x[LANGUAGE_BYTE] & LANGUAGE_MASK)
        >> LANGUAGE_SHIFT;

    if (language >= UI_LANG_COUNT)
        return UI_LANG_EN;

    return (ui_language_t)language;
}

const char *ui_tr(ui_text_id_t id)
{
    if ((unsigned)id >= TXT_COUNT)
        return "?";

    const char *text;

    if (ui_language_get() == UI_LANG_HU)
        text = hungarian[id];
    else
        text = english[id];

    // Fall back to English if a translation is missing.
    if (!text)
        text = english[id];

    return text ? text : "?";
}

// The canonical English key for legacy status strings, regardless of the current language.
const char *ui_tr_english(ui_text_id_t id)
{
    if ((unsigned)id >= TXT_COUNT || !english[id])
        return "?";
    return english[id];
}

// Match only the explicitly registered backend diagnostics, not user-provided text.
static const char *notice_part(const char *s, size_t len, const ui_text_id_t *ids, unsigned count)
{
	for (unsigned i = 0; i < count; i++) {
		const char *en = ui_tr_english(ids[i]);
		if (strlen(en) == len && !memcmp(s, en, len)) return ui_tr(ids[i]);
	}
	return 0;
}

const char *ui_tr_radio_notice(const char *message)
{
	if (!message || !*message || ui_language_get() == UI_LANG_EN) return message;
	static const ui_text_id_t fixed[] = {
		TXT_RADIO_NXDN_PLAN,
		TXT_RADIO_STILL_SENDING,
		TXT_RADIO_NEEDS_DMR,
		TXT_RADIO_SET_DMR_ID,
		TXT_RADIO_NO_RECIPIENT,
		TXT_RADIO_CANNOT_SEND,
		TXT_RADIO_BUSY_TX,
		TXT_RADIO_CALLS_DMR,
		TXT_RADIO_CHANNEL_BUSY,
		TXT_RADIO_SSB_RX_ONLY,
		TXT_RADIO_AM_RX_ONLY,
		TXT_RADIO_CHANNEL_RX_ONLY,
		TXT_RADIO_TRUNK_REGISTER,
		TXT_RADIO_SET_P25_ID,
		TXT_RADIO_SET_DPMR_ID,
		TXT_RADIO_SET_CALLSIGN,
		TXT_RADIO_NO_ENCRYPT,
		TXT_RADIO_PRIORITY,
		TXT_RADIO_DUTY,
		TXT_RADIO_WIRESX_YSF,
		TXT_RADIO_ROOM_ID,
		TXT_RADIO_DTMF_YSF,
		TXT_RADIO_ROAM_BEST,
		TXT_RADIO_ROAM_NONE,
		TXT_RADIO_VOX_LIMIT,
		TXT_RADIO_VOX_NO_MIC,
		TXT_RADIO_TX_TIMEOUT,
		TXT_RADIO_TX_NO_SLOTS,
		TXT_RADIO_RPT_LOST,
		TXT_RADIO_RPT_NO_ANSWER,
		TXT_RADIO_POSITION_SENT,
		TXT_RADIO_CALL_UPDATE_SENT,
		TXT_RADIO_MESSAGE_SENT,
		TXT_RADIO_TX_ENDED,
		TXT_RADIO_RPT_OK,
		TXT_RADIO_NO_PLL,
		TXT_RADIO_DISTRESS_BEACONS,
		TXT_RADIO_NO_TX_LOW,
		TXT_RADIO_NO_TX_HW,
		TXT_RADIO_LISTEN_ONLY_INSTALL,
		TXT_RADIO_GMRS_FM_ONLY,
		TXT_RADIO_MARINE_RX_ONLY,
		TXT_RADIO_TX_BANDS,
		TXT_RADIO_TX_PLL,
		TXT_RADIO_SET_CALLSIGN_FIRST,
		TXT_RADIO_NO_GPS_FIX,
		TXT_RADIO_POSITION_DMR_SENT,
		TXT_RADIO_BEACON_SENT,
		TXT_RADIO_BOOT_ZONE,
		TXT_UI_TRANSMITTING,
		TXT_UI_NO_VOICE_CODEC,
		TXT_CLONE_NEED_PC, TXT_CLONE_NO_RADIO, TXT_CLONE_VERSION,
		TXT_CLONE_NO_REPLY, TXT_CLONE_WRITE_REFUSED, TXT_CLONE_SAVE_FAILED,
	};
	const char *tr = notice_part(message, strlen(message), fixed, sizeof fixed / sizeof fixed[0]);
	if (tr) return tr;

	// Roaming includes the channel name: translate the prefix, preserve the name.
	static char out[96];
	const char *prefix = ui_tr_english(TXT_RADIO_ROAMED_PREFIX);
	size_t n = strlen(prefix), len = strlen(message);
	if (len >= n && !memcmp(message, prefix, n)) {
		tr = ui_tr(TXT_RADIO_ROAMED_PREFIX);
		if (strlen(tr) + len - n < sizeof out) {
			strcpy(out, tr);
			strcpy(out + strlen(tr), message + n);
			return out;
		}
		return message;
	}

	// Bandplan notes have two English lines and a final region digit. The band's
	// original classification, frequency limits and notification suppression stay unchanged.
	static const ui_text_id_t segments[] = {
		TXT_BP_CW_SSB_BEACON,
		TXT_BP_ALL_NO_UNATTENDED,
		TXT_BP_DATA_144800,
		TXT_BP_GUARD_UNPLANNED,
		TXT_BP_REPEATER_INPUTS,
		TXT_BP_SPACE,
		TXT_BP_SIMPLEX,
		TXT_BP_REPEATER_OUTPUTS,
		TXT_BP_SATELLITE,
		TXT_BP_NATIONAL,
		TXT_BP_ALL_APRS432500,
		TXT_BP_SSTV_SIMPLEX,
		TXT_BP_ALL_MODES,
		TXT_BP_WEAK_SIGNAL,
		TXT_BP_DATA_144390,
		TXT_BP_BEACONS,
		TXT_BP_ISS,
		TXT_BP_LOCAL,
		TXT_BP_FM_DV_WEAK,
		TXT_BP_ACDS_GATEWAY,
		TXT_BP_GUARD,
		TXT_BP_SIMPLEX146520,
		TXT_BP_ATV,
		TXT_BP_ACDS,
		TXT_BP_VOICE_GATEWAY,
		TXT_BP_NARROW_EME,
		TXT_BP_EME_WEAK,
		TXT_BP_FM_WIDE,
	};
	static const ui_text_id_t reasons[] = {
		TXT_BP_NOT_DATA,
		TXT_BP_NOT_DV,
		TXT_BP_NOT_TONE,
		TXT_BP_NOT_FM,
		TXT_BP_NARROW_CHANNELS,
	};
	const char *nl = message;
	while (*nl && *nl != '\n') nl++;
	if (!*nl || len < (size_t)(nl - message) + 3) return message;
	char region = message[len - 1];
	if (region < '1' || region > '3') return message;
	const char *first = notice_part(message, nl - message, segments, sizeof segments / sizeof segments[0]);
	const char *second = notice_part(nl + 1, len - (size_t)(nl - message) - 2, reasons, sizeof reasons / sizeof reasons[0]);
	if (!first || !second || strlen(first) + strlen(second) + 3 > sizeof out) return message;
	strcpy(out, first);
	size_t pos = strlen(out);
	out[pos++] = '\n';
	strcpy(out + pos, second);
	pos += strlen(second);
	out[pos++] = region; out[pos] = 0;
	return out;
}
