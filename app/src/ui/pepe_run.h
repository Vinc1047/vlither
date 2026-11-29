// Pepe Run: the minigame above the connecting screen's loading bar (game/loop.c), shown from the third failed
// connection attempt on. A Chrome-dino style runner: Pepe jumps bananas, rocks, cones, crates and water pits,
// runs over hills that grow as he goes, through day and night; a duck carries him now and then (faster, and it
// takes one hit for him), and hearts let him get up again after a fall.
#ifndef PEPE_RUN_H
#define PEPE_RUN_H
#include "../user.h"

// Runs and draws one frame of it in min..max (in the current ImGui window).
void pepe_run_frame(tenv* env, ImVec2 min, ImVec2 max);
// The same over a wider box: the road's view starts at origin_x (where Pepe keeps his place); left of it, the road
// behind him.
void pepe_run_frame_from(tenv* env, ImVec2 min, ImVec2 max, float origin_x);
// It is no longer shown (connected and entered, cancelled): a run in progress is kept, to Continue next time.
void pepe_run_hide(void);
// Whether a run is going on (not the title, a game over or a saved run waiting).
bool pepe_run_playing(void);
// Paused: drawn, but nothing moves and it takes no input (the "Connected!" prompt over it).
void pepe_run_set_paused(bool paused);
// Paused by the player (a name in the leaderboard clicked): it waits for a click in it or Space.
void pepe_run_pause(void);
float pepe_run_score(void);
// Pepe himself (his first running frame) in min..max: the Pepe Runner play mode's icon.
void pepe_run_icon(ImDrawList* draw, ImVec2 min, ImVec2 max);
// The global boards beside the game and where results go (game/loop.c sets them; the social code has both):
// board draws the top tens in min..max and says whether a name was clicked (the game then pauses); report sends a
// run's score and the seconds played since the last report.
void pepe_run_set_hooks(bool (*board)(ImVec2 min, ImVec2 max), void (*report)(int score, int seconds));
// Its save (coins, upgrades, stats, daily challenges) kept with the account: push sends this game's (JSON and its
// revision); received is the account's (json NULL: none yet), for account (the signed-in player's id).
void pepe_run_set_sync(void (*push)(const char* json, long long rev));
void pepe_run_sync_received(const char* json, long long rev, unsigned account);
bool pepe_run_sync_linked(void);
// The look of its shop (after a fall, and from the title): the Social theme's begin and end (ui/social_ui.h).
void pepe_run_set_theme(ImGuiStyle (*begin)(void), void (*end)(ImGuiStyle saved));
// The whole screen while the game goes on behind the run (game/loop.c): the run at the top, what the bot is
// doing and the buttons under it, and at the bottom a window onto the game. *camera_offset: how far below the
// screen's middle the game should draw the snake, so it shows in that window (0 when not live).
typedef struct pepe_run_screen_info {
  bool prompt;    // just connected: "Connected to Server! Bot Enabled", Enter Server or Continue Playing
  bool live;      // connected (else the bot is joining again)
  bool bot_died;  // the last game ended in the bot's death
  int score, last_score, rank, players;
} pepe_run_screen_info;
enum { PEPE_RUN_NOTHING, PEPE_RUN_ENTER, PEPE_RUN_KEEP_PLAYING };
int pepe_run_screen(tenv* env, const pepe_run_screen_info* info, float* camera_offset);
// Which art it uses: 0 classic (the running Pepe), 1 duck ride (the rider's look). Kept with its scores.
// The Pepe Dev Workbench (game/debug_menu.c, developers only): every tunable value, live; shipping sends them to the
// social server as everyone's defaults, which come back to every game through pepe_run_tuning_shipped.
typedef struct pepe_tuning_field { const char* key; const char* section; float* value; float* shipped; const float* factory; float low, high; const char* format; } pepe_tuning_field;
int pepe_run_tuning_count(void);
const pepe_tuning_field* pepe_run_tuning_field(int i);
void pepe_run_tuning_shipped(const char* key, float value);
// Paused for the public by the developers (the social server's /v1/pepe-run/tuning "paused"; developers are never
// told so): the game is not drawn, a line says it is paused.
void pepe_run_set_public_paused(bool paused);
// Whether Pepe Runner may be offered: the social server said it is on (or the player is a developer).
bool pepe_run_available(void);
void pepe_run_tuning_revert(void);
void pepe_run_tuning_factory(void);
int pepe_run_tuning_json(char* out, int size);
#define PEPE_RUN_ART_CLASSIC 0
#define PEPE_RUN_ART_DUCK 1
int pepe_run_art(void);
void pepe_run_set_art(int art);
// A player's Pepe (the Pepe Runner leaderboard's look column) in min..max: outfit = shoes, pants, shirt, hat levels
// (0 none), accessory (-1 none), as kept in their save.
void pepe_run_draw_look(ImDrawList* draw, ImVec2 min, ImVec2 max, const int outfit[4], int accessory);
#endif
