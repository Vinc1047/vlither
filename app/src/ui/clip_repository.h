// The Clip Repository in the game (the backend's clips.go): Trending, New, Top Clips and the player's own uploads,
// on the Community Leaderboards page; a clip's window with its player, votes, settings and comments, opened from
// anywhere (a card, a chat message, My Clips); and the card a clip shared in a chat shows.
#ifndef CLIP_REPOSITORY_H
#define CLIP_REPOSITORY_H
#include <thermite.h>

// The Repository, drawn into the current window (the Community Leaderboards page's board).
void ui_clip_repository(tenv* env);
// Account-owned uploads, embedded in My Clips without public sorting tabs.
void ui_clip_my_uploads(tenv* env);
void ui_battle_domes(tenv* env);
// The Repository in a window of its own (My Clips' button).
void ui_clip_repository_open(void);
// Public clips uploaded since the player last looked at the Repository (for the social window's bubble).
int ui_clip_unseen(void);
// Hover previews: local clips after half a second; Repository clips after two seconds.
void ui_clip_preview_hover(const char* local_path, const char* key);
// Opens a clip's window.
void ui_clip_open(const char* key);
// The same by its number (from a notification about the player's clip).
void ui_clip_open_id(unsigned id);
// Every frame, over everything else: the clip's window while it is open.
void ui_clip_window(tenv* env);
// A shared clip's card in a chat message; a click opens it.
void ui_clip_chat_card(tenv* env, const char* key, const char* title, const char* victim, int score, float seconds);
// A game server's page (server_stats.inc): its players, busiest hours, clans, rivalless hours and MVPs.
void ui_server_stats_open(const char* server);
// Releases the pictures and the player (at exit).
void ui_clip_destroy(tenv* env);
void ui_clip_reset_backend(tenv* env);
#endif
