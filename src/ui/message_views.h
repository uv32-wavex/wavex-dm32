// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "route.h"

void text_draw(int full);
void text_key(int key);
void text_elapsed(uint32_t ms);
void text_compose(const char *text);	// what TEXT opens with in its line, to read and send with OK
void text_and_chats_refresh(void);
void chats_enter(void);
void chats_draw(void);
void chats_key(int key);
int chats_back(void);
int chats_unread(void);
void chats_open_contact(uint32_t peer, int group);
void chats_open_dmr(const char *from, const char *text);

void inbox_draw(int full);
void inbox_key(int key);
int inbox_back(void);
void msgs_draw(void);
void msgs_key(int key);
void msgs_back(ui_app_t app);
void msgs_reset_origin(void);
int msgs_should_return(ui_app_t app);
void msgs_publish_clock(uint32_t ms);

void pager_open(void);
void pager_draw(void);
void pager_key(int key);
int pager_back(void);
void pager_restore(void);
int pager_refresh(void);
