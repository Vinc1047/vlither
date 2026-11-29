#ifndef GAME_DATA_H
#define GAME_DATA_H

#include <thermite.h>

#include "../external/mongoose.h"
#include "../network/community_leaderboard.h"
#include "snake.h"
#include "game_kill_counter.h"
#include "food.h"
#include "prey.h"
#include "sbot.h"

typedef struct default_skin_data {
  vec3s ec;
  vec3s ppc;
  float pr;
} default_skin_data;

typedef struct leaderboard {
  struct {
    char nickname[MAX_NICKNAME_LEN + 1];
    int score;
    int cv;
  } entries[NUM_LEADERBOARD_ENTRIES];
} leaderboard;

typedef struct accessory_data {
  vec4s uv;
  float sc;
  float of;
} accessory_data;

typedef struct game_data {
 game_kill_counter own_kills;
 char result_game_id[33],result_server[32];
 int64_t result_started;
 unsigned result_snake,result_owner;
 bool result_death_seen,result_social_death_seen;
#ifdef VLITHER_OBSERVER_ROUTES
  uint32_t observer_lifetimes[65536];
  // When the server's last message arrived (time()): the BattleDome observer pauses its timers once it goes quiet.
  long long observer_heard_at;
  uint64_t observer_heard_ms; // Monotonic packet time for optional steering safety.
#endif
  screen curr_screen;
  conn_status conn;
  
  uint8_t default_skins[NUM_DEFAULT_SKINS][64];
  char ntl_cg_map[NUM_COLOR_GROUPS];
  vec4s cg_uvs[NUM_COLOR_GROUPS];
  vec3s cg_colors[NUM_COLOR_GROUPS]; // original rgbs
  accessory_data accessories[NUM_ACCESSORIES];
  vec3s cg_glow_colors[NUM_COLOR_GROUPS]; // glow color rgbs
  bool cg_colors_ct[NUM_COLOR_GROUPS]; // original rgbs' contrasts
  float worm_effect[WORM_EFFECT_LEN]; // skin effect for default skins
  float fsz[NUM_FOOD_SIZES]; // food sizes
  float psz[NUM_PREY_SIZES]; // prey sizes
  default_skin_data dfs[NUM_DEFAULT_SKINS + 1]; // + 1 for custom skin
  int u_m[7];
  char observer_join_name[1024]; // BattleDome wire name; empty for ordinary clients.
  sbot bot;
  struct {bool mouse_held,valid;float raw_x,raw_y,last_x,last_y,angle;int snake_id;double at;} steering;
  bool background_join_bot; // temporary protection after spawning while the PC window is unfocused
  // The game goes on behind Pepe Run (game/loop.c): the bot plays, the player's keys and mouse are the minigame's.
  bool minigame_bot;

  vec4s SHADOW_UV;
  vec4s CURSOR_UV;
  vec4s SKIN_LESS_UV;

  struct mg_mgr network_manager;
  struct mg_connection* connection;
  community_leaderboard community_leaderboard;

  bool restart_req;
  bool closed;

  struct {
    bool local_world;
    float local_vision_radius;
    float grd;
    float sector_size;
    float ssd256;
    float spangdv;
    float nsp1;
    float nsp2;
    float nsp3;
    float mamu;
    float mamu2;
    float cst;
    float default_msl;
    float flux_grd;
    float real_flux_grd;
    float view_xx;
    float view_yy;
    float lview_xx;
    float lview_yy;
    float lfsx;
    float lfsy;
    float lfcv;
    float lfvsx;
    float lfvsy;
    float gsc;
    float lag_mult;
    float etm;
    double tick_time_sec; // Per-game high precision clock; reset across menus/reconnects.
    float ltm;
    float ctm;
    float vfr;
    float avfr;
    float last_ping_mtm;
    float last_accel_mtm;
    float last_e_mtm;
    float fps_etm;
    float fps_ltm;
    double fr;
    float bpx1;
    float bpy1;
    float bpx2;
    float bpy2;
    float fpx1;
    float fpy1;
    float fpx2;
    float fpy2;
    float ping_follow;
    float ms_zoom;
    float lkstm;

    double play_etm;

    int lsxm;
    int lsym;
    int mmsz;
    int flx_tg;
    int flux_grd_pos;
    int mscps;
    int protocol_version;
    int lfesid;
    int lsang;
    int vfrb;
    int frames;
    int fps;
    int cping;
    int ping;
    int ping_average;
    int previous_ping;
    int ping_samples;
    int ping_trend;
    int score;
    int lb_pos;
    int rank;
    int slither_count;
    int kills;
    int snake_id;
    int kd_l_frb;
    int kd_r_frb;

    float* fmlts;
    float* fpsls;
    
    float pings[PING_SAMPLE_COUNT];
    float xfas[GD_EEZ];
    float afas[GD_AFC];
    float flxas[GD_FLXC];
    float flux_grds[GD_EEZ];
    float smus[GD_SMUC];
    float p12[250];
    float pbx[32767];
    float pby[32767];
    float pba[32767];

    uint8_t pbu[32767];
    uint8_t mm_data[MAX_MINIMAP_SIZE * MAX_MINIMAP_SIZE];
    float mm_data_follow[MAX_MINIMAP_SIZE * MAX_MINIMAP_SIZE];

    snake* snakes;
    food* foods;
    prey* preys;
    body_part** pts_dp;
    gpt** gptz_dp;

    bool wfpr;
    bool lagging;
    bool md;
    bool wmd;
    bool dead;
    bool follow_view;
    bool mmgad;
    bool gotlb;

    leaderboard lb;
  } data;
} game_data;

void display_hotkeys(tuser_data* usr, float offset, font_size sz, float scale);

void recalc_sep_mults(game_data* gdata);
void set_mscps(game_data* gdata, int nmscps);
// The score of a snake of this many parts (sct) and fullness (fam), as the leaderboard computes it.
// sct comes from the server, so it is clamped into the score tables; 0 before the tables exist.
int game_score(game_data* gdata, int sct, float fam);

snake* get_snake(game_data* gdata, int id);
// Whether a snake looks like one of the server's own bots: its name ends with "(bot)", its skin is one colour,
// it wears no cosmetic and it was never seen boosting. A player who names themselves so but boosts or wears
// a cosmetic counts as real.
bool snake_is_bot(game_data* gdata, const snake* o);
// The live snakes on the screen now, the player's own left out, and how many of them are bots.
void count_seen_bots(game_data* gdata, int* snakes, int* bots);

int get_cg_id(game_data* gdata, char skin_code_cg_id);

void game_data_init(tenv* env);
void game_data_reset(tenv* env);
void game_data_destroy(tenv* env);

#endif
