// SPDX-License-Identifier: GPL-3.0-or-later
#include "tick.h"
#include "ui.h"

void ui_tick(uint32_t ms)
{
	// Services can change the active screen or paint a banner. Keep overlay expiry
	// before status/live redraws and leave the elapsed-time gates with their owners.
	ui_tick_start(ms);
	ui_tick_input_and_inbox(ms);
	ui_tick_activity(ms);
	ui_tick_radio_feedback(ms);
	ui_tick_fm_rds(ms);
	ui_tick_idle(ms);
	ui_tick_clock_app(ms);
	ui_tick_location(ms);
	ui_tick_tx_display(ms);
	ui_tick_toast(ms);
	ui_tick_status(ms);
	ui_tick_live(ms);
	ui_tick_second(ms);
}
