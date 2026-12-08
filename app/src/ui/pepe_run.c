/*
 * File:   app/src/ui/pepe_run.c
 * Author: Vinc1047
 * Added:  before 2026-12-06
 * Last Edited by: Vinc1047 [2026-12-06]
 *
 * Notes:
 *  - The save goes to the account only when the wallet differs from the account's copy (B11).
 */
#include "pepe_run.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "picture_atlas.h"
#include "../localization.h"
#include "../../../thermite/src/external/stb/stb_image.h"

// The world is measured in units of a 150 tall box; the box's height on screen sets their size (scale).
#define VIEW_H 150.0f
#define GROUND 124.0f        // where the flat ground is, from the top
#define RUNNER_X 70.0f       // the runner's place from the left edge
#define PX 2.4f              // one pixel of the pixel art
#define MAX_HEARTS 3
#define DAY_SECONDS 100.0f   // one day and night
#define PEPE_SIZE 50.0f
#define LOOK_AHEAD 700.0f  // the least road in view, in units
#define SPACE_ALT 240.0f     // space starts this high above the ground (the same world: the camera follows him up)
#define SPACE_TOP 540.0f     // and ends here
#define SPACE_LOW 340.0f     // planets, asteroids and rockets keep above this (out of sight from the ground)
#define AIR_LOW 135.0f       // birds and airplanes: the lower stratosphere, between these
#define AIR_HIGH 225.0f
#define PARTICLES 700
#define JET_FALL .42f        // let go: gravity times this
#define JET_PACE .25f        // flying: the road this much faster
// What can be tuned (the Pepe Dev Workbench, game/debug_menu.c): live for a developer, shipped to everyone from the
// social server (GET /v1/pepe-run/tuning). Each has its key there, its label, its section, its range.
struct pepe_tuning {
  float jump, gravity, start_speed, top_speed, acceleration, duck_speed, duck_seconds, joe_speed;
  float trampoline_speed, trampoline_pace, trampoline_float, jet_thrust, jet_climb, jet_fuel, oxygen, rocket_seconds, rocket_speed;
  float cheer_first, cheer_every, cheer_spacing, scene_distance;
  // Pepe Coins: the first checkpoint (points), how much further each next one is, the coins for the first one and
  // how many more each next one gives; the shop's prices times price_scale; birds and planes about this far apart.
  float checkpoint_first, checkpoint_growth, checkpoint_coins, checkpoint_coins_growth, price_scale, air_gap;
  float vehicle_speed, truck_speed;
};
#define TUNING_FACTORY {430, 1500, 230, 640, 5.5f, 1.3f, 12, 150, 540, 1.1f, .85f, 2600, 300, .875f, 20, 12, 1.4f, 10000, 50000, 70, 18000, \
                        100, 60, 10, 5, 1, 1600, 260, 190}
static const struct pepe_tuning tuning_factory = TUNING_FACTORY;
static struct pepe_tuning tuning_shipped = TUNING_FACTORY;
static struct pepe_tuning tuning = TUNING_FACTORY;
#define START_SPEED tuning.start_speed   // units a second
#define TOP_SPEED tuning.top_speed
#define ACCELERATION tuning.acceleration
#define DUCK_SPEED tuning.duck_speed      // times as fast on the duck
#define DUCK_SECONDS tuning.duck_seconds
#define JUMP_SPEED tuning.jump
#define GRAVITY tuning.gravity
#define JOE_SPEED tuning.joe_speed        // Joe runs at Pepe this fast (units a second), on top of the road going by
#define TRAMPOLINE_SPEED tuning.trampoline_speed
#define LAUNCH_PACE tuning.trampoline_pace  // the road goes this much faster again while a trampoline's jump lasts
#define LAUNCH_FLOAT tuning.trampoline_float // and gravity this much of itself, so the jump lasts longer
// Seconds of thrust in a jetpack: an eighth of a second short of a second, more with its upgrade (up to eight times).
#define JET_FUEL (tuning.jet_fuel * (1 + wallet.level[UPG_FUEL]))
#define OXYGEN tuning.oxygen              // seconds of air in space (refilled on the ground and in the rocket)
#define ROCKET_SECONDS tuning.rocket_seconds
#define ROCKET_SPEED tuning.rocket_speed
#define JET_THRUST tuning.jet_thrust      // held: up this fast (units a second, each second)
#define JET_CLIMB tuning.jet_climb
#define DUCK_SIZE 60.0f
#ifndef SAVE_FILE
#define SAVE_FILE "app/res/config/pepe_run.cfg"
#endif

#define COL(r, g, b, a) ((ImU32)(a) << 24 | (ImU32)(b) << 16 | (ImU32)(g) << 8 | (ImU32)(r))
#define PI_F 3.14159265f

// ---- colours: day, sunset and night ---------------------------------------------------------------------------------
typedef struct rgb { float r, g, b; } rgb;
static rgb mix3(rgb a, rgb b, float t) { return (rgb){a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
static ImU32 col(rgb c, float alpha) { return COL((int)fminf(255, fmaxf(0, c.r)), (int)fminf(255, fmaxf(0, c.g)), (int)fminf(255, fmaxf(0, c.b)), (int)(255 * fminf(1, fmaxf(0, alpha)))); }
// The light now: night 0 (day) to 1 (night), and how much of a sunset or dawn glow there is.
static struct { float night, glow; rgb tint, ink; } light;
static void light_at(float clock) {
  float p = fmodf(clock / DAY_SECONDS + .05f, 1);
  // Day until .45, dusk to .55, night until .9, dawn to 1.
  light.night = p < .45f ? 0 : p < .55f ? (p - .45f) / .1f : p < .9f ? 1 : 1 - (p - .9f) / .1f;
  float dusk = fmaxf(0, 1 - fabsf(p - .5f) / .07f), dawn = fmaxf(0, 1 - fabsf(p - .95f) / .07f);
  light.glow = fmaxf(dusk, dawn);
  // What the sprites and the art are multiplied with: a little blue at night, a little orange at dusk.
  light.tint = mix3(mix3((rgb){255, 255, 255}, (rgb){150, 160, 210}, light.night), (rgb){255, 205, 170}, light.glow * .6f);
  light.ink = mix3((rgb){70, 74, 80}, (rgb){215, 220, 232}, light.night);
}
static ImU32 tinted(ImU32 c) {
  float r = (c & 255) * light.tint.r / 255, g = (c >> 8 & 255) * light.tint.g / 255, b = (c >> 16 & 255) * light.tint.b / 255;
  return COL((int)r, (int)g, (int)b, c >> 24);
}

// ---- the sprites -------------------------------------------------------------------------------------------------
// app/res/minigame/<set>_run.png, <set>_duck.png and <set>_goose.png (tools/make_pepe_run_art.py): square frames.
typedef struct sprite { uint32_t* pixels; int side, frames; bool loaded, failed; } sprite;
enum { SP_RUN, SP_DUCK, SP_GOOSE };
static sprite sprites[2][3];
static void sprite_load(sprite* s, const char* path) {
  if (s->loaded || s->failed) return;
  int w = 0, h = 0, n = 0;
  unsigned char* data = stbi_load(path, &w, &h, &n, 4);
  if (!data || h < 1 || w < h || w % h || w / h > 16 || h > 512) { stbi_image_free(data); s->failed = true; return; }
  s->side = h; s->frames = w / h;
  s->pixels = malloc((size_t)w * h * 4);
  if (!s->pixels) { stbi_image_free(data); s->failed = true; return; }
  // Frame by frame, each its own block of pixels (the atlas takes a picture as one block).
  for (int f = 0; f < s->frames; f++)
    for (int y = 0; y < h; y++) memcpy(s->pixels + ((size_t)f * h + y) * h, data + ((size_t)y * w + (size_t)f * h) * 4, (size_t)h * 4);
  stbi_image_free(data);
  s->loaded = true;
}
static sprite* sprite_get(int art, int kind) {
  static const char* const names[2][3] = {{"app/res/minigame/classic_run.png", "app/res/minigame/classic_duck.png", "app/res/minigame/classic_goose.png"},
                                          {"app/res/minigame/duck_run.png", "app/res/minigame/duck_duck.png", "app/res/minigame/duck_goose.png"}};
  sprite* s = &sprites[art][kind];
  sprite_load(s, names[art][kind]);
  return s->loaded ? s : NULL;
}
// Joe's parts (tools/make_joe_art.py), the same in both art sets; each one picture.
enum { JOE_HEAD, JOE_GLOVE_A, JOE_GLOVE_B, JOE_SHOE };
static sprite joe_sprites[4];
static sprite* joe_get(int part) {
  static const char* const names[4] = {"app/res/minigame/joe_head.png", "app/res/minigame/joe_glove_a.png", "app/res/minigame/joe_glove_b.png", "app/res/minigame/joe_shoe.png"};
  sprite_load(&joe_sprites[part], names[part]);
  return joe_sprites[part].loaded ? &joe_sprites[part] : NULL;
}
// The cheering Pepes (tools/make_cheer_art.py).
#define CHEERS 5
static sprite cheer_sprites[CHEERS];
static sprite* cheer_get(int n) {
  char path[64];
  snprintf(path, sizeof(path), "app/res/minigame/cheer_%d.png", n % CHEERS);
  sprite_load(&cheer_sprites[n % CHEERS], path);
  return cheer_sprites[n % CHEERS].loaded ? &cheer_sprites[n % CHEERS] : NULL;
}
static const uint32_t* sprite_frame(sprite* s, int frame) { frame = ((frame % s->frames) + s->frames) % s->frames; return s->pixels + (size_t)frame * s->side * s->side; }
// A sprite's frame in min..max in the light of the hour. False while it is not on the GPU yet.
static bool sprite_draw(ImDrawList* draw, sprite* s, int frame, ImVec2 min, ImVec2 max, float alpha) {
  if (!s) return false;
  ImU32 c = col(light.tint, alpha);
  return picture_atlas_draw_quad(draw, sprite_frame(s, frame), s->side, s->side, min, (ImVec2){max.x, min.y}, max, (ImVec2){min.x, max.y}, c);
}

// ---- pixel art drawn from text -------------------------------------------------------------------------------------
typedef struct palette_entry { char key; ImU32 color; } palette_entry;
static const palette_entry palette[] = {
  {'y', COL(242, 214, 75, 255)}, {'Y', COL(196, 160, 40, 255)}, {'b', COL(110, 78, 40, 255)},
  {'g', COL(150, 154, 160, 255)}, {'G', COL(104, 108, 114, 255)}, {'o', COL(240, 120, 40, 255)}, {'w', COL(240, 240, 236, 255)},
  {'k', COL(60, 62, 66, 255)}, {'c', COL(176, 124, 70, 255)}, {'K', COL(112, 74, 38, 255)},
  {'r', COL(226, 52, 70, 255)}, {'p', COL(255, 150, 160, 255)}, {'R', COL(150, 24, 40, 255)},
  {'u', COL(70, 140, 240, 255)}, {'U', COL(40, 90, 180, 255)}, {'s', COL(196, 200, 206, 255)}, {'a', COL(255, 190, 60, 255)},
  {'d', COL(226, 196, 140, 255)}, {'D', COL(190, 160, 100, 255)}, {'q', COL(70, 150, 70, 255)}, {'Q', COL(40, 100, 50, 255)}, {'n', COL(34, 36, 40, 255)},
  {'v', COL(150, 200, 240, 255)}, {'h', COL(232, 200, 90, 255)}, {'H', COL(190, 150, 50, 255)}, {'l', COL(200, 204, 210, 255)}, {'e', COL(80, 84, 90, 255)},
  {'m', COL(150, 90, 220, 255)}, {'M', COL(96, 50, 160, 255)}, {'z', COL(255, 236, 120, 255)}, {'Z', COL(214, 150, 20, 255)}, {'t', COL(30, 30, 34, 255)},
  {'i', COL(250, 120, 180, 255)}, {'j', COL(100, 220, 120, 255)}, {'J', COL(40, 150, 70, 255)},
};
// outline and fill: the colours of the keys 'x' and 'f' (clouds, the score), in the light of the hour.
static void pixel_art(ImDrawList* draw, const char* const* rows, int count, float x, float y, float pixel, float alpha, ImU32 outline, ImU32 fill) {
  for (int r = 0; r < count; r++)
    for (int c = 0; rows[r][c]; c++) {
      char key = rows[r][c];
      if (key == '.') continue;
      ImU32 color = 0;
      if (key == 'x') color = outline;
      else if (key == 'f') color = fill;
      else
        for (size_t k = 0; k < sizeof(palette) / sizeof(palette[0]); k++) if (palette[k].key == key) { color = tinted(palette[k].color); break; }
      if (!color) continue;
      if (alpha < 1) color = (color & 0x00ffffff) | (ImU32)((color >> 24) * alpha) << 24;
      ImDrawList_AddRectFilled(draw, (ImVec2){x + c * pixel, y + r * pixel}, (ImVec2){x + (c + 1) * pixel + .4f, y + (r + 1) * pixel + .4f}, color, 0, 0);
    }
}
static void pixel_art_flipped(ImDrawList* draw, const char* const* rows, int count, float x, float y, float pixel, float alpha) {
  for (int r = 0; r < count; r++) {
    int w = (int)strlen(rows[r]);
    char line[64];
    for (int c = 0; c < w && c < 63; c++) line[c] = rows[r][w - 1 - c];
    line[w < 63 ? w : 63] = 0;
    const char* one[1] = {line};
    pixel_art(draw, one, 1, x, y + r * pixel, pixel, alpha, 0, 0);
  }
}
static const char* const banana_art[] = {"..........bb", "y........yy.", "yy......yyy.", "Yyyy..yyyyY.", ".YyyyyyyyY..", "...YYYYY...."};
static const char* const rock_art[] = {"....gggg....", "..gggGgggg..", ".ggGgggggGg.", "gggggggGgggg", "gGgggggggggG", "GgggGGggggGG"};
static const char* const cone_art[] = {"...oo...", "...oo...", "..oooo..", "..wwww..", "..oooo..", ".oooooo.", ".wwwwww.", ".oooooo.", "oooooooo", "kkkkkkkk"};
static const char* const crate_art[] = {"KKKKKKKKKK", "KccccccccK", "KcKccccKcK", "KccKccKccK", "KcccKKcccK", "KcccKKcccK", "KccKccKccK", "KcKccccKcK", "KccccccccK", "KKKKKKKKKK"};
static const char* const trampoline_art[] = {"uuuuuuuuuuuuuuuu", "kUUUUUUUUUUUUUUk", ".k.s..s..s..s.k.", ".k.s..s..s..s.k.", "kk............kk"};
static const char* const trampoline_down_art[] = {"................", "uuuuuuuuuuuuuuuu", "kUUUUUUUUUUUUUUk", ".kssssssssssssk.", "kk............kk"};
static const char* const jetpack_art[] = {".kk..kk.", "kswkkswk", "kswkkswk", "krrkkrrk", "kswkkswk", "kswkkswk", "kswkkswk", ".kGkkGk.", "..k..k.."};
static const char* const knife_art[] = {"KKKk.......", "KKKkssssssw", "KKKkwwwwww.", "KKKk......."};
static const char* const rocket_art[] = {"...rr...........", "..rrwwwwwwwwr...", ".rrwwwuuuwwwwrr.", "rrrwwuuuuuwwwwrr", "rrrwwuuuuuwwwwrr", ".rrwwwuuuwwwwrr.", "..rrwwwwwwwwr...", "...rr..........."};
static const char* const heart_art[] = {".rr.rr.", "rprrrrr", "rrrrrrR", ".rrrrR.", "..rrR..", "...R..."};
static const char* const cloud_art[] = {"......xxxx.......", "....xxffffxx.....", "...xffffffffxxx..", ".xxfffffffffffffx", "xfffffffffffffffx", "xxxxxxxxxxxxxxxxx"};
// The score's digits, Chrome-dino style: a 3x5 pixel font.
static const char* const digit_art[12][5] = {
  {"xxx", "x.x", "x.x", "x.x", "xxx"}, {".x.", "xx.", ".x.", ".x.", "xxx"}, {"xxx", "..x", "xxx", "x..", "xxx"}, {"xxx", "..x", "xxx", "..x", "xxx"},
  {"x.x", "x.x", "xxx", "..x", "..x"}, {"xxx", "x..", "xxx", "..x", "xxx"}, {"xxx", "x..", "xxx", "x.x", "xxx"}, {"xxx", "..x", "..x", "..x", "..x"},
  {"xxx", "x.x", "xxx", "x.x", "xxx"}, {"xxx", "x.x", "xxx", "..x", "xxx"}, {"x.x", "x.x", "xxx", "x.x", "x.x"}, {"xxx", ".x.", ".x.", ".x.", "xxx"}};
static float pixel_text(ImDrawList* draw, const char* text, float x, float y, float pixel, ImU32 color) {
  float start = x;
  for (const char* c = text; *c; c++) {
    int glyph = *c >= '0' && *c <= '9' ? *c - '0' : *c == 'H' ? 10 : *c == 'I' ? 11 : -1;
    if (glyph >= 0) pixel_art(draw, digit_art[glyph], 5, x, y, pixel, 1, color, color);
    x += pixel * 4;
  }
  return x - start;
}

// ---- ragdolls: Pepe when he falls, the goose when it takes a hit ------------------------------------------------------
// The sprite's frame cut into bands (head, body, legs), each between two points of a chain; the points fall,
// bounce and slide on the ground (Verlet), the chain keeps their distances. World x, view y (down), in units.
#define RAG_POINTS 4
typedef struct ragdoll {
  bool active;
  int pieces;
  float x[RAG_POINTS], y[RAG_POINTS], ox[RAG_POINTS], oy[RAG_POINTS], length[RAG_POINTS], width, alpha, fade_after, fade, t, owed;
  uint32_t* band[RAG_POINTS - 1];
  int side, rows[RAG_POINTS - 1];
} ragdoll;
static ragdoll pepe_doll, goose_doll;
static float ground_at(float x, bool* pit);
static float floor_at(float x, bool* pit);
#define RAG_STEP (1.f / 60)
static void ragdoll_start(ragdoll* r, sprite* s, int frame, const float* cuts, int pieces, float cx, float top, float size, float vx, float vy, float spin, float fade_after) {
  for (int i = 0; i < RAG_POINTS - 1; i++) { free(r->band[i]); r->band[i] = NULL; }
  r->active = false;
  if (!s) return;
  const uint32_t* pixels = sprite_frame(s, frame);
  r->pieces = pieces; r->side = s->side; r->width = size; r->alpha = 1; r->fade_after = fade_after; r->fade = .9f; r->t = 0; r->owed = 0;
  for (int i = 0; i <= pieces; i++) {
    float y = top + size * cuts[i], lever = y - (top + size * .5f);
    r->x[i] = cx; r->y[i] = y;
    // Thrown: the same push for all of it, and a turn (the top one way, the bottom the other).
    r->ox[i] = cx - (vx - spin * lever) * RAG_STEP; r->oy[i] = y - vy * RAG_STEP;
    if (i) r->length[i - 1] = size * (cuts[i] - cuts[i - 1]);
  }
  for (int i = 0; i < pieces; i++) {
    int y0 = (int)(cuts[i] * s->side), y1 = (int)(cuts[i + 1] * s->side);
    if (y1 <= y0) y1 = y0 + 1;
    r->rows[i] = y1 - y0;
    r->band[i] = malloc((size_t)s->side * r->rows[i] * 4);
    if (!r->band[i]) return;
    memcpy(r->band[i], pixels + (size_t)y0 * s->side, (size_t)s->side * r->rows[i] * 4);
  }
  r->active = true;
}
// In steps of a sixtieth of a second, whatever the frame rate.
static void ragdoll_step(ragdoll* r) {
  int n = r->pieces + 1;
  for (int i = 0; i < n; i++) {
    float vx = (r->x[i] - r->ox[i]) * .995f, vy = (r->y[i] - r->oy[i]) * .995f;
    r->ox[i] = r->x[i]; r->oy[i] = r->y[i];
    r->x[i] += vx; r->y[i] += vy + GRAVITY * RAG_STEP * RAG_STEP;
  }
  for (int pass = 0; pass < 6; pass++) {
    for (int i = 0; i + 1 < n; i++) {
      float dx = r->x[i + 1] - r->x[i], dy = r->y[i + 1] - r->y[i], d = sqrtf(dx * dx + dy * dy);
      if (d < .001f) continue;
      float k = (d - r->length[i]) / d * .5f;
      r->x[i] += dx * k; r->y[i] += dy * k; r->x[i + 1] -= dx * k; r->y[i + 1] -= dy * k;
    }
    // The ground (none over a water pit): it stops them, with a little bounce and some friction.
    for (int i = 0; i < n; i++) {
      bool pit;
      float g = GROUND - floor_at(r->x[i], &pit);
      if (pit || r->y[i] <= g) continue;
      float vy = r->y[i] - r->oy[i], vx = r->x[i] - r->ox[i];
      r->y[i] = g; r->oy[i] = g + vy * .35f; r->ox[i] = r->x[i] - vx * .7f;
    }
  }
}
static void ragdoll_update(ragdoll* r, float dt) {
  if (!r->active || dt <= 0) return;
  r->t += dt;
  if (r->t > r->fade_after) { r->alpha -= dt / r->fade; if (r->alpha <= 0) { r->active = false; return; } }
  r->owed += dt;
  while (r->owed >= RAG_STEP) { r->owed -= RAG_STEP; ragdoll_step(r); }
}
static void ragdoll_draw(ImDrawList* draw, ragdoll* r, ImVec2 min, float s, float dist) {
  if (!r->active) return;
  ImU32 c = col(light.tint, r->alpha);
  for (int i = 0; i < r->pieces; i++) {
    if (!r->band[i]) continue;
    float ax = r->x[i], ay = r->y[i], bx = r->x[i + 1], by = r->y[i + 1], dx = bx - ax, dy = by - ay, d = sqrtf(dx * dx + dy * dy);
    if (d < .001f) { dx = 0; dy = 1; d = 1; }
    // Along the band, top to bottom; across it, left to right.
    float rx = dy / d * r->width * .5f, ry = -dx / d * r->width * .5f;
    ImVec2 a = {min.x + (ax - dist) * s, min.y + ay * s}, b = {min.x + (bx - dist) * s, min.y + by * s};
    picture_atlas_draw_quad(draw, r->band[i], r->side, r->rows[i], (ImVec2){a.x - rx * s, a.y - ry * s}, (ImVec2){a.x + rx * s, a.y + ry * s}, (ImVec2){b.x + rx * s, b.y + ry * s}, (ImVec2){b.x - rx * s, b.y - ry * s}, c);
  }
}

// ---- particles: blood and confetti -------------------------------------------------------------------------------
// World x, view y (down); ground: they settle on the ground (blood), else they fall out of sight (confetti).
typedef struct particle { float x, y, vx, vy, life, size, spin; ImU32 color; bool ground, landed; } particle;
static particle particles[PARTICLES];
static int particle_next;
static void particle_add(float x, float y, float vx, float vy, float life, float size, ImU32 color, bool ground) {
  particles[particle_next] = (particle){.x = x, .y = y, .vx = vx, .vy = vy, .life = life, .size = size, .color = color, .ground = ground, .spin = vx * .03f};
  particle_next = (particle_next + 1) % PARTICLES;
}
static float ground_at(float x, bool* pit);
static void particles_update(float dt) {
  for (int i = 0; i < PARTICLES; i++) {
    particle* p = &particles[i];
    if (p->life <= 0) continue;
    p->life -= dt;
    if (p->landed) continue;
    // Confetti flutters down slowly; blood falls.
    float g = p->ground ? GRAVITY * .7f : 260;
    p->vy += g * dt;
    if (!p->ground) { p->vx *= 1 - fminf(1, 1.2f * dt); p->vy = fminf(p->vy, 70); }
    p->x += p->vx * dt; p->y += p->vy * dt;
    if (p->ground) { bool pit; float floor = GROUND - floor_at(p->x, &pit); if (!pit && p->y >= floor) { p->y = floor; p->landed = true; p->life = fminf(p->life, 3); } }
  }
}
static void particles_draw(ImDrawList* draw, ImVec2 min, float s, float dist) {
  for (int i = 0; i < PARTICLES; i++) {
    particle* p = &particles[i];
    if (p->life <= 0) continue;
    float a = fminf(1, p->life / .6f), x = min.x + (p->x - dist) * s, y = min.y + p->y * s, w = p->size * s;
    float h = p->ground ? (p->landed ? w * .45f : w) : w * (.35f + .65f * fabsf(sinf((float)igGetTime() * 9 + p->spin * 40)));
    ImDrawList_AddRectFilled(draw, (ImVec2){x - w * .5f, y - h * .5f}, (ImVec2){x + w * .5f, y + h * .5f}, (p->color & 0x00ffffff) | (ImU32)(((p->color >> 24) & 255) * a) << 24, 0, 0);
  }
}

// ---- the run -------------------------------------------------------------------------------------------------------
enum { OB_BANANA, OB_ROCK, OB_CONE, OB_CRATE, OB_PIT, OB_HILL, OB_DUCK, OB_HEART, OB_TRAMPOLINE, OB_JETPACK, OB_JOE, OB_KNIFE, OB_CHEER, OB_PLANET, OB_ASTEROID, OB_ROCKET, OB_CRITTER, OB_VEHICLE, OB_BIRD, OB_PLANE,
       OB_COIN, OB_VAN, OB_FAMILY, OB_FAMILY_CAR, OB_DOOR, OB_KINDS };
// OB_KNIFE: the weapon pickup (whichever weapon he has upgraded to). OB_JOE with variant 1: Joe in the Patty Wagon.
// OB_COIN: a coin on the road (y: its height). OB_FAMILY: a broken-down family member (variant 0, 2) or their grill (1).
// The kinds by the road, as each scene draws them: OB_BANANA its first small thing, OB_ROCK its second, OB_CONE its
// tall one, OB_CRATE its box (run over it), OB_PIT its pit, OB_CRITTER its creature.
// x: world units, where it starts. Joe also: y (his height off the ground: his hops), vy, and hit (taken apart).
// A vehicle's variant: 0 a car, 1 a semi truck.
typedef struct thing { int kind; float x, w, h; bool alive; float y, vy, hit; int scene, variant; } thing;
#define THINGS 192
enum { ST_TITLE, ST_RUN, ST_DEAD, ST_RESUME };
static struct {
  bool loaded, paused;
  int art, state, hearts;
  float top, score, speed, dist, duck, invulnerable, y, vy, anim, flash, spawn, since_duck, since_heart, saved_at, burst_x, burst_t, dead_t, clock;
  // The trampoline's jump (until he lands), the jetpack (flown: he has taken off with it), how high he can go.
  float launch, since_jet, ceiling, view;
  bool jetpack, jet_flown, thrusting;
  // The jetpack that fell off: where it is (world x, view y), how fast it falls, how long since.
  float drop_x, drop_y, drop_vy, drop_t;
  // Jetpack fuel (seconds left), space (oxygen, how long held at the top to get there, the rocket's time), the
  // knife (one stab at Joe), the next milestone's cheering, and the user's own pause (a click in the leaderboard).
  float fuel, oxygen, climb, rocket, since_knife, since_rocket, cheer_t, cam, sky_spawn;
  // The scenes: the one being laid down, the one before it, where the new one starts (world x), and the next change.
  int scene, scene_prev;
  float scene_at, scene_next;
  bool space, knife, held;
  int milestone;
  // The jetpack fires only from a press made in the air (a jump from the ground is a jump). Birds and planes: where
  // the next one comes. Checkpoints (Pepe Coins): the next one's number, its banner's time and its coins.
  bool jet_armed;
  float jump_buffer;
  float air_spawn, checkpoint_t;
  int checkpoint, checkpoint_coins;
  // The shop over the game: open, its tab, the accessory looked at.
  bool shop_open;
  int shop_tab, hair_view, run_coins;
  // His weapon (-1 none, else WEAPON_*), its ammunition (cuts for the machete), the shot's cooldown and flash.
  int weapon, ammo;
  float fire_t, muzzle_t;
  struct { float x, y, vx, life; } bullets[16];
  // The ride of the power-up he is on; his pet's save (the goose, once a run) used; the shiba's bark.
  int ride; bool pet_used; float bark_t, woof_t, pet_hop; bool pet_flying;
  // The kidnapper van: taken (the fade), in the cellar (until cellar_end), the scene to go back to; the fade's time.
  float kidnap_t, cellar_end, fade_t; bool cellar; int cellar_return;
  float since_van, since_family;
  // A banner across the top (an escape, a daily challenge done): its text and time.
  char banner[96]; float banner_t;
  bool grounded, swimming, has_progress, fell;
  thing things[THINGS];
  unsigned seed;
} run;

// The road behind him in view (units): the box reaches this far left of where the road's view begins.
static float view_behind;
#include "pepe_scenes.inc"
#include "pepe_gear.inc"
static float rnd(void) { run.seed = run.seed * 1664525u + 1013904223u; return (run.seed >> 8) / 16777216.0f; }

static void (*sync_push)(const char* json, long long rev);
static float sync_wait;
// what the account holds as far as we know: a wallet that matches it is not sent again
static char synced[2048];
static void save(void) {
  FILE* f = fopen(SAVE_FILE, "w");
  if (!f) return;
  {char json[2048]; wallet_json(json, sizeof(json)); fprintf(f, "wallet=%s\nrev=%lld\naccount=%u\n", json, wallet.rev, wallet.account);}
  fprintf(f, "top=%.1f\nart=%d\nprogress=%d\nscore=%.1f\nspeed=%.1f\nduck=%.2f\nhearts=%d\nclock=%.1f\n", run.top, run.art, run.has_progress ? 1 : 0, run.score, run.speed, run.duck, run.hearts, run.clock);
  fclose(f);
}
static void load(void) {
  if (run.loaded) return;
  run.loaded = true;
  run.speed = START_SPEED;
  run.seed = 12345;
  FILE* f = fopen(SAVE_FILE, "r");
  if (f) {
    char line[2200];
    while (fgets(line, sizeof(line), f)) {
      float v;
      int i;
      if (sscanf(line, "top=%f", &v) == 1 && isfinite(v) && v >= 0) run.top = v;
      else if (sscanf(line, "art=%d", &i) == 1) run.art = i == PEPE_RUN_ART_DUCK ? 1 : 0;
      else if (sscanf(line, "progress=%d", &i) == 1) run.has_progress = i == 1;
      else if (sscanf(line, "score=%f", &v) == 1 && isfinite(v) && v >= 0) run.score = v;
      else if (sscanf(line, "speed=%f", &v) == 1 && isfinite(v)) run.speed = fminf(TOP_SPEED, fmaxf(START_SPEED, v));
      else if (sscanf(line, "duck=%f", &v) == 1 && isfinite(v)) run.duck = fminf(DUCK_SECONDS, fmaxf(0, v));
      else if (sscanf(line, "hearts=%d", &i) == 1) run.hearts = i < 0 ? 0 : i > MAX_HEARTS ? MAX_HEARTS : i;
      else if (sscanf(line, "clock=%f", &v) == 1 && isfinite(v) && v >= 0) run.clock = fmodf(v, DAY_SECONDS);
      else if (!strncmp(line, "wallet=", 7)) wallet_from_json(line + 7);
      else if (sscanf(line, "rev=%lld", &wallet.rev) == 1) {}
      else if (sscanf(line, "account=%u", &wallet.account) == 1) {}
      // The first shop's lines (before the wallet was one JSON line).
      else if (sscanf(line, "coins=%d", &i) == 1) wallet.coins = i < 0 ? 0 : i;
      else if (sscanf(line, "shoes=%d", &i) == 1) wallet.level[UPG_SHOES] = clampi(i, 0, 5);
      else if (sscanf(line, "pants=%d", &i) == 1) wallet.level[UPG_PANTS] = clampi(i, 0, 5);
      else if (sscanf(line, "shirt=%d", &i) == 1) wallet.level[UPG_SHIRT] = clampi(i, 0, 5);
      else if (sscanf(line, "hat=%d", &i) == 1) wallet.level[UPG_HAT] = clampi(i, 0, 5);
    }
    fclose(f);
  }
  run.weapon = -1;
  // A run that was going on when the game was left is the one to Continue; a game over is not.
  run.state = run.has_progress ? ST_RESUME : ST_TITLE;
}

int pepe_run_art(void) { load(); return run.art; }
void pepe_run_set_art(int art) { load(); run.art = art == PEPE_RUN_ART_DUCK ? 1 : 0; save(); }
bool pepe_run_playing(void) { return run.loaded && run.state == ST_RUN; }
void pepe_run_set_paused(bool paused) { run.paused = paused; }
static bool (*board_hook)(ImVec2, ImVec2);
static void (*report_hook)(int, int);
static float unreported;  // seconds played not yet sent
void pepe_run_set_hooks(bool (*board)(ImVec2, ImVec2), void (*report)(int, int)) { board_hook = board; report_hook = report; }
static void report(void) {
  if (report_hook && (unreported >= 1 || run.score >= 1)) report_hook((int)run.score, (int)unreported);
  unreported = 0;
}
// ---- the Pepe Dev Workbench's values (game/debug_menu.c draws it) ---------------------------------------------------
#define TUNE(field, key, section, low, high, format) {key, section, &tuning.field, &tuning_shipped.field, &tuning_factory.field, low, high, format}
static const pepe_tuning_field tuning_fields[] = {
  TUNE(jump, "jump", "MOVEMENT", 250, 800, "%.0f"), TUNE(gravity, "gravity", "MOVEMENT", 700, 2600, "%.0f"),
  TUNE(start_speed, "start_speed", "MOVEMENT", 100, 500, "%.0f"), TUNE(top_speed, "top_speed", "MOVEMENT", 250, 1400, "%.0f"),
  TUNE(acceleration, "acceleration", "MOVEMENT", 0, 25, "%.1f"),
  TUNE(trampoline_speed, "trampoline_speed", "TRAMPOLINE", 250, 1000, "%.0f"), TUNE(trampoline_pace, "trampoline_pace", "TRAMPOLINE", 0, 3, "%.2f"),
  TUNE(trampoline_float, "trampoline_float", "TRAMPOLINE", .3f, 1, "%.2f"),
  TUNE(jet_thrust, "jet_thrust", "JETPACK", 800, 5000, "%.0f"), TUNE(jet_climb, "jet_climb", "JETPACK", 100, 600, "%.0f"),
  TUNE(jet_fuel, "jet_fuel", "JETPACK", .2f, 30, "%.2f"), TUNE(oxygen, "oxygen", "JETPACK", 3, 60, "%.0f"),
  TUNE(rocket_seconds, "rocket_seconds", "JETPACK", 2, 40, "%.0f"), TUNE(rocket_speed, "rocket_speed", "JETPACK", 1, 3, "%.2f"),
  TUNE(duck_speed, "duck_speed", "RIDERS", 1, 3, "%.2f"), TUNE(duck_seconds, "duck_seconds", "RIDERS", 2, 40, "%.0f"),
  TUNE(joe_speed, "joe_speed", "RIDERS", 0, 500, "%.0f"),
  TUNE(cheer_first, "cheer_first", "CHEERING", 500, 50000, "%.0f"), TUNE(cheer_every, "cheer_every", "CHEERING", 1000, 200000, "%.0f"),
  TUNE(cheer_spacing, "cheer_spacing", "CHEERING", 30, 250, "%.0f"),
  TUNE(scene_distance, "scene_distance", "SCENES", 1500, 100000, "%.0f"),
  TUNE(vehicle_speed, "vehicle_speed", "SCENES", 0, 600, "%.0f"), TUNE(truck_speed, "truck_speed", "SCENES", 0, 600, "%.0f"),
  TUNE(air_gap, "air_gap", "SCENES", 300, 8000, "%.0f"),
  TUNE(checkpoint_first, "checkpoint_first", "ECONOMY", 20, 2000, "%.0f"), TUNE(checkpoint_growth, "checkpoint_growth", "ECONOMY", 0, 1000, "%.0f"),
  TUNE(checkpoint_coins, "checkpoint_coins", "ECONOMY", 1, 200, "%.0f"), TUNE(checkpoint_coins_growth, "checkpoint_coins_growth", "ECONOMY", 0, 100, "%.0f"),
  TUNE(price_scale, "price_scale", "ECONOMY", .1f, 5, "%.2f"),
};
#undef TUNE
int pepe_run_tuning_count(void) { return (int)(sizeof(tuning_fields) / sizeof(tuning_fields[0])); }
const pepe_tuning_field* pepe_run_tuning_field(int i) { return i >= 0 && i < pepe_run_tuning_count() ? &tuning_fields[i] : NULL; }
// From the social server: the values everyone plays with. A developer's edits not yet shipped stay as they are.
void pepe_run_tuning_shipped(const char* key, float value) {
  for (int i = 0; i < pepe_run_tuning_count(); i++) {
    const pepe_tuning_field* f = &tuning_fields[i];
    if (strcmp(f->key, key) || !isfinite(value)) continue;
    value = fminf(f->high, fmaxf(f->low, value));
    if (*f->value == *f->shipped) *f->value = value;
    *f->shipped = value;
  }
}
void pepe_run_tuning_revert(void) { tuning = tuning_shipped; }
void pepe_run_tuning_factory(void) { tuning = tuning_factory; }
// Shipped: what is set now becomes what everyone gets (the caller sends it); as JSON {"key":value,...}.
int pepe_run_tuning_json(char* out, int size) {
  int n = snprintf(out, size, "{");
  for (int i = 0; i < pepe_run_tuning_count() && n < size; i++) n += snprintf(out + n, size - n, "%s\"%s\":%.4g", i ? "," : "", tuning_fields[i].key, *tuning_fields[i].value);
  if (n < size) n += snprintf(out + n, size - n, "}");
  tuning_shipped = tuning;
  return n;
}
void pepe_run_icon(ImDrawList* draw, ImVec2 min, ImVec2 max) {
  load();
  sprite* s = sprite_get(run.art, SP_RUN);
  if (s) picture_atlas_draw_quad(draw, sprite_frame(s, 0), s->side, s->side, min, (ImVec2){max.x, min.y}, max, (ImVec2){min.x, max.y}, 0xffffffff);
}
// ---- the save kept with the account (game/loop.c sets the hook; the social code fetches and sends) ----------------------
void pepe_run_set_sync(void (*push)(const char* json, long long rev)) { sync_push = push; }
void pepe_run_sync_received(const char* json, long long rev, unsigned account) {
  load();
  bool fresh = account != wallet.account;
  // The account's save is newer (or this game holds another account's): it is the one. Else this game's is sent.
  if (json && rev > 0 && (fresh || rev > wallet.rev)) {
    int seen = wallet.shop_seen;
    memset(&wallet, 0, sizeof(wallet)); wallet.accessory = -1; wallet.rides = 1; wallet.pet = -1;
    wallet_from_json(json);
    wallet.shop_seen |= seen; wallet.rev = rev;
    wallet_json(synced, sizeof(synced));
  } else {
    snprintf(synced, sizeof(synced), "%s", json && rev > 0 ? json : "");
    if (rev < wallet.rev || fresh) wallet.dirty = true, sync_wait = 1e9f;
  }
  wallet.account = account;
  save();
}
bool pepe_run_sync_linked(void) { return run.loaded && wallet.account != 0; }
void pepe_run_pause(void) { if (run.loaded && run.state == ST_RUN) run.held = true; }
float pepe_run_score(void) { return run.loaded ? run.score : 0; }

// A clear road ahead: what is on it is gone, the next thing comes after a moment.
static void clear_road(void) {
  memset(run.things, 0, sizeof(run.things));
  run.spawn = run.dist + 520;
  run.y = 0; run.vy = 0; run.grounded = true; run.swimming = false; run.fell = false;
  run.pet_flying = false; run.launch = 0; run.jetpack = false; run.jet_flown = false; run.thrusting = false; run.drop_t = 0;
  run.fuel = 0; run.space = false; run.climb = 0; run.rocket = 0; run.sky_spawn = run.dist + 900;
  run.jet_armed = false; run.air_spawn = run.dist + tuning.air_gap * (.6f + rnd() * .8f);
}
// The checkpoints (Pepe Coins, Hill Climb style): further apart each time, each giving more coins (the hat adds).
static float checkpoint_at(int k) { return tuning.checkpoint_first * (k + 1) + tuning.checkpoint_growth * k * (k + 1) * .5f; }
static int checkpoint_reward(int k) { return (int)roundf((tuning.checkpoint_coins + tuning.checkpoint_coins_growth * k) * (1 + bonus_per_level[UPG_HAT] * wallet.level[UPG_HAT] + (wallet.pet == PET_KITTEN ? .25f : 0))); }
static void coins_add(int n) { wallet.coins += n; wallet.earned += n; run.run_coins += n; wallet_changed(); }
static void banner(const char* text) { snprintf(run.banner, sizeof(run.banner), "%s", text); run.banner_t = 2.6f; }
// ---- daily challenges --------------------------------------------------------------------------------------------------
// Three a day (UTC), the same for everyone that day: picked from the day's number.
static int today(void) { return (int)(time(NULL) / 86400); }
static void daily_refresh(void) {
  int day = today();
  if (wallet.daily.day == day) return;
  unsigned seed = (unsigned)day * 2654435761u;
  wallet.daily.day = day;
  for (int i = 0; i < 3; i++) {
    int kind;
    do { seed = seed * 1664525u + 1013904223u; kind = (int)((seed >> 8) % CH_KINDS); } while ((i > 0 && kind == wallet.daily.kind[0]) || (i > 1 && kind == wallet.daily.kind[1]));
    seed = seed * 1664525u + 1013904223u;
    wallet.daily.kind[i] = kind; wallet.daily.tier[i] = kind == CH_ESCAPE || kind == CH_PLANETS ? 0 : (int)((seed >> 8) % 3);
    wallet.daily.progress[i] = 0; wallet.daily.done[i] = 0;
  }
  // no wallet_changed(): the roll comes from the day alone, so a new day with no play sends nothing
}
static int challenge_target(int i) { int k = wallet.daily.kind[i]; return challenge_base[k] * (1 + wallet.daily.tier[i]); }
static int challenge_reward(int i) { return 50 * (1 + wallet.daily.tier[i]) + (wallet.daily.kind[i] == CH_ESCAPE ? 50 : 0); }
// Something counted: the stat, and the day's challenges of that kind (a score: the best of the day).
static void count(int stat, int challenge, long long n) {
  if (stat >= 0) wallet.stats[stat] += n;
  daily_refresh();
  for (int i = 0; i < 3 && challenge >= 0; i++) {
    if (wallet.daily.kind[i] != challenge || wallet.daily.done[i]) continue;
    if (challenge == CH_SCORE) wallet.daily.progress[i] = (int)fmaxf((float)wallet.daily.progress[i], (float)n);
    else wallet.daily.progress[i] += (int)n;
    if (wallet.daily.progress[i] >= challenge_target(i)) {
      wallet.daily.done[i] = 1;
      int reward = challenge_reward(i);
      wallet.coins += reward; wallet.earned += reward;
      char text[96]; snprintf(text, sizeof(text), LocalizeText("TEXT_PEPE_DAILY_DONE"), reward); banner(text);
    }
  }
  wallet_changed();
}
// The weapon he gets from a pickup (or the store): the one he has upgraded to, with its ammunition.
static void arm(void) {
  run.weapon = wallet.level[UPG_WEAPON];
  int ammo = wallet.level[UPG_AMMO];
  run.ammo = run.weapon == WEAPON_KNIFE ? 1 : run.weapon == WEAPON_MACHETE ? 2 : run.weapon == WEAPON_PISTOL ? 1 + (ammo < 2 ? ammo : 2) : 3 + ammo;
}
// The milestones the cheering Pepes come out for: 10k, 25k, 50k, then every 50k.
// The milestones the cheering Pepes come out for: the first (10k), two and a half times it, five times it, then
// every cheer_every after that (tuning).
static float milestone_at(int k) { static const float first[] = {1, 2.5f, 5}; return k < 3 ? first[k] * tuning.cheer_first : 5 * tuning.cheer_first + tuning.cheer_every * (k - 2); }
static void start(bool keep) {
  if (!keep) { run.score = 0; run.speed = START_SPEED; run.duck = 0; run.hearts = 0; run.clock = 0; run.weapon = -1; count(STAT_RUNS, -1, 1); }
  run.cam = 0; run.pet_used = false; run.cellar = false; run.kidnap_t = run.fade_t = 0; run.banner_t = 0; run.since_van = run.since_family = 0; run.ride = wallet.ride;
  memset(run.bullets, 0, sizeof(run.bullets));
  // The next milestone to cheer: the first one past the score he starts with.
  run.milestone = 0;
  while (milestone_at(run.milestone) <= run.score) run.milestone++;
  run.oxygen = OXYGEN; run.since_knife = run.since_rocket = 0;
  run.checkpoint = 0;
  while (checkpoint_at(run.checkpoint) <= run.score) run.checkpoint++;
  run.checkpoint_t = 0; run.shop_open = false;
  if (!keep) run.run_coins = 0;
  run.scene = run.scene_prev = SCENE_MEADOW; run.scene_at = 0; run.scene_next = tuning.scene_distance * (.75f + rnd() * .5f);
  memset(particles, 0, sizeof(particles));
  run.dist = 0; run.since_duck = 0; run.since_heart = 0; run.since_jet = 0; run.invulnerable = keep ? 1.5f : 0;
  run.seed ^= (unsigned)(igGetTime() * 1000);
  pepe_doll.active = goose_doll.active = false;
  clear_road();
  // What was bought in the store for this run: hearts, and a start with the knife, on the goose, with a jetpack.
  if (!keep) {
    run.hearts = wallet.stock[STORE_HEART] < MAX_HEARTS ? wallet.stock[STORE_HEART] : MAX_HEARTS; wallet.stock[STORE_HEART] = 0;
    if (wallet.stock[STORE_WEAPON]) { arm(); wallet.stock[STORE_WEAPON] = 0; }
    if (wallet.stock[STORE_RIDE]) { run.ride = wallet.ride; run.duck = DUCK_SECONDS * (run.ride == RIDE_BICYCLE ? 1.5f : 1); wallet.stock[STORE_RIDE] = 0; }
    if (wallet.stock[STORE_JETPACK]) { run.jetpack = true; run.fuel = JET_FUEL; wallet.stock[STORE_JETPACK] = 0; }
  }
  run.state = ST_RUN; run.has_progress = true;
  save();
}
// He falls: his ragdoll, then the game over (or a heart to get up again). Nothing of this run is kept to Continue.
// This run's distance and time into the stats (and the day's best score).
static float run_seconds;
static void flush_stats(void) {
  count(STAT_DISTANCE, -1, (long long)run.score);
  count(STAT_SECONDS, -1, (long long)run_seconds);
  count(-1, CH_SCORE, (long long)run.score);
  run_seconds = 0;
}
static void die(float vx, float vy, float spin) {
  // His goose (the pet) takes it for him, once a run: it flies off, he bounces up and runs on.
  if (wallet.pet == PET_GOOSE && !run.pet_used) {
    static const float goose_cuts[] = {0, .5f, 1};
    run.pet_used = true;
    ragdoll_start(&goose_doll, sprite_get(run.art, SP_GOOSE), (int)run.anim, goose_cuts, 2, run.dist + RUNNER_X - 34, GROUND - 40, 34, 220, -320, 4, .5f);
    run.fell = false; run.swimming = false; run.grounded = false; run.y = fmaxf(run.y, floor_at(run.dist + RUNNER_X, NULL)) + 2; run.vy = 460; run.invulnerable = 1.6f;
    banner(LocalizeText("TEXT_PEPE_PET_SAVED"));
    return;
  }
  if (run.score > run.top) run.top = run.score;
  flush_stats();
  static const float pepe_cuts[] = {0, .42f, .7f, 1};
  bool duck = run.duck > 0;
  float size = duck ? DUCK_SIZE : PEPE_SIZE, bottom = GROUND - run.y + (duck ? 6 : 3);
  ragdoll_start(&pepe_doll, sprite_dressed(run.art, duck ? 1 : 0, NULL), (int)run.anim, pepe_cuts, 3, run.dist + RUNNER_X, bottom - size, size, vx, vy, spin, 1e9f);
  run.state = ST_DEAD;
  run.dead_t = 0;
  run.has_progress = false;
  report();
  save();
}
static void revive(void) {
  if (run.hearts <= 0) return;
  run.hearts--;
  pepe_doll.active = false;
  run.duck = 0;
  clear_road();
  run.oxygen = OXYGEN;
  run.invulnerable = 2;
  run.state = ST_RUN; run.has_progress = true;
  save();
}
void pepe_run_hide(void) {
  if (!run.loaded) return;
  if (run.state == ST_RUN) flush_stats();
  if (run.state == ST_RUN) report();
  run.paused = false;
  if (run.state == ST_RUN) { if (run.score > run.top) run.top = run.score; run.state = ST_RESUME; run.has_progress = true; }
  else if (run.state == ST_DEAD) run.state = ST_TITLE;
  save();
}

// The ground's height above the flat ground at world x (hills), and whether there is a water pit there.
static float ground_at(float x, bool* pit) {
  float h = 0;
  if (pit) *pit = false;
  for (int i = 0; i < THINGS; i++) {
    thing* t = &run.things[i];
    if (t->w <= 0 || (t->kind != OB_PIT && t->kind != OB_HILL) || x < t->x || x > t->x + t->w) continue;
    if (t->kind == OB_HILL) h += t->h * (.5f - .5f * cosf(2 * PI_F * (x - t->x) / t->w));
    else if (pit) *pit = true;
  }
  return h;
}
// What he stands on at world x: the ground, or a box's top (a crate, a hay bale, a dumpster, a car's roof).
static bool smooth(const thing* t) { return t->alive && t->w > 0 && t->hit <= 0 && (t->kind == OB_CRATE || t->kind == OB_VEHICLE || t->kind == OB_VAN || t->kind == OB_FAMILY_CAR || (t->kind == OB_JOE && t->variant == 1)); }
static float floor_at(float x, bool* pit) {
  float h = ground_at(x, pit);
  for (int i = 0; i < THINGS; i++) {
    thing* t = &run.things[i];
    if (!smooth(t) || x < t->x + 2 || x > t->x + t->w - 2) continue;
    float top = ground_at(t->x + t->w * .5f, NULL) + t->h;
    if (top > h) { h = top; if (pit) *pit = false; }
  }
  return h;
}
static thing* new_thing(void) {
  for (int i = 0; i < THINGS; i++) if (run.things[i].w <= 0) return &run.things[i];
  return NULL;
}
// The next thing on the road at world x; it takes up to its width plus a gap long enough to land and jump again.
// In space: planets and asteroids at all heights, now and then a rocket to catch.
static void spawn_space(float x) {
  thing* t = new_thing();
  if (!t) { run.sky_spawn = x + 200; return; }
  float r = rnd();
  int kind = r < .4f ? OB_PLANET : OB_ASTEROID;
  if (run.since_rocket > 10 + rnd() * 10 && run.rocket <= 0) { kind = OB_ROCKET; run.since_rocket = 0; }
  *t = (thing){.kind = kind, .x = x, .alive = true};
  switch (kind) {
    case OB_PLANET: t->w = 40 + rnd() * 50; t->h = rnd() < .35f ? 1 : 0; t->hit = rnd(); break;   // h: rings; hit: its colour
    case OB_ASTEROID: t->w = 9 + rnd() * 14; t->vy = (rnd() - .5f) * 40; t->hit = rnd(); break; // vy: it drifts up or down
    case OB_ROCKET: t->w = 26; break;
  }
  t->y = SPACE_LOW + t->w * .5f + rnd() * fmaxf(1, SPACE_TOP - SPACE_LOW - 10 - t->w);  // its centre's height
  run.sky_spawn = x + t->w + run.speed * (.35f + rnd() * .6f);
}
// The lower stratosphere, now and then: a flock's bird flapping by, or an airliner flying at him.
static void spawn_air(float x) {
  thing* t = new_thing();
  run.air_spawn = x + tuning.air_gap * (.6f + rnd() * .8f);
  if (!t) return;
  bool plane = rnd() < .3f;
  *t = (thing){.kind = plane ? OB_PLANE : OB_BIRD, .x = x, .alive = true, .vy = rnd() * 6.3f};  // vy: its flight's phase
  t->w = plane ? 30 * PX * .9f : 7 * PX; t->h = plane ? PLANE_ROWS * PX * .9f : 4 * PX;
  t->y = AIR_LOW + rnd() * (AIR_HIGH - AIR_LOW);  // its bottom's height
}
static void vehicle_size(thing* t) {
  if (t->variant) { t->w = 46 * PX * .85f; t->h = TRUCK_ROWS * PX * .85f; }
  else { t->w = 26 * PX; t->h = 11 * PX; }
}
// Coins on the road: a line along the ground from a to b, or an arc over something (centre cx, its top at top).
static void coin_line(float a, float b) {
  for (float x = a; x <= b; x += 22) { thing* c = new_thing(); if (!c) return; *c = (thing){.kind = OB_COIN, .x = x, .w = 10, .h = 10, .alive = true, .y = ground_at(x, NULL) + 12}; }
}
static void coin_arc(float cx, float top) {
  for (int k = 0; k < 5; k++) { thing* c = new_thing(); if (!c) return; float d = k - 2.f; *c = (thing){.kind = OB_COIN, .x = cx + d * 20 - 5, .w = 10, .h = 10, .alive = true, .y = top + 22 + 30 * (1 - d * d / 4)}; }
}
static void spawn(float x) {
  thing* t = new_thing();
  if (!t) { run.spawn = x + 200; return; }
  // In the cellar: at its end the way out (a door), then nothing more until he is through it.
  if (run.cellar && x >= run.cellar_end) {
    *t = (thing){.kind = OB_DOOR, .x = x, .w = 10 * PX * 1.4f, .h = 11 * PX * 1.4f, .alive = true, .scene = SCENE_CELLAR};
    run.spawn = x + 1e7f;
    return;
  }
  // The kidnapper van now and then (not in the cellar), and the broken-down family by the road.
  if (!run.cellar && run.score > 400 && run.since_van > 70 + rnd() * 50) {
    run.since_van = 0;
    // Its roof (to stand on) is 0.79 of its picture's height above the road.
    *t = (thing){.kind = OB_VAN, .x = x, .w = 86, .alive = true, .scene = run.scene};
    t->h = t->w * 132 / 240 * .79f;
    run.spawn = x + t->w + run.speed * 1.8f + 120;
    return;
  }
  if (!run.cellar && run.score > 200 && run.since_family > 80 + rnd() * 60) {
    run.since_family = 0;
    // Him plowing through the family (they fly), then their car to jump.
    static const float widths[3] = {32, 26, 30};
    float at = x;
    for (int k = 0; k < 3; k++) {
      thing* f = k ? new_thing() : t;
      if (!f) break;
      int which = k == 0 ? PIC_FAMILY_LEFT : k == 1 ? PIC_FAMILY_GRILL : PIC_FAMILY_RIGHT;
      *f = (thing){.kind = OB_FAMILY, .variant = k, .x = at, .w = widths[k], .alive = true, .scene = run.scene};
      f->h = f->w * pic_aspect(which);
      at += widths[k] + 6;
    }
    thing* car = new_thing();
    if (car) { *car = (thing){.kind = OB_FAMILY_CAR, .x = at + 60, .w = 70, .alive = true, .scene = run.scene}; car->h = car->w * 108 / 190 * .76f; at = car->x + car->w; }
    run.spawn = at + run.speed * .9f + 90;
    return;
  }
  // Past the scene's distance: the next scene, any other one, starts here (the road blends into it).
  if (!run.cellar && x >= run.scene_next) {
    int next = (run.scene + 1 + (int)(rnd() * (SCENES - 1))) % SCENES;
    run.scene_prev = run.scene; run.scene = next; run.scene_at = x;
    run.scene_next = x + tuning.scene_distance * (.75f + rnd() * .5f);
  }
  const scene* sc = &scenes[run.scene];
  float r = rnd();
  int kind = r < .17f ? OB_BANANA : r < .30f ? OB_ROCK : r < .40f ? OB_CONE : r < .50f ? OB_CRATE : r < .61f ? OB_PIT : r < .67f ? OB_TRAMPOLINE : r < .75f ? OB_JOE : r < .84f ? OB_CRITTER : OB_HILL;
  // Joe only once the run is under way; the Meadow has no creature but him; flat scenes have no hills.
  if (kind == OB_JOE && run.score < 40) kind = OB_BANANA;
  if (kind == OB_CRITTER && sc->creature_speed <= 0) kind = OB_JOE;
  if (kind == OB_JOE && run.score < 40) kind = OB_ROCK;
  if (kind == OB_HILL && sc->hills <= 0) kind = r < .92f ? OB_CRATE : OB_BANANA;
  if (run.cellar && (kind == OB_JOE || kind == OB_TRAMPOLINE)) kind = OB_CRITTER;
  // On the highway the boxes and the creatures are traffic, cars and semi trucks driving at him; in the city some.
  bool vehicle = (run.scene == SCENE_HIGHWAY && (kind == OB_CRATE || kind == OB_CRITTER)) || (run.scene == SCENE_CITY && kind == OB_CRITTER && rnd() < .45f);
  // A duck about every half minute; a heart about half as often; a jetpack about as often as a heart.
  if (run.since_duck > 25 + rnd() * 15 && run.duck <= 0) { kind = OB_DUCK; run.since_duck = 0; }
  else if (run.since_heart > 55 + rnd() * 30 && run.hearts < MAX_HEARTS) { kind = OB_HEART; run.since_heart = 0; }
  else if (run.since_jet > 45 + rnd() * 30 && !run.jetpack) { kind = OB_JETPACK; run.since_jet = 0; }
  else if (run.since_knife > 35 + rnd() * 30 && run.weapon < 0 && run.score > 60) { kind = OB_KNIFE; run.since_knife = 0; }
  *t = (thing){.kind = kind, .x = x, .alive = true, .scene = run.scene};
  if (vehicle && kind != OB_DUCK && kind != OB_HEART && kind != OB_JETPACK && kind != OB_KNIFE) { t->kind = kind = OB_VEHICLE; t->variant = run.scene == SCENE_HIGHWAY && rnd() < .4f; }
  // The further he gets, the bigger the hills (up to about four times as high).
  float grow = 1 + fminf(2.5f, run.score / 900);
  const scene_art* look = kind == OB_BANANA ? &sc->small1 : kind == OB_ROCK ? &sc->small2 : kind == OB_CONE ? &sc->tall : kind == OB_CRATE ? &sc->box : NULL;
  if (look) { t->w = (float)strlen(look->rows[0]) * PX; t->h = look->count * PX; }
  switch (kind) {
    case OB_PIT: t->w = 34 + rnd() * fminf(36, run.speed * .06f); t->h = 0; break;
    case OB_HILL: t->h = fminf(62, (14 + rnd() * 16) * grow * sc->hills); t->w = (150 + rnd() * 120) * (sc->hills > 1 ? 1.4f : 1) + t->h * 3.5f; break;
    case OB_DUCK: case OB_HEART: case OB_JETPACK: case OB_KNIFE: t->w = 26; t->h = 26 + rnd() * 34; break; // h: how high it floats
    case OB_TRAMPOLINE: t->w = 16 * PX; t->h = 5 * PX; break;
    case OB_JOE:
      // Joe on foot, or (further on) in the Patty Wagon.
      if (run.score > 300 && rnd() < .3f) { t->variant = 1; t->w = 60; t->h = 60 * 168 / 220 * .8f; } else { t->w = 24; t->h = 44; }
      break;
    case OB_VEHICLE: vehicle_size(t); break;
    case OB_CRITTER: {
      // Its creature: a tumbleweed rolling, a pigeon walking, a car driving, a chicken running, all at him.
      static const float sizes[ALL_SCENES][2] = {{0, 0}, {16, 16}, {8 * PX, 6 * PX}, {26 * PX, 11 * PX}, {8 * PX, 8 * PX}, {10 * PX, 5 * PX}};
      t->w = sizes[run.scene][0]; t->h = sizes[run.scene][1];
      break;
    }
  }
  // Now and then two of the first small thing in a row.
  if (kind == OB_BANANA && rnd() < .3f) t->w = t->w * 2 + 2 * PX;
  float reach = run.speed * .55f;
  // Joe and the creatures come to meet him: more room after them. A trampoline throws him: more room to land.
  float extra = kind == OB_VEHICLE ? reach * (t->variant ? 1.9f : 1.5f) : kind == OB_JOE || kind == OB_CRITTER ? reach * .8f : kind == OB_TRAMPOLINE ? run.speed * 1.2f : 0;
  run.spawn = x + t->w + extra + (kind == OB_HILL ? 40 : reach + 70 + rnd() * run.speed * .9f);
  // Coins: an arc over a pit or something small to jump, or a line along the road in the gap after it.
  if ((kind == OB_PIT || kind == OB_BANANA || kind == OB_ROCK) && rnd() < .35f) coin_arc(t->x + t->w * .5f, ground_at(t->x + t->w * .5f, NULL) + t->h);
  else if (kind != OB_HILL && rnd() < .45f) {
    float a = t->x + t->w + extra * .5f + 50, b = run.spawn - 50;
    if (b - a > 60) coin_line(a, fminf(b, a + 22 * 9));
  }
}

// Joe, once he is in sight: he runs at Pepe, along the ground and over the hills, hopping over what is in his way.
static void joe_update(thing* t, float dt) {
  if (t->hit > 0) { t->hit -= dt; if (t->hit <= 0) t->w = 0; return; }
  if (t->x - run.dist > run.view + 30) return;
  // In the Patty Wagon he drives faster and does not hop.
  if (t->variant == 1) { t->x -= JOE_SPEED * 1.7f * dt; return; }
  t->x -= JOE_SPEED * dt;
  if (t->y > 0 || t->vy > 0) { t->vy -= GRAVITY * dt; t->y += t->vy * dt; if (t->y <= 0) { t->y = 0; t->vy = 0; } return; }
  // Something just ahead of him (on his left): a hop. A pit too, or he would run into it.
  for (int i = 0; i < THINGS; i++) {
    thing* o = &run.things[i];
    if (o == t || o->w <= 0 || o->kind == OB_HILL || o->kind == OB_DUCK || o->kind == OB_HEART || o->kind == OB_JETPACK || o->kind == OB_JOE || (o->kind >= OB_CHEER && o->kind != OB_VEHICLE) || (!o->alive && o->kind != OB_PIT)) continue;
    float gap = t->x - (o->x + o->w);
    if (gap > 0 && gap < 26) { t->vy = o->kind == OB_PIT ? 330 : 300; t->y = .01f; break; }
  }
}
// The jetpack falls off (he landed with it): it tumbles down where he was and fades.
static void jetpack_drop(void) {
  run.jetpack = false; run.jet_flown = false; run.thrusting = false; run.fuel = 0;
  run.drop_x = run.dist + RUNNER_X - 14; run.drop_y = GROUND - run.y - 28; run.drop_vy = -120; run.drop_t = 1.2f;
}
// Joe down (shot, barked away): he comes apart (out of the Patty Wagon, which goes too), blood flying.
static void joe_down(thing* joe) {
  joe->hit = .9f;
  float cx = joe->x + joe->w * .5f, cy = GROUND - ground_at(cx, NULL) - joe->y - 26;
  for (int i = 0; i < 30; i++) { float a = -PI_F * (.05f + .9f * rnd()), v = 80 + rnd() * 240; particle_add(cx, cy, cosf(a) * v + 60, sinf(a) * v, 2.2f + rnd() * 2, 1.2f + rnd() * 2, rnd() < .5f ? COL(200, 16, 30, 255) : COL(150, 8, 20, 255), true); }
  count(STAT_JOES, CH_JOES, 1);
}
// Joe stabbed with the knife: he comes apart, and blood sprays, falls and lies on the ground a while.
static void stab(thing* joe) {
  count(STAT_JOES, CH_JOES, 1);
  joe->hit = .9f;
  if (run.weapon >= 0 && --run.ammo <= 0) run.weapon = -1;
  float cx = joe->x + joe->w * .5f, cy = GROUND - ground_at(cx, NULL) - joe->y - 26;
  for (int i = 0; i < 46; i++) {
    float a = -PI_F * (.05f + .9f * rnd()), v = 80 + rnd() * 260;
    ImU32 c = rnd() < .5f ? COL(200, 16, 30, 255) : rnd() < .5f ? COL(150, 8, 20, 255) : COL(235, 50, 50, 255);
    particle_add(cx + (rnd() - .5f) * 8, cy + (rnd() - .5f) * 10, cosf(a) * v + 60, sinf(a) * v, 2.5f + rnd() * 2, 1.2f + rnd() * 2.2f, c, true);
  }
}
static ImU32 palette_color(char key) { for (size_t k = 0; k < sizeof(palette) / sizeof(palette[0]); k++) if (palette[k].key == key) return palette[k].color; return 0; }
// A thing hit by Pepe flying off a trampoline: it shatters into its own pixels, which fly, fall and lie a while.
static void shatter_art(const char* const* rows, int count, float x, float top, float pixel, bool flipped) {
  int cells = 0;
  for (int r = 0; r < count; r++) cells += (int)strlen(rows[r]);
  int step = cells > 220 ? 2 : 1;
  float cx = x + (float)strlen(rows[0]) * pixel * .5f, cy = top + count * pixel * .5f;
  for (int r = 0; r < count; r += step)
    for (int c = 0, w = (int)strlen(rows[r]); c < w; c += step) {
      ImU32 color = palette_color(rows[r][flipped ? w - 1 - c : c]);
      if (!color) continue;
      float px = x + (c + .5f) * pixel, py = top + (r + .5f) * pixel, dx = px - cx, dy = py - cy;
      particle_add(px, py, dx * 7 + 140 + (rnd() - .5f) * 160, dy * 7 - 220 - rnd() * 200, 2.2f + rnd() * 1.8f, pixel * step * (.8f + rnd() * .5f), color, true);
    }
}
static void shatter(thing* t) {
  float base = ground_at(t->x + t->w * .5f, NULL), bottom = GROUND - base - (t->kind == OB_BIRD || t->kind == OB_PLANE || t->kind == OB_CRITTER || t->kind == OB_JOE ? t->y : 0);
  const scene* sc = &scenes[t->scene];
  const scene_art* look = t->kind == OB_BANANA ? &sc->small1 : t->kind == OB_ROCK ? &sc->small2 : t->kind == OB_CONE ? &sc->tall : t->kind == OB_CRATE ? &sc->box : NULL;
  if (look) shatter_art(look->rows, look->count, t->x, bottom - look->count * PX, PX, false);
  else if (t->kind == OB_VEHICLE) { float p = t->variant ? PX * .85f : PX; if (t->variant) shatter_art(truck_art, TRUCK_ROWS, t->x, bottom - TRUCK_ROWS * p, p, true); else shatter_art(car_art, 11, t->x, bottom - 11 * p, p, true); }
  else if (t->kind == OB_PLANE) shatter_art(plane_art, PLANE_ROWS, t->x, bottom - t->h, PX * .9f, true);
  else if (t->kind == OB_BIRD) shatter_art(bird_up_art, 4, t->x, bottom - t->h, PX, false);
  else if (t->kind == OB_CRITTER && t->scene == SCENE_CITY) shatter_art(pigeon_art, 6, t->x, bottom - 6 * PX, PX, true);
  else if (t->kind == OB_CRITTER && t->scene == SCENE_FARM) shatter_art(chicken_art, 8, t->x, bottom - 8 * PX, PX, true);
  else if (t->kind == OB_CRITTER && t->scene == SCENE_CELLAR) shatter_art(rat_art, 5, t->x, bottom - 5 * PX, PX, true);
  else if (t->kind == OB_VAN || t->kind == OB_FAMILY_CAR) {
    // A van in pieces: white panels, glass, tyres.
    for (int i = 0; i < 70; i++) {
      float px = t->x + rnd() * t->w, py = bottom - rnd() * t->h;
      ImU32 c = rnd() < .55f ? COL(226, 222, 214, 255) : rnd() < .5f ? COL(40, 40, 44, 255) : COL(150, 190, 220, 255);
      particle_add(px, py, (px - t->x - t->w * .5f) * 6 + 140, -160 - rnd() * 260, 2 + rnd() * 2, 2 + rnd() * 2.5f, c, true);
    }
  }
  else {
    // A tumbleweed's twigs; Joe: he comes apart (his own way), blood flying.
    bool joe = t->kind == OB_JOE;
    for (int i = 0; i < 34; i++) {
      float a = -PI_F * (.05f + .9f * rnd()), v = 90 + rnd() * 240;
      ImU32 c = joe ? (rnd() < .5f ? COL(200, 16, 30, 255) : COL(150, 8, 20, 255)) : (rnd() < .5f ? COL(150, 110, 60, 255) : COL(120, 86, 46, 255));
      particle_add(t->x + t->w * .5f, bottom - t->h * .5f, cosf(a) * v + 80, sinf(a) * v, 2.5f + rnd() * 2, 1.2f + rnd() * 1.8f, c, true);
    }
  }
  if (t->kind == OB_JOE) { t->hit = .9f; count(STAT_JOES, CH_JOES, 1); }
  else { t->alive = false; t->hit = 0; }
}
// A milestone: the cheering Pepes line the road ahead (nothing to jump), confetti flies from them.
static void cheer(void) {
  float x = run.dist + run.view * .45f;
  for (int i = 0; i < 5; i++) {
    thing* t = new_thing();
    if (!t) break;
    *t = (thing){.kind = OB_CHEER, .x = x + i * tuning.cheer_spacing, .w = 40, .h = (float)i, .alive = true};
  }
  run.cheer_t = 4;
}
static void update(float dt, bool jump_pressed, bool jump_held, bool down_held) {
  bool flying = run.jetpack && !run.grounded;
  // The pace: the duck's, a trampoline's long jump, the jetpack's or the rocket's, on top of the run's own.
  float speed = run.speed * (run.duck > 0 ? DUCK_SPEED * (run.ride == RIDE_BICYCLE ? 1.35f : 1) : 1) * (run.rocket > 0 ? ROCKET_SPEED : 1) * (1 + run.launch * LAUNCH_PACE + (flying ? JET_PACE : 0));
  // His outfit: shoes run faster, a shirt carries a jump further.
  speed *= (1 + bonus_per_level[UPG_SHOES] * wallet.level[UPG_SHOES]) * (run.grounded ? 1 : 1 + bonus_per_level[UPG_SHIRT] * wallet.level[UPG_SHIRT]);
  run_seconds += dt;
  run.since_van += dt; run.since_family += dt;
  if (run.banner_t > 0) run.banner_t -= dt;
  if (run.fire_t > 0) run.fire_t -= dt;
  if (run.muzzle_t > 0) run.muzzle_t -= dt;
  if (run.woof_t > 0) run.woof_t -= dt;
  run.bark_t -= dt;
  run.pet_hop += dt * (6 + speed / 60);
  // Kidnapped: the screen goes dark, then he wakes in the cellar; out through its door, back to the road.
  if (run.fade_t > 0) {
    run.fade_t -= dt;
    if (run.fade_t <= .6f && run.kidnap_t > 0) {
      run.kidnap_t = 0;
      if (run.cellar) {
        run.cellar = false; run.scene = run.scene_prev = run.cellar_return; run.scene_at = run.dist; run.scene_next = run.dist + tuning.scene_distance * .5f;
      } else {
        run.cellar = true; run.cellar_return = run.scene; run.scene = run.scene_prev = SCENE_CELLAR; run.scene_at = run.dist; run.cellar_end = run.dist + 520 + 3000;
      }
      {int hearts = run.hearts, weapon = run.weapon, ammo = run.ammo; clear_road(); run.hearts = hearts; run.weapon = weapon; run.ammo = ammo;}
      run.duck = 0; run.rocket = 0; run.invulnerable = 1.2f; run.cam = 0;
    }
  }
  float before = run.score;
  run.dist += speed * dt;
  run.score += speed * dt * .04f;
  run.speed = fminf(TOP_SPEED, run.speed + ACCELERATION * dt);
  run.anim += dt * (6 + speed / 45);
  run.since_duck += dt; run.since_heart += dt; run.since_jet += dt; run.since_knife += dt;
  if (run.space) run.since_rocket += dt;
  run.clock = fmodf(run.clock + dt, DAY_SECONDS);
  if (run.invulnerable > 0) run.invulnerable -= dt;
  if (run.burst_t > 0) run.burst_t -= dt;
  if (run.cheer_t > 0) run.cheer_t -= dt;
  if (run.drop_t > 0) { run.drop_t -= dt; run.drop_vy += GRAVITY * .8f * dt; run.drop_y += run.drop_vy * dt; }
  if ((int)(run.score / 100) != (int)(before / 100)) run.flash = 1.2f;
  if (run.flash > 0) run.flash -= dt;
  if (run.duck > 0) { run.duck -= dt; if (run.duck <= 0) { run.duck = 0; run.invulnerable = fmaxf(run.invulnerable, .6f); } }
  if (run.rocket > 0) { run.rocket -= dt; if (run.rocket <= 0) { run.rocket = 0; run.invulnerable = fmaxf(run.invulnerable, .6f); } }
  // A milestone passed: the cheering (on the ground; in space it waits for him to come back down).
  if (run.score >= milestone_at(run.milestone) && !run.space) { cheer(); run.milestone++; coins_add(100); }
  // A checkpoint passed: its coins (and a little shower of them).
  if (run.checkpoint_t > 0) run.checkpoint_t -= dt;
  while (run.score >= checkpoint_at(run.checkpoint)) {
    run.checkpoint_coins = checkpoint_reward(run.checkpoint);
    coins_add(run.checkpoint_coins);
    run.checkpoint++; run.checkpoint_t = 2.2f;
    count(STAT_CHECKPOINTS, CH_CHECKPOINTS, 1);
    for (int k = 0; k < 18; k++) particle_add(run.dist + RUNNER_X, GROUND - run.y - 30, (rnd() - .3f) * 300, -(200 + rnd() * 260), 1.6f + rnd(), 2.2f, rnd() < .5f ? COL(255, 220, 80, 255) : COL(214, 150, 20, 255), false);
    save();
  }
  particles_update(dt);
  // New things come in from the right; old ones leave on the left.
  while (run.spawn < run.dist + 2600) spawn(run.spawn);
  // Space above: filled in while he is up there or on his way (else it starts at the edge of the view when he comes).
  if (run.y > SPACE_ALT - 160 || run.cam > SPACE_ALT - 260) { while (run.sky_spawn < run.dist + 2600) spawn_space(run.sky_spawn); }
  else run.sky_spawn = fmaxf(run.sky_spawn, run.dist + run.view + 40);
  while (run.air_spawn < run.dist + 2600) spawn_air(run.air_spawn);
  for (int i = 0; i < THINGS; i++) {
    thing* t = &run.things[i];
    if (t->w > 0 && t->x + t->w < run.dist - 200 - view_behind) t->w = 0;
    if (t->w > 0 && t->kind == OB_JOE) joe_update(t, dt);
    // A scene's creature comes at him once in sight, each in its way: a tumbleweed bouncing, a chicken now and then
    // hopping, a pigeon and a car straight on. Knocked away (hit), it flies off and goes.
    if (t->w > 0 && t->kind == OB_CRITTER) {
      if (t->hit > 0) { t->hit -= dt; t->y += 160 * dt; if (t->hit <= 0) t->w = 0; }
      else if (t->x - run.dist < run.view + 30) {
        t->x -= scenes[t->scene].creature_speed * dt;
        bool bouncy = t->scene == SCENE_DESERT || (t->scene == SCENE_FARM && rnd() < dt * .8f);
        if (t->y > 0 || t->vy > 0) { t->vy -= GRAVITY * .8f * dt; t->y += t->vy * dt; if (t->y <= 0) { t->y = 0; t->vy = 0; } }
        else if (bouncy) t->vy = t->scene == SCENE_DESERT ? 160 + rnd() * 120 : 220;
      }
    }
    // Traffic drives at him once it is in sight (as Joe runs); birds flap by, bobbing; planes fly at him.
    if (t->w > 0 && t->alive && t->kind == OB_VEHICLE && t->x - run.dist < run.view + 30) t->x -= (t->variant ? tuning.truck_speed : tuning.vehicle_speed) * dt;
    if (t->w > 0 && t->alive && t->kind == OB_BIRD && t->x - run.dist < run.view + 200) { t->x -= 90 * dt; t->vy += dt * 9; t->y += sinf(t->vy * .5f) * 12 * dt; }
    if (t->w > 0 && t->alive && t->kind == OB_PLANE && t->x - run.dist < run.view + 500) t->x -= 330 * dt;
    // The kidnapper van creeps up on him; a family member plowed through flies off, spinning, and is gone.
    if (t->w > 0 && t->alive && t->kind == OB_VAN && t->x - run.dist < run.view + 30) t->x -= 150 * dt;
    if (t->w > 0 && t->kind == OB_FAMILY && t->hit > 0) { t->hit -= dt; t->x += 260 * dt; t->vy -= GRAVITY * .7f * dt; t->y += t->vy * dt; if (t->hit <= 0) t->w = 0; }
    // Coins: drawn to him within the magnet's reach (and the doggo's).
    if (t->w > 0 && t->alive && t->kind == OB_COIN) {
      float reach = magnet_reach[wallet.level[UPG_MAGNET]] + (wallet.pet == PET_DOGGO ? 60 : 0);
      float dx = run.dist + RUNNER_X - (t->x + 5), dy = run.y + 18 - (t->y + 5), d = sqrtf(dx * dx + dy * dy);
      if (reach > 0 && d < reach && d > 1) { float step = fminf(d, (420 + speed) * dt); t->x += dx / d * step; t->y += dy / d * step; }
    }
    if (t->w > 0 && t->kind == OB_TRAMPOLINE && t->hit > 0) t->hit -= dt;
    if (t->w > 0 && t->kind == OB_ASTEROID) { t->y += t->vy * dt; if (t->y < SPACE_LOW + t->w * .5f || t->y > SPACE_TOP) t->vy = -t->vy; }
    // Confetti from the cheering Pepes while they are in sight.
    if (t->w > 0 && t->kind == OB_CHEER && t->x - run.dist < run.view && t->x > run.dist - 40 && rnd() < dt * 22) {
      static const ImU32 colors[] = {COL(255, 70, 90, 255), COL(255, 210, 60, 255), COL(80, 200, 255, 255), COL(120, 230, 110, 255), COL(220, 120, 255, 255), COL(255, 255, 255, 255)};
      float cx = t->x + t->w * .5f, cy = GROUND - ground_at(cx, NULL) - 40;
      for (int k = 0; k < 3; k++) particle_add(cx, cy, (rnd() - .5f) * 260, -(220 + rnd() * 260), 3 + rnd() * 2, 1.4f + rnd() * 1.4f, colors[(int)(rnd() * 6) % 6], false);
    }
  }

  float x = run.dist + RUNNER_X;
  bool duck = run.duck > 0, rocket = run.rocket > 0;
  // A gun: it fires by itself at Joe (and the van, the creatures) ahead in its range, a shot at a time.
  if (run.weapon >= WEAPON_PISTOL && run.ammo > 0 && run.fire_t <= 0) {
    float hand_y = run.y + (duck ? 34 : 22);
    for (int i = 0; i < THINGS; i++) {
      thing* t = &run.things[i];
      if (t->w <= 0 || !t->alive || t->hit > 0 || (t->kind != OB_JOE && t->kind != OB_VAN && t->kind != OB_CRITTER)) continue;
      float ahead = t->x - x, low = ground_at(t->x + t->w * .5f, NULL) + (t->kind == OB_VAN ? 0 : t->y);
      if (ahead < 0 || ahead > weapon_range[run.weapon] || hand_y < low - 20 || hand_y > low + t->h + 20) continue;
      for (int b = 0; b < 16; b++) if (run.bullets[b].life <= 0) { run.bullets[b].x = x + 14; run.bullets[b].y = hand_y; run.bullets[b].vx = 1100 + speed; run.bullets[b].life = .6f; break; }
      run.fire_t = weapon_cooldown[run.weapon]; run.muzzle_t = .07f;
      count(STAT_SHOTS, CH_SHOTS, 1);
      if (--run.ammo <= 0) run.weapon = -1;
      break;
    }
  }
  // The shots: through the air; the first thing they meet goes down.
  for (int b = 0; b < 16; b++) {
    if (run.bullets[b].life <= 0) continue;
    run.bullets[b].life -= dt; run.bullets[b].x += run.bullets[b].vx * dt;
    for (int i = 0; i < THINGS; i++) {
      thing* t = &run.things[i];
      if (t->w <= 0 || !t->alive || t->hit > 0 || (t->kind != OB_JOE && t->kind != OB_VAN && t->kind != OB_CRITTER)) continue;
      float low = ground_at(t->x + t->w * .5f, NULL) + (t->kind == OB_VAN ? 0 : t->y), by = run.bullets[b].y;
      if (run.bullets[b].x < t->x || run.bullets[b].x > t->x + t->w || by < low - 6 || by > low + t->h + 6) continue;
      if (t->kind == OB_JOE) joe_down(t); else shatter(t);
      run.bullets[b].life = 0;
      break;
    }
  }
  // The shiba barks Joe (or a creature) away now and then.
  if (wallet.pet == PET_SHIBA && run.bark_t <= 0) {
    for (int i = 0; i < THINGS; i++) {
      thing* t = &run.things[i];
      if (t->w <= 0 || !t->alive || t->hit > 0 || (t->kind != OB_JOE && t->kind != OB_CRITTER)) continue;
      float ahead = t->x - x;
      if (ahead < 10 || ahead > 150) continue;
      if (t->kind == OB_JOE) joe_down(t); else shatter(t);
      run.bark_t = 6; run.woof_t = 1;
      break;
    }
  }
  // Space is up there in the same world: above SPACE_ALT the air runs out (not in the rocket, which fills it up
  // again); out of air, or out of fuel, nothing holds him up and he falls back down through the sky to the ground.
  run.space = run.y > SPACE_ALT;
  if (run.space && !rocket) run.oxygen = fmaxf(0, run.oxygen - dt);
  else run.oxygen = fminf(OXYGEN, run.oxygen + dt * (rocket ? 6 : 4));
  bool air = run.oxygen > 0 || !run.space;
  // Fuel: used while it pushes (not in the rocket, which flies itself); empty, the jetpack falls off.
  // Only from a press made in the air: jumping off the ground is a plain jump; press again up there to fly.
  // A press just before landing (still a little in the air, coming down) is a jump, kept for the moment he lands.
  {float above = run.y - floor_at(x, NULL);
   if (run.jump_buffer > 0) run.jump_buffer -= dt;
   if (!jump_held) run.jet_armed = false;
   else if (jump_pressed && !run.grounded) { if (above > 18 || run.vy > 0) run.jet_armed = true; else run.jump_buffer = .18f; }
   if (run.grounded && run.jump_buffer > 0) { jump_pressed = true; run.jump_buffer = 0; }}
  run.thrusting = run.jetpack && jump_held && run.jet_armed && !run.grounded && !duck && !rocket && run.fuel > 0 && air;
  if (run.thrusting) { run.fuel -= dt; if (run.fuel <= 0) { run.fuel = 0; jetpack_drop(); } }
  bool pit = false;
  float ground = floor_at(x, &pit);
  // A planet's top is ground too, up in space: he lands on it and runs over it.
  thing* planet = NULL;
  for (int i = 0; i < THINGS; i++) {
    thing* t = &run.things[i];
    if (t->w <= 0 || !t->alive || t->kind != OB_PLANET) continue;
    float r = t->w * .5f * .85f, dx = x - (t->x + t->w * .5f);
    if (fabsf(dx) > r * .9f) continue;
    float top = t->y + sqrtf(r * r - dx * dx);
    if (run.y >= top - 14 && top > ground) { ground = top; pit = false; planet = t; }
  }
  if (run.grounded) {
    if (pit && !duck) { run.grounded = false; run.fell = true; run.vy = 0; }
    else if (pit && duck) { run.swimming = true; run.y = -4; }
    else if (ground > run.y + 10) {}  // a box's side ahead: he runs into it (the touching below)
    else if (ground < run.y - 10) { run.grounded = false; run.vy = 0; }  // off a box's edge: down he goes
    else {
      // Off the water on the duck: that was its one save.
      if (run.swimming) { run.swimming = false; run.duck = 0; run.invulnerable = 1.0f; }
      run.y = ground;
    }
    if (jump_pressed && !run.fell) { run.vy = JUMP_SPEED * (duck ? (run.ride == RIDE_OSTRICH ? 1.35f : 1.05f) : 1) * (1 + bonus_per_level[UPG_PANTS] * wallet.level[UPG_PANTS]); run.grounded = false; run.swimming = false; if (run.jetpack) run.jet_flown = true; }
  } else {
    // Floating up in space while he can keep himself there; falling as usual (a little gently with a jetpack) below,
    // or when he cannot.
    bool floating = run.space && air && (run.jetpack || rocket);
    float gravity = GRAVITY * (floating ? .22f : run.jetpack ? JET_FALL : jump_held && run.vy > 0 ? .55f : 1) * (down_held ? 2.6f : 1) * (run.launch > 0 ? LAUNCH_FLOAT : 1);
    run.vy -= gravity * dt;
    // The jetpack, held: up, fast; it can even pull him out of a pit before the water has him. The rocket too.
    if (run.thrusting) { run.vy = fminf(JET_CLIMB, run.vy + JET_THRUST * dt); run.jet_flown = true; if (run.fell && run.y > -8) run.fell = false; }
    if (rocket && jump_held && air) run.vy = fminf(JET_CLIMB * .9f, run.vy + JET_THRUST * .6f * dt);
    run.vy = fmaxf(run.vy, -720);
    run.y += run.vy * dt;
    if (run.y > SPACE_TOP) { run.y = SPACE_TOP; run.vy = fminf(run.vy, 0); }
    // The cellar has a ceiling.
    if (run.cellar && run.y > 120) { run.y = 120; run.vy = fminf(run.vy, 0); }
    if (run.y <= ground && run.vy <= 0 && !run.fell) {
      if (pit && !duck) run.fell = true;
      else if (pit && duck) { run.y = -4; run.vy = 0; run.grounded = true; run.swimming = true; }
      else { run.y = ground; run.vy = 0; run.grounded = true; }
      // Landed: the trampoline's jump is over. The jetpack stays on while it has fuel.
      if (run.grounded) { run.launch = 0; if (run.jetpack && run.fuel <= 0) jetpack_drop(); }
      // On a vehicle's roof (a car, a truck, the van, the Patty Wagon): counted.
      if (run.grounded && !planet && run.y > 8)
        for (int i = 0; i < THINGS; i++) {
          thing* t = &run.things[i];
          if (!smooth(t) || t->kind == OB_CRATE || x < t->x || x > t->x + t->w || fabsf(ground_at(t->x + t->w * .5f, NULL) + t->h - run.y) > 2) continue;
          count(STAT_ROOFS, CH_ROOFS, 1);
          break;
        }
      // On a planet (the first time on this one): counted.
      if (run.grounded && planet && planet->variant == 0) { planet->variant = 1; count(STAT_PLANETS, CH_PLANETS, 1); }
    }
    // Into the water: he goes down with it.
    if (run.fell && run.y < -10) { die(0, 60, .5f); return; }
  }

  // Touching things: obstacles end the run (the duck or the rocket takes one for him, the knife Joe), the pickups
  // are his, a trampoline throws him high and far.
  float half = duck ? 17 : rocket ? 20 : 10, height = duck ? 40 : rocket ? 24 : 36;
  float left = x - half, right = x + half, bottom = run.y, top = run.y + height;
  for (int i = 0; i < THINGS; i++) {
    thing* t = &run.things[i];
    if (t->w <= 0 || !t->alive || t->kind == OB_PIT || t->kind == OB_HILL || t->kind == OB_CHEER) continue;
    if (t->kind == OB_BIRD || t->kind == OB_PLANE) {
      // In the air: birds and planes, by their boxes (a little forgiving).
      float in = t->w * .12f;
      if (!(right > t->x + in && left < t->x + t->w - in && top > t->y + 2 && bottom < t->y + t->h - 2)) continue;
      if (run.launch > 0) { shatter(t); continue; }
      if (run.invulnerable > 0) continue;
      if (rocket) { shatter(t); run.rocket = 0; run.invulnerable = 1.5f; continue; }
      if (duck) { shatter(t); run.duck = 0; run.invulnerable = 1.2f; continue; }
      die(-60, -60, -3); return;
    }
    if (t->kind == OB_PLANET || t->kind == OB_ASTEROID || t->kind == OB_ROCKET) {
      // In space: round things, by the distance from his middle to theirs.
      float cx = t->x + t->w * .5f, cy = t->y, dx = fmaxf(left, fminf(cx, right)) - cx, dy = fmaxf(bottom, fminf(cy, top)) - cy;
      float r = t->kind == OB_ROCKET ? 14 : t->w * .5f * .85f;
      if (dx * dx + dy * dy > r * r) continue;
      if (t->kind == OB_ROCKET) { t->alive = false; run.rocket = ROCKET_SECONDS; run.flash = .5f; continue; }
      // A planet's top half is ground to stand on.
      if (t->kind == OB_PLANET && run.y >= cy) continue;
      if (run.invulnerable > 0) continue;
      if (rocket) { if (t->kind == OB_ASTEROID) t->alive = false; run.burst_x = cx; run.burst_t = .5f; run.rocket = 0; run.invulnerable = 1.5f; continue; }
      die(-40, -80, -3); return;
    }
    float base = ground_at(t->x + t->w * .5f, NULL);
    if (t->kind == OB_COIN) {
      // A coin: his (and counted).
      float cx = t->x + 5, cy = t->y + 5;
      if (right > cx - 7 && left < cx + 7 && top > cy - 7 && bottom < cy + 7) { t->alive = false; t->w = 0; coins_add(1); count(STAT_ROAD_COINS, CH_ROAD_COINS, 1); }
      continue;
    }
    if (t->kind == OB_FAMILY) {
      // The broken-down family: he plows through them, and they fly.
      if (t->hit <= 0 && right > t->x + 2 && left < t->x + t->w - 2 && bottom < base + t->h && top > base) { t->hit = 1.2f; t->vy = 280 + rnd() * 220; }
      continue;
    }
    if (t->kind == OB_DOOR) {
      // The cellar's door: out, back to the road, with coins for the escape.
      if (right > t->x && left < t->x + t->w && run.kidnap_t <= 0) {
        t->alive = false; coins_add(50); count(STAT_ESCAPES, CH_ESCAPE, 1);
        banner(LocalizeText("TEXT_PEPE_ESCAPED")); run.kidnap_t = 1; run.fade_t = 1.2f; run.invulnerable = 2.4f;
      }
      continue;
    }
    if (t->kind == OB_DUCK || t->kind == OB_HEART || t->kind == OB_JETPACK || t->kind == OB_KNIFE) {
      float cy = base + t->h, cx = t->x + t->w * .5f;
      if (right > cx - 13 && left < cx + 13 && top > cy - 13 && bottom < cy + 13) {
        t->alive = false;
        if (t->kind == OB_DUCK) { run.ride = wallet.ride; run.duck = DUCK_SECONDS * (run.ride == RIDE_BICYCLE ? 1.5f : 1); }
        else if (t->kind == OB_HEART) { if (run.hearts < MAX_HEARTS) run.hearts++; }
        else if (t->kind == OB_KNIFE) arm();
        else { run.jetpack = true; run.fuel = JET_FUEL; run.jet_flown = !run.grounded; }
        run.flash = .5f;
      }
      continue;
    }
    if (t->kind == OB_TRAMPOLINE) {
      // Onto it, from above or running into it: up he goes, and far.
      if (right > t->x + 4 && left < t->x + t->w - 4 && bottom <= base + t->h + 2 && run.vy <= 0) {
        run.vy = TRAMPOLINE_SPEED; run.y = fmaxf(run.y, base + t->h); run.grounded = false; run.swimming = false; run.fell = false;
        run.launch = 1; t->hit = .25f;
        if (run.jetpack) run.jet_flown = true;
      }
      continue;
    }
    if ((t->kind == OB_JOE || t->kind == OB_CRITTER) && t->hit > 0) continue;
    // A little forgiving: the art's edges do not count. Joe and the creatures: where they are in their hop.
    float inset = t->w * .12f, low = base + (t->kind == OB_JOE || t->kind == OB_CRITTER ? t->y : 0);
    // A box, a car's, a truck's or a van's roof is ground to stand on: only running into its side (or it driving into
    // him) counts.
    if (smooth(t) && bottom >= low + t->h - (t->kind == OB_CRATE ? 6 : 10)) continue;
    if (right > t->x + inset && left < t->x + t->w - inset && bottom < low + t->h * .85f && top > low) {
      // Flying off a trampoline: whatever he hits shatters, and on he goes.
      if (run.launch > 0) {
        shatter(t);
        run.vy = fmaxf(run.vy, 160); run.invulnerable = fmaxf(run.invulnerable, .25f);
        continue;
      }
      // The knife (the machete twice): Joe gets it, whatever else is going on; the machete cuts the creatures too.
      if (t->kind == OB_JOE && (run.weapon == WEAPON_KNIFE || run.weapon == WEAPON_MACHETE)) { stab(t); run.invulnerable = fmaxf(run.invulnerable, .3f); continue; }
      if (t->kind == OB_CRITTER && run.weapon == WEAPON_MACHETE) { shatter(t); if (--run.ammo <= 0) run.weapon = -1; continue; }
      // The ostrich kicks Joe away.
      if (t->kind == OB_JOE && duck && run.ride == RIDE_OSTRICH) { joe_down(t); continue; }
      if (run.invulnerable > 0) continue;
      // The kidnapper van: he is taken (unless his ride takes it), to its cellar.
      if (t->kind == OB_VAN && !duck) {
        t->alive = false; run.kidnap_t = 1; run.fade_t = 1.2f; run.invulnerable = 3;
        banner(LocalizeText("TEXT_PEPE_KIDNAPPED"));
        continue;
      }
      if (duck) {
        // The duck takes it: the thing breaks (Joe comes apart), the duck tumbles away and fades, Pepe runs on.
        if (t->kind == OB_VEHICLE || t->kind == OB_VAN || t->kind == OB_FAMILY_CAR) shatter(t);
        else if (t->kind == OB_JOE) joe_down(t);
        else if (t->kind == OB_CRITTER) t->hit = .9f;
        else { t->alive = false; run.burst_x = t->x + t->w * .5f; run.burst_t = .5f; }
        static const float goose_cuts[] = {0, .5f, 1};
        float bottom_y = GROUND - run.y + 6;
        ragdoll_start(&goose_doll, sprite_get(run.art, SP_GOOSE), (int)run.anim, goose_cuts, 2, x, bottom_y - DUCK_SIZE, DUCK_SIZE, speed * .35f, -260, 3, .4f);
        run.duck = 0; run.invulnerable = 1.2f;
        run.y = fmaxf(run.y, floor_at(x, NULL)); run.vy = 220; run.grounded = false;
      } else { die(-55, -300, -4); return; }
    }
  }
}

// ---- drawing -------------------------------------------------------------------------------------------------------
// min..max: the whole box; world: where the world's units start (the sky above it is the box's extra height).
static void draw_sky(ImDrawList* draw, ImVec2 min, ImVec2 max, ImVec2 world, float s, float width) {
  rgb day_top = {112, 172, 232}, day_low = {196, 228, 250}, night_top = {8, 12, 30}, night_low = {28, 38, 74}, glow = {250, 158, 112};
  rgb top = mix3(day_top, night_top, light.night), low = mix3(mix3(day_low, night_low, light.night), glow, light.glow * .8f);
  ImDrawList_AddRectFilledMultiColor(draw, min, max, col(top, 1), col(top, 1), col(low, 1), col(low, 1));
  // Stars at night, the same ones every night.
  if (light.night > .05f)
    for (int i = 0; i < 60; i++) {
      unsigned h = (unsigned)i * 2654435761u;
      float sx = (h % 1000) / 1000.f * width, sy = (h >> 10) % 1000 / 1000.f * ((world.y - min.y) / s + GROUND - 40) + 4;
      float twinkle = .6f + .4f * sinf((float)igGetTime() * (1 + i % 3) + i);
      ImDrawList_AddRectFilled(draw, (ImVec2){min.x + sx * s, min.y + sy * s}, (ImVec2){min.x + sx * s + fmaxf(1, s * .8f), min.y + sy * s + fmaxf(1, s * .8f)}, col((rgb){240, 240, 255}, light.night * twinkle), 0, 0);
    }
  // The sun by day and the moon by night, each along its arc.
  float p = fmodf(run.clock / DAY_SECONDS + .05f, 1);
  bool sun = p < .5f;
  float u = sun ? p / .5f : (p - .5f) / .5f;
  float cx = world.x + (width * .08f + width * .84f * u) * s, cy = world.y + (78 - sinf(u * PI_F) * 62) * s;
  if (sun) {
    ImDrawList_AddCircleFilled(draw, (ImVec2){cx, cy}, 13 * s, col(mix3((rgb){255, 236, 140}, glow, light.glow), .25f), 24);
    ImDrawList_AddCircleFilled(draw, (ImVec2){cx, cy}, 8 * s, col(mix3((rgb){255, 236, 140}, glow, light.glow), 1), 24);
  } else {
    ImDrawList_AddCircleFilled(draw, (ImVec2){cx, cy}, 8 * s, col((rgb){236, 236, 220}, 1), 24);
    ImDrawList_AddCircleFilled(draw, (ImVec2){cx + 3.5f * s, cy - 2 * s}, 7 * s, col(top, 1), 24);
  }
}
// One of Joe's parts, centred at (x, y) (units: x from the left edge, y up from the flat ground), size across.
static void joe_part(ImDrawList* draw, ImVec2 origin, float s, int part, float x, float y, float size, float alpha, float shade) {
  sprite* sp = joe_get(part);
  if (!sp) return;
  rgb c = mix3((rgb){0, 0, 0}, light.tint, shade);
  float h = size * .5f;
  ImVec2 lo = {origin.x + (x - h) * s, origin.y + (GROUND - y - h) * s}, hi = {origin.x + (x + h) * s, origin.y + (GROUND - y + h) * s};
  picture_atlas_draw_quad(draw, sprite_frame(sp, 0), sp->side, sp->side, lo, (ImVec2){hi.x, lo.y}, hi, (ImVec2){lo.x, hi.y}, col(c, alpha));
}
// Joe running: his head bobbing, his fists swinging and his shoes going round under him, none of it joined.
// Taken apart by the duck: the parts fly off and fade.
static void draw_joe(ImDrawList* draw, ImVec2 origin, float s, const thing* t, float base) {
  float cx = t->x + t->w * .5f - run.dist, y = base + t->y + 1, a = (float)igGetTime() * 15 + t->x * .05f;
  if (t->variant == 1) {
    // Joe driving the Patty Wagon (turned to face Pepe), his head in its driver's seat; shot or stabbed, it tumbles.
    // The side-view wagon, its front to the left; Joe's head in its cockpit.
    float apart = t->hit > 0 ? 1 - t->hit / .9f : 0, alpha = t->hit > 0 ? fminf(1, t->hit / .5f) : 1, w = t->w, h = w * pic_aspect(PIC_WAGON);
    float x0 = origin.x + (cx - w * .5f + apart * 40) * s, top = origin.y + (GROUND - y + 1 - apart * 30) * s - h * .995f * s;
    float bounce = fabsf(sinf(a * .3f)) * 1.2f * s;
    sprite* head = joe_get(JOE_HEAD);
    float hs = w * .3f * s, hx = x0 + w * .52f * s - hs * .5f, hy = top + h * .43f * s - hs - bounce;
    pic_draw(draw, PIC_WAGON, (ImVec2){x0, top - bounce}, (ImVec2){x0 + w * s, top + h * s - bounce}, alpha, false);
    if (head) sprite_draw(draw, head, 0, (ImVec2){hx, hy}, (ImVec2){hx + hs, hy + hs}, alpha);
    return;
  }
  bool hopping = t->y > 0;
  float apart = t->hit > 0 ? 1 - t->hit / .9f : 0, alpha = t->hit > 0 ? fminf(1, t->hit / .5f) : 1, fly = apart * 46, drop = apart * apart * 50;
  // The shoes: one in front (lifting as it comes forward), one behind; tucked up in a hop.
  for (int pass = 0; pass < 2; pass++) {
    for (int i = 0; i < 2; i++) {
      float phase = a + i * PI_F, sx = cx + cosf(phase) * 7, sy = y + 3 + (hopping ? 4 : fmaxf(0, sinf(phase)) * 6);
      bool behind = cosf(phase) > 0;
      if (behind != (pass == 0)) continue;
      joe_part(draw, origin, s, JOE_SHOE, sx + (i ? fly : -fly) * .6f, sy + fly * .2f - drop, 14, alpha, behind ? .78f : 1);
    }
    if (pass == 0) {
      // The far fist, then the head, then the near fist.
      joe_part(draw, origin, s, JOE_GLOVE_B, cx + 15 - cosf(a) * 8 + fly, y + 24 - sinf(a) * 3 + fly * .3f - drop, 12, alpha, .85f);
      joe_part(draw, origin, s, JOE_HEAD, cx + sinf(a * 2) * .6f + fly * .2f, y + 29 + fabsf(sinf(a)) * 2.5f + fly * .9f - drop, 32, alpha, 1);
      joe_part(draw, origin, s, JOE_GLOVE_A, cx - 15 + cosf(a) * 8 - fly, y + 22 + sinf(a) * 3 + fly * .4f - drop, 12, alpha, 1);
    }
  }
}
// The Pepe Coin, centred at c: the picture app/res/minigame/pepe_coin.png when there is one, else its pixel art.
static sprite coin_sprite;
static void draw_coin(ImDrawList* draw, ImVec2 c, float r) {
  sprite_load(&coin_sprite, "app/res/minigame/pepe_coin.png");
  if (coin_sprite.loaded && picture_atlas_draw_quad(draw, coin_sprite.pixels, coin_sprite.side, coin_sprite.side, (ImVec2){c.x - r, c.y - r}, (ImVec2){c.x + r, c.y - r}, (ImVec2){c.x + r, c.y + r}, (ImVec2){c.x - r, c.y + r}, 0xffffffff)) return;
  float px = r * 2 / 9;
  ImDrawList_AddCircleFilled(draw, c, r * 1.25f, COL(255, 210, 80, 40), 16);
  for (int y = 0; y < 9; y++) for (int x = 0; coin_art[y][x]; x++) {
    ImU32 color = palette_color(coin_art[y][x]);
    if (color) ImDrawList_AddRectFilled(draw, (ImVec2){c.x - r + x * px, c.y - r + y * px}, (ImVec2){c.x - r + (x + 1) * px + .4f, c.y - r + (y + 1) * px + .4f}, color, 0, 0);
  }
}
// The cellar: dark stone walls (going by slower than the floor), torches flickering on them, a low ceiling.
static void draw_cellar(ImDrawList* draw, ImVec2 box_min, ImVec2 box_max, ImVec2 min, float s, float width) {
  ImDrawList_AddRectFilled(draw, box_min, box_max, COL(26, 22, 22, 255), 0, 0);
  float pace = .5f, brick = 22, rows_top = GROUND - 150;
  for (float row = 0; row * 11 + rows_top < GROUND; row++) {
    float y = min.y + (rows_top + row * 11) * s, shift = fmodf(run.dist * pace + (int)row % 2 * brick * .5f, brick);
    for (float bx = -shift; bx < width + brick; bx += brick) {
      unsigned h = (unsigned)(int)((bx + run.dist * pace) / brick) * 2654435761u + (unsigned)row * 97u;
      int shade = 40 + (int)(h % 14);
      ImDrawList_AddRectFilled(draw, (ImVec2){min.x + bx * s + 1, y + 1}, (ImVec2){min.x + (bx + brick) * s - 1, y + 11 * s - 1}, COL(shade + 6, shade, shade - 2, 255), 1.5f * s, 0);
    }
  }
  // The ceiling's beams.
  ImDrawList_AddRectFilled(draw, box_min, (ImVec2){box_max.x, min.y + (GROUND - 128) * s}, COL(18, 14, 12, 255), 0, 0);
  for (float bx = -fmodf(run.dist, 90); bx < width + 90; bx += 90) ImDrawList_AddRectFilled(draw, (ImVec2){min.x + bx * s, min.y + (GROUND - 132) * s}, (ImVec2){min.x + (bx + 12) * s, min.y + (GROUND - 118) * s}, COL(62, 40, 24, 255), 0, 0);
  // Torches, their light flickering.
  for (float bx = -fmodf(run.dist * pace, 220); bx < width + 220; bx += 220) {
    ImVec2 t = {min.x + (bx + 100) * s, min.y + (GROUND - 78) * s};
    float flick = .8f + .2f * sinf((float)igGetTime() * 13 + bx);
    ImDrawList_AddCircleFilled(draw, t, 42 * flick * s, COL(255, 150, 60, 28), 24);
    ImDrawList_AddCircleFilled(draw, t, 18 * flick * s, COL(255, 170, 70, 50), 16);
    ImDrawList_AddRectFilled(draw, (ImVec2){t.x - 1.5f * s, t.y}, (ImVec2){t.x + 1.5f * s, t.y + 12 * s}, COL(90, 60, 30, 255), 0, 0);
    ImDrawList_AddTriangleFilled(draw, (ImVec2){t.x - 3 * s, t.y}, (ImVec2){t.x + 3 * s, t.y}, (ImVec2){t.x, t.y - 8 * flick * s}, COL(255, 200, 80, 255));
  }
}
static void draw_world(ImDrawList* draw, ImVec2 min, float s, float width) {
  // Clouds, far away: they move at a fifth of the pace. White by day, pink at dusk, slate at night.
  rgb cloud = mix3(mix3((rgb){255, 255, 255}, (rgb){72, 82, 116}, light.night), (rgb){255, 196, 176}, light.glow * .7f);
  rgb cloud_line = mix3(mix3((rgb){170, 190, 210}, (rgb){44, 52, 80}, light.night), (rgb){220, 140, 120}, light.glow * .6f);
  for (int k = -2 - (int)(view_behind * .2f / 230); k < 3 + (int)(width / 230) && !run.cellar; k++) {
    float spacing = 230, base = floorf(run.dist * .2f / spacing) + k;
    unsigned h = (unsigned)(int)base * 2654435761u;
    float cx = base * spacing - run.dist * .2f + (h % 97), cy = 10 + (h >> 8) % 44;
    if (cx > -view_behind - 80 && cx < width) pixel_art(draw, cloud_art, 6, min.x + cx * s, min.y + cy * s, PX * .9f * s, .92f, col(cloud_line, 1), col(cloud, 1));
  }
  // The scenes' backgrounds: the one coming in fades in as its stretch of road comes into view.
  {float into = fminf(1, fmaxf(0, (run.dist + width * .5f - run.scene_at) / 500));
   if (run.scene_prev != run.scene) scene_backdrop(draw, run.scene_prev, min, s, width, 1 - into);
   scene_backdrop(draw, run.scene, min, s, width, run.scene_prev == run.scene ? 1 : into);}
  // The ground: the scene's top (grass, sand, pavement, road, field), earth under it with specks; open over the
  // pits. At a change of scene, one blends into the other over a short stretch.
  float step = 3, bottom = min.y + VIEW_H * s + 2;
  for (float sx = -view_behind - step; sx <= width + step; sx += step) {
    bool pit0, pit1;
    float wx = run.dist + sx, h0 = ground_at(wx, &pit0), h1 = ground_at(wx + step, &pit1);
    if (pit0 || pit1) continue;
    float into = fminf(1, fmaxf(0, (wx - run.scene_at + 60) / 120));
    const scene *from = &scenes[run.scene_prev], *to = &scenes[run.scene];
    rgb dirt = mix3(mix3(from->dirt, to->dirt, into), (rgb){50, 40, 40}, light.night * .65f), dirt_dark = mix3(mix3(from->dirt_dark, to->dirt_dark, into), (rgb){34, 28, 26}, light.night * .65f);
    rgb grass = mix3(mix3(from->grass, to->grass, into), (rgb){34, 54, 46}, light.night * .55f), grass_light = mix3(mix3(from->grass_light, to->grass_light, into), (rgb){60, 80, 70}, light.night * .5f);
    int here = into > .5f ? run.scene : run.scene_prev;
    ImVec2 a = {min.x + sx * s, min.y + (GROUND - h0) * s}, b = {min.x + (sx + step) * s + .5f, min.y + (GROUND - h1) * s};
    ImDrawList_AddQuadFilled(draw, a, b, (ImVec2){b.x, bottom}, (ImVec2){a.x, bottom}, col(dirt, 1));
    ImDrawList_AddQuadFilled(draw, a, b, (ImVec2){b.x, b.y + 4 * s}, (ImVec2){a.x, a.y + 4 * s}, col(grass, 1));
    // Pebbles and grass tufts, fixed to the ground as it goes by.
    unsigned hash = (unsigned)(int)floorf(wx / step) * 2246822519u;
    if (hash % 9 == 0) { float py = a.y + (7 + hash % 14) * s; ImDrawList_AddRectFilled(draw, (ImVec2){a.x, py}, (ImVec2){a.x + (1.5f + hash % 3) * s, py + 1.4f * s}, col(dirt_dark, 1), 0, 0); }
    if (here == SCENE_MEADOW || here == SCENE_FARM) { if (hash % 11 == 1) ImDrawList_AddTriangleFilled(draw, (ImVec2){a.x, a.y + 1}, (ImVec2){a.x + 1.5f * s, a.y - 3 * s}, (ImVec2){a.x + 3 * s, a.y + 1}, col(grass_light, 1)); }
    else if (here == SCENE_HIGHWAY) { if ((int)floorf(wx / 12) % 3 == 0) ImDrawList_AddRectFilled(draw, (ImVec2){a.x, a.y + 1.4f * s}, (ImVec2){b.x, a.y + 2.4f * s}, col(grass_light, 1), 0, 0); }
    else if (here == SCENE_CITY) { if ((int)floorf(wx / 3) % 9 == 0) ImDrawList_AddRectFilled(draw, (ImVec2){a.x, a.y}, (ImVec2){a.x + .8f * s, a.y + 4 * s}, col(dirt_dark, 1), 0, 0); }
    else if (hash % 13 == 2) ImDrawList_AddRectFilled(draw, (ImVec2){a.x, a.y - .8f * s}, (ImVec2){a.x + 2 * s, a.y}, col(grass_light, 1), 0, 0);
  }
  for (int i = 0; i < THINGS; i++) {
    thing* t = &run.things[i];
    if (t->w <= 0) continue;
    float sx = t->x - run.dist;
    if (sx > width + 40 || sx + t->w < -view_behind - 40) continue;
    float base = ground_at(t->x + t->w * .5f, NULL);
    float x = min.x + sx * s, ground_y = min.y + (GROUND - base) * s;
    switch (t->kind) {
      case OB_PIT: {
        // Water: a sunken pool with little waves, its banks earth.
        float y = min.y + GROUND * s, x1 = min.x + (sx + t->w) * s;
        rgb water = mix3(scenes[t->scene].pit, (rgb){24, 30, 50}, light.night * .6f);
        rgb dirt_dark = mix3(scenes[t->scene].dirt_dark, (rgb){34, 28, 26}, light.night * .65f);
        ImDrawList_AddRectFilled(draw, (ImVec2){x, y + 5 * s}, (ImVec2){x1, bottom}, col(water, 1), 0, 0);
        ImDrawList_AddRectFilled(draw, (ImVec2){x, y}, (ImVec2){x + 1.5f * s, bottom}, col(dirt_dark, 1), 0, 0);
        ImDrawList_AddRectFilled(draw, (ImVec2){x1 - 1.5f * s, y}, (ImVec2){x1, bottom}, col(dirt_dark, 1), 0, 0);
        float wave = fmodf((float)igGetTime() * 30, 8);
        for (float wx = x + wave * s; wx < x1 - 4 * s; wx += 8 * s) ImDrawList_AddLine(draw, (ImVec2){wx, y + 7 * s}, (ImVec2){wx + 3 * s, y + 6 * s}, col(mix3((rgb){190, 225, 250}, (rgb){90, 120, 170}, light.night), .9f), fmaxf(1, s));
        break;
      }
      case OB_BANANA: case OB_ROCK: case OB_CONE: case OB_CRATE: {
        // The scene's own: two small things, a tall one, a box; a pair of the first now and then.
        if (!t->alive) break;
        const scene* sc = &scenes[t->scene];
        const scene_art* look = t->kind == OB_BANANA ? &sc->small1 : t->kind == OB_ROCK ? &sc->small2 : t->kind == OB_CONE ? &sc->tall : &sc->box;
        float one = (float)strlen(look->rows[0]) * PX;
        pixel_art(draw, look->rows, look->count, x, ground_y - look->count * PX * s, PX * s, 1, 0, 0);
        if (t->kind == OB_BANANA && t->w > one * 1.5f) pixel_art(draw, look->rows, look->count, x + (one + 2 * PX) * s, ground_y - look->count * PX * s, PX * s, 1, 0, 0);
        break;
      }
      case OB_CRITTER: {
        float alpha = t->hit > 0 ? fminf(1, t->hit / .5f) : 1, y = ground_y - t->y * s, spin = t->hit > 0 ? (1 - t->hit) * 6 : 0;
        (void)spin;
        if (t->scene == SCENE_DESERT) {
          // A tumbleweed: a ball of dry twigs, rolling.
          ImVec2 c = {x + t->w * .5f * s, y - t->h * .5f * s};
          float turn = (float)igGetTime() * 9 + t->x * .1f, r = t->h * .5f * s;
          for (int k = 0; k < 7; k++) { float a1 = turn + k * .9f; ImDrawList_AddLine(draw, (ImVec2){c.x + cosf(a1) * r, c.y + sinf(a1) * r}, (ImVec2){c.x + cosf(a1 + 2.4f) * r, c.y + sinf(a1 + 2.4f) * r}, tinted(COL(150, 110, 60, (int)(255 * alpha))), 1.6f * s); }
          ImDrawList_AddCircle(draw, c, r, tinted(COL(120, 86, 46, (int)(255 * alpha))), 16, 1.4f * s);
        } else {
          // A pigeon, a car, a chicken: coming from the right, so turned to face left.
          const char* const* rows = t->scene == SCENE_CITY ? pigeon_art : t->scene == SCENE_HIGHWAY ? car_art : t->scene == SCENE_CELLAR ? rat_art : chicken_art;
          int count = t->scene == SCENE_CITY ? 6 : t->scene == SCENE_HIGHWAY ? 11 : t->scene == SCENE_CELLAR ? 5 : 8;
          float bob = t->scene == SCENE_HIGHWAY ? 0 : fabsf(sinf((float)igGetTime() * 14 + t->x)) * 1.5f;
          pixel_art_flipped(draw, rows, count, x, y - (count * PX + bob) * s, PX * s, alpha);
          // The car's headlights at night.
          if (t->scene == SCENE_HIGHWAY && light.night > .3f) ImDrawList_AddTriangleFilled(draw, (ImVec2){x + PX * s, y - 5.5f * PX * s}, (ImVec2){x - 60 * s, y - 9 * PX * s}, (ImVec2){x - 60 * s, y}, COL(255, 240, 180, (int)(60 * light.night)));
        }
        break;
      }
      case OB_VEHICLE: {
        // Traffic, turned to face him: a car or a semi truck, its headlights on at night.
        if (!t->alive) break;
        float p = t->variant ? PX * .85f : PX;
        int rows = t->variant ? TRUCK_ROWS : 11;
        pixel_art_flipped(draw, t->variant ? truck_art : car_art, rows, x, ground_y - rows * p * s, p * s, 1);
        if (light.night > .3f) ImDrawList_AddTriangleFilled(draw, (ImVec2){x + p * s, ground_y - (t->variant ? 7.5f : 5.5f) * p * s}, (ImVec2){x - 70 * s, ground_y - (t->variant ? 12 : 9) * p * s}, (ImVec2){x - 70 * s, ground_y}, COL(255, 240, 180, (int)(60 * light.night)));
        break;
      }
      case OB_TRAMPOLINE:
        if (t->hit > 0) pixel_art(draw, trampoline_down_art, 5, x, ground_y - 5 * PX * s, PX * s, 1, 0, 0);
        else pixel_art(draw, trampoline_art, 5, x, ground_y - 5 * PX * s, PX * s, 1, 0, 0);
        break;
      case OB_JOE: draw_joe(draw, min, s, t, base); break;
      case OB_CHEER: {
        // A cheering Pepe at the roadside, bobbing to his own beat.
        float hop = fabsf(sinf((float)igGetTime() * 7 + t->h)) * 4, size = 46;
        ImVec2 lo = {x + (t->w - size) * .5f * s, ground_y - (size + hop) * s}, hi = {lo.x + size * s, ground_y - hop * s};
        sprite_draw(draw, cheer_get((int)t->h), (int)(igGetTime() * 9 + t->h * 3), lo, hi, 1);
        break;
      }
      case OB_DUCK: case OB_HEART: case OB_JETPACK: case OB_KNIFE: {
        if (!t->alive) break;
        // The pickups, bobbing in a soft glow: the duck (its own sprite, small) and the heart.
        float bob = sinf((float)igGetTime() * 5 + t->x) * 3;
        ImVec2 c = {min.x + (sx + t->w * .5f) * s, min.y + (GROUND - base - t->h + bob) * s};
        ImU32 halo = t->kind == OB_DUCK ? COL(255, 230, 120, 60) : t->kind == OB_HEART ? COL(255, 110, 130, 60) : t->kind == OB_KNIFE ? COL(230, 230, 240, 60) : COL(120, 190, 255, 60);
        ImDrawList_AddCircleFilled(draw, c, 17 * s, halo, 24);
        ImDrawList_AddCircle(draw, c, 17 * s, halo | 0x80000000u, 24, fmaxf(1, s));
        if (t->kind == OB_DUCK) sprite_draw(draw, sprite_get(run.art, SP_DUCK), (int)(igGetTime() * 8), (ImVec2){c.x - 15 * s, c.y - 15 * s}, (ImVec2){c.x + 15 * s, c.y + 15 * s}, 1);
        else if (t->kind == OB_HEART) pixel_art(draw, heart_art, 6, c.x - 3.5f * PX * 1.4f * s, c.y - 3 * PX * 1.4f * s, PX * 1.4f * s, 1, 0, 0);
        else if (t->kind == OB_KNIFE) { int w = wallet.level[UPG_WEAPON]; float len = 24 * s, h = len * pic_aspect(weapon_pics[w]); pic_draw(draw, weapon_pics[w], (ImVec2){c.x - len * .5f, c.y - h * .5f}, (ImVec2){c.x + len * .5f, c.y + h * .5f}, 1, false); }
        else pixel_art(draw, jetpack_art, 9, c.x - 4 * PX * 1.1f * s, c.y - 4.5f * PX * 1.1f * s, PX * 1.1f * s, 1, 0, 0);
        break;
      }
      case OB_COIN: {
        // A coin, spinning.
        if (!t->alive) break;
        float spin = fabsf(cosf((float)igGetTime() * 4 + t->x * .05f)), r = 5 * s;
        ImVec2 c = {min.x + (t->x + 5 - run.dist) * s, min.y + (GROUND - t->y - 5) * s};
        if (!pic_draw(draw, PIC_COIN, (ImVec2){c.x - r * fmaxf(.15f, spin), c.y - r}, (ImVec2){c.x + r * fmaxf(.15f, spin), c.y + r}, 1, false)) draw_coin(draw, c, r);
        break;
      }
      case OB_VAN: case OB_FAMILY_CAR: {
        // The kidnapper van (FREE CANDY) driving at him; the family's broken-down car, standing.
        if (!t->alive) break;
        // Side views, their fronts to the left; the bottom of their wheels on the road.
        int which = t->kind == OB_VAN ? PIC_VAN : PIC_FAMILY_CAR;
        float w = t->w, h = w * pic_aspect(which), wheels = t->kind == OB_VAN ? .995f : .963f;
        pic_draw(draw, which, (ImVec2){x, ground_y - h * wheels * s}, (ImVec2){x + w * s, ground_y + h * (1 - wheels) * s}, 1, false);
        if (t->kind == OB_VAN && light.night > .3f) ImDrawList_AddTriangleFilled(draw, (ImVec2){x + 4 * s, ground_y - t->h * .45f * s}, (ImVec2){x - 80 * s, ground_y - t->h * .7f * s}, (ImVec2){x - 80 * s, ground_y}, COL(255, 240, 180, (int)(60 * light.night)));
        break;
      }
      case OB_FAMILY: {
        // The family by their car: grilling, chatting; plowed through, they fly, spinning.
        int which = t->variant == 0 ? PIC_FAMILY_LEFT : t->variant == 1 ? PIC_FAMILY_GRILL : PIC_FAMILY_RIGHT;
        float alpha = t->hit > 0 ? fminf(1, t->hit / .6f) : 1, turn = t->hit > 0 ? (1.2f - t->hit) * 7 : 0;
        ImVec2 c = {x + t->w * .5f * s, ground_y - (t->y + t->h * .5f) * s};
        float hw = t->w * .5f * s, hh = t->h * .5f * s, cs = cosf(turn), sn = sinf(turn);
        picture* pc = pic(which);
        if (pc) {
          ImVec2 q[4]; float ux[4] = {-hw, hw, hw, -hw}, uy[4] = {-hh, -hh, hh, hh};
          for (int k = 0; k < 4; k++) q[k] = (ImVec2){c.x + ux[k] * cs - uy[k] * sn, c.y + ux[k] * sn + uy[k] * cs};
          picture_atlas_draw_quad(draw, pc->pixels, pc->w, pc->h, q[0], q[1], q[2], q[3], col(light.tint, alpha));
        }
        break;
      }
      case OB_DOOR: {
        // The cellar's way out: a wooden door, light around it.
        if (!t->alive) break;
        float p = PX * 1.4f;
        ImDrawList_AddRectFilled(draw, (ImVec2){x - 6 * s, ground_y - (11 * p + 8) * s}, (ImVec2){x + (10 * p + 6) * s, ground_y}, COL(255, 220, 140, 60), 6 * s, 0);
        pixel_art(draw, door_art, 11, x, ground_y - 11 * p * s, p * s, 1, 0, 0);
        break;
      }
      default: break;
    }
  }
  // The checkpoints on the road: the next one's flag (its coins floating over it), the last one going by.
  for (int k = run.checkpoint - 1; k <= run.checkpoint; k++) {
    if (k < 0) continue;
    float wx = run.dist + RUNNER_X + (checkpoint_at(k) - run.score) / .04f, sx = wx - run.dist;
    if (sx < -view_behind - 30 || sx > width + 30) continue;
    float gy = min.y + (GROUND - ground_at(wx, NULL)) * s, x = min.x + sx * s, p = PX * 1.3f;
    pixel_art(draw, flag_art, 10, x, gy - 10 * p * s, p * s, 1, 0, 0);
    if (k == run.checkpoint) {
      char label[16]; snprintf(label, sizeof(label), "+%d", checkpoint_reward(k));
      float bob = sinf((float)igGetTime() * 4) * 2 * s, r = 5 * s;
      ImVec2 c = {x + 3 * p * s, gy - 10 * p * s - 10 * s + bob};
      draw_coin(draw, c, r);
      ImDrawList_AddText_Vec2(draw, (ImVec2){c.x + r + 3, c.y - igGetFontSize() * .5f}, COL(255, 226, 120, 255), label, NULL);
    }
  }
  // A thing knocked away by the duck: a few flying bits.
  if (run.burst_t > 0) {
    float sx = run.burst_x - run.dist, k = 1 - run.burst_t / .5f;
    for (int i = 0; i < 8; i++) {
      float a = i * .785f, d = 6 + k * 34, bx = min.x + (sx + cosf(a) * d) * s, by = min.y + (GROUND - 12 - sinf(a) * d + k * k * 30) * s;
      ImDrawList_AddRectFilled(draw, (ImVec2){bx, by}, (ImVec2){bx + PX * s, by + PX * s}, col(light.ink, 1), 0, 0);
    }
  }
}
// The jetpack on his back (drawn before him), with its flame while he holds it; the one that fell off, fading.
// Where Pepe's head, back and hand are (world units: x from the box's left, y down), however he goes: running, on
// the goose (its rider) or riding the rocket; his gear (the jetpack, the knife, the head lamp) hangs from these, so
// it stays with him through all of them. size: how big he is drawn there (the gear scales with him).
typedef struct gear_anchor { float head_x, head_y, back_x, back_y, hand_x, hand_y, size; } gear_anchor;
// Where he is drawn now: his sprite (dressed), its frame, its square (world units: x from the box's left, y down)
// and the marks of that frame (NULL until the sprite is loaded).
// picture: -1 (his sprites); w x h: his square; unit: units a pixel of his sprite.
typedef struct pose { sprite* sp; int kind, frame, picture; float x0, y0, size, w, h, unit; const body_marks* m; } pose;
// The bicycle and the ostrich (drawn in parts by draw_ride): where they stand, and their seat (world units, y down).
#define BIKE_W 62.0f
#define OSTRICH_W 70.0f
static void ride_seat(float* x, float* y) {
  float bottom = GROUND - run.y + 2;
  if (run.ride == RIDE_BICYCLE) {
    float w = BIKE_W, h = w * 90 / 140, wheel_y = bottom - .2f * w;  // the wheels touch the ground
    float top = wheel_y - .689f * h;
    *x = RUNNER_X - w * .5f + .386f * w; *y = top + .289f * h;
  } else {
    float w = OSTRICH_W, h = w * 120 / 150, leg = .467f * h, bob = run.grounded ? fabsf(sinf(run.anim * 1.6f)) * 2.5f : 0;
    float top = bottom - leg * .95f - .617f * h - bob;
    *x = RUNNER_X - w * .5f + .387f * w; *y = top + .333f * h;
  }
}
static pose pose_now(void) {
  bool duck = run.duck > 0, rocket = run.rocket > 0, riding = duck && run.ride != RIDE_GOOSE;
  pose p = {.picture = -1};
  p.kind = duck && !riding ? 1 : 0;
  const body_marks* marks = NULL;
  p.sp = sprite_dressed(run.art, p.kind, &marks);
  p.size = p.w = p.h = riding ? 40 : duck ? DUCK_SIZE : rocket ? 38 : PEPE_SIZE;
  float bottom = GROUND - run.y + (duck ? 6 : rocket ? -6 : 3);
  p.x0 = RUNNER_X - p.size * .5f; p.y0 = bottom - p.size;
  // On the bicycle (pedalling) or the ostrich: sitting on its seat.
  if (riding) { float sx, sy; ride_seat(&sx, &sy); p.x0 = sx + 2 - p.size * .5f; p.y0 = sy - p.size * .6f; }
  p.frame = rocket ? 1 : run.grounded || run.swimming || riding ? (int)run.anim : 1;
  if (p.sp && marks) {
    int f = ((p.frame % p.sp->frames) + p.sp->frames) % p.sp->frames;
    p.frame = f; p.unit = p.size / p.sp->side;
    if (f < MAX_FRAMES && marks[f].found) p.m = &marks[f];
  }
  return p;
}
// The bicycle (its wheels turning) or the ostrich (striding) under him: behind him (back) or in front (front).
static void draw_ride(ImDrawList* draw, ImVec2 min, float s, bool front) {
  if (run.duck <= 0 || run.ride == RIDE_GOOSE || run.state == ST_DEAD) return;
  float bottom = GROUND - run.y + 2;
  if (run.ride == RIDE_BICYCLE) {
    if (front) return;
    float w = BIKE_W, h = w * 90 / 140, r = .2f * w, wheel_y = bottom - r, x0 = RUNNER_X - w * .5f, top = wheel_y - .689f * h, turn = run.dist / r;
    for (int k = 0; k < 2; k++) pic_draw_turned(draw, PIC_BIKE_WHEEL, (ImVec2){min.x + (x0 + (k ? .786f : .214f) * w) * s, min.y + wheel_y * s}, .5f, .5f, r * 2 * s, turn, 1);
    pic_draw(draw, PIC_BIKE_FRAME, (ImVec2){min.x + x0 * s, min.y + top * s}, (ImVec2){min.x + (x0 + w) * s, min.y + (top + h) * s}, 1, false);
    return;
  }
  float w = OSTRICH_W, h = w * 120 / 150, leg = .467f * h, lw = leg * 16 / 56, bob = run.grounded ? fabsf(sinf(run.anim * 1.6f)) * 2.5f : 0;
  float x0 = RUNNER_X - w * .5f, top = bottom - leg * .95f - .617f * h - bob, phase = run.anim * 1.6f;
  // The legs: striding on the ground, tucked back in the air; the far one behind the body, the near one in front.
  for (int k = 0; k < 2; k++) {
    if ((k == 0) == front) continue;
    float angle = run.grounded ? sinf(phase + k * PI_F) * .55f : .7f - k * .25f;
    ImVec2 hip = {min.x + (x0 + (k ? .44f : .32f) * w) * s, min.y + (top + .617f * h) * s};
    pic_draw_turned(draw, PIC_OSTRICH_LEG, hip, .5f, .04f, lw * s, angle, k ? 1 : .85f);
  }
  if (!front) pic_draw(draw, PIC_OSTRICH, (ImVec2){min.x + x0 * s, min.y + top * s}, (ImVec2){min.x + (x0 + w) * s, min.y + (top + h) * s}, 1, false);
}
// Where his head (its front: the brow), back and front hand are now, in whatever pose: the gear hangs from these.
static gear_anchor gear_at(void) {
  pose p = pose_now();
  bool duck = run.duck > 0, rocket = run.rocket > 0;
  float x = RUNNER_X, bottom = GROUND - run.y + (duck ? 6 : rocket ? -6 : 3);
  float size = duck ? .75f : rocket ? .76f : 1;
  if (p.m) return (gear_anchor){p.x0 + p.m->brow_x * p.unit, p.y0 + p.m->brow_y * p.unit, p.x0 + p.m->back_x * p.unit - 12 * size, p.y0 + p.m->back_y * p.unit - 6 * size,
                                p.x0 + p.m->hand_x * p.unit, p.y0 + p.m->hand_y * p.unit, size};
  if (duck) return (gear_anchor){x + 6, bottom - 54, x - 16, bottom - 54, x + 4, bottom - 40, size};
  if (rocket) return (gear_anchor){x + 9, bottom - 34, x - 16, bottom - 33, x + 6, bottom - 19, size};
  return (gear_anchor){x + 13, bottom - 45, x - 21, bottom - 41, x + 10, bottom - 25, size};
}
// A picture (cut from a Pepe emoji) centred at x, its top at top, w wide.
static void wear_at(ImDrawList* draw, ImVec2 min, float s, int which, float x, float top, float w) {
  float h = w * pic_aspect(which);
  pic_draw(draw, which, (ImVec2){min.x + (x - w * .5f) * s, min.y + top * s}, (ImVec2){min.x + (x + w * .5f) * s, min.y + (top + h) * s}, 1, false);
}
// His outfit on him: sneakers on his feet (running), his accessory and his hat on his head, placed by his eyes, his
// lips and his head as found in each frame of his sprite (so they move with him).
static void draw_outfit(ImDrawList* draw, ImVec2 min, float s, const pose* p) {
  if (!p->m) return;
  const body_marks* m = p->m;
  float u = p->unit;
  float head_l = p->x0 + (m->head_x - m->head_w * .5f) * u, head_w = m->head_w * u, head_x = p->x0 + m->head_x * u, head_top = p->y0 + m->head_top * u, head_h = m->head_h * u;
  float eye_x = p->x0 + (m->eye_x0 + m->eye_x1) * .5f * u, eye_y = p->y0 + (m->eye_y0 + m->eye_y1) * .5f * u, eye_w = (m->eye_x1 - m->eye_x0 + 1) * u;
  float lip_x = p->x0 + (m->lip_x0 + m->lip_x1) * .5f * u, lip_y = p->y0 + m->lip_y * u, lip_w = (m->lip_x1 - m->lip_x0 + 1) * u;
  (void)head_l;
  switch (wallet.accessory) {
    case 0: case 1: {  // glasses over his eyes
      int which = accessory_pics[wallet.accessory]; float w = fmaxf(eye_w * 1.6f, head_w * .55f);
      wear_at(draw, min, s, which, eye_x, eye_y - w * pic_aspect(which) * .5f, w);
      break;
    }
    case 2: {  // a mustache on his lip
      float w = fmaxf(lip_w * .8f, head_w * .35f);
      wear_at(draw, min, s, PIC_ACC_MUSTACHE, lip_x, lip_y - w * pic_aspect(PIC_ACC_MUSTACHE) * .55f, w);
      break;
    }
    case 3: {  // headphones round his head
      float w = head_w * 1.05f, h = w * pic_aspect(PIC_ACC_HEADPHONES);
      // Register the visible ear cup, not the centre of the rectangular cutout.
      wear_at(draw, min, s, PIC_ACC_HEADPHONES, head_x - head_w * .36f + w * .38f, head_top + head_h * .9f - h * .76f, w);
      break;
    }
    case 4: {  // the bear hood over his head
      float w = head_w * 1.5f;
      wear_at(draw, min, s, PIC_ACC_BEARHOOD, head_x, head_top - head_h * .55f, w);
      break;
    }
  }
  // The hat: its own head's middle and top (as cut from its emoji) on his.
  if (wallet.level[UPG_HAT]) {
    int k = wallet.level[UPG_HAT] - 1, which = hat_pics[k];
    float w = head_w * 1.05f / hat_anchor[k][2], h = w * pic_aspect(which);
    float x = head_x - (hat_anchor[k][0] - .5f) * w, top = head_top + head_h * .08f - hat_anchor[k][1] * h;
    wear_at(draw, min, s, which, x, top, w);
  }
}
// The head lamp: at night (or up in space) a flashlight on his head, its beam ahead of him.
static void draw_lamp(ImDrawList* draw, ImVec2 min, float s, float dark) {
  if (run.state == ST_DEAD || dark <= .05f) return;
  gear_anchor g = gear_at();
  ImVec2 lamp = {min.x + g.head_x * s, min.y + g.head_y * s};
  if (dark > .05f) {
    // The beam: bright at the lamp, fading out ahead, a little downwards.
    ImVec2 uv; igGetFontTexUvWhitePixel(&uv);
    float reach = 230 * s, spread = .24f, tilt = .1f;
    const int steps = 12;
    ImDrawList_PrimReserve(draw, steps * 3, steps + 2);
    unsigned first = draw->_VtxCurrentIdx;
    ImDrawList_PrimWriteVtx(draw, lamp, uv, COL(255, 242, 190, (int)(130 * dark)));
    for (int k = 0; k <= steps; k++) { float a = tilt - spread + 2 * spread * k / steps; ImDrawList_PrimWriteVtx(draw, (ImVec2){lamp.x + cosf(a) * reach, lamp.y + sinf(a) * reach}, uv, COL(255, 242, 190, 0)); }
    for (int k = 0; k < steps; k++) { ImDrawList_PrimWriteIdx(draw, (ImDrawIdx)first); ImDrawList_PrimWriteIdx(draw, (ImDrawIdx)(first + 1 + k)); ImDrawList_PrimWriteIdx(draw, (ImDrawIdx)(first + 2 + k)); }
    ImDrawList_AddCircleFilled(draw, lamp, 5 * g.size * s, COL(255, 240, 180, (int)(90 * dark)), 16);
  }
  // The headband and the lamp itself.
  int on = (int)(255 * fminf(1, dark * 3));
  ImDrawList_AddRectFilled(draw, (ImVec2){lamp.x - 7 * g.size * s, lamp.y - .9f * g.size * s}, (ImVec2){lamp.x, lamp.y + .9f * g.size * s}, COL(40, 40, 46, on), 0, 0);
  ImDrawList_AddCircleFilled(draw, lamp, 2 * g.size * s, COL(255, 250, 210, on), 10);
}
static void draw_jetpack(ImDrawList* draw, ImVec2 min, float s, bool flame) {
  float p = PX * .8f;
  if (run.drop_t > 0 && !flame) pixel_art(draw, jetpack_art, 9, min.x + (run.drop_x - run.dist) * s, min.y + run.drop_y * s, p * s, fminf(1, run.drop_t / .6f), 0, 0);
  if (!run.jetpack || run.state == ST_DEAD) return;
  // On his back, wherever he is (running, on the goose, in the rocket).
  gear_anchor g = gear_at();
  p *= g.size;
  float x = min.x + g.back_x * s, y = min.y + g.back_y * s;
  if (!flame) pixel_art(draw, jetpack_art, 9, x, y, p * s, 1, 0, 0);
  // The flame over him (his legs would hide it), longer the harder it pushes.
  else if (run.thrusting) {
    float flick = 1 + .35f * sinf((float)igGetTime() * 60);
    for (int k = 0; k < 2; k++) {
      float fx = x + (k ? 5.5f : 1.5f) * p * s, fy = y + 9 * p * s, f = g.size;
      ImDrawList_AddTriangleFilled(draw, (ImVec2){fx - 2.2f * f * s, fy}, (ImVec2){fx + 2.2f * f * s, fy}, (ImVec2){fx, fy + 14 * f * flick * s}, COL(255, 120, 30, 235));
      ImDrawList_AddTriangleFilled(draw, (ImVec2){fx - 1.2f * f * s, fy}, (ImVec2){fx + 1.2f * f * s, fy}, (ImVec2){fx, fy + 8 * f * flick * s}, COL(255, 236, 120, 255));
    }
  }
}
// Space: deep blue to violet, stars at three depths going by, a nebula's glow, the Earth's edge below; planets
// (shaded, with craters, some ringed) and tumbling asteroids; rockets to catch.
static void draw_space(ImDrawList* draw, ImVec2 box_min, ImVec2 box_max, ImVec2 min, float s, float width, float alpha) {
  (void)min;
  if (alpha <= 0) return;
  int a = (int)(255 * alpha);
  ImDrawList_AddRectFilledMultiColor(draw, box_min, box_max, COL(6, 6, 22, a), COL(14, 8, 34, a), COL(24, 12, 48, a), COL(8, 10, 30, a));
  float tall = (box_max.y - box_min.y) / s;
  for (int layer = 0; layer < 3; layer++)
    for (int i = 0; i < 50; i++) {
      unsigned h = (unsigned)(i + layer * 97 + 1) * 2654435761u;
      float depth = .1f + layer * .2f, sx = fmodf((h % 4000) - run.dist * depth, (float)4000);
      if (sx < 0) sx += 4000;
      sx = sx / 4000 * (width + 40) - 20;
      float sy = (h >> 12) % 1000 / 1000.f * tall, twinkle = .5f + .5f * sinf((float)igGetTime() * (1 + i % 4) + i);
      float r = (.5f + layer * .4f) * s;
      ImDrawList_AddCircleFilled(draw, (ImVec2){box_min.x + sx * s, box_min.y + sy * s}, r, COL(230, 230, 255, (int)((120 + 100 * twinkle) * alpha)), 6);
    }
  ImDrawList_AddCircleFilled(draw, (ImVec2){box_min.x + (width * .7f) * s, box_min.y + tall * .35f * s}, 70 * s, COL(120, 60, 200, (int)(24 * alpha)), 32);
  ImDrawList_AddCircleFilled(draw, (ImVec2){box_min.x + (width * .75f) * s, box_min.y + tall * .3f * s}, 40 * s, COL(200, 80, 200, (int)(20 * alpha)), 32);
}
// Space's things, at their heights above the sky (the same world as the road).
static void draw_space_things(ImDrawList* draw, ImVec2 min, float s, float width) {
  for (int i = 0; i < THINGS; i++) {
    thing* t = &run.things[i];
    if (t->w <= 0 || !t->alive) continue;
    float sx = t->x + t->w * .5f - run.dist;
    if (sx > width + 60 || sx < -view_behind - 60) continue;
    ImVec2 c = {min.x + sx * s, min.y + (GROUND - t->y) * s};
    float r = t->w * .5f * s;
    if (t->kind == OB_PLANET) {
      static const ImU32 bodies[] = {COL(220, 120, 70, 255), COL(90, 170, 220, 255), COL(200, 180, 110, 255), COL(150, 110, 200, 255), COL(110, 190, 120, 255)};
      ImU32 body = bodies[(int)(t->hit * 5) % 5];
      if (t->h > 0) ImDrawList_AddEllipse(draw, c, (ImVec2){r * 1.7f, r * .45f}, COL(230, 210, 170, 160), -.25f, 48, 3 * s);
      ImDrawList_AddCircleFilled(draw, c, r, body, 40);
      ImDrawList_AddCircleFilled(draw, (ImVec2){c.x + r * .35f, c.y + r * .3f}, r * .8f, 0x40000000, 40);
      for (int k = 0; k < 4; k++) { float a = t->hit * 20 + k * 1.7f, d = r * (.2f + .12f * k); ImDrawList_AddCircleFilled(draw, (ImVec2){c.x + cosf(a) * d, c.y + sinf(a) * d}, r * (.12f - .015f * k), 0x30000000, 12); }
      ImDrawList_AddCircleFilled(draw, (ImVec2){c.x - r * .35f, c.y - r * .35f}, r * .25f, 0x18ffffff, 16);
    } else if (t->kind == OB_ASTEROID) {
      ImVec2 points[9];
      float turn = (float)igGetTime() * (t->hit - .5f) * 2;
      for (int k = 0; k < 9; k++) { float a = turn + k * 6.2831853f / 9, d = r * (.75f + .3f * fabsf(sinf(t->hit * 31 + k * 2.3f))); points[k] = (ImVec2){c.x + cosf(a) * d, c.y + sinf(a) * d}; }
      ImDrawList_AddConvexPolyFilled(draw, points, 9, COL(120, 112, 104, 255));
      ImDrawList_AddPolyline(draw, points, 9, COL(70, 64, 60, 255), ImDrawFlags_Closed, 1.5f * s);
      ImDrawList_AddCircleFilled(draw, (ImVec2){c.x + r * .2f, c.y - r * .1f}, r * .22f, COL(90, 84, 78, 255), 10);
    } else if (t->kind == OB_BIRD) {
      // A bird, its wings beating; its art is a silhouette.
      ImVec2 lo = {min.x + (t->x - run.dist) * s, min.y + (GROUND - t->y - t->h) * s};
      ImU32 ink = col(mix3((rgb){40, 42, 48}, (rgb){200, 205, 220}, fmaxf(light.night, fminf(1, (t->y - 150) / 200))), 1);
      pixel_art(draw, fmodf(t->vy, 1.2f) < .6f ? bird_up_art : bird_down_art, 4, lo.x, lo.y, PX * s, 1, ink, ink);
    } else if (t->kind == OB_PLANE) {
      // An airliner flying at him, its beacon blinking.
      ImVec2 lo = {min.x + (t->x - run.dist) * s, min.y + (GROUND - t->y - t->h) * s};
      pixel_art_flipped(draw, plane_art, PLANE_ROWS, lo.x, lo.y, PX * .9f * s, 1);
      if (fmodf((float)igGetTime(), 1) < .2f) ImDrawList_AddCircleFilled(draw, (ImVec2){lo.x + t->w * .5f * s, lo.y + 6 * PX * .9f * s}, 2 * s, COL(255, 60, 60, 255), 8);
    } else if (t->kind == OB_ROCKET) {
      float bob = sinf((float)igGetTime() * 5 + t->x) * 3 * s;
      ImDrawList_AddCircleFilled(draw, (ImVec2){c.x, c.y + bob}, 17 * s, COL(255, 140, 80, 60), 24);
      pixel_art(draw, rocket_art, 8, c.x - 8 * PX * .9f * s, c.y + bob - 4 * PX * .9f * s, PX * .9f * s, 1, 0, 0);
    }
  }
}
// The rocket he rides: under him, its flame behind.
static void draw_rocket(ImDrawList* draw, ImVec2 min, float s) {
  float x = min.x + (RUNNER_X - 20) * s, y = min.y + (GROUND - run.y - 14) * s, flick = 1 + .3f * sinf((float)igGetTime() * 50);
  ImDrawList_AddTriangleFilled(draw, (ImVec2){x, y + 5 * s}, (ImVec2){x, y + 14 * s}, (ImVec2){x - 18 * flick * s, y + 9.5f * s}, COL(255, 130, 40, 230));
  ImDrawList_AddTriangleFilled(draw, (ImVec2){x, y + 7 * s}, (ImVec2){x, y + 12 * s}, (ImVec2){x - 10 * flick * s, y + 9.5f * s}, COL(255, 236, 120, 255));
  pixel_art(draw, rocket_art, 8, x, y, PX * 1.1f * s, 1, 0, 0);
}
static void draw_runner(ImDrawList* draw, ImVec2 min, float s) {
  if (run.state == ST_DEAD) return; // his ragdoll instead
  if (run.invulnerable > 0 && fmodf(run.invulnerable, .2f) > .1f && run.state == ST_RUN) return;
  bool rocket = run.rocket > 0;
  float x = RUNNER_X;
  // In the air: one frame, legs out; on the ground: the run, faster as he speeds up. In his clothes.
  pose p = pose_now();
  ImVec2 lo = {min.x + p.x0 * s, min.y + p.y0 * s}, hi = {min.x + (p.x0 + p.w) * s, min.y + (p.y0 + p.h) * s};
  draw_ride(draw, min, s, false);
  bool drawn = sprite_draw(draw, p.sp, p.frame, lo, hi, 1);
  draw_ride(draw, min, s, true);
  if (!drawn) ImDrawList_AddRectFilled(draw, (ImVec2){lo.x + 12 * s, lo.y + 10 * s}, (ImVec2){hi.x - 12 * s, hi.y}, COL(90, 160, 70, 255), 4 * s, 0);
  draw_outfit(draw, min, s, &p);
  if (rocket) draw_rocket(draw, min, s);
  // His weapon in his front hand (its grip in his fist), whatever he is doing: a blade swinging a little as he runs,
  // a gun held level, its flash as it fires.
  if (run.weapon >= 0) {
    gear_anchor g = gear_at();
    ImVec2 hand = {min.x + g.hand_x * s, min.y + g.hand_y * s};
    float swing = run.weapon <= WEAPON_MACHETE ? sinf(run.anim * 1.3f) * .18f - .15f : 0;
    pic_draw_turned(draw, weapon_pics[run.weapon], hand, weapon_grip[run.weapon][0], weapon_grip[run.weapon][1], weapon_length[run.weapon] * g.size * s, swing, 1);
    if (run.muzzle_t > 0) {
      ImVec2 tip = {hand.x + weapon_length[run.weapon] * .75f * g.size * s, hand.y - 2 * s};
      ImDrawList_AddCircleFilled(draw, tip, 5 * s, COL(255, 220, 120, 220), 12);
      ImDrawList_AddCircleFilled(draw, tip, 2.5f * s, COL(255, 255, 230, 255), 8);
    }
  }
  if (run.swimming) {
    float y = min.y + GROUND * s + 4 * s;
    for (int i = 0; i < 3; i++) ImDrawList_AddCircle(draw, (ImVec2){min.x + (x - 18 + i * 6) * s, y}, (3 + fmodf((float)igGetTime() * 9 + i * 2, 5)) * s, COL(190, 225, 250, 170), 12, 1);
  }
}
// The shots in flight: little streaks.
static void draw_bullets(ImDrawList* draw, ImVec2 min, float s) {
  for (int b = 0; b < 16; b++) {
    if (run.bullets[b].life <= 0) continue;
    float x = min.x + (run.bullets[b].x - run.dist) * s, y = min.y + (GROUND - run.bullets[b].y) * s;
    ImDrawList_AddLine(draw, (ImVec2){x - 9 * s, y}, (ImVec2){x, y}, COL(255, 230, 140, 160), 1.6f * s);
    ImDrawList_AddCircleFilled(draw, (ImVec2){x, y}, 1.3f * s, COL(255, 250, 220, 255), 6);
  }
}
// His pet, running along behind him on the ground (hopping), its perk's sign: the shiba's WOOF!
static float pet_height(void) {
  float x = run.dist + RUNNER_X - 40, height = fmaxf(0, floor_at(x, NULL));
  for (int i=0;i<THINGS;i++) {
    const thing* o=&run.things[i];
    if(!o->alive || o->hit>0) continue;
    switch(o->kind) {case OB_BANANA:case OB_ROCK:case OB_CONE:case OB_CRATE:case OB_PIT:case OB_JOE:case OB_CRITTER:case OB_VEHICLE:case OB_VAN:case OB_FAMILY:case OB_FAMILY_CAR:break;default:continue;}
    float t=(x-o->x+70)/(o->w+140);
    if(t>0 && t<1)height=fmaxf(height,o->y+(o->h+38)*sinf(PI_F*t));
  }
  if (run.grounded) run.pet_flying = false;
  if (run.thrusting || run.rocket > 0 || run.launch > 0) run.pet_flying = true;
  return fmaxf(height,run.pet_flying ? run.y : 0);
}
static bool pet_eating(void) {
  if (run.state != ST_DEAD || !pepe_doll.active || run.dead_t < .9f) return false;
  return pepe_doll.y[1] >= GROUND - floor_at(pepe_doll.x[1], NULL) - 40;
}
static void draw_pet(ImDrawList* draw, ImVec2 min, float s) {
  if (wallet.pet < 0 || (wallet.pet == PET_GOOSE && run.pet_used)) return;
  bool dead = run.state == ST_DEAD, eating = pet_eating();
  float px = RUNNER_X - 40, ground = dead ? fmaxf(0, floor_at(run.dist + px, NULL)) : pet_height();
  if (dead && pepe_doll.active) {
    float target = pepe_doll.x[1] - run.dist - 18, approach = fminf(1,run.dead_t * 1.5f);
    px += (target - px) * approach;
    ground = fmaxf(0, floor_at(run.dist + px, NULL));
  }
  float chew = eating ? sinf(run.dead_t * 18) * 1.2f : 0;
  float bottom = GROUND - ground + chew, pack_x = px - 9, pack_y = bottom - 24;
  float phase_clock = dead ? (eating ? 0 : run.dead_t * 10) : run.pet_hop;

  if (wallet.pet == PET_GOOSE) {
    float size = 34;
    sprite_draw(draw, sprite_get(run.art, SP_GOOSE), (int)(phase_clock * 1.5f), (ImVec2){min.x + (px - size * .5f) * s, min.y + (bottom - size + 3) * s}, (ImVec2){min.x + (px + size * .5f) * s, min.y + (bottom + 3) * s}, 1);
  } else {
    // A body and four legs, walking: the far pair behind the body (a little darker), the near pair in front.
    static const float hips[3][4] = {{ART3_SHIBA}, {ART3_DOGGO}, {ART3_KITTEN}};
    int k = wallet.pet - PET_SHIBA, body = PIC_SHIBA + k * 2, legpic = body + 1;
    float w = k == 2 ? 30 : k == 1 ? 38 : 40, h = w * pic_aspect(body), leg = hips[k][3] * h, lw = leg / pic_aspect(legpic);
    float x0 = px - w * .5f, top = bottom - leg * .92f - hips[k][2] * h, phase = phase_clock * 1.8f;
    pack_x = x0 + w * .43f - 4; pack_y = top + h * .42f - 4;
    for (int pass = 0; pass < 2; pass++) {
      if (pass == 1) pic_draw(draw, body, (ImVec2){min.x + x0 * s, min.y + top * s}, (ImVec2){min.x + (x0 + w) * s, min.y + (top + h) * s}, 1, false);
      for (int l = 0; l < 2; l++) {
        float swing = eating ? 0 : sinf(phase + l * PI_F + pass * PI_F) * .5f;
        ImVec2 hip = {min.x + (x0 + hips[k][l] * w) * s, min.y + (top + hips[k][2] * h) * s};
        pic_draw_turned(draw, legpic, hip, .5f, .05f, lw * s, swing, pass ? 1 : .8f);
      }
    }
  }
  if (run.jetpack && !dead) {
    pixel_art(draw, jetpack_art, 9, min.x+pack_x*s, min.y+pack_y*s, PX*.42f*s, 1, 0, 0);
    if(run.thrusting)ImDrawList_AddTriangleFilled(draw,(ImVec2){min.x+(pack_x+2)*s,min.y+(pack_y+9)*s},(ImVec2){min.x+(pack_x+6)*s,min.y+(pack_y+9)*s},(ImVec2){min.x+(pack_x+4)*s,min.y+(pack_y+19)*s},COL(255,170,60,255));
  }
  if (eating) {
    // Small green/clothing crumbs and a chewing bob; no combat or score side effects.
    for(int k=0;k<4;k++){
      float t=fmodf(run.dead_t*3+k*.25f,1), x=px+16+t*(5+k), y=bottom-13-t*8+t*t*10;
      ImDrawList_AddCircleFilled(draw,(ImVec2){min.x+x*s,min.y+y*s},s*(1-t),k&1?COL(90,140,55,240):COL(55,60,40,240),5);
    }
  }
  if (run.woof_t > 0) {
    const char* text = LocalizeText("TEXT_PEPE_WOOF");
    ImVec2 size; igCalcTextSize(&size, text, NULL, false, -1);
    float y = min.y + (bottom - 44 - (1 - run.woof_t) * 10) * s;
    ImDrawList_AddRectFilled(draw, (ImVec2){min.x + px * s - size.x * .5f - 5, y - 3}, (ImVec2){min.x + px * s + size.x * .5f + 5, y + size.y + 3}, COL(255, 255, 255, (int)(230 * fminf(1, run.woof_t * 3))), 6, 0);
    ImDrawList_AddText_Vec2(draw, (ImVec2){min.x + px * s - size.x * .5f, y}, COL(30, 30, 30, (int)(255 * fminf(1, run.woof_t * 3))), text, NULL);
  }
}
static void draw_hud(ImDrawList* draw, ImVec2 min, ImVec2 max, float s) {
  char text[40];
  snprintf(text, sizeof(text), "HI %05d  %05d", (int)run.top % 100000, (int)run.score % 100000);
  float pixel = 1.6f * s, width = (float)strlen(text) * pixel * 4;
  // Every hundred points the score blinks, as in the original.
  bool blink = run.flash > 0 && fmodf(run.flash, .3f) > .15f && run.state == ST_RUN;
  if (!blink) pixel_text(draw, text, max.x - width - 10 * s, min.y + 8 * s, pixel, col(light.ink, 1));
  // The duck's time left, as a little bar under the score.
  if (run.duck > 0) {
    float w = 60 * s, x = max.x - w - 10 * s, y = min.y + 20 * s;
    ImDrawList_AddRect(draw, (ImVec2){x, y}, (ImVec2){x + w, y + 4 * s}, col(light.ink, 1), 0, 0, 1);
    ImDrawList_AddRectFilled(draw, (ImVec2){x, y}, (ImVec2){x + w * run.duck / DUCK_SECONDS, y + 4 * s}, COL(255, 220, 110, 230), 0, 0);
  }
  // The jetpack's fuel (orange) and, in space, the air left (light blue), as bars under the score.
  float bar_y = min.y + (run.duck > 0 ? 28 : 20) * s;
  const float* bars[2] = {run.jetpack ? &run.fuel : NULL, run.y > SPACE_ALT - 60 || run.oxygen < OXYGEN ? &run.oxygen : NULL};
  const float full[2] = {JET_FUEL, OXYGEN};
  const ImU32 tints[2] = {COL(255, 150, 50, 235), COL(110, 210, 255, 235)};
  for (int k = 0; k < 2; k++) {
    if (!bars[k]) continue;
    float w = 60 * s, x = max.x - w - 10 * s, part = fmaxf(0, *bars[k] / full[k]);
    bool low = part < .25f && fmodf((float)igGetTime(), .5f) < .25f;
    ImDrawList_AddRect(draw, (ImVec2){x, bar_y}, (ImVec2){x + w, bar_y + 4 * s}, col(run.space ? (rgb){220, 220, 240} : light.ink, 1), 0, 0, 1);
    ImDrawList_AddRectFilled(draw, (ImVec2){x, bar_y}, (ImVec2){x + w * part, bar_y + 4 * s}, low ? COL(255, 60, 60, 255) : tints[k], 0, 0);
    if (k == 0) pixel_art(draw, jetpack_art, 9, x - 7 * s, bar_y - 1.5f * s, .75f * s, 1, 0, 0);
    else ImDrawList_AddCircle(draw, (ImVec2){x - 4 * s, bar_y + 2 * s}, 2.2f * s, tints[1], 10, 1);
    bar_y += 8 * s;
  }
  // The hearts he holds, at the top left, and the knife after them.
  for (int i = 0; i < run.hearts; i++) pixel_art(draw, heart_art, 6, min.x + (10 + i * 12) * s, min.y + 8 * s, 1.4f * s, 1, 0, 0);
  // His weapon after them, with its ammunition (a gun's shots, the machete's cuts).
  if (run.weapon >= 0) {
    float x = min.x + (12 + run.hearts * 12) * s, len = 16 * s, h = len * pic_aspect(weapon_pics[run.weapon]);
    pic_draw(draw, weapon_pics[run.weapon], (ImVec2){x, min.y + 13 * s - h * .5f}, (ImVec2){x + len, min.y + 13 * s + h * .5f}, 1, false);
    if (run.weapon >= WEAPON_MACHETE) { char ammo[16]; snprintf(ammo, sizeof(ammo), "x%d", run.ammo); ImDrawList_AddText_Vec2(draw, (ImVec2){x + len + 3, min.y + 13 * s - igGetFontSize() * .5f}, col(light.ink, 1), ammo, NULL); }
  }
  // His Pepe Coins under them.
  {char text[24]; snprintf(text, sizeof(text), "%d", wallet.coins);
   float r = 6 * s, y = min.y + 24 * s;
   draw_coin(draw, (ImVec2){min.x + 10 * s + r, y + r}, r);
   ImDrawList_AddText_Vec2(draw, (ImVec2){min.x + 10 * s + r * 2 + 5, y + r - igGetFontSize() * .5f}, col(run.space ? (rgb){240, 230, 190} : mix3(light.ink, (rgb){170, 120, 10}, .5f), 1), text, NULL);}
  // The way to the next checkpoint (Hill Climb style): a line from the last flag to the next, Pepe's dot on it, the
  // next one's coins at its flag.
  if (run.state == ST_RUN || run.state == ST_DEAD) {
    float from = run.checkpoint ? checkpoint_at(run.checkpoint - 1) : 0, to = checkpoint_at(run.checkpoint);
    float part = fminf(1, fmaxf(0, (run.score - from) / fmaxf(1, to - from)));
    float w = fminf(340, (max.x - min.x) * .34f), x0 = (min.x + max.x - w) * .5f, y = min.y + 14 * s, h = fmaxf(4, 2.6f * s);
    ImDrawList_AddRectFilled(draw, (ImVec2){x0 - 2, y - 2}, (ImVec2){x0 + w + 2, y + h + 2}, COL(0, 0, 0, 90), h, 0);
    ImDrawList_AddRectFilledMultiColor(draw, (ImVec2){x0, y}, (ImVec2){x0 + w * part, y + h}, COL(120, 220, 120, 255), COL(255, 214, 80, 255), COL(255, 214, 80, 255), COL(120, 220, 120, 255));
    float fp = fmaxf(1.1f, 1.1f * s * .8f);
    pixel_art(draw, flag_art, 10, x0 - 2 * fp, y + h - 10 * fp, fp, 1, 0, 0);
    pixel_art(draw, flag_art, 10, x0 + w - fp * .5f, y + h - 10 * fp, fp, 1, 0, 0);
    ImDrawList_AddCircleFilled(draw, (ImVec2){x0 + w * part, y + h * .5f}, h * 1.3f, COL(110, 190, 90, 255), 12);
    ImDrawList_AddCircle(draw, (ImVec2){x0 + w * part, y + h * .5f}, h * 1.3f, COL(255, 255, 255, 220), 12, 1.5f);
    char text[48]; snprintf(text, sizeof(text), "+%d", checkpoint_reward(run.checkpoint));
    float r = fmaxf(5, 4 * s);
    draw_coin(draw, (ImVec2){x0 + w + 7 * fp + r, y + h * .5f}, r);
    ImDrawList_AddText_Vec2(draw, (ImVec2){x0 + w + 7 * fp + r * 2 + 4, y + h * .5f - igGetFontSize() * .5f}, COL(255, 226, 120, 255), text, NULL);
    snprintf(text, sizeof(text), LocalizeText("TEXT_PEPE_SHOP_TO_GO"), (int)ceilf(to - run.score));
    ImVec2 size; igCalcTextSize(&size, text, NULL, false, -1);
    ImDrawList_AddText_Vec2(draw, (ImVec2){x0 + (w - size.x) * .5f, y + h + 4}, col(run.space ? (rgb){220, 220, 240} : light.ink, .85f), text, NULL);
  }
  // A checkpoint just passed: its coins, big, popping in.
  if (run.checkpoint_t > 0) {
    char text[64]; snprintf(text, sizeof(text), LocalizeText("TEXT_PEPE_SHOP_CHECKPOINT"), run.checkpoint_coins);
    float t = 2.2f - run.checkpoint_t, pop = t < .2f ? .6f + 2 * t : 1, a = fminf(1, run.checkpoint_t / .4f);
    igPushFont(igGetFont(), igGetFontSize() * 1.5f * pop);
    ImVec2 size; igCalcTextSize(&size, text, NULL, false, -1);
    float r = size.y * .45f, total = size.x + r * 2 + 6, x = (min.x + max.x - total) * .5f, y = min.y + (max.y - min.y) * .22f;
    ImDrawList_AddRectFilled(draw, (ImVec2){x - 12, y - 6}, (ImVec2){x + total + 12, y + size.y + 6}, COL(16, 20, 28, (int)(190 * a)), 10, 0);
    draw_coin(draw, (ImVec2){x + r, y + size.y * .5f}, r);
    ImDrawList_AddText_Vec2(draw, (ImVec2){x + r * 2 + 6, y}, COL(255, 226, 120, (int)(255 * a)), text, NULL);
    igPopFont();
  }
}

static float button_width(const char* label) { ImVec2 t; igCalcTextSize(&t, label, NULL, true, -1); return t.x + igGetStyle()->FramePadding.x * 2; }
// Centred buttons in a row (the house style) at y; the one clicked, -1 for none.
static int buttons(const char* const* labels, int count, float cx, float y) {
  float pad = igGetStyle()->FramePadding.x * 2, total = 0;
  for (int i = 0; i < count; i++) { ImVec2 t; igCalcTextSize(&t, labels[i], NULL, true, -1); total += t.x + pad + (i ? 10 : 0); }
  float x = cx - total * .5f;
  int clicked = -1;
  for (int i = 0; i < count; i++) {
    ImVec2 t; igCalcTextSize(&t, labels[i], NULL, true, -1);
    igSetCursorScreenPos((ImVec2){x, y});
    if (igButton(labels[i], (ImVec2){0, 0})) clicked = i;
    x += t.x + pad + 10;
  }
  return clicked;
}

#include "pepe_shop.inc"

// Shown only once the social server says Pepe Runner is on (user, 2026-11-06): until its answer comes (or when it
// cannot be reached), and while the developers pause it for the public, the game is not offered anywhere: not as a
// play mode, not on the connecting screen. Developers always get it once the server has answered.
static bool public_paused = true;
void pepe_run_set_public_paused(bool paused) { if (paused && !public_paused) pepe_run_pause(); public_paused = paused; }
bool pepe_run_available(void) { return !public_paused; }
void pepe_run_frame(tenv* env, ImVec2 min, ImVec2 max) { pepe_run_frame_from(env, min, max, min.x); }
void pepe_run_frame_from(tenv* env, ImVec2 min, ImVec2 max, float origin_x) {
  (void)env;
  if (public_paused) {
    const char* text = LocalizeText("TEXT_PEPE_RUN_PUBLIC_PAUSED");
    ImVec2 size; igCalcTextSize(&size, text, NULL, false, -1);
    ImDrawList* draw = igGetWindowDrawList();
    ImDrawList_AddRectFilled(draw, min, max, 0x60000000, 8, 0);
    ImDrawList_AddText_Vec2(draw, (ImVec2){(min.x + max.x - size.x) * .5f, (min.y + max.y - size.y) * .5f}, 0xffd8d8d8, text, NULL);
    return;
  }
  load();
  origin_x = fmaxf(min.x, fminf(origin_x, max.x - 200));
  // The global top tens on the right, when there is room; a name clicked pauses the game.
  if (board_hook && max.x - min.x > 760) {
    float board_w = fminf(260, (max.x - min.x) * .26f);
    if (board_hook((ImVec2){max.x - board_w, min.y}, max)) pepe_run_pause();
    max.x -= board_w + 10;
  }
  // At least LOOK_AHEAD units of road in view: a taller box shows more sky above it rather than zooming in.
  // The road's view starts at origin_x (Pepe keeps his place there); left of it, what is behind him.
  float s = fminf((max.y - min.y) / VIEW_H, (max.x - origin_x) / LOOK_AHEAD), width = (max.x - origin_x) / s;
  view_behind = (origin_x - min.x) / s;
  // The world's origin: its 150 units at the bottom of the box.
  ImVec2 world = {origin_x, max.y - VIEW_H * s};
  // How much road is in view (Joe starts running once in it), and how high he can be before the camera follows.
  run.ceiling = GROUND + 3 - PEPE_SIZE - 2 + (world.y - min.y) / s;
  run.view = width;
  // The camera: up with him when he climbs past the upper part of the box, smoothly, and down again as he falls.
  {float target = fmaxf(0, run.y - run.ceiling * .6f), step = fminf(1, fminf(.05f, igGetIO_Nil()->DeltaTime) * 6);
   if (!run.paused && !run.held) run.cam += (target - run.cam) * step;
   world.y += run.cam * s;}
  // How far into space the view is: the sky fades into it.
  float space_view = fminf(1, fmaxf(0, (run.cam - 60) / (SPACE_ALT - 100)));
  ImDrawList* draw = igGetWindowDrawList();
  ImVec2 back;
  igGetCursorScreenPos(&back);
  light_at(run.clock);
  // Space has its own light: no day or night, the score in pale ink.
  if (space_view > 0) { light.tint = mix3(light.tint, (rgb){255, 255, 255}, space_view); light.ink = mix3(light.ink, (rgb){215, 220, 235}, space_view); }
  ImDrawList_PushClipRect(draw, min, max, true);

  // Input: Space, Up or W, or a click in the box, jumps (held: higher); Down or S falls faster. With the menu's
  // buttons up (or paused under the "Connected!" prompt), the box takes no clicks.
  bool clicked = false, held_mouse = false;
  if (!run.paused && !run.shop_open && run.state == ST_RUN) {
    igSetCursorScreenPos(min);
    igInvisibleButton("##pepe_run", (ImVec2){max.x - min.x, max.y - min.y}, 0);
    clicked = igIsItemClicked(0); held_mouse = igIsItemActive();
  }
  bool keys = !run.paused;
  bool pressed = keys && (igIsKeyPressed_Bool(ImGuiKey_Space, false) || igIsKeyPressed_Bool(ImGuiKey_UpArrow, false) || igIsKeyPressed_Bool(ImGuiKey_W, false) || clicked);
  bool held = keys && (igIsKeyDown_Nil(ImGuiKey_Space) || igIsKeyDown_Nil(ImGuiKey_UpArrow) || igIsKeyDown_Nil(ImGuiKey_W) || held_mouse);
  bool down = keys && (igIsKeyDown_Nil(ImGuiKey_DownArrow) || igIsKeyDown_Nil(ImGuiKey_S));
  // The player's own pause: the next click in the box or Space goes on (and is not a jump).
  if (run.held && pressed) { run.held = false; pressed = false; }
  float dt = run.paused || run.held ? 0 : fminf(.05f, fmaxf(0, igGetIO_Nil()->DeltaTime));
  // The save goes to the account a while after it changed (at once after a fall).
  sync_wait += igGetIO_Nil()->DeltaTime;
  if (sync_push && wallet.account && wallet.dirty && (sync_wait > 12 || run.state != ST_RUN)) {
    char json[2048]; wallet_json(json, sizeof(json));
    // B11: only a wallet that changed since the account's copy is a save; a played run always changes stats
    if (strcmp(json, synced)) { sync_push(json, wallet.rev); snprintf(synced, sizeof(synced), "%s", json); }
    wallet.dirty = false; sync_wait = 0;
  }

  if (run.state == ST_RUN && dt > 0) {
    update(dt, pressed, held, down);
    run.saved_at += dt;
    unreported += dt;
    if (run.saved_at > 5) { run.saved_at = 0; save(); }
    if (unreported >= 60) report();
  } else if (run.state == ST_TITLE && pressed && !run.shop_open) start(false);
  else if (run.state == ST_DEAD) run.dead_t += dt;
  ragdoll_update(&pepe_doll, dt);
  ragdoll_update(&goose_doll, dt);

  draw_sky(draw, min, max, world, s, width);
  draw_space(draw, min, max, world, s, width, space_view);
  if (run.cellar) draw_cellar(draw, min, max, world, s, width);
  draw_world(draw, world, s, width);
  draw_space_things(draw, world, s, width);
  particles_draw(draw, world, s, run.dist);
  ragdoll_draw(draw, &goose_doll, world, s, run.dist);
  if (run.state != ST_DEAD) draw_pet(draw, world, s);
  draw_jetpack(draw, world, s, false);
  draw_runner(draw, world, s);
  draw_jetpack(draw, world, s, true);
  draw_bullets(draw, world, s);
  draw_lamp(draw, world, s, run.cellar ? 1 : fmaxf(light.night, space_view));
  if (pet_eating() && wallet.pet >= 0 && !(wallet.pet == PET_GOOSE && run.pet_used)) pepe_doll.alpha = fmaxf(0,1-(run.dead_t-.9f)/12);
  ragdoll_draw(draw, &pepe_doll, world, s, run.dist);
  if (run.state == ST_DEAD) draw_pet(draw, world, s);
  // Kidnapped (or escaping): the screen goes black and comes back.
  if (run.fade_t > 0) ImDrawList_AddRectFilled(draw, min, max, COL(0, 0, 0, (int)(255 * fminf(1, 1 - fabsf(run.fade_t - .6f) / .6f))), 0, 0);
  draw_hud(draw, min, max, s);
  // A banner: kidnapped, escaped, the pet's save, a daily challenge done.
  if (run.banner_t > 0) {
    float a = fminf(1, fminf(run.banner_t / .4f, (2.6f - run.banner_t) / .2f));
    igPushFont(igGetFont(), igGetFontSize() * 1.35f);
    ImVec2 size; igCalcTextSize(&size, run.banner, NULL, false, -1);
    ImVec2 at = {(min.x + max.x - size.x) * .5f, min.y + (max.y - min.y) * .36f};
    ImDrawList_AddRectFilled(draw, (ImVec2){at.x - 14, at.y - 6}, (ImVec2){at.x + size.x + 14, at.y + size.y + 6}, COL(16, 20, 28, (int)(200 * a)), 10, 0);
    ImDrawList_AddText_Vec2(draw, at, COL(255, 236, 170, (int)(255 * a)), run.banner, NULL);
    igPopFont();
  }
  // A milestone: its number, big, in the middle of the sky while the cheering lasts.
  if (run.cheer_t > 0 && run.milestone > 0) {
    char number[16];
    snprintf(number, sizeof(number), "%d", (int)milestone_at(run.milestone - 1));
    float pixel = 3.2f * s, w = (float)strlen(number) * pixel * 4, a = fminf(1, run.cheer_t);
    if (fmodf(run.cheer_t, .4f) > .12f) pixel_text(draw, number, (min.x + max.x - w) * .5f, min.y + (max.y - min.y) * .18f, pixel, COL(255, 220, 90, (int)(255 * a)));
  }
  // A new scene: its name across the sky as Pepe runs into it.
  {static const char* const names[] = {"TEXT_PEPE_SCENE_MEADOW", "TEXT_PEPE_SCENE_DESERT", "TEXT_PEPE_SCENE_CITY", "TEXT_PEPE_SCENE_HIGHWAY", "TEXT_PEPE_SCENE_FARM", "TEXT_PEPE_SCENE_CELLAR"};
   float past = run.dist + RUNNER_X - run.scene_at;
   if (run.scene != run.scene_prev && past > 0 && past < 1400 && run.scene >= 0 && run.scene < (int)(sizeof(names) / sizeof(names[0]))) {
     float a = fminf(1, fminf(past / 150, (1400 - past) / 300));
     const char* text = LocalizeText(names[run.scene]);
     igPushFont(igGetFont(), igGetFontSize() * 1.6f);
     ImVec2 size; igCalcTextSize(&size, text, NULL, false, -1);
     ImVec2 at = {(min.x + max.x - size.x) * .5f, min.y + (max.y - min.y) * .3f};
     ImDrawList_AddText_Vec2(draw, (ImVec2){at.x + 2, at.y + 2}, COL(0, 0, 0, (int)(140 * a)), text, NULL);
     ImDrawList_AddText_Vec2(draw, at, COL(255, 245, 220, (int)(255 * a)), text, NULL);
     igPopFont();
   }}
  // Paused by the player (a name in the leaderboard clicked): what is going on, and how to go on.
  if (run.held && run.state == ST_RUN) {
    ImDrawList_AddRectFilled(draw, min, max, COL(0, 0, 0, 110), 0, 0);
    const char* text = LocalizeText("TEXT_PEPE_RUN_PAUSED");
    ImVec2 size; igCalcTextSize(&size, text, NULL, false, -1);
    ImDrawList_AddText_Vec2(draw, (ImVec2){(min.x + max.x - size.x) * .5f, (min.y + max.y - size.y) * .5f}, COL(240, 240, 245, 255), text, NULL);
  }

  // The menus over the road: the title and a run kept from last time (each with the shop's button); after a fall,
  // the shop itself, with Revive and Restart.
  if (run.state == ST_DEAD && run.dead_t > .9f && !run.paused) {
    bool can_revive = false;
    int action = shop(min, max, true, &can_revive);
    // Space does the first of them too, but not the jump that was held as he fell.
    if (action == SHOP_REVIVE || (pressed && can_revive && run.dead_t > 1.3f)) revive();
    else if (action == SHOP_RESTART || (pressed && !can_revive && run.dead_t > 1.3f)) start(false);
  } else if ((run.state == ST_TITLE || run.state == ST_RESUME) && run.shop_open && !run.paused) {
    if (shop(min, max, false, NULL) == SHOP_CLOSE) run.shop_open = false;
  } else if ((run.state == ST_TITLE || run.state == ST_RESUME) && !run.paused) {
    ImDrawList_AddRectFilled(draw, min, max, COL(0, 0, 0, 70), 0, 0);
    char line[160];
    const char* title = LocalizeText("TEXT_PEPE_RUN_TITLE");
    if (run.state == ST_RESUME) { snprintf(line, sizeof(line), LocalizeText("TEXT_PEPE_RUN_SAVED"), (int)run.score); title = line; }
    ImVec2 size, hint_size;
    igCalcTextSize(&size, title, NULL, false, -1);
    const char* hint = LocalizeText("TEXT_PEPE_RUN_HINT");
    igCalcTextSize(&hint_size, hint, NULL, false, -1);
    float cx = (min.x + max.x) * .5f, y = min.y + (max.y - min.y) * .28f;
    ImVec2 panel_min = {cx - fmaxf(size.x, hint_size.x) * .5f - 16, y - 10}, panel_max = {cx + fmaxf(size.x, hint_size.x) * .5f + 16, y + size.y + hint_size.y + 18 + igGetFrameHeight() + 10};
    ImDrawList_AddRectFilled(draw, panel_min, panel_max, COL(10, 14, 20, 190), 8, 0);
    ImDrawList_AddText_Vec2(draw, (ImVec2){cx - size.x * .5f, y}, COL(236, 238, 242, 255), title, NULL);
    ImDrawList_AddText_Vec2(draw, (ImVec2){cx - hint_size.x * .5f, y + size.y + 6}, COL(176, 182, 190, 255), hint, NULL);
    float buttons_y = y + size.y + hint_size.y + 16;
    // Carry on with the kept run or start over; or a new run. And the shop, its coins on its button.
    char shop_label[96]; snprintf(shop_label, sizeof(shop_label), "%s  (%d)##pepe_shop_open", LocalizeText("TEXT_PEPE_SHOP"), wallet.coins);
    const char* labels[3]; int count = 0;
    if (run.state == ST_RESUME) { labels[count++] = LocalizeLabel("TEXT_PEPE_RUN_CONTINUE"); labels[count++] = LocalizeLabel("TEXT_PEPE_RUN_RESTART"); }
    else labels[count++] = LocalizeLabel("TEXT_PEPE_RUN_PLAY");
    labels[count++] = shop_label;
    int choice = buttons(labels, count, cx, buttons_y);
    {ImVec2 lo, hi; igGetItemRectMin(&lo); igGetItemRectMax(&hi); new_pill(lo, hi);}
    if (choice == count - 1) run.shop_open = true;
    else if (run.state == ST_RESUME && (choice == 0 || pressed)) start(true);
    else if (run.state == ST_RESUME && choice == 1) start(false);
    else if (run.state == ST_TITLE && choice == 0) start(false);
  }
  ImDrawList_PopClipRect(draw);
  ImDrawList_AddRect(draw, min, max, col(light.ink, .35f), 0, 0, 1);
  // Back where the caller was, with an item after it, so its layout goes on undisturbed.
  igSetCursorScreenPos(back);
  igDummy((ImVec2){0, 0});
}

int pepe_run_screen(tenv* env, const pepe_run_screen_info* info, float* camera_offset) {
  ImGuiViewport* vp = igGetMainViewport();
  float W = vp->Size.x, H = vp->Size.y, ox = vp->Pos.x, oy = vp->Pos.y;
  igSetNextWindowPos(vp->Pos, ImGuiCond_Always, (ImVec2){0, 0});
  igSetNextWindowSize(vp->Size, ImGuiCond_Always);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding, (ImVec2){0, 0});
  igPushStyleVar_Float(ImGuiStyleVar_WindowBorderSize, 0);
  bool open = igBegin("##pepe_run_screen", NULL, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoFocusOnAppearing);
  igPopStyleVar(2);
  if (!open) { igEnd(); *camera_offset = 0; return PEPE_RUN_NOTHING; }
  ImDrawList* draw = igGetWindowDrawList();
  float line = igGetFrameHeight();
  // The preview at the bottom, the run at the top, the status between them.
  float ph = fminf(300, fmaxf(140, H * .3f)), pw = fminf(W - 40, ph * 1.9f);
  ImVec2 pmin = {ox + (W - pw) * .5f, oy + H - 20 - ph}, pmax = {pmin.x + pw, pmin.y + ph};
  float bw = fminf(1100, W - 40), status_h = line * 2 + 24;
  float bh = fminf(fmaxf(225, bw * .45f), fmaxf(110, pmin.y - oy - 30 - status_h - 20));
  ImVec2 bmin = {ox + (W - bw) * .5f, oy + 30}, bmax = {bmin.x + bw, bmin.y + bh};
  // The game shows only through the preview; a dark backdrop everywhere else.
  ImU32 back = COL(12, 16, 22, 255);
  ImDrawList_AddRectFilled(draw, (ImVec2){ox, oy}, (ImVec2){ox + W, pmin.y}, back, 0, 0);
  ImDrawList_AddRectFilled(draw, (ImVec2){ox, pmax.y}, (ImVec2){ox + W, oy + H}, back, 0, 0);
  ImDrawList_AddRectFilled(draw, (ImVec2){ox, pmin.y}, (ImVec2){pmin.x, pmax.y}, back, 0, 0);
  ImDrawList_AddRectFilled(draw, (ImVec2){pmax.x, pmin.y}, (ImVec2){ox + W, pmax.y}, back, 0, 0);
  *camera_offset = info->live ? (pmin.y + pmax.y) * .5f - (oy + H * .5f) : 0;
  if (!info->live) ImDrawList_AddRectFilled(draw, pmin, pmax, COL(22, 28, 38, 255), 0, 0);
  ImDrawList_AddRect(draw, pmin, pmax, info->live ? COL(138, 217, 127, 255) : COL(112, 104, 96, 255), 6, 0, 2);
  // The run across the whole width; Pepe keeps his place, the road behind him to his left.
  pepe_run_frame_from(env, (ImVec2){ox + 10, bmin.y}, (ImVec2){ox + W - 10, bmax.y}, bmin.x);

  // What the bot is doing.
  char status[200], tag[96];
  if (info->prompt) snprintf(status, sizeof(status), "%s", LocalizeText("TEXT_PEPE_RUN_CONNECTED"));
  else if (!info->live && info->bot_died) snprintf(status, sizeof(status), LocalizeText("TEXT_PEPE_RUN_BOT_DIED"), info->last_score);
  else if (!info->live) snprintf(status, sizeof(status), "%s", LocalizeText("TEXT_PEPE_RUN_BOT_REJOINING"));
  else snprintf(status, sizeof(status), LocalizeText("TEXT_PEPE_RUN_BOT_PLAYING"), info->score, info->rank, info->players);
  ImVec2 size;
  igCalcTextSize(&size, status, NULL, false, -1);
  float cx = ox + W * .5f, sy = bmax.y + 12;
  ImDrawList_AddText_Vec2(draw, (ImVec2){cx - size.x * .5f, sy}, info->prompt ? COL(138, 230, 138, 255) : info->live ? COL(220, 226, 230, 255) : COL(240, 180, 112, 255), status, NULL);
  // The buttons, centred under it; the first the green one.
  const char* labels[2];
  int count;
  if (info->prompt) { labels[0] = LocalizeLabel("TEXT_PEPE_RUN_ENTER"); labels[1] = LocalizeLabel("TEXT_PEPE_RUN_KEEP_PLAYING"); count = 2; }
  else { labels[0] = LocalizeLabel("TEXT_PEPE_RUN_PLAY_SLITHER"); count = 1; }
  igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.16f, .5f, .28f, 1});
  igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){.2f, .62f, .34f, 1});
  int chosen = buttons(labels, 1, cx - (count > 1 ? button_width(labels[1]) * .5f + 5 : 0), sy + size.y + 8);
  igPopStyleColor(2);
  if (count > 1 && buttons(labels + 1, 1, cx + button_width(labels[0]) * .5f + 5, sy + size.y + 8) == 0) chosen = 1;
  // The preview's label, and a click on it enters the game.
  snprintf(tag, sizeof(tag), "%s", LocalizeText(info->live ? "TEXT_PEPE_RUN_PREVIEW_LIVE" : "TEXT_PEPE_RUN_PREVIEW_WAIT"));
  igCalcTextSize(&size, tag, NULL, false, -1);
  ImDrawList_AddRectFilled(draw, (ImVec2){pmin.x + 8, pmin.y + 8}, (ImVec2){pmin.x + 22 + size.x, pmin.y + 12 + size.y}, COL(0, 0, 0, 176), 4, 0);
  if (info->live) ImDrawList_AddCircleFilled(draw, (ImVec2){pmin.x + 15, pmin.y + 10 + size.y * .5f}, 3.5f, COL(255, 64, 64, 255), 12);
  ImDrawList_AddText_Vec2(draw, (ImVec2){pmin.x + (info->live ? 22 : 14), pmin.y + 10}, COL(255, 255, 255, 255), tag, NULL);
  igSetCursorScreenPos(pmin);
  bool preview = igInvisibleButton("##pepe_run_preview", (ImVec2){pw, ph}, 0);
  if (igIsItemHovered(0)) { igSetMouseCursor(ImGuiMouseCursor_Hand); igSetTooltip("%s", LocalizeText("TEXT_PEPE_RUN_PREVIEW_HINT")); }
  igEnd();
  if (info->prompt) return chosen == 0 ? PEPE_RUN_ENTER : chosen == 1 ? PEPE_RUN_KEEP_PLAYING : PEPE_RUN_NOTHING;
  return chosen == 0 || preview ? PEPE_RUN_ENTER : PEPE_RUN_NOTHING;
}

// ---- a player's look, for the Pepe Runner leaderboard (ui/social_ui.c) -------------------------------------------------
// Pepe standing (his first running frame) in min..max, in another player's outfit: outfit = shoes, pants, shirt, hat
// levels as the shop's (0 none), accessory -1 none. Each look's recoloured frame is kept apart (the picture atlas
// keys pictures by their pixels, so one buffer may not be reused for another look within a frame).
#define LOOK_CACHE 32
static struct { int key, art; uint32_t* pixels; int frame_use; } look_cache[LOOK_CACHE];
void pepe_run_draw_look(ImDrawList* draw, ImVec2 min, ImVec2 max, const int outfit[4], int accessory) {
  load();
  int art = run.art;
  const body_marks* marks = NULL;
  sprite* base = sprite_get(art, SP_RUN);
  if (!base || !sprite_dressed(art, 0, &marks) || !marks) return;
  int lv[4];
  for (int i = 0; i < 4; i++) lv[i] = outfit ? clampi(outfit[i], 0, upgrade_max[i]) : 0;
  if (accessory < -1 || accessory >= ACCESSORIES) accessory = -1;
  const uint32_t* pixels = sprite_frame(base, 0);
  if (lv[UPG_SHOES] || lv[UPG_PANTS] || lv[UPG_SHIRT]) {
    char mask_path[128];
    snprintf(mask_path, sizeof(mask_path), "app/res/minigame/%s_run_materials.png", art ? "duck" : "classic");
    sprite* mask = &material_masks[art][0]; sprite_load(mask, mask_path);
    if (mask->loaded && mask->side == base->side && mask->frames == base->frames) {
      int key = 1 + lv[UPG_SHIRT] * 64 + lv[UPG_SHOES] * 8 + lv[UPG_PANTS], slot = -1, oldest = 0;
      for (int i = 0; i < LOOK_CACHE; i++) {
        if (look_cache[i].pixels && look_cache[i].key == key && look_cache[i].art == art) { slot = i; break; }
        if (look_cache[i].frame_use < look_cache[oldest].frame_use) oldest = i;
      }
      if (slot < 0) {
        slot = oldest;
        size_t n = (size_t)base->side * base->side;
        uint32_t* px = realloc(look_cache[slot].pixels, n * 4);
        if (px) {
          memcpy(px, pixels, n * 4);
          const uint32_t* material = sprite_frame(mask, 0);
          for (size_t i = 0; i < n; i++) {
            int part = (material[i] & 255) ? UPG_SHIRT : (material[i] >> 8 & 255) ? UPG_PANTS : (material[i] >> 16 & 255) ? UPG_SHOES : -1;
            if (part < 0 || !lv[part]) continue;
            ImU32 color = part == UPG_SHIRT ? shirt_colors[lv[part] - 1] : part == UPG_PANTS ? pants_colors[lv[part] - 1] : shoe_colors[lv[part] - 1];
            uint32_t old = px[i];
            float shade = fminf(1.25f, fmaxf(.45f, ((old & 255) + (old >> 8 & 255) + (old >> 16 & 255)) / 285.f));
            px[i] = (old & 0xff000000u) | (ImU32)fminf(255, (color & 255) * shade) | (ImU32)fminf(255, (color >> 8 & 255) * shade) << 8 | (ImU32)fminf(255, (color >> 16 & 255) * shade) << 16;
          }
          look_cache[slot].pixels = px; look_cache[slot].key = key; look_cache[slot].art = art;
        } else slot = -1;
      }
      if (slot >= 0) { look_cache[slot].frame_use = igGetFrameCount(); pixels = look_cache[slot].pixels; }
    }
  }
  float side = fminf(max.x - min.x, max.y - min.y);
  if (side < 2) return;
  ImVec2 o = {min.x + (max.x - min.x - side) * .5f, min.y + (max.y - min.y - side) * .5f};
  picture_atlas_draw_quad(draw, pixels, base->side, base->side, o, (ImVec2){o.x + side, o.y}, (ImVec2){o.x + side, o.y + side}, (ImVec2){o.x, o.y + side}, 0xffffffff);
  // The hat and accessory by draw_outfit, in daylight, with the wallet lent this look for the moment.
  unsigned char kept_light[sizeof(light)]; memcpy(kept_light, &light, sizeof(light));
  int kept_hat = wallet.level[UPG_HAT], kept_acc = wallet.accessory;
  light_at(10);
  wallet.level[UPG_HAT] = lv[UPG_HAT]; wallet.accessory = accessory;
  pose p = {.sp = base, .kind = 0, .frame = 0, .picture = -1, .x0 = 0, .y0 = 0, .size = PEPE_SIZE, .w = PEPE_SIZE, .h = PEPE_SIZE, .unit = PEPE_SIZE / base->side, .m = marks[0].found ? &marks[0] : NULL};
  draw_outfit(draw, o, side / PEPE_SIZE, &p);
  wallet.level[UPG_HAT] = kept_hat; wallet.accessory = kept_acc;
  memcpy(&light, kept_light, sizeof(light));
}
