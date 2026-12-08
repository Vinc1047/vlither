/*
 * File:   app/src/network/community_leaderboard.h
 * Author: Vinc1047
 * Added:  before 2026-12-05
 * Last Edited by: Vinc1047 [2026-12-07]
 *
 * Notes:
 *  - Top Scores, Top Clans and the observers' leaderboard as the client reads them; score_board_entry mirrors
 *    the backend's ScoreBoardEntry (client: Game Client, game_client.go).
 */
#ifndef COMMUNITY_LEADERBOARD_H
#define COMMUNITY_LEADERBOARD_H
#include <stdbool.h>
#include <thermite.h>
#include "../external/mongoose.h"
#include "../constants.h"
#include "../social/social_service.h"
#define COMMUNITY_LEADERBOARD_MAX_SERVERS 512 /* was 32: the observers watch every server (142 in 2026-11), all listed */
#define COMMUNITY_LEADERBOARD_MAX_ENTRIES 10
#define COMMUNITY_SERVER_KEY_LEN 32
typedef struct community_leaderboard_entry { int place; int score; char nickname[MAX_NICKNAME_LEN + 1]; } community_leaderboard_entry;
// The leaderboard is the social server's own: its observers (one snake on each game server) read every
// server's top ten and player count, and GET /v1/leaderboard hands out the latest reading of each.
// last_updated: when the observer read this server, by the social server's clock. region: the continent the
// game server is in (as the social regions: 1 Africa .. 6 Oceania, 0 unknown), with its country.
typedef struct community_leaderboard_server { char server_key[COMMUNITY_SERVER_KEY_LEN]; int total_players; community_leaderboard_entry entries[COMMUNITY_LEADERBOARD_MAX_ENTRIES]; int entry_count;
  long long last_updated; int region; char country[3];
  bool trending; /* the most trending server of its region (most players with the best top ten): its fire */ } community_leaderboard_server;
// server_now: the social server's time when it answered; fetched_at: this computer's time then. Together they
// give a reading's age without trusting this computer's clock.
typedef struct community_leaderboard { community_leaderboard_server servers[COMMUNITY_LEADERBOARD_MAX_SERVERS]; int server_count; double last_request_at; double last_success_at; bool refreshing; char status[96];
  long long server_now, fetched_at; bool answered; } community_leaderboard;
void community_leaderboard_init(community_leaderboard* leaderboard);
void community_leaderboard_poll(tenv* env);
void community_leaderboard_refresh(tenv* env);
// How many seconds ago the server's list was read; -1 when that is not known.
long long community_leaderboard_age(const community_leaderboard* leaderboard, const community_leaderboard_server* server);
// The Top Scores board: the best score of each player today, this week or this month (period 0, 1, 2; UTC,
// weeks from Monday), from the players' own reports and the observers' top tens. GET /v1/score-board.
// account: a registered player's (handle with it); reserved: a reserved account's (reserved_name its name);
// neither: a player without an account, known by the snake name alone.
#define SCORE_BOARD_ENTRIES 500 /* a page is 100; Load more adds the next ones */
#define SCORE_BOARD_PAGE 100
#define SCORE_BOARD_MARKS 11
#define SCORE_BOARD_FLOOD_NAMES 12
typedef struct score_board_entry { char name[MAX_NICKNAME_LEN + 1]; int score; char server[COMMUNITY_SERVER_KEY_LEN]; int region; long long at;
  unsigned account, reserved; char handle[32], reserved_name[32]; bool live, botted, anonymous; /* botted: made while its server was flooded with bots */
  char multi_tag[15]; /* the unclaimed account plays for more than one clan: the tag in front of reserved_name, where its [+] goes (backend reserved_clans.go) */
  char played_as[MAX_NICKNAME_LEN + 1]; /* the snake name it was played under, when shown under another name and not hidden (score details) */
  char key[40]; /* which player it is, for the developers (the backend's ScoreRecord.identity) */
  char record[96]; /* which record this entry is (ScoreRecord.ref): a [BOTTED] tag comes off it alone */
  /* The flood a botted entry was made in, when the backend still has it: its first and last sighting, the most bots
     of one name seen at once and their names. */
  long long flood_start, flood_end; int flood_peak, flood_name_count; char flood_names[SCORE_BOARD_FLOOD_NAMES][MAX_NICKNAME_LEN + 1];
  bool rivalless; score_flags flags; /* [RIVALLESS]: made mostly without rivals; flags: the entry's flags, both tags */
  /* The other boards (SCORE_KIND_*): a total's number of games; the seconds of a longest game or to a quickest mark
     (mark: that score); estimated: timed by the observers from when they first saw the snake. */
  int games, mark; long long seconds, longest; bool estimated, rough; /* rough: [ROUGH], too little of the game was seen to time it well */
  int place; /* a search's result: its place on the whole board (1 the first), 0 otherwise */
  bool quick_proof; /* Quickest Rankers: this goal has a proof or a retained expiry summary. */
  unsigned char client; bool client_hidden; /* Game Client (backend game_client.go): 1 PC, 2 Mobile, 3 Extension, 4 3rd party, 5 Vlither (old report); hidden by its player */ } score_board_entry;
// period 3: one past day's board (day: its start, UTC), chosen in the calendar; the backend keeps 62 days.
#define SCORE_BOARD_DATE 3
#define CLAN_BOARD_ALL_TIME 4
#define SCORE_BOARD_ALL_TIME 4 /* all time */
// Which board of Top Scores: each game's score, each player's games added up, the quickest to each score goal
// (backend quickMarks), each player's time played and longest game (Game Time), and Top10 Domination: a row for each
// place of the top tens, whoever held it the longest of those not on a row above (mark: the place, 1 to 10; seconds:
// the time held there; longest: the longest hold without a break).
enum { SCORE_KIND_HIGHEST, SCORE_KIND_TOTAL, SCORE_KIND_QUICKEST, SCORE_KIND_TIME, SCORE_KIND_DOMINATION };
#define SCORE_BOARD_DAYS_KEPT 62
typedef struct score_board { score_board_entry entries[SCORE_BOARD_ENTRIES]; int count; int period, region; long long day; bool refreshing, answered; char status[96];
  double last_request_at; long long server_now, fetched_at;
  /* kind: SCORE_KIND_*; mark: Quickest Rankers' opened score goal (0: the first few of each); marks and mark_players:
     each goal and how many players reached it. */
  int kind, mark, order; int marks[SCORE_BOARD_MARKS], mark_players[SCORE_BOARD_MARKS], mark_count; bool appending;
  char search[33]; /* the player search these entries answer ("" for none) */
  bool approved; /* asked for with Show Approved only */ } score_board;
const score_board* score_board_get(void);
// Asks for that period and region when it is not the one shown, or when the one shown is a minute old.
void score_board_poll(tenv* env, int period, int region);
// The day period SCORE_BOARD_DATE asks for: its start (UTC).
void score_board_set_day(long long day);
// The board asked for (SCORE_KIND_*) and, for Quickest Rankers, the goal opened (0 for none); for Game Time, order 1
// sorts by the longest game.
void score_board_set_kind(int kind, int mark, int order);
// The player search of Highest Scores, Total Score and Game Time (a snake name, @handle or unclaimed account's name
// that has it; "" for none): asked for at the next poll, each found player with its place on the whole board.
void score_board_set_search(const char* text);
// Show Approved only: the boards (and an opened player's games) without the entries tagged [BOTTED] or [RIVALLESS];
// Total Score and Game Time add up approved games alone.
void score_board_set_approved(bool approved);
// One player's games on Total Score and Game Time (their row opened): key is their entry's key, period and region the
// board's. Fifty at a time; more adds the next fifty.
#define SCORE_GAMES_MAX 500
typedef struct score_games { char key[40]; int period, region; long long day; score_board_entry entries[SCORE_GAMES_MAX]; int count, total; bool refreshing, answered, appending, approved; } score_games;
const score_games* score_games_get(void);
void score_games_poll(tenv* env, const char* key, int period, int region, bool more);
// The next page of the opened goal's list, added to the entries shown.
void score_board_more(tenv* env);
// Asks again at the next poll (an admin changed a reserved account).
void score_board_invalidate(void);
// The reserved accounts that can be claimed (social_service.h), sent with the board so a player who is signing
// up can find theirs. count: how many.
struct social_reserved;
const struct social_reserved* score_board_reserved(int* count);
// The Top Clans board (GET /v1/clan-board): per clan, the players who played under its tag in the period (0 day,
// 1 week, 2 month, SCORE_BOARD_DATE a day of the calendar) and their games over 50k, 100k and 300k. team: a
// Vlither-Social clan's id; claimable: a clan the admins made for one that has none here. Two slots: 0 the
// board's own tab, 1 a clan's dashboard (this month, every region).
#define CLAN_BOARD_ENTRIES 100
#define CLAN_BOARD_CLAIMABLE 64
// mvp_*: who played the clan's best game ever (an account's handle, an unclaimed account's name), and its score.
// points: what the board ranks by; today_score: the clan's players' scores today, all together.
typedef struct clan_board_entry { char key[12], tag[15], name[64], tags[4][15]; int tag_count; unsigned color; bool has_color; int points; long long today_score, total_score; /* total_score: every point its games made, all time */ char mvp_name[32], mvp_handle[32], mvp_reserved_name[32]; unsigned mvp_account, mvp_reserved; int mvp_score; long long mvp_contribution; float mvp_percent; unsigned team, claimable; int players, games, score_50k, score_100k, score_300k, best;
  int invalid; /* its games in the period left out of its score: [BOTTED] or [RIVALLESS] (clan_invalid_want) */
  long long invalid_points; float invalid_share; /* their points together, and that as a % of all its games' points then */
  int region; /* the clan's region (1 to 6), 0 none */
  int real_points, nerfed_points, lost_points; int level; /* a Vlither-Social clan's level (backend clan_levels.go) */ /* of points: its clean games' and its [RIVALLESS]-only games' (at 10% of their score) */ } clan_board_entry;
typedef struct clan_board_claimable { unsigned id; char name[64], tag[15], tags[2][15]; int tag_count; unsigned color; bool has_color; int region; /* 1 to 6, 0 not set */ unsigned paused; /* the Vlither-Social clan of its tag it is paused for (backend clan_twins.go), 0 none */ char paused_tag[15], paused_name[64]; } clan_board_claimable;
typedef struct clan_board { clan_board_entry entries[CLAN_BOARD_ENTRIES]; int count; clan_board_claimable claimable[CLAN_BOARD_CLAIMABLE]; int claimable_count;
  int period, region; long long day; bool refreshing, answered; char status[96]; double last_request_at; } clan_board;
// Asks for that period, region and day when it is not the one held, or when the one held is a minute old.
const clan_board* clan_board_want(int slot, int period, int region, long long day);
void clan_board_invalidate(void);
// One clan's players (GET /v1/clan-board/players), Vlither-Social accounts first, then unclaimed accounts, then
// the others. Slots as above.
#define CLAN_PLAYERS_PAGE 25
// other: the clan's Other Members, the snakes without an account whose games are no longer kept (backend clan_archive.go).
typedef struct clan_player { char key[64], name[32], handle[32], reserved_name[32], multi_tag[15]; unsigned account, reserved; int games, best, score_50k, score_100k, score_300k; long long contribution; float percent; bool other; } clan_player;
// tracked: every snake of the time (those in Other Members too; All Time, every one that ever played).
typedef struct clan_players { clan_player* list; int count, capacity, total, tracked, next_offset, request_offset; float median; bool more_requested, failed; char key[12]; int milestone, period, region; long long day; bool refreshing, answered; double last_request_at; } clan_players;
void clan_players_more(const clan_players* list);
const clan_players* clan_players_want(int slot, const char* key, int period, int region, long long day);
const clan_players* clan_milestone_players_want(const char* key,int period,int region,long long day,int milestone);
typedef struct clan_contribution { char name[32]; int score; long long at; bool flagged; score_flags flags; /* flagged: left out of the clan's score, and why */ } clan_contribution;
// One player's games for a clan, the latest first, CLAN_CONTRIBUTIONS_PAGE at a time (clan_contributions_more).
#define CLAN_CONTRIBUTIONS_PAGE 10
#define CLAN_CONTRIBUTIONS_MAX 300
typedef struct clan_contributions { clan_contribution games[CLAN_CONTRIBUTIONS_MAX]; int count, total, milestone, period, region; long long day; char clan[12], player[64]; bool answered, refreshing; double last_request_at; } clan_contributions;
const clan_contributions* clan_contributions_want(const clan_players* list, const char* player);
const clan_contributions* clan_milestone_games_want(const clan_players* list,const char* player,int milestone);
void clan_contributions_more(void);
// The proof of a flagged score (GET /v1/score-proof): what an observer saw of the server as it was flagged. The
// minimap (size by size dots, row by row from the top, highest bit first), the players, the top ten, and the
// snakes seen in the observer's last minute, of them how many bots. failed: none was kept.
// One look at a server (the record's, a flood's start or strongest): its minimap, players, bots seen and top ten;
// by_player: seen by the player's own game, not an observer; present: there is one.
typedef struct proof_view { char server[COMMUNITY_SERVER_KEY_LEN]; long long at; int size, players, snakes, bots, top_count;
  unsigned char bits[192 * 192 / 8]; char top_names[10][MAX_NICKNAME_LEN + 1]; int top_scores[10]; bool by_player, present; } proof_view;
// What set a flood off at one moment (backend FloodTrigger): the name, its different snakes at once and within 10 s,
// the server's players, those snakes (id, score, where in a world of radius grd), and the other names then.
#define FLOOD_TRIGGERS 8
#define FLOOD_SNAKES 32
#define FLOOD_OTHER_NAMES 8
typedef struct flood_trigger { long long at; char name[MAX_NICKNAME_LEN + 1]; int count, recent, players, grd, snake_count, other_count;
  int signals, required_signals, visible, aligned, skin_boost, held; float heading;
  bool has_convergence;
  double convergence_x, convergence_y;
  struct { int id, score; float x, y, heading; char name[MAX_NICKNAME_LEN+1], skin[16]; bool boost; } snakes[FLOOD_SNAKES]; char others[FLOOD_OTHER_NAMES][MAX_NICKNAME_LEN + 1]; int other_counts[FLOOD_OTHER_NAMES], other_recents[FLOOD_OTHER_NAMES]; } flood_trigger;
// failed: neither was kept. A [BOTTED] record's whole flood comes with it (has_flood).
typedef struct score_proof { char record[160]; bool answered, failed, expired; int retention_days; proof_view score;
  bool has_flood, unsure; long long flood_start, flood_end; int flood_peak, flood_peak_recent, players_before, players_peak, trigger_count;
  flood_trigger triggers[FLOOD_TRIGGERS]; proof_view flood_start_view, flood_peak_view;
  /* A Quickest Rankers goal proof (record "q:<mark>:" and its ref): the goal, when it was reached, the server at
     the start and at the finish. */
  bool quick; int quick_mark; long long quick_seconds; proof_view quick_start, quick_finish; } score_proof;
const score_proof* score_proof_want(const char* record);
// A flagged score's dispute (GET /v1/dispute, public, backend disputes.go): whether one was opened (one a score,
// ever), its state and, read only, its messages. again: ask anew (after opening one).
#define SCORE_DISPUTE_MESSAGES 64
typedef struct score_dispute_message { bool staff, system; char who[48]; char text[384]; long long created; } score_dispute_message;
typedef struct score_dispute { char record[160]; bool answered, failed, exists, open, approved, gone; char reason[128], opener[32];
  score_dispute_message messages[SCORE_DISPUTE_MESSAGES]; int count; } score_dispute;
const score_dispute* score_dispute_want(const char* record, bool again);
// A Quickest Rankers game's growth to its goal (GET /v1/score-growth), asked for once its time is clicked: seconds from
// its start and the points made by then, the last at the goal. estimated: timed by the observers from their first
// sighting; detailed: more was kept than the moments it reached each goal; failed: the game is no longer kept.
#define SCORE_GROWTH_POINTS 64
typedef struct score_growth { char record[96]; int mark, count, base, seconds[SCORE_GROWTH_POINTS], points[SCORE_GROWTH_POINTS]; bool estimated, detailed, answered, failed; } score_growth;
const score_growth* score_growth_want(const char* record, int mark);
// A game's client its player hides (GET /v1/score-client, signed in): only admins and that player are told.
typedef struct score_client { char record[96]; int client; bool answered, failed; } score_client;
const score_client* score_client_want(const char* record, const char* token);
// A clan's Insights for a period (GET /v1/clan-insights, signed in): its average daily points, the average player's
// share of its score, a player's play time on a day they play and a game's length (seconds). refused: the clan keeps
// them to its members. period as the clan board's (0 day, 1 week, 2 month, CLAN_BOARD_ALL_TIME).
typedef struct clan_insights { char key[12]; int period; double daily_points, contribution, play_per_day, game_length, infractions; int players, games, infraction_games; /* infractions: % of its 10k+ games tagged and not approved, of infraction_games */ bool answered, failed, refused, revealed; double asked_at; } clan_insights;
const clan_insights* clan_insights_want(const char* key, int period, const char* token);
// A clan's Discarded Scores (GET /v1/clan-board/invalid&group=1): its games in the period left out of its score.
// The totals (points discarded, all the points of its games then, entries), the players who have any, most
// points first, CLAN_INVALID_PAGE at a time (clan_invalid_more_players), and the games of the one player opened
// (clan_invalid_open_player), the latest first, also a page at a time (clan_invalid_more_games). Each game with
// why (reasons: 1 [BOTTED], 2 [RIVALLESS]) and its record's flags.
#define CLAN_INVALID_PAGE 10
#define CLAN_INVALID_PLAYERS 300
#define CLAN_INVALID_GAMES 300
typedef struct clan_invalid_score { char name[32], handle[32], reserved_name[32]; unsigned account, reserved; int score, reasons; long long at; score_flags flags; } clan_invalid_score;
typedef struct clan_invalid_player { char key[64], name[32], handle[32], reserved_name[32]; unsigned account, reserved; int count; long long points; } clan_invalid_player;
typedef struct clan_invalid_scores { long long points, total_points, counted; /* counted: what of them still counts (10% of the [RIVALLESS]-only) */ int entries, hidden; /* hidden: entries under 10k, counted but not listed */
  clan_invalid_player players[CLAN_INVALID_PLAYERS]; int player_count, players_total; bool players_loading;
  char player[64]; clan_invalid_score games[CLAN_INVALID_GAMES]; int game_count, games_total; bool games_loading, games_answered;
  char key[12]; int period, region; long long day; bool answered, asked; } clan_invalid_scores;
const clan_invalid_scores* clan_invalid_want(const char* key, int period, int region, long long day);
void clan_invalid_more_players(void);
// Opens that player's games ("" closes them).
void clan_invalid_open_player(const char* player);
void clan_invalid_more_games(void);
// Asks again from the start (a developer approved one of them).
void clan_invalid_invalidate(void);
// A player's games of at least mark (50000, 100000 or 300000) among the backend's kept records (days of them),
// the latest first, with their flags (GET /v1/player-games). account, or else reserved (an unclaimed account).
#define PLAYER_GAMES_MAX 200
typedef struct player_game { char name[32], server[COMMUNITY_SERVER_KEY_LEN]; int score; long long at; bool flagged; score_flags flags; } player_game;
// private_count: of the kept ones, how many were played anonymously (counted on the profile, never listed).
// B5: asked 10 at a time (limit, player_games_more adds 10); total: how many the backend has, 0 from an old backend.
// One list per mark is kept for the same player, so going back to a milestone shows it at once.
#define PLAYER_GAMES_PAGE 10
typedef struct player_games { player_game games[PLAYER_GAMES_MAX]; int count, mark, days, private_count, limit, total; unsigned account, reserved; bool refreshing, answered; double last_request_at; } player_games;
const player_games* player_games_want(unsigned account, unsigned reserved, int mark);
void player_games_more(unsigned account, unsigned reserved, int mark);
// The total of a list already asked for, -1 when there is none (nothing is asked for).
int player_games_known(unsigned account, unsigned reserved, int mark);
// Asks again at the next want (an approval changed the flags).
void player_games_invalidate(void);
typedef struct clan_board_art {unsigned id;bool has_icon,has_banner;uint32_t icon[64*64],banner[512*128];} clan_board_art;
const clan_board_art* clan_board_art_want(unsigned id);

// Clan Leagues (backend clan_leagues.go, GET /v1/clan-leagues): a second clan ranking beside Top Clans. 14-day seasons;
// leagues 0 Bronze, 1 Silver, 2 Gold, 3 Diamond. token: the signed-in player's (the developers see the leagues while
// the Developer page keeps them from the public), "" for none.
// Whether to show the Classic / Leagues switch: -1 not known yet (asked), 0 hidden, 1 shown.
int clan_leagues_visible(const char* token);
#define CLAN_LEAGUE_ROWS 200
// stash, quest_points: the reward the clan would get if the season ended now. next: the league its points take it to.
typedef struct clan_league_row { char key[12], tag[15], name[64]; unsigned team, claimable, color; bool has_color; int region, level, league, next, points, place, stash, quest_points, season_players; } clan_league_row;
typedef struct clan_leagues { clan_league_row rows[CLAN_LEAGUE_ROWS]; int count, season, region; long long start, end, now; bool preseason;
  int up[3], stay[3], minimum; /* per league from Silver */
  bool refreshing, answered, failed; double last_request_at; } clan_leagues;
// The season being played in a region (0 every clan).
const clan_leagues* clan_leagues_want(int region, const char* token);
// The closed seasons (Seasonal Winners), newest first: per region group, each league's first three and the moves.
#define CLAN_SEASONS_MAX 40
#define CLAN_SEASON_GROUPS 7
#define CLAN_SEASON_MOVES 24
typedef struct clan_season_standing { char tag[15], name[64]; unsigned color; bool has_color; int points, participants; } clan_season_standing;
typedef struct clan_season_group { int region; clan_season_standing top[4][3]; int top_count[4], clans[4]; struct { char tag[15]; int from, to; } moves[CLAN_SEASON_MOVES]; int move_count; } clan_season_group;
typedef struct clan_season { int number; long long start, end; clan_season_group groups[CLAN_SEASON_GROUPS]; int group_count; } clan_season;
typedef struct clan_season_history { clan_season seasons[CLAN_SEASONS_MAX]; int count, total; bool refreshing, answered, failed, more_requested; double last_request_at; } clan_season_history;
const clan_season_history* clan_season_history_want(const char* token);
// Ten older seasons more, at the next want.
void clan_season_history_more(void);
// Asks again at the next want (the Refresh button).
void clan_leagues_invalidate(void);

// An unclaimed account playing for more than one clan (its [+]): its clans of the last 30 days, the clan of the page
// it was clicked on first, each with its last games (backend reserved_clans.go, GET /v1/clan-board/players?reservedClans=).
#define RESERVED_CLANS_MAX 8
#define RESERVED_CLAN_GAMES 3
typedef struct reserved_clan_game { char name[MAX_NICKNAME_LEN + 1], server[COMMUNITY_SERVER_KEY_LEN]; int score; long long at; } reserved_clan_game;
typedef struct reserved_clan_games { char key[12], tag[15], name[64]; reserved_clan_game games[RESERVED_CLAN_GAMES]; int game_count; } reserved_clan_games;
typedef struct reserved_clans { unsigned reserved; char clan[12]; reserved_clan_games clans[RESERVED_CLANS_MAX]; int count; bool refreshing, answered, failed; } reserved_clans;
// Asks for that account's clans (again when another account or clan is asked for); the answer at a later want.
const reserved_clans* reserved_clans_want(unsigned reserved, const char* clan, const char* token);

// Clan achievements (backend clan_achievements.go, GET /v1/clan-achievements, feature set 4 K2/A6). key: "t<id>" a
// Vlither clan, "c<id>" a claimable one. Stages per achievement: Bronze first, 1 to 4 of them. A player's stage 0-4
// per achievement in the list's order. metrics: what each achievement counts, by its metric number, in English.
#define CLAN_ACH_MAX 30
#define CLAN_ACH_PLAYERS 120
#define CLAN_ACH_METRICS 8
typedef struct clan_ach { unsigned id; char name[40]; int metric, stage_count; long long stages[4]; bool is_default; } clan_ach;
typedef struct clan_ach_player { unsigned account, reserved; char name[64]; long long values[CLAN_ACH_MAX]; unsigned char stages[CLAN_ACH_MAX]; } clan_ach_player;
typedef struct clan_achievements { char key[16]; clan_ach list[CLAN_ACH_MAX]; int count; clan_ach_player players[CLAN_ACH_PLAYERS]; int player_count;
  char metrics[CLAN_ACH_METRICS][32]; int metric_count, slots, max_slots, slot_cost; bool hidden, can_edit, claimable;
  bool refreshing, answered, failed; double last_request_at; } clan_achievements;
const clan_achievements* clan_achievements_want(const char* key, const char* token);
// Asks again at the next want (after a save, delete, slot or privacy change).
void clan_achievements_invalidate(void);
// A player's badges for their profile (?account=): every clan achievement they reached a stage of. former: greyed.
#define CLAN_BADGES_MAX 40
typedef struct clan_badge { char tag[15], clan_name[64], name[40]; int metric, stage; long long value; bool former; } clan_badge;
typedef struct clan_badges { unsigned account; clan_badge list[CLAN_BADGES_MAX]; int count; bool hidden, refreshing, answered; double last_request_at; } clan_badges;
const clan_badges* clan_badges_want(unsigned account, const char* token);

#endif
