#ifndef TITLE_SCREEN_H
#define TITLE_SCREEN_H

#include <thermite.h>
#include <stddef.h>
#include "../game/user_settings.h"

void ui_title_screen_init(tenv* env);
// Text glowing in a rank's colour with a band of light running along it (effects: Enhanced Visuals), as the
// server list's addresses.
void ui_glow_text(const char* text, const float color[3], bool effects);
void ui_title_screen(tenv* env);
// The Community Leaderboards page, a screen of its own (COMMUNITY_BOARDS).
void ui_community_boards(tenv* env);
// Opens that page on a board (0 the servers, 4 the Clip Repository).
void ui_community_boards_open(tenv* env, int board);
// Adds play time to a listed server; feeds the most-played stars.
void ui_title_screen_record_play(const char* address, double seconds);
void ui_title_screen_destroy(tenv* env);
// The main menu's server list, for other screens that pick a server: how
// many there are, and one's address (and its short name through id, "" when it has none).
int ui_title_screen_server_count(void);
const char* ui_title_screen_server(int index, const char** id);

// The favourite servers and last used names (and the name in the input) as the JSON kept with the social
// account; 0 when they do not fit in size. Applying one replaces this PC's and saves them.
size_t ui_title_screen_account_prefs(const user_settings* usrs, char* out, size_t size);
void ui_title_screen_apply_account_prefs(user_settings* usrs, const char* json, size_t length);

#endif