/*
 * File:   app/src/game/preview_world.c
 * Author: Vinc1047
 * Added:  before 2026-12-06
 * Last Edited by: Vinc1047 [2026-12-06]
 *
 * Notes:
 *  - the small offline world behind the settings previews and the settings FPS probe (TEXT_PRESET_BENCHMARK)
 */
#include "skin_colors.h"
#include "preview_world.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "oef.h"
#include "redraw.h"
#include "../ui/social_ui.h"

void got_packet(tenv* env, uint8_t* a, int a_len);

// The little world: one snake that goes round in a figure of eight, and food for it to eat.
#define PREVIEW_SNAKE 4242
#define PREVIEW_POINTS 31
#define PREVIEW_FOODS 44
// The two rounds of the eight, in the game's own measure, and how far the game is zoomed in on them.
#define PREVIEW_ROUND 100.0f
#define PREVIEW_ZOOM 1.1f
static bool world_made;
static float editor_zoom=1;static bool editor_boost;
void preview_world_editor_controls(float zoom,bool boost){editor_zoom=fmaxf(.45f,fminf(2.8f,zoom));editor_boost=boost;}
// Counts the worlds made, so that what is timed from a world's start knows a new one.
static int world_number;
static float centre_x, centre_y;
// Where the snake is heading, how far round the present circle it is and which way that circle turns, and
// how far it went since the game was last told a new part of its body.
static float heading, turned, travelled;
static int turning;
static int food_number;
static uint32_t benchmark_random;
static const char* shown_id;
static bool benchmarking(void){return shown_id&&!strcmp(shown_id,"TEXT_PRESET_BENCHMARK");}
static unsigned preview_random(void){if(!benchmarking())return (unsigned)rand();benchmark_random=benchmark_random*1664525u+1013904223u;return benchmark_random>>1;}

static int shown_mode;
// The setting the world was made for: some need a world of their own (see world_make).
static const char* made_for;

#ifndef __ANDROID__
bool preview_world_benchmark_active(void) {
  return world_made && made_for && !strcmp(made_for, "TEXT_PRESET_BENCHMARK");
}
#endif

static bool showing(const char* id) { return shown_id && !strcmp(shown_id, id); }

// One step of a body part's length along the eight.
static void step(float length, float* x, float* y) {
  float turn = length / PREVIEW_ROUND;
  heading += turning * turn;
  turned += turn;
  if (turned >= PI2) { turned -= PI2; turning = -turning; }
  if (x) { *x += cosf(heading) * length; *y += sinf(heading) * length; }
}

static void put24(uint8_t* at, int value) { at[0] = value >> 16 & 255; at[1] = value >> 8 & 255; at[2] = value & 255; }
static int turn16(float angle) { angle = fmodf(angle, PI2); if (angle < 0) angle += PI2; return (int)(angle / PI2 * 65536) & 65535; }

static void add_food(tenv* env, float half_width, float half_height) {
  game_data* gdata = &env->usr->gdata;
  float size = 5 + preview_random() % 90 / 10.0f;
  tdarray_push(&gdata->data.foods,
               (&(food){.id = ++food_number,
                        .cv = preview_random() % NUM_COLOR_GROUPS,
                        .cv2 = GLM_MIN(NUM_FOOD_SIZES - 1, GLM_MAX(0, (int)floorf(NUM_FOOD_SIZES * size / 16.5f))),
                        .xx = centre_x + (preview_random() % 2001 / 1000.0f - 1) * half_width,
                        .yy = centre_y + (preview_random() % 2001 / 1000.0f - 1) * half_height,
                        .rsp = 3,
                        .rad = 1e-5,
                        .sz = size,
                        .lrrad = 1e-5,
                        .gfr = preview_random() % 64,
                        .gr = 0.65f + 0.1f * size,
                        .wsp = (2 * ((float)preview_random() / 2147483647.f) - 1) * 0.0225f}));
}

// The world is made the way a game is: by the messages a server would send, taken by the game's own code.
static void world_make(tenv* env) {
  tuser_data* usr = env->usr;
  game_data* gdata = &usr->gdata;
  user_settings* usrs = &usr->usrs;
  game_data_reset(env);
  if(benchmarking()){benchmark_random=0x6b8b4567u;food_number=0;}
  // The rules of a usual server (the size of the map, speeds, how sharply snakes turn, the length of a part).
  uint8_t rules[64] = {'a', 0, 128, 0, 1, 44, 1, 224, 0, 0, 48, 1, 169, 0, 50, 4, 176, 0, 33, 0, 28, 1, 174, PROTOCOL_VERSION, 42};
  got_packet(env, rules, 25);
  centre_x = centre_y = gdata->data.grd;

  // The snake, with its whole body laid out along the eight. It starts in the middle, going down.
  float part = gdata->data.default_msl, x = centre_x, y = centre_y;
  heading = PI / 2;
  turned = 0;
  turning = 1;
  travelled = 0;
  uint8_t spawn[160] = {0};
  int m = 0;
  spawn[m++] = 's';
  spawn[m++] = PREVIEW_SNAKE >> 8;
  spawn[m++] = PREVIEW_SNAKE & 255;
  int angle_at = m; m += 3;         // its angle, known once the body is laid out
  spawn[m++] = 48;                  // not turning
  int wanted_at = m; m += 3;
  spawn[m++] = 5780 >> 8; spawn[m++] = 5780 & 255;  // its speed, in thousandths
  put24(spawn + m, 16777215 / 2); m += 3;           // half way to its next part
  int skin_at=m;spawn[m++] = usrs->default_skin;
  int head_at = m; m += 6;
  spawn[m++] = 0;                   // no name
  spawn[m++] = 0;                   // no skin of its own in the message (see below)
  spawn[m++] = usrs->accessory;
  int body_at=m;put24(spawn + m, (int)(x * 5)); put24(spawn + m + 3, (int)(y * 5)); m += 6;
  for (int i = 1; i < PREVIEW_POINTS - 1; i++) {
    float before_x = x, before_y = y;
    step(part, &x, &y);
    // The message holds half units: the body is laid where the game will read it.
    int dx = (int)lroundf((x - before_x) * 2), dy = (int)lroundf((y - before_y) * 2);
    x = before_x + dx / 2.0f; y = before_y + dy / 2.0f;
    spawn[m++] = (uint8_t)(dx + 127); spawn[m++] = (uint8_t)(dy + 127);
  }
  step(part, &x, &y);
  int turn = turn16(heading);
  spawn[m++] = turn >> 8; spawn[m++] = turn & 255;
  put24(spawn + angle_at, (int)(turn / 65536.0f * 16777215));
  put24(spawn + wanted_at, (int)(turn / 65536.0f * 16777215));
  put24(spawn + head_at, (int)(x * 5)); put24(spawn + head_at + 3, (int)(y * 5));
  // Taken as any snake is, not as the start of a game (which would count as connecting to one).
  gdata->data.dead = false;
  got_packet(env, spawn, m);
  if(benchmarking())for(int i=1;i<24;i++){
    uint8_t copy[160];memcpy(copy,spawn,m);int id=PREVIEW_SNAKE+i;copy[1]=id>>8;copy[2]=id&255;copy[skin_at]=(usrs->default_skin+i)%NUM_DEFAULT_SKINS;
    float dx=((i%6)-2.5f)*130,dy=((i/6)-1.5f)*130;
    put24(copy+head_at,(int)((x+dx)*5));put24(copy+head_at+3,(int)((y+dy)*5));
    put24(copy+body_at,(int)((centre_x+dx)*5));put24(copy+body_at+3,(int)((centre_y+dy)*5));got_packet(env,copy,m);
  }
  gdata->data.snake_id = PREVIEW_SNAKE;
  gdata->data.follow_view = false;
  snake* o = get_snake(gdata, PREVIEW_SNAKE);
  if(o)o->ntl_tag=ui_ntl_tag_worn();
  if (o && usrs->custom_skin) {
    // The player's own skin, as their snake has it in a game.
    o->cusk_len = 0;
    for (int i = 0; usrs->skin_code[i] && o->cusk_len < MAX_SKIN_CODE_LEN; i++) {
      int cg_id = get_cg_id(gdata, usrs->skin_code[i]);
      o->cusk_data[o->cusk_len++] = (uint8_t)skin_color_group(cg_id);
    }
    o->cusk = o->cusk_len > 0;
  }
  if (o && showing("TEXT_BOT_DETECTION_F21FF454")) {
    // What Bot Detection looks for: a snake named as a bot that has a skin of several colours and boosts.
    // It is another player's snake here, as the player's own is never marked.
    gdata->data.snake_id = PREVIEW_SNAKE + 1;
    strcpy(o->nk, "Player (bot)");
    if (!o->cusk || o->cusk_len < 2 || o->cusk_data[0] == o->cusk_data[1]) {
      o->cusk_len = 8;
      for (int i = 0; i < 8; i++) o->cusk_data[i] = i < 4 ? 0 : 7;
      o->cusk = true;
    }
  }
  made_for = shown_id;
  world_made = o != NULL;
  world_number++;
}

void preview_world_close(tenv* env) {
  if (!world_made) return;
  world_made = false;
  renderer* r = env->usr->r;
  memset(r->clip, 0, sizeof(r->clip));
  r->global.bg_opacity = 0;
  r->global.bd_opacity = 0;
  r->global.minimap_opacity = 0;
  game_data_reset(env);
}

// A frame of the world, drawn into the part of the window given (in window pixels).
bool preview_world_frame(tenv* env, const char* setting, int which, float left, float top, float width, float height, float zoom) {
  shown_id = setting;
  shown_mode = which;
  tuser_data* usr = env->usr;
  game_data* gdata = &usr->gdata;
  user_settings* usrs = &usr->usrs;
  // A world made for another setting is made anew.
  if (world_made && made_for && strcmp(made_for, setting)) preview_world_close(env);
  if (!world_made) world_make(env);
  snake* o = world_made ? get_snake(gdata, PREVIEW_SNAKE) : NULL;
  // When the snake of the Gore preview died, and in which world.
  static double died_at;
  static int died_as;
  if (!o) {
    // The snake is gone (it died, to show what Gore leaves). The next one starts when what it left has
    // faded away.
    double since = glfwGetTime() - died_at;
    bool fading = world_made && showing("TEXT_GORE") && died_as == world_number && since >= 0 && since < usrs->gore_fade[shown_mode] + .5;
    if (!fading) {
      world_make(env);
      o = world_made ? get_snake(gdata, PREVIEW_SNAKE) : NULL;
      if (!o) { world_made = false; return false; }
    }
  }

  // The settings as they are, with the one being looked at switched on; put back after the frame.
  static user_settings kept;
  kept = *usrs;
  gameplay_mode* mode = usrs->modes + shown_mode;
  usrs->hotkeys[HOTKEY_ASSIST].active = shown_mode != 0;
  usrs->hide_ui_hotkey.active = false;
  bool editing=showing("TEXT_EDITOR_GAME_PREVIEW");
  // The FPS probe draws full screen behind the menu: its crosshair would land on the real window.
  if (showing("TEXT_GAME_LAYOUT_EDITOR") || benchmarking()) mode->show_crosshair = false;
  float preview_zoom=PREVIEW_ZOOM*zoom*(editing?editor_zoom*fminf(width/560.f,height/320.f):1);
  bool boosting = (editing&&editor_boost)||benchmarking();
  if(editing&&o){
    o->cv=usrs->default_skin%NUM_DEFAULT_SKINS;o->accessory=usrs->accessory;o->ntl_tag=ui_ntl_tag_worn();o->cusk_len=0;
    if(usrs->custom_skin)for(int i=0;usrs->skin_code[i]&&o->cusk_len<MAX_SKIN_CODE_LEN;i++){int color=get_cg_id(gdata,usrs->skin_code[i]);o->cusk_data[o->cusk_len++]=(uint8_t)skin_color_group(color);}
    o->cusk=usrs->custom_skin&&o->cusk_len>0;
    mode->show_accessories=true;mode->show_boost=true;mode->show_crosshair=false;
  }
  if (showing("TEXT_SHOW_SHADOWS_22B3B1BB")) mode->show_shadows = true;
  if (showing("TEXT_SMOOTH_SKIN")) usrs->smooth_skin[shown_mode] = true;
  if (showing("TEXT_CLASSIC_LOOK")) { usrs->classic_look[shown_mode] = true; mode->show_shadows = true; }
  if (showing("TEXT_SHOW_SNAKE_SPINE")) {
    if (shown_mode) { usrs->assist_snake_spine = true; usrs->assist_spine_targets = 2; }
    else { usrs->normal_snake_spine = true; usrs->normal_spine_targets = 2; }
  }
  if (showing("TEXT_BOOST_EFFECT_F543873A") || showing("TEXT_BOOST_EFFECT_STRENGTH_50BF079D") || showing("TEXT_BOOST_PULSE_INTERVAL") || showing("TEXT_BOOST_SEGMENT_COLORS")) { mode->show_boost = true; boosting = true; }
  if (showing("TEXT_FOOD_FLOAT_C2A7E95D")) mode->food_float = true;
  if (showing("TEXT_FOOD_FLICKER_7E21FFF8") || showing("TEXT_FOOD_FLICKER_INTERVAL")) mode->food_flicker = true;
  if (showing("TEXT_FOOD_SHADER_ROTATION")) usrs->food_rotation[shown_mode] = true;
  if (showing("TEXT_FOOD_NEON")) { if (shown_mode) usrs->assist_food_neon = true; else usrs->normal_food_neon = true; }
  if (showing("TEXT_UNIFORM_FOOD_COLOR_06A311C3")) { mode->uniform_food_color = true; usrs->food_colors[shown_mode].enabled = false; }
  if (showing("TEXT_FOOD_COLOR_RANGE")) usrs->food_colors[shown_mode].enabled = true;
  if (showing("TEXT_BOT_DETECTION_F21FF454")) {
    // Names shown, and the snake boosting, which is what gives it away.
    usrs->bot_detection = true;
    usrs->hotkeys[HOTKEY_SHOW_NAMES].active = true;
    boosting = true;
  }
  if (showing("TEXT_SNAKE_LIMBS")) {
    usrs->limbs[shown_mode] = true;
    // A kill every eight seconds, told as a server tells it, for what the hands and claws do then.
    static double killed_at;
    static int kills;
    if (glfwGetTime() - killed_at > 8 || glfwGetTime() < killed_at) {
      killed_at = glfwGetTime();
      kills = o->kills_count + 1;
      uint8_t kill[8] = {'k', PREVIEW_SNAKE >> 8, PREVIEW_SNAKE & 255, (uint8_t)(kills >> 16), (uint8_t)(kills >> 8), (uint8_t)kills};
      got_packet(env, kill, 6);
    }
  }
  if (showing("TEXT_FOOD_VILLAGE")) { usrs->village[shown_mode] = true; mode->show_background = true; }
  if (showing("TEXT_GORE")) {
    // The snake dies every few seconds, to show what it leaves; a new one takes its place.
    usrs->gore[shown_mode] = true;
    static double born;
    static int born_as;
    if (born_as != world_number) { born_as = world_number; born = glfwGetTime(); }
    double lived = glfwGetTime() - born;
    if (o && !o->dead && (lived > 5 || lived < 0)) { o->dead = true; o->dead_amt = 0; died_at = glfwGetTime(); died_as = world_number; }
    // It boosts now and then, differently in every life.
    boosting = sinf((float)lived * 1.7f + world_number * 2.3f) > .55f;
  }
  if (showing("TEXT_SKIN_TRANSPARENCY_387BABB1")) {
    // See-through for every snake, and enough of it to see when the setting is at none.
    float* amount = shown_mode ? &usrs->assist_skin_transparency : &usrs->normal_skin_transparency;
    if (!(*amount <= .9f)) *amount = .5f;
    if (shown_mode) usrs->assist_transparency_mode = 2; else usrs->normal_transparency_mode = 2;
  }

  time_step(env);
  // The snake goes on round its eight: faster while its boost is being shown.
  if (o) {
  o->sp = o->tsp = boosting ? 12.5f : o->ssp;
  float moved = o->sp * gdata->data.vfr / 4;
  step(moved, NULL, NULL);
  float angle = fmodf(heading, PI2);
  if (angle < 0) angle += PI2;
  o->ang = o->wang = o->eang = angle;
  travelled += moved;
  while (travelled >= o->msl) {
    // A new part at its head, the last one off its tail: what a server tells of a snake that moves.
    travelled -= o->msl;
    int turn = turn16(heading - turning * .5f * o->msl / PREVIEW_ROUND);
    uint8_t move[16] = {'g', PREVIEW_SNAKE >> 8, PREVIEW_SNAKE & 255, (uint8_t)(turn >> 8), (uint8_t)(turn & 255)};
    got_packet(env, move, 5);
    o = get_snake(gdata, PREVIEW_SNAKE);
    if (!o) break;
  }
  }
  // Food all over what is seen; what the head comes close to goes into the snake.
  float half_width = width * .5f / preview_zoom, half_height = height * .5f / preview_zoom;
  int foods = tdarray_length(gdata->data.foods);
  float head_x = o ? o->xx + o->fx : 0, head_y = o ? o->yy + o->fy : 0;
  for (int i = 0; o && i < foods; i++) {
    food* fo = gdata->data.foods + i;
    float dx = fo->xx - head_x, dy = fo->yy - head_y;
    if (!fo->eaten && dx * dx + dy * dy < 62 * 62) { fo->eaten = true; fo->ebid = PREVIEW_SNAKE; fo->eaten_fr = 0; }
  }
  for (; foods < (benchmarking()?1200:PREVIEW_FOODS); foods++) add_food(env, half_width, half_height);

  if(benchmarking()){
    // Move every body rigidly around its local path; there is no server, input or bot connection.
    double clock=glfwGetTime();static double origin;static int origin_world;if(origin_world!=world_number){origin_world=world_number;origin=clock;}float t=(float)(clock-origin);
    for(int i=1;i<24;i++){snake* other=get_snake(gdata,PREVIEW_SNAKE+i);if(!other)continue;
      float target_x=centre_x+((i%6)-2.5f)*130+cosf(t*.65f+i)*35,target_y=centre_y+((i/6)-1.5f)*130+sinf(t*.65f+i)*35;
      float dx=target_x-other->xx,dy=target_y-other->yy;other->xx+=dx;other->yy+=dy;other->sp=other->tsp=12.5f;other->ang=other->wang=other->eang=t*.65f+i+PI*.5f;
      for(int j=0;j<(int)tdarray_length(other->pts);j++){other->pts[j].xx+=dx;other->pts[j].yy+=dy;}
    }
  }
  oef(env);
  // Zoomed and placed so that the middle of the world is the middle of the part given.
  gdata->data.dead = false;
  gdata->data.follow_view = false;
  gdata->data.gsc = preview_zoom;
  gdata->data.view_xx = centre_x - (left + width * .5f - env->ctx->size[0] * .5f) / preview_zoom;
  gdata->data.view_yy = centre_y - (top + height * .5f - env->ctx->size[1] * .5f) / preview_zoom;
  renderer* r = usr->r;
  r->clip[0] = left; r->clip[1] = top; r->clip[2] = width; r->clip[3] = height;
  redraw(env);
  r->global.minimap_opacity = 0;
  *usrs = kept;
  return true;
}

