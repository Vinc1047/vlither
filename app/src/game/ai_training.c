// The network is trained here, inside the game: keep its loops fast even in the debug build.
#pragma GCC optimize("O3")
#include "ai_training.h"
#include "combat_food.h"

#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <windows.h>

#include "../localization.h"
#include "loop.h"
#include "../ui/popup_utils.h"
#include "../ui/settings.h"
#include "../ui/social_ui.h"

// ---- formats (AI_TRAINING.md, sections 3 and 4) ----------------------------------------------------------------
// The observer's AI bots (observer/ai_brain.c) build this file on Linux with their own folder and fewer frames.
#ifndef AI_DIR
#define AI_DIR "app/res/user/training"
#endif
#define AI_CURRENT AI_DIR "/current.tmp"
#define AI_MODEL AI_DIR "/model.vtm"
#define AI_MODEL_TMP AI_DIR "/model.tmp"
#define VTR_VERSION 1
#define LAYOUT_VERSION 5
#define VTM_VERSION 5
#define HEADER_BYTES 64
#define AI_FEATURES 204
#define LAYOUT_V3_FEATURES 199
#define ARENA_FEATURES 199
// Layout 2 recordings (before the map features) still train: their map features read as zero, "unknown".
#define LAYOUT_V2 2
#define LAYOUT_V2_FEATURES 158
#define LAYOUT_V3 3
// The map features (layout 3): flags, position, heading, spawn, time alive, then the minimap's crowds in CROWDS
// directions around the heading (how many, how near).
#define MAP_FEATURES LAYOUT_V2_FEATURES
#define CROWDS 16
#define AI_INPUTS (AI_FEATURES + AI_STYLES)
#define AI_HIDDEN 128
#define AI_TURNS 24
#define AI_OUTPUTS (AI_TURNS + 1)
#define RAYS 32
#define HEADS 8
#define SPEED_BASE 5.78f
#define FRAME_MS 100.0f
// Games shorter than this (in frames) are not worth asking about.
#define MIN_FRAMES 100
// A frame on disk: the features, the wanted turn, boosting, padding.
#define FRAME_BYTES_FOR(features) ((features) * 4 + 4 + 4)
#define FRAME_BYTES FRAME_BYTES_FOR(AI_FEATURES)
// The trainer keeps at most this many frames (evenly picked from all of them).
#ifndef MAX_TRAIN_FRAMES
#define MAX_TRAIN_FRAMES 600000
#endif
#ifndef EPOCHS
#define EPOCHS 20
#endif
// Observer labels are the turn made over 300 ms, decisions come every 100 ms: a third of it each time turns at their rate.
#ifndef AI_PLAY_TURN_SCALE
#define AI_PLAY_TURN_SCALE 1.0f
#endif
#define BATCH 256

static const char* const style_keys[AI_STYLES] = {"TEXT_AI_STYLE_RANKER", "TEXT_AI_STYLE_ATTACKER", "TEXT_AI_STYLE_DEFENDER",
                                                  "TEXT_AI_STYLE_DEF_OFF", "TEXT_AI_STYLE_ALL"};
const char* ai_style_key(int style) { return style_keys[style >= 0 && style < AI_STYLES ? style : 0]; }

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float wrap_angle(float a) {
  return isfinite(a) ? remainderf(a, PI2) : 0;
}
static void put_u16(uint8_t* p, uint16_t v) { memcpy(p, &v, 2); }
static void put_u32(uint8_t* p, uint32_t v) { memcpy(p, &v, 4); }
static void put_i64(uint8_t* p, int64_t v) { memcpy(p, &v, 8); }
static uint16_t get_u16(const uint8_t* p) { uint16_t v; memcpy(&v, p, 2); return v; }
static uint32_t get_u32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
static int64_t get_i64(const uint8_t* p) { int64_t v; memcpy(&v, p, 8); return v; }

// ---- the features: one builder for recording and for playing, so the two never drift apart -----------------------
// What the features remember of one snake's life. The player's own is feat; the observer keeps one per watched player.
typedef struct {
  bool battle,entered;
  float inner_fraction;
  float prev_ang;
  bool has_prev;
  bool spawned; // spawn_* hold where and when this life began
  float spawn_x, spawn_y, spawn_ms;
} feature_memory;
static feature_memory feat;
static bool ai_environment_battle;
static float ai_inner_fraction=2.0f/3.0f;

static int snake_points(game_data* g, const snake* s) {
  int n = tdarray_length(g->data.fpsls), sct = s->sct + s->rsc;
  if (s->sct < 0 || s->rsc < 0 || s->fam < 0 || sct < 0 || sct >= n || sct >= tdarray_length(g->data.fmlts)) return 0;
  int score = (int)(15.0f * (g->data.fpsls[sct] + s->fam / g->data.fmlts[sct] - 1) - 5);
  return score > 0 ? score : 0;
}

// Minimum clearance in each angular wedge, inflating the enemy by our own head radius.
// Cover the entire wedge, not only its centre ray: narrow/thick obstacles must not leak between bins.
static void body_clearance(float* body, float x, float y, float radius, float reach) {
  float d = hypotf(x,y);
  if (d > reach + radius) return;
  if (d <= radius) { for(int r=0;r<RAYS;r++) body[r]=0; return; }
  float angle=atan2f(y,x), half=PI/RAYS, span=asinf(clampf(radius/d,0,1));
  // Only the wedges within span of the angle can be covered: the same test, on those alone (one more each side).
  int centre=(int)floorf((angle+PI)/PI2*RAYS), reachable=(int)ceilf(span/(2*half))+1;
  if(reachable>RAYS/2) reachable=RAYS/2;
  for(int k=-reachable;k<=reachable && k<RAYS-reachable;k++) {
    int r=((centre+k)%RAYS+RAYS)%RAYS;
    float delta=fmaxf(0,fabsf(wrap_angle(angle-(-PI+(r+.5f)*PI2/RAYS)))-half);
    if(delta>span) continue;
    float side=d*sinf(delta), along=d*cosf(delta);
    float entry=fmaxf(0,along-sqrtf(fmaxf(0,radius*radius-side*side)))/reach;
    if(entry<body[r]) body[r]=entry;
  }
}

// Fills out[AI_FEATURES] as seen from snake me (the player's, or one the observer watches); boosting is its
// previous boost command (hidden from the network, kept in recordings).
static bool build_features_of(game_data* g, snake* me, feature_memory* mem, bool boosting, float* out) {
  if (!me || me->dead) return false;
  float width = roundf(me->sc * 29.0f), reach = fmaxf(1200.0f, 40.0f * width);
  float ca = cosf(me->ang), sa = sinf(me->ang);
  float cx = g->data.grd, cy = g->data.grd, border = fmaxf(0,g->data.flux_grd-width*.5f);
  float outer_border=border;
  float inner=outer_border*clampf(mem->inner_fraction>0?mem->inner_fraction:2.0f/3.0f,.2f,.95f);
  if(mem->battle&&hypotf(me->xx-cx,me->yy-cy)<inner)mem->entered=true;
  if(mem->battle&&mem->entered)border=inner;
  int my_points = snake_points(g, me);
  float* f = out;
  // Self.
  float turn = mem->has_prev ? wrap_angle(me->ang - mem->prev_ang) : 0;
  mem->prev_ang = me->ang;
  mem->has_prev = true;
  float to_centre = sqrtf((me->xx - cx) * (me->xx - cx) + (me->yy - cy) * (me->yy - cy));
  f[0] = log1pf((float)my_points) / 12.0f;
  f[1] = me->sp / SPEED_BASE / 3.0f;
  // Previous command: sampled BEFORE input applies the action used as the target.
  f[2] = boosting ? 1.0f : 0.0f;
  f[3] = clampf(turn / (PI / 4), -1, 1);
  f[4] = clampf((border - to_centre) / reach, 0, 1);
  f[5] = wrap_angle(atan2f(cy - me->yy, cx - me->xx) - me->ang) / PI;
  // Rays: the nearest enemy body, the food, the border, in RAYS directions around the head.
  float* body = f + 6;
  float* food_mass = body + RAYS;
  float* wall = food_mass + RAYS;
  for (int r = 0; r < RAYS; r++) body[r] = 1, food_mass[r] = 0;
  int ns = tdarray_length(g->data.snakes);
  float reach2 = reach * reach;
#define SECTOR(lx, ly) ((int)floorf((atan2f(ly, lx) + PI) / PI2 * RAYS) % RAYS)
  for (int i = 0; i < ns; i++) {
    snake* s = g->data.snakes + i;
    if (s == me || s->dead) continue;
    float sr = roundf(s->sc * 29.0f) / 2.0f;
    int pn = tdarray_length(s->pts);
    for (int j = -1; j < pn; j++) {
      float px = j < 0 ? s->xx : s->pts[j].xx, py = j < 0 ? s->yy : s->pts[j].yy;
      if (j >= 0 && s->pts[j].dying) continue;
      float dx = px - me->xx, dy = py - me->yy, d2 = dx * dx + dy * dy;
      if (d2 > (reach+sr+width*.5f)*(reach+sr+width*.5f)) continue;
      float lx = dx * ca + dy * sa, ly = -dx * sa + dy * ca;
      body_clearance(body,lx,ly,sr+width*.5f,reach);
    }
  }
  int nf = tdarray_length(g->data.foods);
  for (int i = 0; i < nf; i++) {
    food* fo = g->data.foods + i;
    if (fo->eaten || (mem->battle && fo->sz < COMBAT_FOOD_MIN_SIZE)) continue;
    float dx = fo->xx - me->xx, dy = fo->yy - me->yy;
    if (dx * dx + dy * dy > reach2) continue;
    float lx = dx * ca + dy * sa, ly = -dx * sa + dy * ca;
    food_mass[SECTOR(lx, ly)] += fo->sz;
  }
  for (int r = 0; r < RAYS; r++) {
    food_mass[r] = 1.0f - expf(-food_mass[r] / 40.0f);
    // The sector's middle direction, in the world; how far the border is along it.
    float a = me->ang - PI + (r + 0.5f) * PI2 / RAYS;
    float dxr = cosf(a), dyr = sinf(a), px = me->xx - cx, py = me->yy - cy;
    float b = px * dxr + py * dyr, c = px * px + py * py - border * border, disc = b * b - c;
    wall[r] = c < 0 && disc >= 0 ? clampf((-b + sqrtf(disc)) / reach, 0, 1) : 0;
  }
  // The nearest HEADS enemy heads.
  float* heads = wall + RAYS;
  int pick[HEADS];
  float pick_d2[HEADS];
  int picked = 0;
  for (int i = 0; i < ns; i++) {
    snake* s = g->data.snakes + i;
    if (s == me || s->dead) continue;
    float dx = s->xx - me->xx, dy = s->yy - me->yy, d2 = dx * dx + dy * dy;
    if (d2 > 4 * reach2) continue;
    int at = picked < HEADS ? picked++ : HEADS;
    if (at == HEADS) {
      if (d2 >= pick_d2[HEADS - 1]) continue;
      at = HEADS - 1;
    }
    while (at > 0 && pick_d2[at - 1] > d2) pick[at] = pick[at - 1], pick_d2[at] = pick_d2[at - 1], at--;
    pick[at] = i, pick_d2[at] = d2;
  }
  for (int h = 0; h < HEADS; h++) {
    float* e = heads + h * 7;
    if (h >= picked) {
      memset(e, 0, 7 * sizeof(float));
      continue;
    }
    snake* s = g->data.snakes + pick[h];
    float dx = s->xx - me->xx, dy = s->yy - me->yy;
    e[0] = clampf((dx * ca + dy * sa) / reach, -2, 2);
    e[1] = clampf((-dx * sa + dy * ca) / reach, -2, 2);
    e[2] = sinf(s->ang - me->ang);
    e[3] = cosf(s->ang - me->ang);
    e[4] = s->sp / SPEED_BASE / 3.0f;
    e[5] = clampf(logf((snake_points(g, s) + 1.0f) / (my_points + 1.0f)) / 3.0f, -1, 1);
    e[6] = s->sp > SPEED_BASE * 1.5f ? 1.0f : 0.0f;
  }
#undef SECTOR
  // Where it is on the map and where it began (centre 0, border about 1, world axes), its heading in the world, and
  // the minimap's players beyond the view: the player's own routes and how they go looking for people.
  float* map = heads + HEADS * 7;
  float grd = g->data.grd > 0 ? g->data.grd : 1;
  if (!mem->spawned) mem->spawned = true, mem->spawn_x = me->xx, mem->spawn_y = me->yy, mem->spawn_ms = g->data.ctm;
  map[0] = 1;
  map[2] = clampf((me->xx - cx) / grd, -1.5f, 1.5f);
  map[3] = clampf((me->yy - cy) / grd, -1.5f, 1.5f);
  map[4] = ca, map[5] = sa;
  map[6] = clampf((mem->spawn_x - cx) / grd, -1.5f, 1.5f);
  map[7] = clampf((mem->spawn_y - cy) / grd, -1.5f, 1.5f);
  map[8] = log1pf(fmaxf(0, g->data.ctm - mem->spawn_ms) / 1000.0f) / 6.0f;
  float* crowd = map + 9;
  float* closest = crowd + CROWDS;
  float count[CROWDS] = {0}, nearest[CROWDS];
  for (int k = 0; k < CROWDS; k++) nearest[k] = INFINITY;
  int n = g->data.mmsz;
  map[1] = n > 0 ? 1.0f : 0.0f;
  // Cell (x, y) of the minimap covers the map square around its centre, rows going down the world's y like the
  // minimap drawn on screen (mm.slang). Players inside the view are already in the rays and heads.
  float span = g->data.flux_grd > 0 ? g->data.flux_grd : grd;
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) {
      if (!g->data.mm_data[y * MAX_MINIMAP_SIZE + x]) continue;
      float dx = cx + ((x + .5f) / n * 2 - 1) * span - me->xx, dy = cy + ((y + .5f) / n * 2 - 1) * span - me->yy;
      float d = hypotf(dx, dy);
      if (d < reach) continue;
      float lx = dx * ca + dy * sa, ly = -dx * sa + dy * ca;
      int k = (int)floorf((atan2f(ly, lx) + PI) / PI2 * CROWDS) % CROWDS;
      count[k]++;
      if (d < nearest[k]) nearest[k] = d;
    }
  for (int k = 0; k < CROWDS; k++) {
    crowd[k] = 1.0f - expf(-count[k] / 6.0f);
    closest[k] = isfinite(nearest[k]) ? clampf(1 - nearest[k] / (2 * grd), 0, 1) : 0;
  }
  out[ARENA_FEATURES]=mem->battle?1:0;
  out[ARENA_FEATURES+1]=mem->battle?inner/fmaxf(1,outer_border):0;
  out[ARENA_FEATURES+2]=mem->battle&&mem->entered?1:0;
  out[ARENA_FEATURES+3]=mem->battle?clampf((inner-to_centre)/reach,-1,1):0;
  out[ARENA_FEATURES+4]=mem->battle&&mem->entered?1:0; // outside→inside allowed; inside→outside fatal
  return true;
}
// The player's own snake; false when it has none (dead, not yet in).
static bool build_features(game_data* g, float* out) {
  feat.battle=ai_environment_battle;feat.inner_fraction=ai_inner_fraction;
  return build_features_of(g, get_snake(g, g->data.snake_id), &feat, g->data.md, out);
}

// Fine near straight, coarser for large turns. One unique backwards class, and an exact zero.
static const float turn_degrees[AI_TURNS] = {0,-2,2,-5,5,-10,10,-15,15,-25,25,-40,40,-60,60,-85,85,-110,110,-140,140,-165,165,180};
static float class_turn(int k) { return turn_degrees[k] * PI / 180.0f; }
static int turn_class(float turn) {
  int best = 0;
  float distance = INFINITY;
  for (int k = 0; k < AI_TURNS; k++) {
    float d = fabsf(wrap_angle(turn - class_turn(k)));
    if (d < distance) distance = d, best = k;
  }
  return best;
}

// ---- the network ---------------------------------------------------------------------------------------------------
// inputs -> AI_HIDDEN -> AI_HIDDEN -> AI_OUTPUTS (AI_TURNS turn classes, then boost), ReLU between.
#define W1 0
#define B1 (W1 + AI_HIDDEN * AI_INPUTS)
#define W2 (B1 + AI_HIDDEN)
#define B2 (W2 + AI_HIDDEN * AI_HIDDEN)
#define W3 (B2 + AI_HIDDEN)
#define B3 (W3 + AI_OUTPUTS * AI_HIDDEN)
#define PARAMS (B3 + AI_OUTPUTS)

typedef struct { uint32_t frames; float turn, boost, degrees, straight; } ai_validation;
typedef struct ai_model {
  float mean[AI_FEATURES], scale[AI_FEATURES];
  float w[PARAMS];
  int64_t trained;
  uint32_t games, frames;
  ai_validation validation[AI_STYLES];
  float accuracy; // held-out, 0..1 (-1: none held out)
  // The same, by the player's size at each frame, and how many frames of each size it learned from. Absent (has_sizes
  // false) in models trained before 2026-10-31; they are an optional block at the end of the file.
  bool has_sizes;
  ai_validation by_size[4];
  uint32_t size_train[4];
} ai_model;
// Size bands by the player's score: Tiny, Medium, Big, Huge.
#define AI_SIZES 4
static const float size_limits[AI_SIZES - 1] = {1000, 10000, 50000};
static const char* const size_keys[AI_SIZES] = {"TEXT_AI_SIZE_TINY", "TEXT_AI_SIZE_MEDIUM", "TEXT_AI_SIZE_BIG", "TEXT_AI_SIZE_HUGE"};
// Fewer training frames than this (five minutes of play) at a size is too little to learn it well.
#define AI_SIZE_FEW 3000
static int size_band(const float* features) {
  float points = roundf(expm1f(features[0] * 12.0f)); // scores are whole; undo the log's rounding error
  int band = 0;
  while (band < AI_SIZES - 1 && points >= size_limits[band]) band++;
  return band;
}

typedef struct { float h1[AI_HIDDEN], h2[AI_HIDDEN], out[AI_OUTPUTS]; } activations;

static void forward(const float* w, const float* in, activations* a) {
  for (int j = 0; j < AI_HIDDEN; j++) {
    const float* row = w + W1 + j * AI_INPUTS;
    float s = w[B1 + j];
    for (int i = 0; i < AI_INPUTS; i++) s += row[i] * in[i];
    a->h1[j] = s > 0 ? s : 0;
  }
  for (int j = 0; j < AI_HIDDEN; j++) {
    const float* row = w + W2 + j * AI_HIDDEN;
    float s = w[B2 + j];
    for (int i = 0; i < AI_HIDDEN; i++) s += row[i] * a->h1[i];
    a->h2[j] = s > 0 ? s : 0;
  }
  for (int j = 0; j < AI_OUTPUTS; j++) {
    const float* row = w + W3 + j * AI_HIDDEN;
    float s = w[B3 + j];
    for (int i = 0; i < AI_HIDDEN; i++) s += row[i] * a->h2[i];
    a->out[j] = s;
  }
}

// Inputs the network is not shown, though they stay in the recordings: its own speed, whether it was boosting and how
// it turned a moment ago. They tell it what it was just doing, so it learned "keep doing that" (boost 99.8% right by
// copying the last frame) and, playing, kept going straight without boosting forever. Model version 3 and later.
#ifdef VLITHER_OBSERVER_AI
// The turn rate stays visible here: with realized turns it raised the right side from 64% to 70% on real dome frames
// without bringing back "always straight". Speed would just copy the boost (97% by cheating).
static const int hidden_inputs[] = {1, 2};
#else
static const int hidden_inputs[] = {1, 2, 3};
#endif

static void model_input(const ai_model* m, const float* features, int style, float* in) {
  for (int i = 0; i < AI_FEATURES; i++) in[i] = (features[i] - m->mean[i]) * m->scale[i];
  for (unsigned h = 0; h < sizeof(hidden_inputs) / sizeof(hidden_inputs[0]); h++) in[hidden_inputs[h]] = 0;
  for (int s = 0; s < AI_STYLES; s++) in[AI_FEATURES + s] = s == style ? 1.0f : 0.0f;
}

// The 24 turns as 8 directions (straight up to 5°, slight / plain / hard turns each way up to 15°, 40°, 110°, and
// turning around), to score whether it went the player's way rather than to the exact degree.
#define TURN_GROUPS 8
static int turn_group(int k) {
  float degrees = turn_degrees[k], size = fabsf(degrees);
  int band = size <= 5 ? 0 : size <= 15 ? 1 : size <= 40 ? 2 : size <= 110 ? 3 : 4;
  return band == 0 ? 0 : band == 4 ? TURN_GROUPS - 1 : 1 + (band - 1) * 2 + (degrees > 0);
}

// The border's distance in a direction (radians from the heading): the ray around it, 1 = not within view.
static float wall_along(const float* features, float angle) {
  int r = (int)floorf((wrap_angle(angle) + PI) / PI2 * RAYS) % RAYS;
  return features[6 + RAYS * 2 + (r + RAYS) % RAYS];
}
// Closer than this ahead (a third of the view) it is near the border.
#define BORDER_NEAR .35f
#define BORDER_REPEAT 3
static bool near_border(const float* features) {
  for (int degrees = -45; degrees <= 45; degrees += 15)
    if (wall_along(features, degrees * PI / 180) < BORDER_NEAR) return true;
  return false;
}

static bool model_save_path(const char* path,const char* temporary,const ai_model* m) {
  FILE* f = fopen(temporary, "wb");
  if (!f) return false;
  uint8_t head[48] = {'V', 'T', 'M', '1'};
  put_u16(head + 4, VTM_VERSION);
  put_u16(head + 6, LAYOUT_VERSION);
  put_u16(head + 8, AI_FEATURES);
  put_u16(head + 10, AI_STYLES);
  put_u16(head + 12, AI_HIDDEN);
  put_u16(head + 14, AI_TURNS);
  put_i64(head + 16, m->trained);
  put_u32(head + 24, m->games);
  put_u32(head + 28, m->frames);
  memcpy(head + 32, &m->accuracy, 4);
  bool ok = fwrite(head, sizeof(head), 1, f) == 1 && fwrite(m->mean, sizeof(m->mean), 1, f) == 1 &&
            fwrite(m->scale, sizeof(m->scale), 1, f) == 1 && fwrite(m->w, sizeof(m->w), 1, f) == 1 && fwrite(m->validation,sizeof(m->validation),1,f)==1;
  if (ok && m->has_sizes) ok = fwrite("SIZE", 4, 1, f) == 1 && fwrite(m->by_size, sizeof(m->by_size), 1, f) == 1 && fwrite(m->size_train, sizeof(m->size_train), 1, f) == 1;
  ok = fclose(f) == 0 && ok;
  if (!ok) return remove(temporary), false;
  return MoveFileExA(temporary,path,MOVEFILE_REPLACE_EXISTING)!=0;
}

static bool model_save(const ai_model* m){return model_save_path(AI_MODEL,AI_MODEL_TMP,m);}

// false when there is none, or it was made for other features ("Train again").
static bool model_load_path(const char* path,ai_model* m,bool* outdated) {
  *outdated = false;
  FILE* f = fopen(path, "rb");
  if (!f) return false;
  uint8_t head[48];
  bool ok = fread(head, sizeof(head), 1, f) == 1 && !memcmp(head, "VTM1", 4);
  if (ok && (get_u16(head + 4) != VTM_VERSION || get_u16(head + 6) != LAYOUT_VERSION || get_u16(head + 8) != AI_FEATURES ||
             get_u16(head + 10) != AI_STYLES || get_u16(head + 12) != AI_HIDDEN || get_u16(head + 14) != AI_TURNS))
    ok = false, *outdated = true;
  if (ok) {
    m->trained = get_i64(head + 16);
    m->games = get_u32(head + 24);
    m->frames = get_u32(head + 28);
    memcpy(&m->accuracy, head + 32, 4);
    ok = fread(m->mean, sizeof(m->mean), 1, f) == 1 && fread(m->scale, sizeof(m->scale), 1, f) == 1 && fread(m->w, sizeof(m->w), 1, f) == 1 && fread(m->validation,sizeof(m->validation),1,f)==1;
    char tag[4];
    m->has_sizes = ok && fread(tag, 4, 1, f) == 1 && !memcmp(tag, "SIZE", 4) && fread(m->by_size, sizeof(m->by_size), 1, f) == 1 &&
                   fread(m->size_train, sizeof(m->size_train), 1, f) == 1;
    if (!m->has_sizes) memset(m->by_size, 0, sizeof(m->by_size)), memset(m->size_train, 0, sizeof(m->size_train));
  }
  fclose(f);
  if(ok) {
    for(int i=0;i<AI_FEATURES;i++) if(!isfinite(m->mean[i]) || !isfinite(m->scale[i]) || m->scale[i]<=0) ok=false;
    for(int i=0;i<PARAMS;i++) if(!isfinite(m->w[i])) ok=false;
  }
  return ok;
}

static bool model_load(ai_model* m,bool* outdated){return model_load_path(AI_MODEL,m,outdated);}

#ifdef VLITHER_OBSERVER_AI
// Preserve the incumbent's function when changing normalization for a new batch.
static bool model_warmstart(ai_model* next,const ai_model* previous){
 memcpy(next->w,previous->w,sizeof(next->w));
 for(int j=0;j<AI_HIDDEN;j++){
  double bias=previous->w[B1+j];
  for(int i=0;i<AI_FEATURES;i++){
   bool hidden=false;for(unsigned h=0;h<sizeof(hidden_inputs)/sizeof(hidden_inputs[0]);h++)if(i==hidden_inputs[h])hidden=true;
   if(hidden){next->w[W1+j*AI_INPUTS+i]=0;continue;}
   float weight=previous->w[W1+j*AI_INPUTS+i];
   bias+=(double)weight*(next->mean[i]-previous->mean[i])*previous->scale[i];
   next->w[W1+j*AI_INPUTS+i]=weight*previous->scale[i]/next->scale[i];
  }
  next->w[B1+j]=(float)bias;
 }
 for(int i=0;i<PARAMS;i++)if(!isfinite(next->w[i]))return false;
 return true;
}
#endif

static ai_model* model;      // the one AI Controlled plays with, NULL for none
static bool model_checked, model_outdated;
static void ensure_model(void) {
  if (model_checked) return;
  model_checked = true;
  ai_model* m = malloc(sizeof(ai_model));
  if (m && model_load(m, &model_outdated)) {
    free(model);
    model = m;
  } else
    free(m);
}
bool ai_model_ready(void) {
  ensure_model();
  return model != NULL;
}

// ---- recording -----------------------------------------------------------------------------------------------------
static struct {
  FILE* file;
  int64_t started;
  uint32_t frames;
  float last_ms;
  bool skip;         // this game is not recorded (AI Controlled, a showcase)
  bool sampled;
  float observation[AI_FEATURES], heading;
  bool in_game;      // a game has begun since the last end
} rec;
// The game that ended and waits for Keep / Discard.
static struct {
  bool waiting;
  int64_t started;
  uint32_t frames, score, kills, seconds, snake;
  int label;
} pending;

static void ensure_dir(void) { CreateDirectoryA(AI_DIR, NULL); }

// Header flags (byte 11): bit 0 kept; bit 1 mistakes, the AI bot's own moves just before it died, learned as moves
// not to make (observer/ai_brain.c); bit 2 from watching other players (BattleDome), not the player's own games.
#define VTR_KEPT 1
#define VTR_MISTAKES 2
#define VTR_WATCHED 4
// Watched frames whose turn is the one really made over the next moments. Older watched files (the server's target
// heading, which is exactly straight whenever a turn has finished) taught "always straight" and are not learned from.
#define VTR_REALIZED 8
static void write_header(FILE* f, int label, bool kept, int64_t started, uint32_t frames, uint32_t score, uint32_t kills,
                         uint32_t seconds, const char* server) {
  uint8_t h[HEADER_BYTES] = {'V', 'T', 'R', '1'};
  put_u16(h + 4, VTR_VERSION);
  put_u16(h + 6, LAYOUT_VERSION);
  put_u16(h + 8, AI_FEATURES);
  h[10] = (uint8_t)label;
  h[11] = kept ? 1 : 0;
  put_i64(h + 12, started);
  put_u32(h + 20, frames);
  put_u32(h + 24, score);
  put_u32(h + 28, kills);
  put_u32(h + 32, seconds);
  snprintf((char*)h + 36, 24, "%s", server ? server : "");
  fseek(f, 0, SEEK_SET);
  fwrite(h, sizeof(h), 1, f);
}

static void discard_pending(void) {
  if (!pending.waiting) return;
  pending.waiting = false;
  remove(AI_CURRENT);
}

#ifndef AI_TRAINING_TEST
static void refresh_counts(bool now);
static void invalidate_counts(void);
#endif
// The waiting game, kept under its chosen label (from the popup, or the default style when it does not ask).
static void keep_pending(tenv* env) {
  FILE* f = fopen(AI_CURRENT, "rb+");
  if (!f) {
    pending.waiting = false;
    return;
  }
  write_header(f, pending.label, true, pending.started, pending.frames, pending.score, pending.kills, pending.seconds, env->usr->usrs.ipv4);
  fclose(f);
  char path[MAX_PATH];
  snprintf(path, sizeof(path), AI_DIR "/game_%lld_%u.vtr", (long long)pending.started, pending.snake);
  if (!MoveFileExA(AI_CURRENT, path, MOVEFILE_REPLACE_EXISTING)) remove(AI_CURRENT);
  pending.waiting = false;
#ifndef AI_TRAINING_TEST
  invalidate_counts();
#endif
}
static void stop_recording(tenv* env) {
  if (!rec.file) return;
  game_data* g = &env->usr->gdata;
  uint32_t seconds = (uint32_t)(rec.frames * FRAME_MS / 1000.0f);
  write_header(rec.file, 255, false, rec.started, rec.frames, (uint32_t)g->data.score, (uint32_t)g->data.kills, seconds, env->usr->usrs.ipv4);
  fclose(rec.file);
  rec.file = NULL;
  if (rec.frames < MIN_FRAMES) {
    remove(AI_CURRENT);
    return;
  }
  snake* me = get_snake(g, g->data.snake_id);
  pending = (typeof(pending)){.waiting = true, .started = rec.started, .frames = rec.frames, .score = (uint32_t)g->data.score,
                              .kills = (uint32_t)g->data.kills, .seconds = seconds, .snake = me ? (uint32_t)me->id : 0, .label = -1};
  // "Don't ask again": kept at once with the default style, so nothing waits on a popup.
  if (!env->usr->usrs.ai_keep_prompt) {
    pending.label = env->usr->usrs.ai_keep_style;
    keep_pending(env);
  }
}

// ---- AI Controlled -------------------------------------------------------------------------------------------------
static struct {
  bool armed;
  int style;
  float last_ms;
  bool steering;
  bool slow;       // wants to boost and holds it, but is not going fast, since slow_since
  float slow_since;
} ctl;
void ai_control_arm(bool on, int style) {
  ctl.armed = on && ai_model_ready();
  ctl.style = style >= 0 && style < AI_STYLES ? style : 0;
}
bool ai_control_steering(void) { return ctl.steering; }

// What the last decision was based on, for the in-game "AI thoughts" panel: the odds of each turn, the boost,
// and the parts of the input the player can follow (rays around the head and the nearest head).
static struct {
  bool valid;
  float odds[AI_TURNS], boost;
  int best;
  int wanted;   // the network's own choice; best differs when the border guard turned it away
  bool guard;
  bool map;     // the minimap was known, crowd[] is where its players are
  float crowd[CROWDS];
  float body[RAYS], food[RAYS], wall[RAYS];
  bool head;
  float head_forward, head_side, head_size;
  bool head_boost;
  double ms;
} thought;

// Also decides: the likeliest turn (tried on the player's games, 2026-10-31: grouping turns into directions or picking
// in proportion to the odds made it drive straighter or wobble at random). Returns it relative to the heading (radians).
// The border guard: when that turn heads at the border closer than BORDER_GUARD of the view, it takes the likeliest turn
// that does not, or the most open one when none is clear. The player's games rarely come this close, so the network
// alone has little to go on there.
#define BORDER_GUARD .25f
static float remember_thought(const float* features, const activations* a) {
  float top = a->out[0], sum = 0;
  for (int k = 1; k < AI_TURNS; k++) top = fmaxf(top, a->out[k]);
  for (int k = 0; k < AI_TURNS; k++) sum += thought.odds[k] = expf(a->out[k] - top);
  for (int k = 0; k < AI_TURNS; k++) thought.odds[k] /= sum;
  thought.boost = 1.0f / (1.0f + expf(-a->out[AI_TURNS]));
  thought.best = 0;
  for (int k = 1; k < AI_TURNS; k++)
    if (thought.odds[k] > thought.odds[thought.best]) thought.best = k;
  thought.wanted = thought.best;
  thought.guard = wall_along(features, class_turn(thought.best)) < BORDER_GUARD;
  if (thought.guard) {
    int clear = -1, open = 0;
    for (int k = 0; k < AI_TURNS; k++) {
      float wall = wall_along(features, class_turn(k));
      if (wall >= BORDER_GUARD && (clear < 0 || thought.odds[k] > thought.odds[clear])) clear = k;
      if (wall > wall_along(features, class_turn(open))) open = k;
    }
    thought.best = clear >= 0 ? clear : open;
  }
  const float* map = features + MAP_FEATURES;
  thought.map = map[1] > .5f;
  memcpy(thought.crowd, map + 9, sizeof(thought.crowd));
  memcpy(thought.body, features + 6, sizeof(thought.body));
  memcpy(thought.food, features + 6 + RAYS, sizeof(thought.food));
  memcpy(thought.wall, features + 6 + RAYS * 2, sizeof(thought.wall));
  const float* head = features + 6 + RAYS * 3;
  thought.head = head[0] != 0 || head[1] != 0;
  thought.head_forward = head[0], thought.head_side = head[1], thought.head_size = head[5], thought.head_boost = head[6] > .5f;
  thought.valid = true;
  return class_turn(thought.best);
}

#define REPRESS_MS 800.0f
// Every decision AI Controlled makes, as a recorded frame would hold it: the observer's AI bot keeps the last ones
// and saves those before a death as mistakes (observer/ai_brain.c).
static struct { unsigned count; float features[AI_FEATURES]; int turn; bool boost; } decision;
static void steer(tenv* env, const float* features) {
  game_data* g = &env->usr->gdata;
  float in[AI_INPUTS];
  activations a;
  model_input(model, features, ctl.style, in);
  forward(model->w, in, &a);
  float turn = remember_thought(features, &a);
  if (!thought.guard) turn *= AI_PLAY_TURN_SCALE;
  snake* me = get_snake(g, g->data.snake_id);
  float dir = (me ? me->ang : 0) + turn;
  // input.c only uses the direction of this vector; it has to be longer than 16 to count.
  g->bot.output.xm = cosf(dir) * 300.0f;
  g->bot.output.ym = sinf(dir) * 300.0f;
  // Boosting down to the shortest length ends the boost, and holding the button on did not start it again once it had
  // grown (seen 2026-10-31); a player lets go and presses again. So when it wants to boost, holds it, and has not been
  // fast for REPRESS_MS, it lets go for this decision and presses again at the next.
  bool boost = a.out[AI_TURNS] > 0; // sigmoid > 0.5
  bool fast = me && me->sp > SPEED_BASE * 1.5f;
  if (!boost || !g->data.md || fast) ctl.slow = false;
  else if (!ctl.slow) ctl.slow = true, ctl.slow_since = g->data.ctm;
  else if (g->data.ctm - ctl.slow_since >= REPRESS_MS || g->data.ctm < ctl.slow_since) boost = false, ctl.slow = false;
  g->bot.output.accel = boost;
  memcpy(decision.features, features, sizeof(decision.features));
  decision.turn = thought.best, decision.boost = boost, decision.count++;
}

static void stop_steering(tenv* env) {
  game_data* g = &env->usr->gdata;
  if (!ctl.steering && !g->bot.ai_steering) return;
  thought.valid = false;
  ctl.steering = false;
  ctl.slow = false;
  g->bot.ai_steering = false;
  g->bot.output.accel = false;
}

// Local evaluation only: no names, server identifiers or recordings are sent anywhere.
static struct {
  int64_t started;
  float start_ms,last_ms,active_ms;
  bool used;
  unsigned decisions;
  int style;
  double decision_ms,max_ms;
} evaluation;
static void evaluation_save(tenv* env) {
  if(!evaluation.used) return;
  ensure_dir();
  FILE* f=fopen(AI_DIR "/evaluation.csv","ab+");
  if(!f) return;
  fseek(f,0,SEEK_END);
  if(ftell(f)==0) fputs("started,model_trained,style,duration_seconds,ai_seconds,score,kills,outcome,decisions,mean_decision_ms,max_decision_ms\n",f);
  game_data* g=&env->usr->gdata;
  fprintf(f,"%lld,%lld,%d,%.3f,%.3f,%d,%d,%s,%u,%.4f,%.4f\n",
    (long long)evaluation.started,(long long)(model?model->trained:0),evaluation.style,
    fmaxf(0,g->data.ctm-evaluation.start_ms)/1000,evaluation.active_ms/1000,
    g->data.score,g->data.kills,!strcmp(env->usr->usrs.last_connection_status,"You Died")?"death":"left",
    evaluation.decisions,evaluation.decisions?evaluation.decision_ms/evaluation.decisions:0,evaluation.max_ms);
  fclose(f);
  evaluation.used=false;
}

// ---- the frame hooks -------------------------------------------------------------------------------------------------
void ai_training_frame(tenv* env) {
  tuser_data* usr = env->usr;
  game_data* g = &usr->gdata;
  user_settings* usrs = &usr->usrs;
  bool saya = usrs->hotkeys[HOTKEY_BOT].active||g->background_join_bot||g->minigame_bot;
  snake* player=get_snake(g,g->data.snake_id);
  bool playing = g->data.follow_view && player && !player->dead;
  float now = g->data.ctm;
  rec.sampled = false;

  if (playing && !rec.in_game) {
    rec.in_game = true;
    feat=(feature_memory){.battle=ai_environment_battle,.inner_fraction=ai_inner_fraction};
    ctl.slow = false;
    rec.last_ms = ctl.last_ms = -1e9f;
    // A new game: the one still waiting to be kept is let go.
    discard_pending();
    rec.skip = ctl.armed || game_showcase_active();
    evaluation=(typeof(evaluation)){.started=(int64_t)time(NULL),.start_ms=now,.last_ms=now};
  }
  if(rec.in_game) {
    if(ctl.steering) evaluation.active_ms+=fmaxf(0,now-evaluation.last_ms);
    evaluation.last_ms=now;
  }

  // AI Controlled steers (the Saya bot's hotkey still wins).
  bool ai = ctl.armed && playing && !saya && model;
  if (ai) {
    if (now - ctl.last_ms >= FRAME_MS || now < ctl.last_ms) {
      float features[AI_FEATURES];
      ctl.last_ms = now;
      LARGE_INTEGER start,end,freq;
      QueryPerformanceFrequency(&freq); QueryPerformanceCounter(&start);
      if (build_features(g, features)) {
        steer(env, features);
        QueryPerformanceCounter(&end);
        double ms=1000.0*(end.QuadPart-start.QuadPart)/freq.QuadPart;
        thought.ms=ms;
        evaluation.decisions++; evaluation.decision_ms+=ms;
        if(ms>evaluation.max_ms) evaluation.max_ms=ms;
      }
    }
    ctl.steering = true;
    if(!evaluation.used) evaluation.style=ctl.style;
    else if(evaluation.style!=ctl.style) evaluation.style=-1;
    evaluation.used=true;
    g->bot.ai_steering = true;
  } else
    stop_steering(env);

  // Recording: the player's own steering only.
  if (rec.skip || !playing) return;
  // Never keep a partial demonstration from a game in which Saya took over.
  if (saya) {
    if (rec.file) fclose(rec.file), rec.file=NULL;
    remove(AI_CURRENT);
    rec.skip=true;
    return;
  }
  if (!usrs->ai_training_enabled) return;
  if (now - rec.last_ms < FRAME_MS && now >= rec.last_ms) return;
  rec.last_ms = now;
  if (!build_features(g,rec.observation)) return;
  rec.heading = get_snake(g,g->data.snake_id)->ang;
  rec.sampled = true;
}

// Pair the pre-input observation with the human action, before server polling/simulation advances the world.
void ai_training_after_input(tenv* env) {
  if (!rec.sampled) return;
  rec.sampled=false;
  game_data* g=&env->usr->gdata;
  snake* me=get_snake(g,g->data.snake_id);
  if (!me || me->dead) return;
  if (!rec.file) {
    ensure_dir();
    rec.file = fopen(AI_CURRENT, "wb+");
    if (!rec.file) {
      rec.skip = true;
      return;
    }
    uint8_t blank[HEADER_BYTES] = {0};
    fwrite(blank, sizeof(blank), 1, rec.file);
    rec.started = (int64_t)time(NULL);
    rec.frames = 0;
  }
  float frame[AI_FEATURES + 1];
  memcpy(frame,rec.observation,sizeof(rec.observation));
  frame[AI_FEATURES] = wrap_angle(me->eang - rec.heading);
  uint8_t tail[4] = {g->data.wmd ? 1 : 0, 0, 0, 0};
  if (fwrite(frame, sizeof(frame), 1, rec.file) != 1 || fwrite(tail, sizeof(tail), 1, rec.file) != 1) {
    fclose(rec.file);
    rec.file = NULL;
    remove(AI_CURRENT);
    rec.skip = true;
    return;
  }
  rec.frames++;
}

void ai_training_game_end(tenv* env, bool leaving) {
  rec.sampled=false;
  evaluation_save(env);
  stop_recording(env);
  stop_steering(env);
  rec.in_game = false;
  rec.skip = false;
  if (leaving) ctl.armed = false;
}

bool ai_training_hold_restart(void) { return pending.waiting; }

// ---- the trainer (its own thread) ---------------------------------------------------------------------------------
enum { TRAIN_IDLE, TRAIN_LOADING, TRAIN_RUNNING, TRAIN_DONE, TRAIN_FAILED };
static struct {
  volatile LONG state;
  volatile LONG cancel;
  volatile int epoch;
  volatile float progress; // of the reading, 0..1
  // The whole run, 0..1, only ever forward: reading the games is the first 5%, then each epoch its share (nine
  // tenths learning, one tenth checking the held-out games).
  volatile float overall;
  volatile float loss, accuracy;
  volatile int checked_epochs; // accuracy is known once one epoch has been checked
  char error[160];
  ai_model* result;
} train;

typedef struct {
  float* x;          // frames * AI_FEATURES
  uint8_t* turn;     // class
  uint8_t* boost;
  uint8_t* style;
  uint8_t* held;     // 1: held out
  uint8_t* quality;
  uint8_t* mistake;  // 1: a move not to make
  uint32_t count, games, held_games;
} dataset;

static void dataset_free(dataset* d) {
  free(d->x), free(d->turn), free(d->boost), free(d->style), free(d->held), free(d->mistake),free(d->quality);
  memset(d, 0, sizeof(*d));
}

typedef struct { char path[MAX_PATH]; int64_t started; uint32_t frames; int label, features, layout; bool held, mistakes, watched, excluded; uint32_t seconds; char source[24]; int64_t held_from; } game_file;

static int game_cmp(const void* a, const void* b) {
  int64_t x = ((const game_file*)a)->started, y = ((const game_file*)b)->started;
  return (x > y) - (x < y);
}

// The kept games of this feature layout or layout 2, oldest first.
static int list_games(game_file** out, uint32_t* frames_total) {
  *out = NULL;
  *frames_total = 0;
  WIN32_FIND_DATAA found;
  HANDLE h = FindFirstFileA(AI_DIR "/*.vtr", &found);
  if (h == INVALID_HANDLE_VALUE) return 0;
  int n = 0, cap = 0;
  game_file* games = NULL;
  do {
    char path[MAX_PATH];
    snprintf(path, sizeof(path), AI_DIR "/%s", found.cFileName);
    FILE* f = fopen(path, "rb");
    if (!f) continue;
    uint8_t h8[HEADER_BYTES];
    bool ok = fread(h8, sizeof(h8), 1, f) == 1;
    fclose(f);
    int layout = ok ? get_u16(h8 + 6) : 0, features = ok ? get_u16(h8 + 8) : 0;
    bool known = (layout == LAYOUT_VERSION && features == AI_FEATURES) || (layout == LAYOUT_V2 && features == LAYOUT_V2_FEATURES) || (layout == LAYOUT_V3 && features == LAYOUT_V3_FEATURES) || (layout == 4 && features == LAYOUT_V3_FEATURES);
    if (!ok || memcmp(h8, "VTR1", 4) || get_u16(h8 + 4) != VTR_VERSION || !known || !(h8[11] & 1) || h8[10] >= AI_STYLES)
      continue;
    if ((h8[11] & VTR_WATCHED) && !(h8[11] & VTR_REALIZED)) continue;
    if (n == cap) {
      cap = cap ? cap * 2 : 64;
      game_file* grown = realloc(games, cap * sizeof(game_file));
      if (!grown) break;
      games = grown;
    }
    game_file* g = games + n++;
    snprintf(g->path, sizeof(g->path), "%s", path);
    g->started = get_i64(h8 + 12);
    g->frames = get_u32(h8 + 20);
    g->label = h8[10];
    g->features = features;
    g->layout = layout;g->excluded=false;g->seconds=get_u32(h8+32);
    g->mistakes = (h8[11] & VTR_MISTAKES) != 0;
    g->watched = (h8[11] & VTR_WATCHED) != 0;memcpy(g->source,h8+36,23);g->source[23]=0;
    *frames_total += g->frames;
  } while (FindNextFileA(h, &found));
  FindClose(h);
  if (n) qsort(games, n, sizeof(game_file), game_cmp);
  // Reserve whole games within EACH style; a rare style always retains training games.
  // Mistakes are only learned from: they are not the player's moves, so they cannot check how well it copies them.
  int per_style[AI_STYLES]={0}, ordinal[AI_STYLES]={0};
  for(int i=0;i<n;i++) if(!games[i].mistakes&&!games[i].watched) per_style[games[i].label]++;
  for(int i=0;i<n;i++) {
    if(games[i].mistakes) {games[i].held=false; continue;}
    if(games[i].watched){
      bool independent=false;int64_t newest=games[i].started/86400;
      for(int j=0;j<n;j++)if(games[j].watched&&!games[j].mistakes&&(!strcmp(games[j].source,games[i].source))){
        if(games[j].started/86400!=games[i].started/86400)independent=true;
        if(games[j].started/86400>newest)newest=games[j].started/86400;
      }
      games[i].held=independent&&games[i].started/86400==newest;games[i].held_from=newest*86400;continue;
    }
    int style=games[i].label, rank=ordinal[style]++, count=per_style[style];
    games[i].held=count>=2 && (count<5 ? rank==count-1 : rank%5==4);
  }
  // A server whose recordings are all from one UTC day: its newest stretch is held out instead, the newest files
  // until a fifth of its frames (at least one file held, two left: the gap takes the newest of those). Files are in time order.
  for(int i=0;i<n;i++){
    if(!games[i].watched||games[i].mistakes)continue;
    bool done=false,any_held=false;uint32_t all=0,files=0;
    for(int j=0;j<i&&!done;j++)if(games[j].watched&&!games[j].mistakes&&!strcmp(games[j].source,games[i].source))done=true; // first file of its server only
    if(done)continue;
    for(int j=0;j<n;j++)if(games[j].watched&&!games[j].mistakes&&!strcmp(games[j].source,games[i].source)){all+=games[j].frames;files++;any_held|=games[j].held;}
    if(any_held||files<3)continue; // one held, one left out for the gap, at least one learned from
    uint32_t held=0;int64_t from=0;
    for(int j=n-1;j>=0&&files>2&&held*5<all;j--)if(games[j].watched&&!games[j].mistakes&&!strcmp(games[j].source,games[i].source)){
      games[j].held=true;held+=games[j].frames;from=games[j].started;files--;
    }
    for(int j=0;j<n;j++)if(games[j].held&&!strcmp(games[j].source,games[i].source))games[j].held_from=from;
  }
  // Keep a five-minute gap between a server's held-out recordings and the training chunks before them.
  for(int i=0;i<n;i++)if(games[i].watched&&!games[i].held&&!games[i].mistakes){
    for(int j=0;j<n;j++)if(games[j].watched&&games[j].held&&!strcmp(games[i].source,games[j].source)){
      int64_t from=games[j].held_from;
      if(games[i].started+games[i].seconds>=from-300){games[i].excluded=true;*frames_total-=games[i].frames;break;}
    }
  }
  *out = games;
  return n;
}

static bool load_dataset(dataset* d) {
  memset(d, 0, sizeof(*d));
  game_file* games;
  uint32_t total;
  int n = list_games(&games, &total);
  if (!n || !total) {
    free(games);
    snprintf(train.error, sizeof(train.error), "%s", LocalizeText("TEXT_AI_TRAIN_NO_DATA"));
    return false;
  }
  // Spread the exact sample budget over the chronological corpus without rounding up to an integer stride.
  uint32_t cap = total < MAX_TRAIN_FRAMES ? total : MAX_TRAIN_FRAMES;
  d->x = malloc((size_t)cap * AI_FEATURES * sizeof(float));
  d->turn = malloc(cap), d->boost = malloc(cap), d->style = malloc(cap), d->held = malloc(cap), d->mistake = malloc(cap); d->quality=malloc(cap);
  if (!d->x || !d->turn || !d->boost || !d->style || !d->held || !d->mistake || !d->quality) {
    free(games);
    dataset_free(d);
    snprintf(train.error, sizeof(train.error), "out of memory");
    return false;
  }
  uint8_t raw[FRAME_BYTES];
  uint64_t seen = 0;
  uint32_t sample = 0;
  for (int i = 0; i < n && !train.cancel; i++) {
    if(games[i].excluded)continue;
    uint64_t start = seen;
    seen += games[i].frames;
    uint32_t end = (uint32_t)((seen * cap + total - 1) / total);
    FILE* f = fopen(games[i].path, "rb");
    if (!f) { sample = end; continue; }
    bool held = games[i].held;
    int features = games[i].features;
    uint32_t got = 0;
    for (; sample < end && !train.cancel; sample++) {
      uint64_t k = (uint64_t)sample * total / cap - start;
      uint64_t offset=HEADER_BYTES+(uint64_t)k*FRAME_BYTES_FOR(features);
      if(offset>LONG_MAX||fseek(f,(long)offset,SEEK_SET)!=0||fread(raw,FRAME_BYTES_FOR(features),1,f)!=1)break;
      float turn;
      float* x = d->x + (size_t)d->count * AI_FEATURES;
      memcpy(x, raw, features * sizeof(float));
      memset(x + features, 0, (AI_FEATURES - features) * sizeof(float));
      // Old food bins mixed small and large pellets; do not present them as filtered observations.
      // Preserve their collision/steering examples and leave their unknown food channels empty.
      if(games[i].layout == 4 || (games[i].watched && games[i].layout < LAYOUT_VERSION)) memset(x + 6 + RAYS, 0, RAYS * sizeof(float));
      memcpy(&turn, raw + features * 4, 4);
      bool finite=isfinite(turn);
      for(int j=0;j<AI_FEATURES && finite;j++) finite=isfinite(d->x[(size_t)d->count*AI_FEATURES+j]);
      if(!finite) continue;
      d->turn[d->count] = (uint8_t)turn_class(turn);
      d->boost[d->count] = raw[features * 4 + 4] ? 1 : 0;
      d->style[d->count] = (uint8_t)games[i].label;
      d->held[d->count] = held;
      d->mistake[d->count] = games[i].mistakes;
      d->quality[d->count]=games[i].watched&&raw[features*4+5]==2?2:1;
      d->count++;
      got++;
    }
    sample = end;
    fclose(f);
    if (got) {
      d->games++;
      if (held) d->held_games++;
    }
    train.progress = (float)(i + 1) / n;
    train.overall = .05f * train.progress;
  }
  free(games);
  if (!d->count) {
    dataset_free(d);
    snprintf(train.error, sizeof(train.error), "%s", LocalizeText("TEXT_AI_TRAIN_NO_DATA"));
    return false;
  }
  return true;
}

static uint64_t rng_state = 0x9e3779b97f4a7c15ull;
static uint32_t rng(void) {
  rng_state ^= rng_state << 13, rng_state ^= rng_state >> 7, rng_state ^= rng_state << 17;
  return (uint32_t)(rng_state >> 32);
}
static float rng_unit(void) { return (rng() + 0.5f) / 4294967296.0f; }
static float rng_normal(void) { return sqrtf(-2 * logf(rng_unit())) * cosf(PI2 * rng_unit()); }

// One sample: the loss, and its gradient added to grad. turn_hit: the most likely class was the player's.
// A mistake (a move made just before dying) is learned the other way, at MISTAKE_WEIGHT: its turn made less likely
// (-log(1 - p)), the boost left alone.
#define MISTAKE_WEIGHT .15f
// Rare turns and the rarer boost choice count more (1 unless the observer balances them), so one common answer cannot win
// every decision. Measured on real dome frames: a power of .5 matched the players' share of straight and of boost.
static float turn_weight[AI_TURNS], boost_weight[2];
static void weights_even(void) { for (int k = 0; k < AI_TURNS; k++) turn_weight[k] = 1; boost_weight[0] = boost_weight[1] = 1; }
static float backprop(const float* w, const float* in, int turn, int boost, bool mistake, float* grad, bool* turn_hit) {
  activations a;
  forward(w, in, &a);
  float dout[AI_OUTPUTS];
  // Softmax cross-entropy over the turn classes.
  float top = a.out[0];
  int best = 0;
  for (int k = 1; k < AI_TURNS; k++)
    if (a.out[k] > top) top = a.out[k], best = k;
  float sum = 0;
  for (int k = 0; k < AI_TURNS; k++) sum += dout[k] = expf(a.out[k] - top);
  float loss;
  *turn_hit = best == turn;
  if (mistake) {
    float chosen = dout[turn] / sum, keep = fmaxf(1 - chosen, 1e-6f);
    loss = -MISTAKE_WEIGHT * logf(keep);
    for (int k = 0; k < AI_TURNS; k++) dout[k] = MISTAKE_WEIGHT * chosen * ((k == turn) - dout[k] / sum) / keep;
    dout[AI_TURNS] = 0;
    *turn_hit = false;
  } else {
    loss = -turn_weight[turn] * logf(dout[turn] / sum + 1e-9f);
    for (int k = 0; k < AI_TURNS; k++) dout[k] = turn_weight[turn] * (dout[k] / sum - (k == turn));
    // Boost: logistic, at half weight.
    float p = 1.0f / (1.0f + expf(-a.out[AI_TURNS]));
    loss += -0.5f * boost_weight[boost != 0] * (boost ? logf(p + 1e-9f) : logf(1 - p + 1e-9f));
    dout[AI_TURNS] = 0.5f * boost_weight[boost != 0] * (p - boost);
  }
  if (!grad) return loss;
  float dh2[AI_HIDDEN] = {0}, dh1[AI_HIDDEN] = {0};
  for (int j = 0; j < AI_OUTPUTS; j++) {
    float* g = grad + W3 + j * AI_HIDDEN;
    const float* row = w + W3 + j * AI_HIDDEN;
    for (int i = 0; i < AI_HIDDEN; i++) g[i] += dout[j] * a.h2[i], dh2[i] += dout[j] * row[i];
    grad[B3 + j] += dout[j];
  }
  for (int j = 0; j < AI_HIDDEN; j++) {
    if (a.h2[j] <= 0) continue;
    float* g = grad + W2 + j * AI_HIDDEN;
    const float* row = w + W2 + j * AI_HIDDEN;
    for (int i = 0; i < AI_HIDDEN; i++) g[i] += dh2[j] * a.h1[i], dh1[i] += dh2[j] * row[i];
    grad[B2 + j] += dh2[j];
  }
  for (int j = 0; j < AI_HIDDEN; j++) {
    if (a.h1[j] <= 0) continue;
    float* g = grad + W1 + j * AI_INPUTS;
    for (int i = 0; i < AI_INPUTS; i++) g[i] += dh1[j] * in[i];
    grad[B1 + j] += dh1[j];
  }
  return loss;
}

#ifdef VLITHER_OBSERVER_AI
static bool turn_model_useful(double loss, double baseline, double picked, double wanted, double all) {
  return all > 0 && loss < baseline && picked / all <= wanted / all + AI_MAX_EXTRA_STRAIGHT;
}
// What the last training measured, for the developer page's Statistics (observer/ai_brain.c writes it out).
// Shares are 0..1 of the checked frames: what the model picks against what the players did.
typedef struct {
  bool valid, held;
  uint32_t checked, learned, mistakes, size_checked[AI_SIZES], size_learned[AI_SIZES];
  double loss, baseline;
  float direction, side, degrees, boost_match, size_direction[AI_SIZES];
  float pick[3], players[3], pick_boost, players_boost; // [0] straight, [1] left, [2] right
} train_report_t;
static train_report_t train_report;
#endif

static DWORD WINAPI train_thread(LPVOID unused) {
  (void)unused;
  dataset d;
  ai_model* m = calloc(1, sizeof(ai_model));
  ai_model* best = calloc(1, sizeof(ai_model));
  float* grad = malloc(PARAMS * sizeof(float));
  float* mom = calloc(PARAMS, sizeof(float));
  float* vel = calloc(PARAMS, sizeof(float));
  uint32_t* order = NULL;
  if (!m || !best || !grad || !mom || !vel) {
    snprintf(train.error, sizeof(train.error), "out of memory");
    goto failed;
  }
  if (!load_dataset(&d)) goto failed;
  bool has_positive=false;for(uint32_t i=0;i<d.count;i++)if(!d.mistake[i]){has_positive=true;break;}
  if(!has_positive){dataset_free(&d);snprintf(train.error,sizeof(train.error),"Need positive demonstrations; mistakes alone cannot train a model");goto failed;}
  order = malloc((size_t)d.count * BORDER_REPEAT * 2 * sizeof(uint32_t));
  if (!order) {
    dataset_free(&d);
    snprintf(train.error, sizeof(train.error), "out of memory");
    goto failed;
  }
  InterlockedExchange(&train.state, TRAIN_RUNNING);
  weights_even();
#ifdef VLITHER_OBSERVER_AI
  {
    double turns[AI_TURNS] = {0}, boosts[2] = {0}, all = 0, sum = 0;
    for (uint32_t s = 0; s < d.count; s++) if (!d.held[s] && !d.mistake[s]) turns[d.turn[s]]++, boosts[d.boost[s]]++, all++;
    for (int k = 0; k < AI_TURNS; k++) { turn_weight[k] = (float)sqrt((all + 1) / (turns[k] + 1)); sum += turn_weight[k] * turns[k]; }
    for (int k = 0; k < AI_TURNS && sum > 0; k++) turn_weight[k] *= (float)(all / sum);
    for (int k = 0; k < 2 && boosts[k] > 0; k++) boost_weight[k] = (float)sqrt(all / (2 * boosts[k]));
  }
#endif
  // Normalization from the frames learned from.
  uint32_t learned = 0;
  for (uint32_t s = 0; s < d.count; s++) {
    if (d.held[s]) continue;
    learned++;
    for (int i = 0; i < AI_FEATURES; i++) m->mean[i] += d.x[(size_t)s * AI_FEATURES + i];
  }
  if (!learned) learned = 1;
  for (int i = 0; i < AI_FEATURES; i++) m->mean[i] /= learned;
  for (uint32_t s = 0; s < d.count; s++) {
    if (d.held[s]) continue;
    for (int i = 0; i < AI_FEATURES; i++) {
      float v = d.x[(size_t)s * AI_FEATURES + i] - m->mean[i];
      m->scale[i] += v * v;
    }
  }
  // A feature that never changed in these games (the map, when every game is from before it) is left out: scaled to
  // almost nothing, so its value in play cannot reach weights that never learned anything.
  for (int i = 0; i < AI_FEATURES; i++) {
    float deviation = sqrtf(m->scale[i] / learned);
    m->scale[i] = deviation < 1e-4f ? 1e-6f : 1.0f / fmaxf(deviation, 1e-3f);
  }
  // He initialisation.
#ifdef AI_TRAIN_SEED
  rng_state ^= (uint64_t)AI_TRAIN_SEED;
#else
  rng_state ^= (uint64_t)time(NULL);
#endif
  for (int i = 0; i < AI_HIDDEN * AI_INPUTS; i++) m->w[W1 + i] = rng_normal() * sqrtf(2.0f / AI_INPUTS);
  for (int i = 0; i < AI_HIDDEN * AI_HIDDEN; i++) m->w[W2 + i] = rng_normal() * sqrtf(2.0f / AI_HIDDEN);
  for (int i = 0; i < AI_OUTPUTS * AI_HIDDEN; i++) m->w[W3 + i] = rng_normal() * sqrtf(1.0f / AI_HIDDEN);
#ifdef VLITHER_OBSERVER_AI
  ai_model* seed=calloc(1,sizeof(ai_model));bool old_layout=false;
  if(seed&&model_load(seed,&old_layout)&&!model_warmstart(m,seed)){
    free(seed);dataset_free(&d);snprintf(train.error,sizeof(train.error),"Could not preserve incumbent across normalization change");goto failed;
  }free(seed);
#endif
  // Moments close to the border are rare and deadly: they are learned from BORDER_REPEAT times each epoch.
  uint32_t n_order = 0, n_held = 0;
  for (uint32_t s = 0; s < d.count; s++)
    if (d.held[s]) n_held++;
    else
      for (int r = (near_border(d.x + (size_t)s * AI_FEATURES) ? BORDER_REPEAT : 1)*d.quality[s]; r > 0; r--) order[n_order++] = s;
  if(!n_order) {
    dataset_free(&d);
    snprintf(train.error,sizeof(train.error),"No valid training frames (only validation games remain).");
    goto failed;
  }
  float best_loss = INFINITY;
  const float lr_start = 1e-3f, beta1 = .9f, beta2 = .999f;
  const float steps_total = EPOCHS * (n_order / (float)BATCH + 1);
  int step = 0;
  float in[AI_INPUTS];
  for (int epoch = 0; epoch < EPOCHS && !train.cancel; epoch++) {
    train.epoch = epoch + 1;
    for (uint32_t i = n_order - 1; i > 0 && n_order; i--) {
      uint32_t j = rng() % (i + 1), t = order[i];
      order[i] = order[j], order[j] = t;
    }
    double epoch_loss = 0;
    for (uint32_t at = 0; at < n_order && !train.cancel; at += BATCH) {
      uint32_t end = at + BATCH < n_order ? at + BATCH : n_order;
      memset(grad, 0, PARAMS * sizeof(float));
      for (uint32_t b = at; b < end; b++) {
        uint32_t s = order[b];
        bool hit;
        model_input(m, d.x + (size_t)s * AI_FEATURES, d.style[s], in);
        epoch_loss += backprop(m->w, in, d.turn[s], d.boost[s], d.mistake[s], grad, &hit);
      }
      // Adam.
      step++;
      float inv = 1.0f / (end - at), c1 = 1 - powf(beta1, step), c2 = 1 - powf(beta2, step);
#ifdef VLITHER_OBSERVER_AI
      float lr = lr_start * (.05f + .475f * (1 + cosf(PI * fminf(step / steps_total, 1))));
#else
      float lr = lr_start;
      (void)steps_total;
#endif
      for (int p = 0; p < PARAMS; p++) {
        float g = grad[p] * inv;
        mom[p] = beta1 * mom[p] + (1 - beta1) * g;
        vel[p] = beta2 * vel[p] + (1 - beta2) * g * g;
        m->w[p] -= lr * (mom[p] / c1) / (sqrtf(vel[p] / c2) + 1e-8f);
      }
      train.overall = .05f + .95f * (epoch + .9f * end / n_order) / EPOCHS;
    }
    // The held-out games (or, without any, the games learned from).
    double check_loss = 0;
    uint32_t hits = 0, checked = 0;
    for (uint32_t s = 0; s < d.count && !train.cancel; s++) {
      if ((n_held && !d.held[s]) || d.mistake[s]) continue;
      bool hit;
      model_input(m, d.x + (size_t)s * AI_FEATURES, d.style[s], in);
      check_loss += backprop(m->w, in, d.turn[s], d.boost[s], false, NULL, &hit);
      hits += hit, checked++;
      if (!(checked & 4095)) train.overall = .05f + .95f * (epoch + .9f + .1f * checked / (n_held ? n_held : d.count)) / EPOCHS;
    }
    train.overall = .05f + .95f * (epoch + 1.0f) / EPOCHS;
    if(!isfinite(check_loss)) {
      dataset_free(&d);
      snprintf(train.error,sizeof(train.error),"Training diverged; check the recordings.");
      goto failed;
    }
    if (!checked) checked = 1;
    train.loss = (float)(epoch_loss / (n_order ? n_order : 1));
    train.accuracy = (float)hits / checked;
    train.checked_epochs = epoch + 1;
    if (check_loss / checked < best_loss) {
      best_loss = (float)(check_loss / checked);
      *best = *m;
      best->accuracy = n_held ? train.accuracy : -1;
    }
  }
  if (train.cancel) {
    dataset_free(&d);
    snprintf(train.error, sizeof(train.error), "%s", LocalizeText("TEXT_AI_TRAIN_CANCELLED"));
    goto failed;
  }
  // Evaluate the selected checkpoint, separately by style and by the player's size, including boost and a
  // straight-only baseline. Training frames are counted per size too: a weak size usually means few games at it.
  memset(best->by_size,0,sizeof(best->by_size)); memset(best->size_train,0,sizeof(best->size_train)); best->has_sizes=true;
  for(uint32_t sample=0;sample<d.count && !train.cancel;sample++) {
    int band=size_band(d.x+(size_t)sample*AI_FEATURES);
    if(d.mistake[sample]) continue;
    if(!d.held[sample]) {best->size_train[band]++; continue;}
    activations a;
    model_input(best,d.x+(size_t)sample*AI_FEATURES,d.style[sample],in);
    forward(best->w,in,&a);
    // Scored as it steers (the likeliest turn): did it go the player's way (of 8 directions), and how many degrees off.
    int predicted=0;
    for(int k=1;k<AI_TURNS;k++) if(a.out[k]>a.out[predicted]) predicted=k;
    int chosen=turn_group(predicted),wanted=turn_group(d.turn[sample]);
    ai_validation* tallies[2]={&best->validation[d.style[sample]],&best->by_size[band]};
    for(int t=0;t<2;t++) {
      ai_validation* v=tallies[t];
      v->frames++;
      v->turn+=chosen==wanted;
      v->boost+=(a.out[AI_TURNS]>0)==d.boost[sample];
      v->straight+=wanted==0;
      v->degrees+=fabsf(wrap_angle(class_turn(predicted)-class_turn(d.turn[sample])))*180/PI;
    }
  }
  for(int k=0;k<AI_STYLES+AI_SIZES;k++) {
    ai_validation* v=k<AI_STYLES?&best->validation[k]:&best->by_size[k-AI_STYLES];
    if(v->frames) v->turn/=v->frames,v->boost/=v->frames,v->degrees/=v->frames,v->straight/=v->frames;
  }
  if(train.cancel) {dataset_free(&d); snprintf(train.error,sizeof(train.error),"%s",LocalizeText("TEXT_AI_TRAIN_CANCELLED"));goto failed;}
#ifdef VLITHER_OBSERVER_AI
  // A model that only repeats the common answer must not play: compare it on the held-out frames (the learned ones when
  // there is no second day yet) with just knowing how often each turn happens, and with the players' share of straight.
  {
    double counts[AI_TURNS] = {0}, all = 0, loss = 0, baseline = 0, picked = 0, wanted = 0;
    train_report_t* r = &train_report;
    memset(r, 0, sizeof(*r));
    r->held = n_held != 0;
    uint32_t turns_big = 0, side_ok = 0, size_hits[AI_SIZES] = {0};
    double degrees = 0;
    for (uint32_t s = 0; s < d.count; s++) {
      if (d.mistake[s]) { r->mistakes++; continue; }
      if (!d.held[s]) r->learned++, r->size_learned[size_band(d.x + (size_t)s * AI_FEATURES)]++;
    }
    for (uint32_t s = 0; s < d.count; s++) if ((!n_held || d.held[s]) && !d.mistake[s]) counts[d.turn[s]]++, all++;
    for (uint32_t s = 0; s < d.count; s++) if ((!n_held || d.held[s]) && !d.mistake[s]) {
      activations a;
      model_input(best, d.x + (size_t)s * AI_FEATURES, d.style[s], in);
      forward(best->w, in, &a);
      float top = a.out[0], sum = 0;
      int k_best = 0;
      for (int k = 1; k < AI_TURNS; k++) if (a.out[k] > top) top = a.out[k], k_best = k;
      for (int k = 0; k < AI_TURNS; k++) sum += expf(a.out[k] - top);
      loss += -turn_weight[d.turn[s]] * log(expf(a.out[d.turn[s]] - top) / sum + 1e-9);
      baseline += -turn_weight[d.turn[s]] * log((counts[d.turn[s]] + 1) / (all + AI_TURNS));
      picked += k_best == 0, wanted += d.turn[s] == 0;
      // The report: same direction (of 8), the right side on real turns, degrees off, straight/left/right, boost.
      float want_deg = turn_degrees[d.turn[s]], pick_deg = turn_degrees[k_best];
      int band = size_band(d.x + (size_t)s * AI_FEATURES), hit = turn_group(k_best) == turn_group(d.turn[s]);
      r->direction += hit, size_hits[band] += hit, r->size_checked[band]++;
      degrees += fabsf(wrap_angle(class_turn(k_best) - class_turn(d.turn[s]))) * 180 / PI;
      if (fabsf(want_deg) > 15) turns_big++, side_ok += (pick_deg > 0) == (want_deg > 0) && pick_deg != 0;
      r->pick[turn_group(k_best) == 0 ? 0 : pick_deg < 0 ? 1 : 2]++;
      r->players[turn_group(d.turn[s]) == 0 ? 0 : want_deg < 0 ? 1 : 2]++;
      bool boosts = a.out[AI_TURNS] > 0;
      r->pick_boost += boosts, r->players_boost += d.boost[s], r->boost_match += boosts == d.boost[s];
    }
    if (all > 0) {
      r->valid = true, r->checked = (uint32_t)all, r->loss = loss / all, r->baseline = baseline / all;
      r->direction /= all, r->degrees = (float)(degrees / all), r->boost_match /= all, r->pick_boost /= all, r->players_boost /= all;
      for (int k = 0; k < 3; k++) r->pick[k] /= all, r->players[k] /= all;
      r->side = turns_big ? (float)side_ok / turns_big : -1;
      for (int b = 0; b < AI_SIZES; b++) r->size_direction[b] = r->size_checked[b] ? (float)size_hits[b] / r->size_checked[b] : -1;
    }
    if (!turn_model_useful(loss, baseline, picked, wanted, all)) {
      dataset_free(&d);
      snprintf(train.error, sizeof(train.error), "Model rejected: turn loss %.3f against %.3f for no learning, picks straight %.0f%% (players %.0f%%)", all ? loss / all : 0, all ? baseline / all : 0, all ? 100 * picked / all : 0, all ? 100 * wanted / all : 0);
      goto failed;
    }
  }
#endif
  best->trained = (int64_t)time(NULL);
  best->games = d.games;
  best->frames = d.count;
#ifdef VLITHER_OBSERVER_AI
  ai_model* incumbent=calloc(1,sizeof(ai_model));bool obsolete=false;
  if (!incumbent) {
    dataset_free(&d);
    snprintf(train.error, sizeof(train.error), "Out of memory comparing the candidate with the current model");
    goto failed;
  }
  if (model_load(incumbent, &obsolete)) {
    double prior_loss = 0, new_loss = 0;
    uint32_t checks = 0;
    // Use the same holdout as checkpoint selection, even if more recordings have arrived.
    for (uint32_t i = 0; i < d.count && !train.cancel; i++) {
      if (!d.held[i] || d.mistake[i]) continue;
      const float* features = d.x + (size_t)i * AI_FEATURES;
      bool hit;
      model_input(incumbent, features, d.style[i], in);
      prior_loss += backprop(incumbent->w, in, d.turn[i], d.boost[i], false, NULL, &hit);
      model_input(best, features, d.style[i], in);
      new_loss += backprop(best->w, in, d.turn[i], d.boost[i], false, NULL, &hit);
      checks++;
    }
    dataset_free(&d);
    free(incumbent);
    if (train.cancel || !checks || !isfinite(new_loss) || !isfinite(prior_loss)) {
      const char* reason = train.cancel ? LocalizeText("TEXT_AI_TRAIN_CANCELLED") :
          !checks ? "Kept the current model: no independent validation frames were available" :
          "Kept the current model: validation loss was not finite";
      snprintf(train.error, sizeof(train.error), "%s", reason);
      goto failed;
    }
    if (new_loss > prior_loss) {
      snprintf(train.error, sizeof(train.error), "Candidate rejected: validation loss %.5f vs current model %.5f on %u frames",
               new_loss / checks, prior_loss / checks, checks);
      goto failed;
    }
    if (!model_save_path(AI_DIR "/model.candidate.vtm", AI_DIR "/model.candidate.tmp", best)) {
      snprintf(train.error, sizeof(train.error), "Could not stage candidate model");
      goto failed;
    }
    goto model_published;
  }
  free(incumbent);
#endif
  dataset_free(&d);
  if (!model_save(best)) {
    snprintf(train.error, sizeof(train.error), "could not write %s", AI_MODEL);
    goto failed;
  }
model_published:
  free(m), free(grad), free(mom), free(vel), free(order);
  train.result = best;
  InterlockedExchange(&train.state, TRAIN_DONE);
  return 0;
failed:
  free(m), free(best), free(grad), free(mom), free(vel), free(order);
  InterlockedExchange(&train.state, TRAIN_FAILED);
  return 0;
}

static void train_start(void) {
  if (train.state == TRAIN_LOADING || train.state == TRAIN_RUNNING) return;
  train.cancel = 0, train.epoch = 0, train.progress = 0, train.overall = 0, train.loss = 0, train.accuracy = 0, train.checked_epochs = 0, train.error[0] = 0;
  InterlockedExchange(&train.state, TRAIN_LOADING);
  HANDLE t = CreateThread(NULL, 0, train_thread, NULL, 0, NULL);
  if (!t) {
    snprintf(train.error, sizeof(train.error), "could not start");
    InterlockedExchange(&train.state, TRAIN_FAILED);
  } else
    CloseHandle(t);
}

// The main thread takes the new model once the trainer is done.
static void train_collect(void) {
  if (train.state != TRAIN_DONE || !train.result) return;
  free(model);
  model = train.result;
  train.result = NULL;
  model_checked = true;
  model_outdated = false;
}

// tests/ai_training builds the formats and the trainer alone, without the UI below.
#ifndef AI_TRAINING_TEST
// ---- the panel (Debug Menu, Experiments) ---------------------------------------------------------------------------
static struct { double at; int games, map_games; uint32_t frames; int per_style[AI_STYLES]; } counts;
// Saving a game must not rescan every recording on the render thread during disconnect.
// The statistics panel refreshes this cache only when it is actually displayed.
static void invalidate_counts(void) { counts.at=0; }
static void refresh_counts(bool now) {
  double t = glfwGetTime();
  if (!now && counts.at > 0 && fabs(t - counts.at) < 5) return;
  counts.at = t > 0 ? t : 1e-3;
  game_file* games;
  uint32_t total;
  int n = list_games(&games, &total);
  counts.games = n, counts.frames = total, counts.map_games = 0;
  memset(counts.per_style, 0, sizeof(counts.per_style));
  for (int i = 0; i < n; i++) counts.per_style[games[i].label]++, counts.map_games += games[i].features == AI_FEATURES;
  free(games);
}

static void delete_recordings(void) {
  WIN32_FIND_DATAA found;
  HANDLE h = FindFirstFileA(AI_DIR "/*.vtr", &found);
  if (h == INVALID_HANDLE_VALUE) return;
  do {
    char path[MAX_PATH];
    snprintf(path, sizeof(path), AI_DIR "/%s", found.cFileName);
    remove(path);
  } while (FindNextFileA(h, &found));
  FindClose(h);
}

static void new_bubble_after_item(const char* key) {
  if (ui_settings_seen(key)) return;
  ImVec2 end;
  igGetItemRectMax(&end);
  ui_settings_new_bubble_for(end.x + 8, end.y - igGetFrameHeight(), igGetFrameHeight(), key);
}

bool ai_training_has_new(tenv* env) {
  return env->usr->usrs.ai_training_enabled && (!ui_settings_seen("TEXT_AI_TRAIN_NOW") || !ui_settings_seen("TEXT_PLAY_AI") ||
                                                !ui_settings_seen("TEXT_AI_KEEP_ASK") || !ui_settings_seen("TEXT_AI_KEEP_DEFAULT_STYLE"));
}

static void centred_row(float width) {
  ImVec2 room;
  igGetContentRegionAvail(&room);
  if (room.x > width) igSetCursorPosX(igGetCursorPosX() + (room.x - width) * .5f);
}

// The buttons share one width, and the status under them keeps its height, so nothing moves while training runs.
static bool panel_button(const char* key, float width, bool enabled) {
  igBeginDisabled(!enabled);
  bool pressed = igButton(LocalizeLabel(key), (ImVec2){width, 0});
  igEndDisabled();
  return pressed;
}

void ai_training_panel(tenv* env) {
  train_collect();
  ensure_model();
  if (!env->usr->usrs.ai_training_enabled) return;
  refresh_counts(false);
  char line[256];
  ImGuiStyle* style = igGetStyle();
  igSpacing();
  igSeparatorText(LocalizeText("TEXT_AI_RECORDINGS"));
  int minutes = (int)(counts.frames * FRAME_MS / 60000.0f);
  snprintf(line, sizeof(line), LocalizeText("TEXT_AI_RECORDED"), counts.games, minutes / 60, minutes % 60);
  igTextUnformatted(line, NULL);
  // Per style, on as many lines as the width needs.
  line[0] = 0;
  for (int s = 0; s < AI_STYLES; s++) {
    size_t n = strlen(line);
    snprintf(line + n, sizeof(line) - n, "%s%s %d", s ? "   ·   " : "", LocalizeText(style_keys[s]), counts.per_style[s]);
  }
  igPushStyleColor_Vec4(ImGuiCol_Text, igGetStyle()->Colors[ImGuiCol_TextDisabled]);
  igPushTextWrapPos(0);
  igTextUnformatted(line, NULL);
  // Where the player goes (position, spawn, minimap) is only in games recorded since layout 3.
  snprintf(line, sizeof(line), LocalizeText("TEXT_AI_MAP_GAMES"), counts.map_games, counts.games);
  igTextUnformatted(line, NULL);
  igPopTextWrapPos();
  igPopStyleColor(1);
  // The end-of-game popup, and the style games are kept with when it is off.
  user_settings* usrs = &env->usr->usrs;
  if (igCheckbox(LocalizeText("TEXT_AI_KEEP_ASK"), &usrs->ai_keep_prompt)) {
    save_user_settings(usrs);
    ui_settings_mark_seen("TEXT_AI_KEEP_ASK");
  }
  new_bubble_after_item("TEXT_AI_KEEP_ASK");
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_AI_KEEP_ASK_HINT"));
  igAlignTextToFramePadding();
  igTextUnformatted(LocalizeText("TEXT_AI_KEEP_DEFAULT_STYLE"), NULL);
  igSameLine(0, 10);
  bool style_fresh = !ui_settings_seen("TEXT_AI_KEEP_DEFAULT_STYLE");
  ImVec2 combo_room;
  igGetContentRegionAvail(&combo_room);
  igSetNextItemWidth(fminf(220, combo_room.x - (style_fresh ? ui_settings_new_bubble_width() + 16 : 0)));
  if (igBeginCombo("##ai_keep_style", LocalizeText(style_keys[usrs->ai_keep_style]), 0)) {
    for (int s = 0; s < AI_STYLES; s++)
      if (igSelectable_Bool(LocalizeLabel(style_keys[s]), usrs->ai_keep_style == s, 0, (ImVec2){0, 0})) {
        usrs->ai_keep_style = s;
        save_user_settings(usrs);
        ui_settings_mark_seen("TEXT_AI_KEEP_DEFAULT_STYLE");
      }
    igEndCombo();
  }
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_AI_KEEP_ASK_HINT"));
  new_bubble_after_item("TEXT_AI_KEEP_DEFAULT_STYLE");
  igSpacing();
  igSeparatorText(LocalizeText("TEXT_AI_MODEL"));
  LONG state = train.state;
  bool busy = state == TRAIN_LOADING || state == TRAIN_RUNNING;
  if (model) {
    char when[32];
    time_t t = (time_t)model->trained;
    strftime(when, sizeof(when), "%Y-%m-%d %H:%M", localtime(&t));
    if (model->accuracy >= 0)
      snprintf(line, sizeof(line), LocalizeText("TEXT_AI_MODEL_INFO"), when, (int)model->games, (int)model->frames, model->accuracy * 100);
    else
      snprintf(line, sizeof(line), LocalizeText("TEXT_AI_MODEL_INFO_NO_HELD"), when, (int)model->games, (int)model->frames);
    igPushTextWrapPos(0);
    igTextUnformatted(line, NULL);
    igPopTextWrapPos();
    for(int st=0;st<AI_STYLES;st++) {
      const ai_validation* v=&model->validation[st];
      if(!v->frames) continue;
      snprintf(line,sizeof(line),LocalizeText("TEXT_AI_STYLE_VALIDATION"),LocalizeText(style_keys[st]),v->turn*100,v->boost*100,v->degrees,v->straight*100,(unsigned)v->frames);
      igPushTextWrapPos(0); igTextDisabled("%s",line); igPopTextWrapPos();
    }
    // By snake size: where it plays well and where it lacks games to learn from.
    igTextUnformatted(LocalizeText("TEXT_AI_BY_SIZE"), NULL);
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_AI_BY_SIZE_HINT"));
    if (!model->has_sizes) {
      igPushTextWrapPos(0); igTextDisabled("%s", LocalizeText("TEXT_AI_SIZE_RETRAIN")); igPopTextWrapPos();
    } else
      for (int b = 0; b < AI_SIZES; b++) {
        const ai_validation* v = &model->by_size[b];
        bool few = model->size_train[b] < AI_SIZE_FEW;
        if (v->frames)
          snprintf(line, sizeof(line), LocalizeText("TEXT_AI_SIZE_VALIDATION"), LocalizeText(size_keys[b]), v->turn * 100, v->boost * 100, v->degrees,
                   v->straight * 100, (unsigned)model->size_train[b], (unsigned)v->frames);
        else
          snprintf(line, sizeof(line), LocalizeText("TEXT_AI_SIZE_UNTESTED"), LocalizeText(size_keys[b]), (unsigned)model->size_train[b]);
        if (few) snprintf(line + strlen(line), sizeof(line) - strlen(line), "  %s", LocalizeText("TEXT_AI_SIZE_FEW"));
        igPushTextWrapPos(0);
        if (few) igTextColored((ImVec4){1, .65f, .25f, 1}, "%s", line);
        else igTextDisabled("%s", line);
        igPopTextWrapPos();
      }
  } else {
    igTextDisabled("%s", LocalizeText(model_outdated ? "TEXT_AI_MODEL_OUTDATED" : "TEXT_AI_MODEL_NONE"));
  }
  igSpacing();
  // The buttons: one width for all, centred, whatever the first one says.
  const char* keys[3] = {"TEXT_AI_TRAIN_NOW", "TEXT_AI_DELETE_MODEL", "TEXT_AI_DELETE_RECORDINGS"};
  float width = 0;
  for (int k = 0; k < 3; k++) {
    ImVec2 size;
    igCalcTextSize(&size, LocalizeText(keys[k]), NULL, true, -1);
    width = fmaxf(width, size.x);
  }
  ImVec2 cancel;
  igCalcTextSize(&cancel, LocalizeText("TEXT_AI_TRAIN_CANCEL"), NULL, true, -1);
  width = fmaxf(width, cancel.x) + style->FramePadding.x * 2 + 8;
  bool fresh = !ui_settings_seen("TEXT_AI_TRAIN_NOW");
  centred_row(width * 3 + style->ItemSpacing.x * 2);
  if (panel_button(busy ? "TEXT_AI_TRAIN_CANCEL" : "TEXT_AI_TRAIN_NOW", width, busy || counts.games > 0)) {
    ui_settings_mark_seen("TEXT_AI_TRAIN_NOW");
    if (busy) train.cancel = 1;
    else train_start();
  }
  if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", LocalizeText(counts.games ? "TEXT_AI_TRAIN_TOOLTIP" : "TEXT_AI_TRAIN_NO_DATA"));
  // The bubble sits over the button's corner, so the row does not move once it is clicked away.
  if (fresh && !busy) {
    ImVec2 hi;
    igGetItemRectMax(&hi);
    ui_settings_new_bubble_for(hi.x - igGetFrameHeight() * .9f, hi.y - igGetFrameHeight() * 1.45f, igGetFrameHeight(), "TEXT_AI_TRAIN_NOW");
  }
  igSameLine(0, -1);
  if (panel_button("TEXT_AI_DELETE_MODEL", width, !busy && model)) igOpenPopup_Str("##ai_delete_model", 0);
  igSameLine(0, -1);
  if (panel_button("TEXT_AI_DELETE_RECORDINGS", width, !busy && counts.games > 0)) igOpenPopup_Str("##ai_delete_recordings", 0);
  // The status: always two rows tall.
  float top = igGetCursorPosY(), rows = igGetFrameHeightWithSpacing() + igGetTextLineHeightWithSpacing();
  if (busy) {
    float shown = clampf(train.overall, 0, 1);
    char percent[16];
    snprintf(percent, sizeof(percent), "%d%%", (int)(shown * 100));
    igProgressBar(shown, (ImVec2){-1, 0}, percent);
    if (state == TRAIN_LOADING) snprintf(line, sizeof(line), "%s", LocalizeText("TEXT_AI_TRAIN_LOADING"));
    else if (train.checked_epochs > 0) snprintf(line, sizeof(line), LocalizeText("TEXT_AI_TRAINING_PROGRESS"), train.epoch, EPOCHS, train.accuracy * 100);
    else snprintf(line, sizeof(line), LocalizeText("TEXT_AI_TRAINING_FIRST"), train.epoch, EPOCHS);
    igTextDisabled("%s", line);
  } else if (state == TRAIN_FAILED && train.error[0]) {
    snprintf(line, sizeof(line), LocalizeText("TEXT_AI_TRAIN_FAILED"), train.error);
    igTextColored((ImVec4){1, .45f, .4f, 1}, "%s", line);
  }
  float used = igGetCursorPosY() - top;
  if (used < rows) igDummy((ImVec2){1, rows - used - igGetStyle()->ItemSpacing.y});
  if (ui_glow_popup_begin("##ai_delete_model", 0)) {
    ui_glow_popup_text(LocalizeText("TEXT_AI_DELETE_MODEL_ASK"), (ImVec4){1, 1, 1, 1});
    int pressed = ui_glow_popup_buttons(GLOW_KEY("TEXT_AI_DELETE_MODEL"), 2, true, GLOW_KEY("TEXT_CANCEL_19766ED6"));
    if (pressed == 1) {
      remove(AI_MODEL);
      free(model);
      model = NULL;
      ctl.armed = false;
    }
    if (pressed) igCloseCurrentPopup();
    ui_dismiss_popup_outside();
    ui_glow_popup_end();
  }
  if (ui_glow_popup_begin("##ai_delete_recordings", 0)) {
    ui_glow_popup_text(LocalizeText("TEXT_AI_DELETE_RECORDINGS_ASK"), (ImVec4){1, 1, 1, 1});
    int pressed = ui_glow_popup_buttons(GLOW_KEY("TEXT_AI_DELETE_RECORDINGS"), 2, true, GLOW_KEY("TEXT_CANCEL_19766ED6"));
    if (pressed == 1) {
      delete_recordings();
      refresh_counts(true);
    }
    if (pressed) igCloseCurrentPopup();
    ui_dismiss_popup_outside();
    ui_glow_popup_end();
  }
}

// ---- the end-of-game prompt (title screen) -------------------------------------------------------------------------

// Text centred across lo..hi at height y, in color; made smaller (to two thirds at most) when it would not fit.
static void centred_text(ImDrawList* draw, ImVec2 lo, ImVec2 hi, float y, const char* text, ImU32 color, float scale) {
  ImFont* font = igGetFont();
  float size = igGetFontSize() * scale, room = hi.x - lo.x - 12;
  ImVec2 extent;
  ImFont_CalcTextSizeA(&extent, font, size, FLT_MAX, 0, text, NULL, NULL);
  if (extent.x > room && room > 0) {
    float smaller = fmaxf(size * room / extent.x, igGetFontSize() * scale * .66f);
    y += (size - smaller) * .5f, size = smaller;
    ImFont_CalcTextSizeA(&extent, font, size, FLT_MAX, 0, text, NULL, NULL);
  }
  ImDrawList_AddText_FontPtr(draw, font, size, (ImVec2){(float)(int)(lo.x + (hi.x - lo.x - extent.x) * .5f), (float)(int)y}, color, text, NULL, 0, NULL);
}

// One of the game's numbers: its icon and value over its label, in a rounded card width wide.
static void stat_card(const char* icon, const char* value, const char* label, float width) {
  float line = igGetFontSize(), height = line * 2.9f;
  ImVec2 lo;
  igGetCursorScreenPos(&lo);
  igDummy((ImVec2){width, height});
  ImVec2 hi = {lo.x + width, lo.y + height};
  ImDrawList* draw = igGetWindowDrawList();
  ImDrawList_AddRectFilled(draw, lo, hi, igGetColorU32_Col(ImGuiCol_FrameBg, 1), 10, 0);
  char top[96];
  snprintf(top, sizeof(top), "%s  %s", icon, value);
  centred_text(draw, lo, hi, lo.y + line * .45f, top, igGetColorU32_Col(ImGuiCol_Text, 1), 1.15f);
  centred_text(draw, lo, hi, lo.y + line * 1.75f, label, igGetColorU32_Col(ImGuiCol_TextDisabled, 1), .85f);
}

// A style to pick: its name over what it means, highlighted while chosen.
static bool style_tile(int style, float width, bool chosen) {
  float line = igGetFontSize(), height = line * 3.1f;
  ImVec2 lo;
  igGetCursorScreenPos(&lo);
  igPushID_Int(style);
  bool pressed = igInvisibleButton("##style", (ImVec2){width, height}, 0);
  igPopID();
  bool hovered = igIsItemHovered(0);
  ImVec2 hi = {lo.x + width, lo.y + height};
  ImDrawList* draw = igGetWindowDrawList();
  ImVec4 accent = igGetStyle()->Colors[ImGuiCol_CheckMark];
  ImU32 fill = chosen ? igColorConvertFloat4ToU32((ImVec4){accent.x, accent.y, accent.z, .28f})
                      : igGetColorU32_Col(hovered ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg, 1);
  ImDrawList_AddRectFilled(draw, lo, hi, fill, 10, 0);
  if (chosen) ImDrawList_AddRect(draw, lo, hi, igColorConvertFloat4ToU32(accent), 10, 0, 2);
  else if (hovered) ImDrawList_AddRect(draw, lo, hi, igGetColorU32_Col(ImGuiCol_Border, 1), 10, 0, 1);
  char hint[64];
  snprintf(hint, sizeof(hint), "%s_HINT", style_keys[style]);
  centred_text(draw, lo, hi, lo.y + line * .5f, LocalizeText(style_keys[style]), igGetColorU32_Col(ImGuiCol_Text, 1), 1.0f);
  centred_text(draw, lo, hi, lo.y + line * 1.75f, LocalizeText(hint), igGetColorU32_Col(ImGuiCol_TextDisabled, 1), .82f);
  if (hovered) igSetMouseCursor(ImGuiMouseCursor_Hand);
  return pressed;
}

void ai_training_prompt(tenv* env) {
  train_collect();
  // Called at a stable root scope every frame, independent of the current screen.
  // Clearing pending state must also close its modal, otherwise ImGui can keep input blocked.
  bool opened=igIsPopupOpen_Str("##ai_keep_game",0);
  if(pending.waiting && (env->usr->gdata.conn==CONNECTING || env->usr->gdata.conn==CONNECTED)) discard_pending();
  if(!pending.waiting) {
    if(opened && igBeginPopupModal("##ai_keep_game",NULL,ImGuiWindowFlags_NoSavedSettings)) {
      igCloseCurrentPopup();
      igEndPopup();
    }
    return;
  }
  // Kill-cam/save/other modals get their turn first. Never open competing sibling modals.
  if(!opened && igGetTopMostPopupModal()) return;
  ImGuiStyle saved = ui_social_theme_begin();
  if (!opened) igOpenPopup_Str("##ai_keep_game", 0);
  ImGuiViewport* vp = igGetMainViewport();
  float width = fminf(igGetFontSize() * 36, vp->Size.x - 32);
  igSetNextWindowPos((ImVec2){vp->Pos.x + vp->Size.x * .5f, vp->Pos.y + vp->Size.y * .5f}, ImGuiCond_Always, (ImVec2){.5f, .5f});
  igSetNextWindowSize((ImVec2){width, 0}, ImGuiCond_Always);
  // Small windows keep a scrollable, reachable dialog instead of placing its actions off-screen.
  igSetNextWindowSizeConstraints((ImVec2){0,0},(ImVec2){fmaxf(1,vp->Size.x-16),fmaxf(1,vp->Size.y-16)},NULL,NULL);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding, ui_social_window_padding((ImVec2){24, 20}));
  igPushStyleVar_Float(ImGuiStyleVar_WindowRounding, 14);
  igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing, (ImVec2){10, 10});
  if (igBeginPopupModal("##ai_keep_game", NULL, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) {
    ImVec2 room;
    igGetContentRegionAvail(&room);
    float gap = igGetStyle()->ItemSpacing.x;
    ImDrawList* draw = igGetWindowDrawList();
    ImVec2 at;
    // The heading.
    igGetCursorScreenPos(&at);
    igDummy((ImVec2){room.x, igGetFontSize() * 1.4f});
    centred_text(draw, at, (ImVec2){at.x + room.x, 0}, at.y, LocalizeText("TEXT_AI_KEEP_TITLE"), igGetColorU32_Col(ImGuiCol_Text, 1), 1.3f);
    ui_glow_popup_text(LocalizeText("TEXT_AI_KEEP_SUBTITLE"), igGetStyle()->Colors[ImGuiCol_TextDisabled]);
    igSpacing();
    // The game: score, time, kills.
    char value[3][32];
    snprintf(value[0], sizeof(value[0]), "%u", pending.score);
    snprintf(value[1], sizeof(value[1]), "%u:%02u", pending.seconds / 60, pending.seconds % 60);
    snprintf(value[2], sizeof(value[2]), "%u", pending.kills);
    const char* icons[3] = {"\ue99e", "\ue952", "\ueaeb"};
    const char* labels[3] = {"TEXT_TOP_SCORES_SCORE", "TEXT_TOP_SCORES_TIME_HEAD", "TEXT_PLAYER_RANKING_KILLS"};
    float card = (room.x - gap * 2) / 3;
    for (int k = 0; k < 3; k++) {
      if (k) igSameLine(0, gap);
      stat_card(icons[k], value[k], LocalizeText(labels[k]), card);
    }
    igSpacing();
    igTextDisabled("%s", LocalizeText("TEXT_AI_KEEP_STYLE_QUESTION"));
    // The styles: three, then two in the middle; keys 1 to 5 pick them too.
    float tile = (room.x - gap * 2) / 3;
    for (int s = 0; s < AI_STYLES; s++) {
      if (s == 3) igSetCursorPosX(igGetCursorPosX() + (tile + gap) * .5f);
      else if (s) igSameLine(0, gap);
      if (style_tile(s, tile, pending.label == s)) pending.label = s;
      if (igIsKeyPressed_Bool((ImGuiKey)(ImGuiKey_1 + s), false)) pending.label = s;
    }
    igSpacing();
    // Keep with this ticked: the chosen style becomes the default and the popup stops (Debug Menu can bring it back).
    static bool dont_ask;
    if (igIsWindowAppearing()) dont_ask = false;
    {
      ImVec2 box;
      igCalcTextSize(&box, LocalizeText("TEXT_AI_KEEP_DONT_ASK"), NULL, false, -1);
      float wide = box.x + igGetFrameHeight() + igGetStyle()->ItemInnerSpacing.x + (ui_settings_seen("TEXT_AI_KEEP_DONT_ASK") ? 0 : ui_settings_new_bubble_width() + 8);
      centred_row(wide);
      if (igCheckbox(LocalizeText("TEXT_AI_KEEP_DONT_ASK"), &dont_ask)) ui_settings_mark_seen("TEXT_AI_KEEP_DONT_ASK");
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_AI_KEEP_DONT_ASK_HINT"));
      new_bubble_after_item("TEXT_AI_KEEP_DONT_ASK");
    }
    igSpacing();
    int pressed = ui_glow_popup_buttons(GLOW_KEY("TEXT_AI_KEEP"), 1, pending.label >= 0, GLOW_KEY("TEXT_AI_DISCARD"));
    if (igIsKeyPressed_Bool(ImGuiKey_Escape, false)) pressed = 2;
    if (pending.label >= 0 && (igIsKeyPressed_Bool(ImGuiKey_Enter, false) || igIsKeyPressed_Bool(ImGuiKey_KeypadEnter, false))) pressed = 1;
    if (pressed == 1) {
      if (dont_ask) {
        env->usr->usrs.ai_keep_prompt = false;
        env->usr->usrs.ai_keep_style = pending.label;
        save_user_settings(&env->usr->usrs);
      }
      keep_pending(env);
    } else if (pressed == 2) discard_pending();
    if (pressed) igCloseCurrentPopup();
    igEndPopup();
  }
  igPopStyleVar(3);
  ui_social_theme_end(saved);
}

// ---- in game: what the AI is thinking ------------------------------------------------------------------------------
// Ray r looks at this angle from the heading; positive is to the right (screen clockwise).
static float ray_angle(int r) { return -PI + (r + 0.5f) * PI2 / RAYS; }
// Direction k of the minimap's crowds, the same way.
static float crowd_angle(int k) { return -PI + (k + 0.5f) * PI2 / CROWDS; }
static const char* direction_key(float angle) {
  float degrees = fabsf(angle) * 180.0f / PI;
  return degrees < 35 ? "TEXT_AI_DIR_AHEAD" : degrees > 145 ? "TEXT_AI_DIR_BEHIND" : angle > 0 ? "TEXT_AI_DIR_RIGHT" : "TEXT_AI_DIR_LEFT";
}
// A turn (radians, positive right) in words: straight under 3°, turning around from 160°.
static void turn_text(char* out, size_t size, float angle) {
  int degrees = (int)roundf(angle * 180.0f / PI);
  if (abs(degrees) < 3) snprintf(out, size, "%s", LocalizeText("TEXT_AI_STRAIGHT"));
  else if (abs(degrees) >= 160) snprintf(out, size, "%s", LocalizeText("TEXT_AI_TURN_BACK"));
  else snprintf(out, size, LocalizeText(degrees > 0 ? "TEXT_AI_TURN_RIGHT" : "TEXT_AI_TURN_LEFT"), abs(degrees));
}
// A plain reading of the situation the decision was made in. It describes the input, not the network's reasons.
static void situation_text(char* out, size_t size) {
  float danger = 1, danger_at = 0, border = 1, food = 0, food_at = 0;
  for (int r = 0; r < RAYS; r++) {
    float a = ray_angle(r), degrees = fabsf(a) * 180.0f / PI;
    if (degrees <= 100 && thought.body[r] < danger) danger = thought.body[r], danger_at = a;
    if (degrees <= 70 && thought.wall[r] > 0 && thought.wall[r] < border) border = thought.wall[r];
    if (degrees <= 120 && thought.food[r] > food) food = thought.food[r], food_at = a;
  }
  float crowd = 0, crowd_at = 0;
  for (int k = 0; k < CROWDS && thought.map; k++)
    if (thought.crowd[k] > crowd) crowd = thought.crowd[k], crowd_at = crowd_angle(k);
  float head_distance = hypotf(thought.head_forward, thought.head_side), head_at = atan2f(thought.head_side, thought.head_forward);
  if (danger < .3f) snprintf(out, size, LocalizeText("TEXT_AI_INTENT_DODGE"), LocalizeText(direction_key(danger_at)));
  else if (border < .3f) snprintf(out, size, "%s", LocalizeText("TEXT_AI_INTENT_BORDER"));
  else if (thought.head && head_distance < .6f && thought.head_size < -.05f) snprintf(out, size, LocalizeText("TEXT_AI_INTENT_HUNT"), LocalizeText(direction_key(head_at)));
  else if (thought.head && head_distance < .6f && thought.head_size > .05f) snprintf(out, size, LocalizeText("TEXT_AI_INTENT_AVOID_BIG"), LocalizeText(direction_key(head_at)));
  else if (food > .25f) snprintf(out, size, LocalizeText("TEXT_AI_INTENT_FOOD"), LocalizeText(direction_key(food_at)));
  else if (crowd > .2f) snprintf(out, size, LocalizeText("TEXT_AI_INTENT_SEEK"), LocalizeText(direction_key(crowd_at)));
  else snprintf(out, size, "%s", LocalizeText("TEXT_AI_INTENT_CRUISE"));
}
// The rays around the head, forward up: red spokes reach as far as it is clear, green marks food, orange the border,
// and the white arrow is where it steers.
static void thought_radar(float radius) {
  ImVec2 lo;
  igGetCursorScreenPos(&lo);
  ImVec2 room;
  igGetContentRegionAvail(&room);
  float side = radius * 2 + 24;
  igDummy((ImVec2){room.x, side});
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_AI_RADAR_HINT"));
  ImDrawList* draw = igGetWindowDrawList();
  ImVec2 c = {lo.x + room.x * .5f, lo.y + side * .5f};
  ImDrawList_AddCircleFilled(draw, c, radius + 6, igGetColorU32_Col(ImGuiCol_FrameBg, 1), 48);
  ImDrawList_AddCircle(draw, c, radius, igGetColorU32_Col(ImGuiCol_Border, 1), 48, 1);
  // The steering arrow first: the rays are drawn over it, so one blocked straight ahead is not hidden.
  float steer_at = class_turn(thought.best), dx = sinf(steer_at), dy = -cosf(steer_at);
  ImVec2 tip = {c.x + dx * radius * 1.05f, c.y + dy * radius * 1.05f};
  ImU32 white = igColorConvertFloat4ToU32((ImVec4){1, 1, 1, .8f});
  ImDrawList_AddLine(draw, c, tip, white, 2.5f);
  ImDrawList_AddTriangleFilled(draw, tip, (ImVec2){tip.x - dx * 9 - dy * 5, tip.y - dy * 9 + dx * 5}, (ImVec2){tip.x - dx * 9 + dy * 5, tip.y - dy * 9 - dx * 5}, white);
  ImDrawList_AddCircleFilled(draw, c, 3.5f, white, 12);
  for (int r = 0; r < RAYS; r++) {
    float a = ray_angle(r), dx = sinf(a), dy = -cosf(a), clear = clampf(thought.body[r], 0, 1);
    ImU32 spoke = igColorConvertFloat4ToU32((ImVec4){.95f, .3f + .5f * clear, .3f + .5f * clear, .35f + .5f * (1 - clear)});
    ImDrawList_AddLine(draw, c, (ImVec2){c.x + dx * radius * clear, c.y + dy * radius * clear}, spoke, 2 + 3 * (1 - clear));
    if (thought.food[r] > .05f)
      ImDrawList_AddCircleFilled(draw, (ImVec2){c.x + dx * (radius + 3), c.y + dy * (radius + 3)}, 2 + 2 * thought.food[r],
                                 igColorConvertFloat4ToU32((ImVec4){.35f, .95f, .45f, .3f + .7f * thought.food[r]}), 8);
    if (thought.wall[r] > 0 && thought.wall[r] < 1)
      ImDrawList_AddCircleFilled(draw, (ImVec2){c.x + dx * radius * thought.wall[r], c.y + dy * radius * thought.wall[r]}, 2.5f,
                                 igColorConvertFloat4ToU32((ImVec4){1, .62f, .2f, .9f}), 8);
  }
  // The minimap's players beyond the view, just outside the ring.
  for (int k = 0; k < CROWDS && thought.map; k++) {
    if (thought.crowd[k] < .05f) continue;
    float a = crowd_angle(k);
    ImDrawList_AddCircleFilled(draw, (ImVec2){c.x + sinf(a) * (radius + 9), c.y - cosf(a) * (radius + 9)}, 1.5f + 2.5f * thought.crowd[k],
                               igColorConvertFloat4ToU32((ImVec4){.75f, .55f, 1, .35f + .65f * thought.crowd[k]}), 10);
  }
  if (thought.head) {
    float a = atan2f(thought.head_side, thought.head_forward), d = clampf(hypotf(thought.head_forward, thought.head_side), 0, 1);
    ImVec4 tint = thought.head_size > .05f ? (ImVec4){1, .35f, .35f, 1} : (ImVec4){.4f, .75f, 1, 1};
    ImDrawList_AddCircle(draw, (ImVec2){c.x + sinf(a) * radius * d, c.y - cosf(a) * radius * d}, 4, igColorConvertFloat4ToU32(tint), 12, 2);
  }
}
// One option the network weighed: its turn and a bar of its odds.
static void option_bar(float angle, float odds, bool chosen, float width) {
  char label[64], text[96];
  turn_text(label, sizeof(label), angle);
  snprintf(text, sizeof(text), "%s  %d%%", label, (int)roundf(odds * 100));
  ImVec2 lo;
  igGetCursorScreenPos(&lo);
  float height = igGetFontSize() + 6;
  igDummy((ImVec2){width, height});
  ImDrawList* draw = igGetWindowDrawList();
  ImVec4 accent = igGetStyle()->Colors[ImGuiCol_CheckMark];
  ImDrawList_AddRectFilled(draw, lo, (ImVec2){lo.x + width, lo.y + height}, igGetColorU32_Col(ImGuiCol_FrameBg, 1), 4, 0);
  ImDrawList_AddRectFilled(draw, lo, (ImVec2){lo.x + width * clampf(odds, 0, 1), lo.y + height},
                           igColorConvertFloat4ToU32((ImVec4){accent.x, accent.y, accent.z, chosen ? .55f : .25f}), 4, 0);
  ImDrawList_AddText_Vec2(draw, (ImVec2){lo.x + 6, lo.y + 3}, igGetColorU32_Col(chosen ? ImGuiCol_Text : ImGuiCol_TextDisabled, 1), text, NULL);
}
static void thoughts_window(void) {
  if (!thought.valid) return;
  ImGuiViewport* vp = igGetMainViewport();
  float font = igGetFontSize(), width = font * 17;
  // Under the hotkey list and its Social / Chats buttons; raised when that would run into the stats at the bottom.
  static float height = 380;
  float top = fminf(ui_social_entry_bottom() + 6, vp->Size.y - height - font * 5);
  igSetNextWindowPos((ImVec2){vp->Pos.x + 10, vp->Pos.y + fmaxf(8, top)}, ImGuiCond_Always, (ImVec2){0, 0});
  igSetNextWindowSize((ImVec2){width, 0}, ImGuiCond_Always);
  igSetNextWindowBgAlpha(.72f);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding, ui_social_window_padding((ImVec2){10, 8}));
  igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing, (ImVec2){6, 5});
  if (igBegin(LocalizeLabel("TEXT_AI_THOUGHTS"), NULL, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize |
                                                          ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav)) {
    char line[160], turn[64];
    situation_text(line, sizeof(line));
    igTextDisabled("%s", LocalizeText("TEXT_AI_THINK_THINKING"));
    igPushTextWrapPos(0);
    igTextUnformatted(line, NULL);
    igPopTextWrapPos();
    turn_text(turn, sizeof(turn), class_turn(thought.best));
    snprintf(line, sizeof(line), LocalizeText(thought.boost > .5f ? "TEXT_AI_THINK_DOING_BOOST" : "TEXT_AI_THINK_DOING"), turn,
             (int)roundf(thought.odds[thought.best] * 100), (int)roundf(thought.boost * 100));
    igTextDisabled("%s", LocalizeText("TEXT_AI_THINK_ACTION"));
    igPushTextWrapPos(0);
    igTextUnformatted(line, NULL);
    if (thought.guard) {
      turn_text(turn, sizeof(turn), class_turn(thought.wanted));
      snprintf(line, sizeof(line), LocalizeText("TEXT_AI_THINK_BORDER_GUARD"), turn);
      igTextColored((ImVec4){1, .62f, .2f, 1}, "%s", line);
    }
    igPopTextWrapPos();
    thought_radar(font * 3.4f);
    igTextDisabled("%s", LocalizeText("TEXT_AI_THINK_OPTIONS"));
    int top[3] = {-1, -1, -1};
    for (int k = 0; k < AI_TURNS; k++)
      for (int t = 0; t < 3; t++)
        if (top[t] < 0 || thought.odds[k] > thought.odds[top[t]]) {
          for (int m = 2; m > t; m--) top[m] = top[m - 1];
          top[t] = k;
          break;
        }
    ImVec2 room;
    igGetContentRegionAvail(&room);
    for (int t = 0; t < 3; t++) option_bar(class_turn(top[t]), thought.odds[top[t]], top[t] == thought.best, room.x);
    igTextDisabled(LocalizeText("TEXT_AI_THINK_TIME"), thought.ms);
  }
  ImVec2 size;
  igGetWindowSize(&size);
  height = size.y;
  igEnd();
  igPopStyleVar(2);
}

// ---- in game: switching the style ----------------------------------------------------------------------------------
void ai_training_style_button(tenv* env) {
  if (!ctl.steering) return;
  thoughts_window();
  ImGuiViewport* vp = igGetMainViewport();
  char label[96];
  snprintf(label, sizeof(label), LocalizeText("TEXT_AI_STYLE_BUTTON"), LocalizeText(style_keys[ctl.style]));
  ImVec2 size;
  igCalcTextSize(&size, label, NULL, false, -1);
  float pad = 10;
  igSetNextWindowPos((ImVec2){vp->Pos.x + vp->Size.x - size.x - pad * 4, vp->Pos.y + vp->Size.y * .5f}, ImGuiCond_Always, (ImVec2){0, .5f});
  igSetNextWindowBgAlpha(.55f);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding, ui_social_window_padding((ImVec2){8, 8}));
  if (igBegin("##ai_style_switch", NULL, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                                             ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav)) {
    if (igButton(label, (ImVec2){0, 0})) igOpenPopup_Str("##ai_style_pick", 0);
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_AI_STYLE_SWITCH_TOOLTIP"));
    if (igBeginPopup("##ai_style_pick", 0)) {
      for (int s = 0; s < AI_STYLES; s++)
        if (igSelectable_Bool(LocalizeLabel(style_keys[s]), ctl.style == s, 0, (ImVec2){0, 0})) {
          ctl.style = s;
          env->usr->usrs.ai_style = s;
          save_user_settings(&env->usr->usrs);
        }
      igEndPopup();
    }
  }
  igEnd();
  igPopStyleVar(1);
}
#endif
