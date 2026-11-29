#ifndef UI_BACKGROUND_FX_H
#define UI_BACKGROUND_FX_H
#include "../imgui_setup.h"
#include "../localization.h"
#include "../game/user_settings.h"
#include "settings.h"
#include "world_shapes.h"
#include <math.h>
#include <string.h>
#include <stdint.h>
// The colour effects over a background (background_fx in user_settings.h), for the main menu and the Social Theme:
// how they are painted, and the editor shared by both.

static inline float background_fx_falloff(float d) { return d >= 1 ? 0 : (1 - d * d) * (1 - d * d); }
// 0 at 0, 1 from 1 on, easing in and out between.
static inline float background_fx_ease(float x) { x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
// Where a blob is, in units of the background's longer side, and how fast it is moving there.
typedef struct { float x, y, vx, vy; } background_blob_pose;
static inline void background_blob_warp(float nx, float ny, float tau, float* wx, float* wy) {
  *wx = sinf(ny + tau * .61f + 1.3f * sinf(nx * .7f + tau * .23f)) + .5f * sinf(ny * 2.1f - tau * .43f + 2);
  *wy = sinf(nx - tau * .53f + 1.3f * sinf(ny * .8f - tau * .29f + 1)) + .5f * sinf(nx * 1.9f + tau * .37f);
}
// The blob's opacity at (px, py). A slowly changing warp of the space around it bends its soft edge into a mass that
// never quite repeats: the frequencies share no common period.
static inline float background_blob_alpha(const background_fx* fx, const background_blob* b, background_blob_pose pose, float px, float py, double t) {
  float tau = (float)fmod(t, 100000.0), drift = b->drift * .25f / 1.5f;
  float dx = px - pose.x - drift * (sinf(tau * .31f) + .5f * sinf(tau * .73f + 1)), dy = py - pose.y - drift * (sinf(tau * .37f + 2) + .5f * sinf(tau * .61f));
  // Drawn out along its way while it moves, narrower across, as a mass keeps its volume.
  float moving = sqrtf(pose.vx * pose.vx + pose.vy * pose.vy);
  if (moving > .001f && b->motion > 0) {
    float ux = pose.vx / moving, uy = pose.vy / moving, along = 1 + b->motion * fminf(moving * 3, 1.5f);
    float u = (dx * ux + dy * uy) / along, v = (dy * ux - dx * uy) * sqrtf(along);
    dx = u * ux - v * uy; dy = u * uy + v * ux;
  }
  float qx = dx / (fx->size * b->stretch), qy = dy / fx->size, wx, wy, centre_x, centre_y;
  // Less the warp at its middle, which would only carry it away: drift is what moves it.
  background_blob_warp(qx * b->lumps, qy * b->lumps, tau, &wx, &wy);
  background_blob_warp(0, 0, tau, &centre_x, &centre_y);
  qx += b->deform * .6f * (wx - centre_x); qy += b->deform * .6f * (wy - centre_y);
  float d = sqrtf(qx * qx + qy * qy), fade = .1f + .9f * b->softness;
  return fx->strength * (1 - background_fx_ease((d - (1 - fade)) / fade));
}
// The accent's opacity at (px, py), in units of the background's longer side from its top left (w by h of them),
// t seconds in at the usual pace (the effect's speed is applied by the caller, see background_fx_clock). Each
// animation starts again only once its last run has faded out completely, so it never jumps.
static inline float background_fx_alpha(const background_fx* fx, float px, float py, float w, float h, double t) {
  float dx = px - fx->x * w, dy = py - fx->y * h, d = sqrtf(dx * dx + dy * dy);
  if (fx->style == BACKGROUND_FX_ACCENT) return fx->strength * background_fx_falloff(d / fx->size);
  const float pi2 = 6.2831853f;
  double cycle = t;
  switch (fx->animation) {
  case BACKGROUND_FX_GLOW: {
    // Breathing in and out every three seconds, a little larger at its brightest.
    float pulse = .5f + .5f * sinf((float)fmod(cycle, 3.0) / 3 * pi2), r = fx->size * (.8f + .3f * pulse);
    return fx->strength * (.35f + .65f * pulse) * background_fx_falloff(d / r);
  }
  case BACKGROUND_FX_WAVE: {
    // A crest with an uneven front rolls over the whole background every seven seconds, leaving a fading wake.
    float a = fx->angle * pi2 / 360, ux = cosf(a), uy = sinf(a), u = px * ux + py * uy, v = py * ux - px * uy;
    float corners[4] = {0, w * ux, h * uy, w * ux + h * uy}, low = corners[0], high = corners[0];
    for (int i = 1; i < 4; i++) { low = fminf(low, corners[i]); high = fmaxf(high, corners[i]); }
    // It starts and ends three widths off the background, where neither the crest (with its wobble) nor its wake shows.
    float width = fx->size * .5f, phase = (float)fmod(cycle, 7.0) / 7, crest = low - width * 3 + (high - low + width * 6) * phase;
    u += width * .35f * sinf(v / fmaxf(width, .02f) * 1.3f + (float)fmod(cycle * 1.7, 1000 * pi2));
    float b = (u - crest) / width, ahead = expf(-b * b * 2.2f), behind = b < 0 ? .35f * expf(b * .9f) * (1 - phase) : 0;
    return fx->strength * fminf(1, ahead + behind);
  }
  case BACKGROUND_FX_RIPPLE: {
    // A ring spreading from where it is placed until it has left the farthest corner, every five seconds. It fades in
    // as it starts and out before it ends, so the next ring follows once the last one is gone.
    float farthest = 0;
    for (int i = 0; i < 4; i++) { float cx = (i & 1) * w - fx->x * w, cy = (i >> 1) * h - fx->y * h; farthest = fmaxf(farthest, sqrtf(cx * cx + cy * cy)); }
    float phase = (float)fmod(cycle, 5.0) / 5, width = fmaxf(fx->size * .35f, .01f), b = (d - (farthest + width * 2) * phase) / width;
    float envelope = background_fx_ease(phase / .12f) * background_fx_ease((1 - phase) / .25f) * (1 - phase * .5f);
    return fx->strength * expf(-b * b * 2) * envelope;
  }
  default:  // BACKGROUND_FX_FADE: the whole background into the accent and back, every four seconds.
    return fx->strength * (.5f + .5f * sinf((float)fmod(cycle, 4.0) / 4 * pi2));
  }
}
// An effect's own clock: t seconds in, at its speed. It runs on from where it was when the speed changes, so the
// animation does not jump while the Speed slider is moved. Kept per effect, for a few of them at once.
static inline double background_fx_clock(const background_fx* fx, double t) {
  static struct { const background_fx* fx; double last, clock; } clocks[8];
  static int next;
  int slot = -1;
  for (int i = 0; i < 8; i++) if (clocks[i].fx == fx) { slot = i; break; }
  if (slot < 0) { slot = next; next = (next + 1) % 8; clocks[slot].fx = fx; clocks[slot].last = t; clocks[slot].clock = t * fx->speed; }
  // A step back in time (another caller's clock) or a long pause starts it again from t.
  double step = t - clocks[slot].last;
  if (step < 0 || step > 5) clocks[slot].clock = t * fx->speed; else clocks[slot].clock += step * fx->speed;
  clocks[slot].last = t;
  return clocks[slot].clock;
}
// BEGIN galaxy
// The Galaxy's clouds: smooth noise in a few layers, one warping the next so they curl like gas.
static inline float background_galaxy_hash(int x, int y) {
  unsigned h = (unsigned)x * 374761393u + (unsigned)y * 668265263u;
  h = (h ^ h >> 13) * 1274126177u;
  return ((h ^ h >> 16) & 0xffff) / 65535.f;
}
static inline float background_galaxy_noise(float x, float y) {
  float fx0 = floorf(x), fy0 = floorf(y), u = x - fx0, v = y - fy0;
  int ix = (int)fx0, iy = (int)fy0;
  u = u * u * (3 - 2 * u); v = v * v * (3 - 2 * v);
  float a = background_galaxy_hash(ix, iy), b = background_galaxy_hash(ix + 1, iy), c = background_galaxy_hash(ix, iy + 1), d = background_galaxy_hash(ix + 1, iy + 1);
  return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v;
}
static inline float background_galaxy_layers(float x, float y) {
  return .53f * background_galaxy_noise(x, y) + .27f * background_galaxy_noise(x * 2.03f + 17, y * 2.03f + 9) + .13f * background_galaxy_noise(x * 4.1f + 5, y * 4.1f + 31) + .07f * background_galaxy_noise(x * 8.2f + 41, y * 8.2f + 3);
}
// The clouds at (px, py): how thick they are (0 to 1) and how far from the accent towards color2.
static inline void background_galaxy_cloud(const background_galaxy* g, float px, float py, float tau, float* thick, float* mix) {
  float scale = g->detail * 2.2f, along = tau * g->drift * .05f, x = px * scale + along, y = py * scale - along * .4f, morph = tau * .012f;
  // The warp and the colour vary slowly, so two layers do for them: this runs for every point of the grid.
  float warp_x = .66f * background_galaxy_noise(x + morph, y + 3) + .34f * background_galaxy_noise(x * 2.03f + 17, y * 2.03f + 9);
  float warp_y = .66f * background_galaxy_noise(x + 7, y - morph) + .34f * background_galaxy_noise(x * 2.03f + 3, y * 2.03f + 29);
  float n = background_galaxy_layers(x + warp_x * 1.6f, y + warp_y * 1.6f);
  // More of the background clouded the higher nebula is; the thin parts are left dark, as space.
  // A long fade, so that they have no edge: gas, not shapes.
  float low = .58f - g->nebula * .34f, fade = background_fx_ease((n - low) / .5f);
  *thick = g->nebula <= 0 ? 0 : fade * fade;
  *mix = background_fx_ease((.66f * background_galaxy_noise(x * .45f + 11 - morph, y * .45f + 23) + .34f * background_galaxy_noise(x * .9f + 5, y * .9f + 13) - .3f) / .4f);
}
// One star, from its number alone so that it stays the same from frame to frame: where it is (0 to 1 across and down),
// how large and bright, and its colour (white to pale blue, some violet).
typedef struct { float x, y, size, bright, r, g, b; } background_galaxy_star;
static inline background_galaxy_star background_galaxy_star_at(const background_galaxy* g, int i, float tau) {
  float a = background_galaxy_hash(i, 1), b = background_galaxy_hash(i, 2), c = background_galaxy_hash(i, 3), d = background_galaxy_hash(i, 4), e = background_galaxy_hash(i, 5);
  float along = tau * g->drift * (.002f + .006f * c);
  float pulse = .5f + .5f * sinf(tau * (.5f + 2.2f * d) + e * 6.2831853f);
  background_galaxy_star s = {fmodf(a + along, 1), fmodf(b + along * .3f, 1), .6f + 1.5f * c * c, (.25f + .75f * c) * (1 - g->twinkle + g->twinkle * pulse), 1, 1, 1};
  if (e < .45f) { s.r = .72f; s.g = .84f; } else if (e < .6f) { s.r = .78f; s.g = .62f; }
  return s;
}
// The n-th bright star: at any moment it swells up and fades for a while, then rests before its next time, somewhere
// else. size: 0 while it rests, up to 1 at its height.
static inline background_galaxy_star background_galaxy_flare_at(int n, float tau) {
  float period = 7 + 9 * background_galaxy_hash(n, 11), at = tau / period + background_galaxy_hash(n, 12);
  int round = (int)floorf(at);
  float phase = (at - round) / .55f, swell = phase < 1 ? sinf(phase * 3.1415927f) : 0, tint = background_galaxy_hash(n + round * 31, 15);
  background_galaxy_star s = {background_galaxy_hash(n + round * 31, 13), background_galaxy_hash(n + round * 31, 14), swell * swell, swell, 1, 1, 1};
  if (tint < .4f) { s.r = .45f; s.g = .95f; s.b = .85f; } else if (tint < .75f) { s.r = .45f; s.g = .6f; } else { s.r = .7f; s.g = .45f; }
  return s;
}
// The cursor's smoke: a coarse grid over the background of how far the clouds there have been shoved (in units of its
// longer side) and how much they are thinned. The cursor stirs it each frame; it spreads and dies away by itself.
enum { BACKGROUND_SMOKE_W = 40, BACKGROUND_SMOKE_H = 28 };
typedef struct {
  const background_smoke* smoke;
  float w, h, x, y;
  int frame;
  bool started, active;
  float cells[BACKGROUND_SMOKE_H][BACKGROUND_SMOKE_W][3];
} background_smoke_field;
// One step of dt seconds, with the cursor at (cx, cy), when it is there at all (nearby: false otherwise).
static inline void background_smoke_advance(background_smoke_field* f, const background_smoke* s, bool nearby, float cx, float cy, float dt, float tau) {
  float vx = 0, vy = 0;
  if (nearby && f->started && dt > 0) {
    vx = (cx - f->x) / dt; vy = (cy - f->y) / dt;
    float fast = sqrtf(vx * vx + vy * vy);
    if (fast > 3) { vx *= 3 / fast; vy *= 3 / fast; }
  }
  f->x = cx; f->y = cy; f->started = nearby;
  if (!nearby && !f->active) return;
  float keep = expf(-dt / s->settle), take = fminf(1, dt * 8), spread = fminf(.25f, dt * 5), most = 0;
  for (int j = 0; j < BACKGROUND_SMOKE_H; j++) for (int i = 0; i < BACKGROUND_SMOKE_W; i++) {
    float* c = f->cells[j][i], x = i / (float)(BACKGROUND_SMOKE_W - 1) * f->w, y = j / (float)(BACKGROUND_SMOKE_H - 1) * f->h;
    float dx = x - cx, dy = y - cy, d = sqrtf(dx * dx + dy * dy) / s->reach;
    if (nearby && d < 1) {
      // Out from the cursor, most of all halfway to the edge of its reach, curling by the noise so that it wisps.
      float fall = (1 - d * d) * (1 - d * d), turn = (background_galaxy_noise(x * 9 + tau * .3f, y * 9 - tau * .2f) - .5f) * s->swirl * 3;
      float out = d > .0001f ? s->push * s->reach * 1.2f * 4 * d * (1 - d) / (d * s->reach) : 0, ox = dx * out, oy = dy * out, co = cosf(turn), si = sinf(turn);
      c[0] += (ox * co - oy * si - c[0]) * fall * take; c[1] += (ox * si + oy * co - c[1]) * fall * take;
      // And along with the cursor as it moves, leaving a wake.
      c[0] += vx * fall * dt * s->push * .8f; c[1] += vy * fall * dt * s->push * .8f;
      if (fall * s->clear > c[2]) c[2] += (fall * s->clear - c[2]) * take;
    }
    // Spreads into its neighbours, as smoke does.
    float* l = f->cells[j][i > 0 ? i - 1 : i], *r = f->cells[j][i + 1 < BACKGROUND_SMOKE_W ? i + 1 : i], *u = f->cells[j > 0 ? j - 1 : j][i], *b = f->cells[j + 1 < BACKGROUND_SMOKE_H ? j + 1 : j][i];
    for (int k = 0; k < 3; k++) { c[k] += ((l[k] + r[k] + u[k] + b[k]) * .25f - c[k]) * spread; c[k] *= keep; most = fmaxf(most, fabsf(c[k])); }
  }
  f->active = most > .0005f;
}
// What the field holds at (px, py), between its cells.
static inline void background_smoke_at(const background_smoke_field* f, float px, float py, float out[3]) {
  float x = fminf(BACKGROUND_SMOKE_W - 1.001f, fmaxf(0, px / f->w * (BACKGROUND_SMOKE_W - 1))), y = fminf(BACKGROUND_SMOKE_H - 1.001f, fmaxf(0, py / f->h * (BACKGROUND_SMOKE_H - 1)));
  int i = (int)x, j = (int)y;
  float u = x - i, v = y - j;
  for (int k = 0; k < 3; k++) out[k] = (f->cells[j][i][k] * (1 - u) + f->cells[j][i + 1][k] * u) * (1 - v) + (f->cells[j + 1][i][k] * (1 - u) + f->cells[j + 1][i + 1][k] * u) * v;
}
// END galaxy
// The field of a background, kept per size so that each window and preview has its own; moved once a frame.
static inline background_smoke_field* background_smoke_step(const background_smoke* s, ImVec2 min, float width, float height, float side, float tau) {
  static background_smoke_field fields[8];
  static int next;
  float w = width / side, h = height / side;
  background_smoke_field* f = NULL;
  for (int i = 0; i < 8; i++) if (fields[i].smoke == s && fabsf(fields[i].w - w) < .001f && fabsf(fields[i].h - h) < .001f && fields[i].frame) { f = &fields[i]; break; }
  if (!f) { f = &fields[next]; next = (next + 1) % 8; memset(f, 0, sizeof(*f)); f->smoke = s; f->w = w; f->h = h; }
  int frame = igGetFrameCount();
  if (f->frame != frame) {
    f->frame = frame;
    ImGuiIO* io = igGetIO_Nil();
    ImVec2 mouse = io->MousePos;
    float cx = (mouse.x - min.x) / side, cy = (mouse.y - min.y) / side;
    bool nearby = igIsMousePosValid(&mouse) && cx > -s->reach && cy > -s->reach && cx < w + s->reach && cy < h + s->reach;
    background_smoke_advance(f, s, nearby, cx, cy, fminf(io->DeltaTime, .05f), tau);
  }
  return f;
}
// A soft dot, brightest in its middle.
static inline void background_galaxy_dot(ImDrawList* draw, ImVec2 uv, float x, float y, float radius, ImU32 color) {
  enum { SIDES = 10 };
  ImDrawList_PrimReserve(draw, SIDES * 3, SIDES + 1);
  unsigned first = draw->_VtxCurrentIdx;
  ImDrawList_PrimWriteVtx(draw, (ImVec2){x, y}, uv, color);
  for (int i = 0; i < SIDES; i++) { float a = i * 6.2831853f / SIDES; ImDrawList_PrimWriteVtx(draw, (ImVec2){x + cosf(a) * radius, y + sinf(a) * radius}, uv, color & 0x00ffffff); }
  for (int i = 0; i < SIDES; i++) { ImDrawList_PrimWriteIdx(draw, (ImDrawIdx)first); ImDrawList_PrimWriteIdx(draw, (ImDrawIdx)(first + 1 + i)); ImDrawList_PrimWriteIdx(draw, (ImDrawIdx)(first + 1 + (i + 1) % SIDES)); }
}
// One arm of a flare's cross: thin, from bright at the star to nothing at its tip.
static inline void background_galaxy_ray(ImDrawList* draw, ImVec2 uv, float x, float y, float dx, float dy, float thick, ImU32 color) {
  ImDrawList_PrimReserve(draw, 3, 3);
  unsigned first = draw->_VtxCurrentIdx;
  ImDrawList_PrimWriteVtx(draw, (ImVec2){x - dy * thick, y + dx * thick}, uv, color);
  ImDrawList_PrimWriteVtx(draw, (ImVec2){x + dy * thick, y - dx * thick}, uv, color);
  ImDrawList_PrimWriteVtx(draw, (ImVec2){x + dx, y + dy}, uv, color & 0x00ffffff);
  for (int i = 0; i < 3; i++) ImDrawList_PrimWriteIdx(draw, (ImDrawIdx)(first + i));
}
static inline ImU32 background_galaxy_rgba(float r, float g, float b, float a) {
  a = a < 0 ? 0 : a > 1 ? 1 : a;
  return (ImU32)(r * 255 + .5f) | (ImU32)(g * 255 + .5f) << 8 | (ImU32)(b * 255 + .5f) << 16 | (ImU32)(a * 255 + .5f) << 24;
}
// The Galaxy's stars over its clouds. Sized by the background, so that a small window or preview is not crowded.
static inline void background_galaxy_paint_stars(ImDrawList* draw, ImVec2 uv, ImVec2 min, float width, float height, float strength, const background_galaxy* g, float tau) {
  float scale = fminf(1.4f, fmaxf(.5f, sqrtf(width * height) / 700));
  int count = (int)fminf(400, g->stars * 500 * width * height / (900.f * 900.f) + (g->stars > 0 ? 12 : 0));
  for (int i = 0; i < count; i++) {
    background_galaxy_star s = background_galaxy_star_at(g, i, tau);
    if (s.bright <= .02f) continue;
    background_galaxy_dot(draw, uv, min.x + s.x * width, min.y + s.y * height, s.size * 2.4f * scale, background_galaxy_rgba(s.r, s.g, s.b, s.bright * strength));
  }
  int flares = (int)roundf(g->flares * 12);
  for (int i = 0; i < flares; i++) {
    background_galaxy_star s = background_galaxy_flare_at(i, tau);
    if (s.size <= .002f) continue;
    float x = min.x + s.x * width, y = min.y + s.y * height, reach = 34 * g->flare_size * scale * s.size;
    ImU32 glow = background_galaxy_rgba(s.r, s.g, s.b, s.bright * .55f * strength), core = background_galaxy_rgba(1, 1, 1, s.bright * strength), ray = background_galaxy_rgba(s.r, s.g, s.b, s.bright * .95f * strength);
    background_galaxy_dot(draw, uv, x, y, reach * .55f, glow);
    background_galaxy_ray(draw, uv, x, y, reach, 0, .035f, ray); background_galaxy_ray(draw, uv, x, y, -reach, 0, .035f, ray);
    background_galaxy_ray(draw, uv, x, y, 0, reach, .035f, ray); background_galaxy_ray(draw, uv, x, y, 0, -reach, .035f, ray);
    background_galaxy_dot(draw, uv, x, y, reach * .13f + 1.5f, core);
  }
}
// Where a blob going after the cursor is, in screen pixels, so that all the windows of a theme show the same one.
// A spring: it moves once a frame however many windows paint it, and starts from home when it starts following.
static inline background_blob_pose background_blob_place(const background_fx* fx, const background_blob* b, ImVec2 min, float width, float height, float side) {
  background_blob_pose pose = {fx->x * width / side, fx->y * height / side, 0, 0};
  if (!b->follow) return pose;
  static struct { const background_blob* blob; int frame; float x, y, vx, vy; } blobs[8];
  static int next;
  int slot = -1, frame = igGetFrameCount();
  for (int i = 0; i < 8; i++) if (blobs[i].blob == b) { slot = i; break; }
  if (slot < 0) { slot = next; next = (next + 1) % 8; blobs[slot].blob = b; blobs[slot].frame = frame - 1000; }
  if (frame - blobs[slot].frame > 30) { blobs[slot].x = min.x + fx->x * width; blobs[slot].y = min.y + fx->y * height; blobs[slot].vx = blobs[slot].vy = 0; blobs[slot].frame = frame - 1; }
  if (blobs[slot].frame != frame) {
    blobs[slot].frame = frame;
    ImGuiIO* io = igGetIO_Nil();
    ImVec2 mouse = io->MousePos;
    if (igIsMousePosValid(&mouse)) {
      float dt = fminf(io->DeltaTime, .05f), pull = b->follow_speed * b->follow_speed, damp = 2 * b->follow_speed * (1 - b->bounce * .9f);
      blobs[slot].vx += ((mouse.x - blobs[slot].x) * pull - blobs[slot].vx * damp) * dt;
      blobs[slot].vy += ((mouse.y - blobs[slot].y) * pull - blobs[slot].vy * damp) * dt;
      blobs[slot].x += blobs[slot].vx * dt;
      blobs[slot].y += blobs[slot].vy * dt;
    }
  }
  // Held at the edge of a window the cursor is away from, so it stays in sight there.
  pose.x = fminf(width, fmaxf(0, blobs[slot].x - min.x)) / side; pose.y = fminf(height, fmaxf(0, blobs[slot].y - min.y)) / side;
  pose.vx = blobs[slot].vx / side; pose.vy = blobs[slot].vy / side;
  return pose;
}
// Frame-rate independent cursor trailing, shared by windows with the same speed.
static inline ImVec2 background_grid_cursor(float speed,ImVec2 fallback){
 static struct {bool used;float speed;int frame;ImVec2 position;} trails[16];static int next;
 int slot=-1,frame=igGetFrameCount();for(int i=0;i<16;i++)if(trails[i].used&&trails[i].speed==speed){slot=i;break;}
 ImGuiIO* io=igGetIO_Nil();ImVec2 target=io->MousePos;if(!igIsMousePosValid(&target))return fallback;
 if(slot<0){slot=next;next=(next+1)%16;trails[slot].used=true;trails[slot].speed=speed;trails[slot].frame=frame-1000;}
 if(frame-trails[slot].frame>30)trails[slot].position=target;
 if(trails[slot].frame!=frame){float blend=1-expf(-4*fmaxf(.05f,speed)*fminf(.1f,io->DeltaTime));trails[slot].position.x+=(target.x-trails[slot].position.x)*blend;trails[slot].position.y+=(target.y-trails[slot].position.y)*blend;trails[slot].frame=frame;}
 return trails[slot].position;
}
// A soft round glow: color at the centre, nothing at radius (a fan of triangles, its colours blended).
static inline void background_radial(ImDrawList* draw, ImVec2 c, float radius, ImU32 rgb, float alpha) {
  if (alpha <= 0 || radius <= 0) return;
  ImVec2 uv; igGetFontTexUvWhitePixel(&uv);
  const int sides = 40;
  ImDrawList_PrimReserve(draw, sides * 3, sides + 1);
  unsigned first = draw->_VtxCurrentIdx;
  ImDrawList_PrimWriteVtx(draw, c, uv, rgb | (ImU32)(fminf(1, alpha) * 255) << 24);
  for (int i = 0; i < sides; i++) { float a = i * 6.2831853f / sides; ImDrawList_PrimWriteVtx(draw, (ImVec2){c.x + cosf(a) * radius, c.y + sinf(a) * radius}, uv, rgb); }
  for (int i = 0; i < sides; i++) { ImDrawList_PrimWriteIdx(draw, (ImDrawIdx)first); ImDrawList_PrimWriteIdx(draw, (ImDrawIdx)(first + 1 + i)); ImDrawList_PrimWriteIdx(draw, (ImDrawIdx)(first + 1 + (i + 1) % sides)); }
}
// Network's points, one set for each window painting it (each its own draw list): they drift, bounce off the
// window's edges, and the cursor draws the ones that come near it: each comes towards it with the speed it
// has and settles at a distance of its own, the caught ones keeping room between them, so they gather round the
// cursor without circling it or piling onto it; when the cursor goes too far, they fly on with the speed they had. Some points live a
// while, fade, and come back somewhere else small, growing. How many: the dot count (kept in fx->angle, 0 to 1).
#define NETWORK_MOST 200
#define NETWORK_FEWEST 10
typedef struct { float x, y, vx, vy, cruise, grow, age, life, size, alpha, rope; bool held; } network_dot; // cruise: its own pace, in px a second
typedef struct { const ImDrawList* draw; const background_fx* fx; int frame, count; float w, h; ImVec2 mouse; bool mouse_in; unsigned seed; network_dot dots[NETWORK_MOST]; } network_sim;
static inline int background_network_count(const background_fx* fx) { float k = fx->angle >= 0 && fx->angle <= 1 ? fx->angle : .5f; return NETWORK_FEWEST + (int)roundf(k * (NETWORK_MOST - NETWORK_FEWEST)); }
static inline float background_network_random(unsigned* seed) { *seed = *seed * 1664525u + 1013904223u; return (*seed >> 8) / 16777216.f; }
// A new point somewhere in the window, moving slowly; small (growing) unless it is one of the first ones.
static inline void background_network_spawn(network_sim* sim, network_dot* p, float side, float pace, bool grown) {
  // Its own direction and pace, from slow to brisk (squared: most are slow, a few quick).
  float angle = background_network_random(&sim->seed) * 6.2831853f, r = background_network_random(&sim->seed), speed = side * (.01f + .07f * r * r) * pace;
  *p = (network_dot){.x = 4 + background_network_random(&sim->seed) * (sim->w - 8), .y = 4 + background_network_random(&sim->seed) * (sim->h - 8), .vx = cosf(angle) * speed, .vy = sinf(angle) * speed, .cruise = speed,
                     .grow = grown ? 1 : 0, .size = .6f + .8f * background_network_random(&sim->seed), .alpha = grown ? 1 : 0};
  // Half of them stay; the others live 8 to 30 seconds, then fade and come back as a new small one.
  p->life = background_network_random(&sim->seed) < .5f ? 1e9f : 8 + 22 * background_network_random(&sim->seed);
  if (grown && p->life < 1e9f) p->age = background_network_random(&sim->seed) * p->life;
}
static inline float background_network_reach(float size, float side) {
  // Ease into the existing scale below 5%, starting at 1% of the longer side.
  return side * (size < .05f ? .01f + (size - .01f) * (.047f / .04f) : .05f + size * .14f);
}
static inline network_sim* background_network_step(const background_fx* fx, const ImDrawList* draw, ImVec2 min, float width, float height, float side) {
  static network_sim sims[12];
  static int next;
  int frame = igGetFrameCount();
  network_sim* sim = NULL;
  for (int i = 0; i < 12 && !sim; i++) if (sims[i].draw == draw && sims[i].fx == fx && frame - sims[i].frame < 120) sim = &sims[i];
  float pace = fx->speed;
  if (!sim) {
    // A window new to it (or back after a while): the points spread out over it, grown.
    sim = &sims[next]; next = (next + 1) % 12;
    *sim = (network_sim){.draw = draw, .fx = fx, .frame = frame - 1, .w = width, .h = height, .seed = (unsigned)(uintptr_t)draw * 2654435761u + 7};
    sim->count = background_network_count(fx);
    for (int i = 0; i < sim->count; i++) background_network_spawn(sim, &sim->dots[i], side, pace, true);
  }
  if (sim->frame == frame) return sim;
  sim->frame = frame;
  // The window resized: the points keep their places in it.
  if (sim->w != width || sim->h != height) {
    for (int i = 0; i < sim->count; i++) { sim->dots[i].x *= width / sim->w; sim->dots[i].y *= height / sim->h; }
    sim->w = width; sim->h = height;
  }
  // The dot count changed: new ones come in small, the last ones go.
  int wanted = background_network_count(fx);
  for (int i = sim->count; i < wanted; i++) background_network_spawn(sim, &sim->dots[i], side, pace, false);
  sim->count = wanted;
  ImGuiIO* io = igGetIO_Nil();
  float dt = fminf(.05f, io->DeltaTime) * pace;
  ImVec2 mouse = io->MousePos;
  sim->mouse_in = igIsMousePosValid(&mouse) && mouse.x >= min.x && mouse.x <= min.x + width && mouse.y >= min.y && mouse.y <= min.y + height && igIsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem | ImGuiHoveredFlags_AllowWhenBlockedByPopup);
  sim->mouse = (ImVec2){mouse.x - min.x, mouse.y - min.y};
  float reach = background_network_reach(fx->size, side), catch_at = reach * 1.1f, fastest = side * .32f;
  for (int i = 0; i < sim->count; i++) {
    network_dot* p = &sim->dots[i];
    p->age += dt;
    p->grow = fminf(1, p->grow + dt / 3);
    // Living: in over a second; at the end of its life, out over a second and back as a new one.
    p->alpha = fminf(1, p->alpha + dt);
    if (p->age > p->life) { p->alpha = fmaxf(0, 1 - (p->age - p->life)); if (p->alpha <= 0) { background_network_spawn(sim, p, side, pace, false); continue; } }
    float dx = sim->mouse.x - p->x, dy = sim->mouse.y - p->y, d = sqrtf(dx * dx + dy * dy);
    // Caught: each point its own distance to keep from the cursor, so they gather round it, not on it.
    if (sim->mouse_in && !p->held && d < catch_at) { p->held = true; p->rope = reach * (.35f + .5f * background_network_random(&sim->seed)); }
    if (p->held && (!sim->mouse_in || d > catch_at * 1.9f)) p->held = false;  // the string snaps
    if (p->held && d > .001f) {
      float ux = dx / d, uy = dy / d;
      // Towards the cursor down to its distance, back out when closer: a soft spring, so it comes on with the
      // speed it has and settles there instead of landing on the cursor.
      float pull = (d - p->rope) * 4;
      p->vx += ux * pull * dt; p->vy += uy * pull * dt;
      // No circling: motion across the line to the cursor dies down; along it, a little less quickly.
      float along = p->vx * ux + p->vy * uy, across = -p->vx * uy + p->vy * ux;
      float keep_along = 1 - fminf(1, 1.6f * dt), keep_across = 1 - fminf(1, 2.2f * dt);
      along *= keep_along; across *= keep_across;
      p->vx = ux * along - uy * across; p->vy = uy * along + ux * across;
      // And room between the caught ones: a gentle shove apart when two come close.
      float room = reach * .3f;
      for (int j = 0; j < sim->count; j++) {
        network_dot* q = &sim->dots[j];
        if (q == p || !q->held) continue;
        float sx = p->x - q->x, sy = p->y - q->y, sd = sqrtf(sx * sx + sy * sy);
        if (sd > .001f && sd < room) { float push = (room - sd) * 6 * dt; p->vx += sx / sd * push; p->vy += sy / sd * push; }
      }
    } else {
      // Free: it keeps its speed, settling back to its own pace over a few seconds.
      float v = sqrtf(p->vx * p->vx + p->vy * p->vy), drift = p->cruise > 0 ? p->cruise : side * .02f * pace;
      if (v > drift) { float k = fmaxf(drift / v, 1 - .5f * dt); p->vx *= k; p->vy *= k; }
      else if (v < drift * .6f) { float k = v > .001f ? 1 + dt : 1; p->vx *= k; p->vy *= k; if (v <= .001f) p->vx = drift * .5f; }
    }
    float v = sqrtf(p->vx * p->vx + p->vy * p->vy);
    if (v > fastest) { p->vx *= fastest / v; p->vy *= fastest / v; }
    p->x += p->vx * dt; p->y += p->vy * dt;
    // The window's edges: they bounce off, losing a little.
    float edge = 3 * p->size;
    if (p->x < edge) { p->x = edge; p->vx = fabsf(p->vx) * .85f; }
    if (p->x > width - edge) { p->x = width - edge; p->vx = -fabsf(p->vx) * .85f; }
    if (p->y < edge) { p->y = edge; p->vy = fabsf(p->vy) * .85f; }
    if (p->y > height - edge) { p->y = height - edge; p->vy = -fabsf(p->vy) * .85f; }
  }
  return sim;
}
// Network (user, 2026-11-03, from a reference video): the world map in the background's own colour, a little
// darker; glows in the accent at the edges; and points of light drifting slowly, joined by thin lines to the
// ones near them, and to the cursor when it comes close. Size: how far the lines reach. Speed: how fast they drift.
static inline void background_network_paint(ImDrawList* draw, ImVec2 min, ImVec2 max, const background_fx* fx, double t) {
  float width = max.x - min.x, height = max.y - min.y, side = fmaxf(width, height), tau = (float)fmod(t, 100000.0);
  ImU32 rgb = (ImU32)(fx->color[0] * 255 + .5f) | (ImU32)(fx->color[1] * 255 + .5f) << 8 | (ImU32)(fx->color[2] * 255 + .5f) << 16;
  float strength = fminf(1, fx->strength * 1.6f);
  ImVec2 lo, hi; ImDrawList_GetClipRectMin(&lo, draw); ImDrawList_GetClipRectMax(&hi, draw);
  lo.x = fmaxf(lo.x, min.x); lo.y = fmaxf(lo.y, min.y); hi.x = fminf(hi.x, max.x); hi.y = fminf(hi.y, max.y);
  if (hi.x <= lo.x || hi.y <= lo.y) return;
  ImDrawList_PushClipRect(draw, lo, hi, true);
  // The glows: a large one on the right, smaller ones in the left corners, breathing slowly.
  background_radial(draw, (ImVec2){max.x, min.y + height * .42f}, side * .48f, rgb, .16f * strength * (1 + .15f * sinf(tau * .3f)));
  background_radial(draw, (ImVec2){min.x, min.y}, side * .3f, rgb, .1f * strength);
  background_radial(draw, (ImVec2){min.x, max.y}, side * .3f, rgb, .1f * strength * (1 + .15f * sinf(tau * .23f + 2)));
  // The map, covering the background (cut at its edges), centred a little north as the inhabited world is.
  float map_w = 360, map_h = WORLD_NORTH - WORLD_SOUTH, scale = fmaxf(width / map_w, height / map_h) * 1.04f;
  float ox = min.x + (width - map_w * scale) * .5f, oy = min.y + (height - map_h * scale) * .5f;
  ImU32 land = 0x000000 | (ImU32)(70 * strength) << 24, coast = rgb | (ImU32)(40 * strength) << 24;
  for (int p = 0; p < WORLD_SHAPES; p++) {
    ImVec2 points[128];
    int count = world_shapes[p].count < 128 ? world_shapes[p].count : 128;
    for (int k = 0; k < count; k++) points[k] = (ImVec2){ox + (world_shapes[p].points[k * 2] + 180) * scale, oy + (WORLD_NORTH - world_shapes[p].points[k * 2 + 1]) * scale};
    // The filling wants its outline clockwise on the screen (see the region picker).
    float turn = 0;
    for (int k = 0; k < count; k++) { ImVec2 a = points[k], b = points[(k + 1) % count]; turn += a.x * b.y - b.x * a.y; }
    if (turn < 0) for (int k = 0; k < count / 2; k++) { ImVec2 swap = points[k]; points[k] = points[count - 1 - k]; points[count - 1 - k] = swap; }
    ImDrawList_AddConcavePolyFilled(draw, points, count, land);
    ImDrawList_AddPolyline(draw, points, count, coast, ImDrawFlags_Closed, 1);
  }
  // The points (background_network_step): their lines to the ones near them, fainter the further apart, and to
  // the cursor the strings of the ones it holds; then the points, growing from small after they appear.
  network_sim* sim = background_network_step(fx, draw, min, width, height, side);
  float reach = background_network_reach(fx->size, side);
  for (int i = 0; i < sim->count; i++)
    for (int j = i + 1; j < sim->count; j++) {
      network_dot *p = &sim->dots[i], *q = &sim->dots[j];
      float dx = q->x - p->x, dy = q->y - p->y;
      if (fabsf(dx) > reach || fabsf(dy) > reach) continue;
      float d = sqrtf(dx * dx + dy * dy);
      if (d < reach) ImDrawList_AddLine(draw, (ImVec2){min.x + p->x, min.y + p->y}, (ImVec2){min.x + q->x, min.y + q->y}, rgb | (ImU32)(150 * strength * (1 - d / reach) * fminf(p->alpha, q->alpha)) << 24, 1);
    }
  if (sim->mouse_in)
    for (int i = 0; i < sim->count; i++)
      if (sim->dots[i].held) ImDrawList_AddLine(draw, (ImVec2){min.x + sim->mouse.x, min.y + sim->mouse.y}, (ImVec2){min.x + sim->dots[i].x, min.y + sim->dots[i].y}, rgb | (ImU32)(190 * strength * sim->dots[i].alpha) << 24, 1);
  for (int i = 0; i < sim->count; i++) {
    network_dot* p = &sim->dots[i];
    float grown = .3f + .7f * background_fx_ease(p->grow), twinkle = .65f + .35f * sinf(tau * (1 + i % 3) + i), r = p->size * grown;
    ImVec2 c = {min.x + p->x, min.y + p->y};
    ImDrawList_AddCircleFilled(draw, c, 3.4f * r, rgb | (ImU32)(60 * strength * twinkle * p->alpha) << 24, 12);
    ImDrawList_AddCircleFilled(draw, c, 1.5f * r, rgb | (ImU32)(255 * fminf(1, strength * 1.3f) * twinkle * p->alpha) << 24, 8);
  }
  ImDrawList_PopClipRect(draw);
}
// Paints the effect over min..max: a grid of vertices, each with the accent at its opacity there, blended between.
static inline void background_fx_paint(ImDrawList* draw, ImVec2 min, ImVec2 max, const background_fx* fx, const background_blob* blob, const background_galaxy* galaxy, const background_smoke* smoke, double t) {
  if (!fx || fx->style == BACKGROUND_FX_SINGLE || fx->strength <= 0) return;
  t = background_fx_clock(fx, t);
  float width = max.x - min.x, height = max.y - min.y;
  if (width < 1 || height < 1) return;
  float side = fmaxf(width, height);
  if (fx->style == BACKGROUND_FX_ANIMATED && fx->animation == BACKGROUND_FX_NETWORK) { background_network_paint(draw, min, max, fx, t); return; }
  if(fx->style==BACKGROUND_FX_ANIMATED&&fx->animation==BACKGROUND_FX_GRID){
    ImVec2 center={min.x+width*fx->x,min.y+height*fx->y};float clock=(float)t;
    if(fx->angle>=.5f){center=background_grid_cursor(fx->speed,center);}
    else {center.x=min.x+width*(.5f+.35f*sinf(clock*.11f)+.08f*sinf(clock*.197f));center.y=min.y+height*(.5f+.34f*cosf(clock*.092f)+.09f*sinf(clock*.176f));}
    float radius=fmaxf(24,side*fx->size*.55f),spacing=fmaxf(14,sqrtf(width*height/4000));ImVec2 lo,hi;ImDrawList_GetClipRectMin(&lo,draw);ImDrawList_GetClipRectMax(&hi,draw);
    lo.x=fmaxf(lo.x,min.x);lo.y=fmaxf(lo.y,min.y);hi.x=fminf(hi.x,max.x);hi.y=fminf(hi.y,max.y);ImDrawList_PushClipRect(draw,lo,hi,true);
    for(float y=min.y+7+fmaxf(0,ceilf((lo.y-min.y-7)/spacing))*spacing;y<hi.y;y+=spacing)for(float x=min.x+7+fmaxf(0,ceilf((lo.x-min.x-7)/spacing))*spacing;x<hi.x;x+=spacing){float distance=hypotf(x-center.x,y-center.y)/radius;float fall=background_fx_falloff(distance);if(fall<=0)continue;ImVec4 dot={fx->color[0],fx->color[1],fx->color[2],fminf(1,fx->strength*4)*fall};ImDrawList_AddCircleFilled(draw,(ImVec2){x,y},1.25f,igColorConvertFloat4ToU32(dot),8);}
    ImDrawList_PopClipRect(draw);return;
  }
  bool blobby = blob && fx->style == BACKGROUND_FX_ANIMATED && fx->animation == BACKGROUND_FX_BLOB;
  bool starry = galaxy && fx->style == BACKGROUND_FX_ANIMATED && fx->animation == BACKGROUND_FX_GALAXY;
  // A blob's curved edge and a galaxy's clouds ask for a finer grid in a small preview.
  float cell = blobby ? 8 : starry ? (width < 300 ? 8 : 14) : 18;
  int columns = (int)fminf(starry ? 64 : 96, fmaxf(8, width / cell)), rows = (int)fminf(starry ? 44 : 64, fmaxf(6, height / cell));
  float tau = (float)fmod(t, 100000.0);
  background_smoke_field* field = starry && smoke && smoke->enabled ? background_smoke_step(smoke, min, width, height, side, tau) : NULL;
  background_blob_pose pose = {0};
  if (blobby) pose = background_blob_place(fx, blob, min, width, height, side);
  ImU32 rgb = (ImU32)(fx->color[0] * 255 + .5f) | (ImU32)(fx->color[1] * 255 + .5f) << 8 | (ImU32)(fx->color[2] * 255 + .5f) << 16;
  ImVec2 uv; igGetFontTexUvWhitePixel(&uv);
  ImDrawList_PrimReserve(draw, columns * rows * 6, (columns + 1) * (rows + 1));
  unsigned first = draw->_VtxCurrentIdx;
  for (int y = 0; y <= rows; y++) for (int x = 0; x <= columns; x++) {
    float fx_x = x / (float)columns * width, fx_y = y / (float)rows * height;
    if (starry) {
      float thick, mix, stirred[3] = {0, 0, 0};
      if (field && field->active) background_smoke_at(field, fx_x / side, fx_y / side, stirred);
      // Clouds shoved out to here came from nearer the cursor: looked up back along the way they went.
      background_galaxy_cloud(galaxy, fx_x / side - stirred[0], fx_y / side - stirred[1], tau, &thick, &mix);
      thick *= 1 - fminf(1, stirred[2]);
      ImDrawList_PrimWriteVtx(draw, (ImVec2){min.x + fx_x, min.y + fx_y}, uv, background_galaxy_rgba(fx->color[0] + (galaxy->color2[0] - fx->color[0]) * mix, fx->color[1] + (galaxy->color2[1] - fx->color[1]) * mix, fx->color[2] + (galaxy->color2[2] - fx->color[2]) * mix, thick * fx->strength));
      continue;
    }
    float alpha = blobby ? background_blob_alpha(fx, blob, pose, fx_x / side, fx_y / side, t) : background_fx_alpha(fx, fx_x / side, fx_y / side, width / side, height / side, t);
    alpha = alpha < 0 ? 0 : alpha > 1 ? 1 : alpha;
    ImDrawList_PrimWriteVtx(draw, (ImVec2){min.x + fx_x, min.y + fx_y}, uv, rgb | (ImU32)(alpha * 255 + .5f) << 24);
  }
  for (int y = 0; y < rows; y++) for (int x = 0; x < columns; x++) {
    unsigned at = first + y * (columns + 1) + x, below = at + columns + 1;
    ImDrawList_PrimWriteIdx(draw, (ImDrawIdx)at); ImDrawList_PrimWriteIdx(draw, (ImDrawIdx)(at + 1)); ImDrawList_PrimWriteIdx(draw, (ImDrawIdx)(below + 1));
    ImDrawList_PrimWriteIdx(draw, (ImDrawIdx)at); ImDrawList_PrimWriteIdx(draw, (ImDrawIdx)(below + 1)); ImDrawList_PrimWriteIdx(draw, (ImDrawIdx)below);
  }
  if (starry) background_galaxy_paint_stars(draw, uv, min, width, height, fmaxf(.35f, fx->strength), galaxy, tau);
}

// The background under the effect in the editor's placement pad (the editor fills it with base when there is none).
typedef void (*background_fx_base_painter)(ImDrawList* draw, ImVec2 min, ImVec2 max, void* context);
static inline void background_fx_row(const char* label, float column) {
  igAlignTextToFramePadding(); igTextUnformatted(label, NULL); igSameLine(column, -1); igSetNextItemWidth(-1);
}
// What of the editor to show: all of it, or a part, for a window that lays them out itself.
enum { BACKGROUND_FX_PART_MAIN = 1, BACKGROUND_FX_PART_PAD = 2, BACKGROUND_FX_PART_SHAPE = 4, BACKGROUND_FX_PART_ALL = 7 };
// One setting of the Blob, as a percentage, with what it does in its tooltip.
static inline void background_blob_percent(const char* label, const char* hint, const char* id, float* value, float low, float high, float column) {
  background_fx_row(LocalizeText(label), column);
  int percent = (int)roundf(*value * 100);
  if (igSliderInt(id, &percent, (int)roundf(low * 100), (int)roundf(high * 100), "%d%%", ImGuiSliderFlags_AlwaysClamp)) *value = percent / 100.0f;
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText(hint));
}
// The pad of the editor, as high as most_height at the most. Single color shows the background alone, with nothing to place.
static inline void background_fx_pad(background_fx* fx, background_blob* blob, background_galaxy* galaxy, background_smoke* smoke, float aspect, float most_height, ImVec4 base, background_fx_base_painter paint_base, void* context) {
    bool animated = fx->style == BACKGROUND_FX_ANIMATED, starry = animated && galaxy && fx->animation == BACKGROUND_FX_GALAXY, blobby = animated && blob && fx->animation == BACKGROUND_FX_BLOB, wave = animated && fx->animation == BACKGROUND_FX_WAVE;
    bool fade = fx->style == BACKGROUND_FX_SINGLE || (animated && fx->animation == BACKGROUND_FX_FADE) || starry;
    // The pad: the background with the effect as it will look. A click or a drag places the effect there; for the
    // wave, it points the way it travels (from the middle towards the cursor). The colour fade has no place.
    ImVec2 room; igGetContentRegionAvail(&room);
    float pad_height = fminf(most_height, fmaxf(90, room.x / fmaxf(aspect, .2f))), pad_width = fminf(room.x, pad_height * fmaxf(aspect, .2f));
    ImVec2 at; igGetCursorScreenPos(&at); at.x += (room.x - pad_width) * .5f; igSetCursorScreenPos(at);
    igInvisibleButton("##fx_pad", (ImVec2){pad_width, pad_height}, 0);
    ImVec2 end = {at.x + pad_width, at.y + pad_height}, mouse = igGetIO_Nil()->MousePos;
    bool following = blobby && blob->follow;
    if (!fade && !following && igIsItemActive()) {
      if (wave) { float dx = mouse.x - (at.x + end.x) * .5f, dy = mouse.y - (at.y + end.y) * .5f; if (dx * dx + dy * dy > 16) fx->angle = roundf(atan2f(dy, dx) * 360 / 6.2831853f); }
      else { fx->x = fminf(1, fmaxf(0, (mouse.x - at.x) / pad_width)); fx->y = fminf(1, fmaxf(0, (mouse.y - at.y) / pad_height)); }
    }
    if (!fade && !following && igIsItemHovered(0)) igSetMouseCursor(ImGuiMouseCursor_Hand);
    ImDrawList* draw = igGetWindowDrawList();
    ImDrawList_PushClipRect(draw, at, end, true);
    if (paint_base) paint_base(draw, at, end, context); else ImDrawList_AddRectFilled(draw, at, end, igColorConvertFloat4ToU32(base), 0, 0);
    background_fx_paint(draw, at, end, fx, blob, galaxy, smoke, igGetTime());
    if (wave) {
      ImVec2 middle = {(at.x + end.x) * .5f, (at.y + end.y) * .5f};
      float a = fx->angle * 6.2831853f / 360, reach = fminf(pad_width, pad_height) * .3f, ux = cosf(a), uy = sinf(a);
      ImVec2 tip = {middle.x + ux * reach, middle.y + uy * reach};
      ImDrawList_AddLine(draw, middle, tip, 0xe6ffffff, 2.5f);
      ImDrawList_AddTriangleFilled(draw, (ImVec2){tip.x + ux * 9, tip.y + uy * 9}, (ImVec2){tip.x - uy * 6, tip.y + ux * 6}, (ImVec2){tip.x + uy * 6, tip.y - ux * 6}, 0xe6ffffff);
    } else if (!fade && !(blobby && blob->follow)) {
      ImVec2 place = {at.x + fx->x * pad_width, at.y + fx->y * pad_height};
      ImDrawList_AddCircle(draw, place, 7, 0xe6ffffff, 20, 2);
      ImDrawList_AddCircle(draw, place, 9, 0x80000000, 20, 1);
    }
    ImDrawList_PopClipRect(draw);
    ImDrawList_AddRect(draw, at, end, igGetColorU32_Col(ImGuiCol_Border, 1), 6, 0, 1);
    igPushTextWrapPos(0);
    if (fx->style != BACKGROUND_FX_SINGLE) igTextDisabled("%s", LocalizeText(following ? "TEXT_BG_FX_BLOB_FOLLOW_ACTIVE" : starry ? "TEXT_BG_FX_GALAXY_HINT" : fade ? "TEXT_BG_FX_FADE_HINT" : wave ? "TEXT_BG_FX_DIRECTION_HINT" : "TEXT_BG_FX_PLACE_HINT"));
    igPopTextWrapPos();
}
// The Galaxy's own settings: what its clouds are, and its stars.
static inline void background_galaxy_cloud_controls(background_galaxy* g, float column) {
  background_fx_row(LocalizeText("TEXT_BG_FX_GALAXY_COLOR2"), column);
  igColorEdit3("##galaxy_color2", g->color2, 0);
  background_blob_percent("TEXT_BG_FX_GALAXY_NEBULA", "TEXT_BG_FX_GALAXY_NEBULA_HINT", "##galaxy_nebula", &g->nebula, 0, 1, column);
  background_blob_percent("TEXT_BG_FX_GALAXY_DETAIL", "TEXT_BG_FX_GALAXY_DETAIL_HINT", "##galaxy_detail", &g->detail, .5f, 4, column);
  background_blob_percent("TEXT_BG_FX_GALAXY_DRIFT", "TEXT_BG_FX_GALAXY_DRIFT_HINT", "##galaxy_drift", &g->drift, 0, 1, column);
}
static inline void background_galaxy_star_controls(background_galaxy* g, float column) {
  background_blob_percent("TEXT_BG_FX_GALAXY_STARS", "TEXT_BG_FX_GALAXY_STARS_HINT", "##galaxy_stars", &g->stars, 0, 1, column);
  background_blob_percent("TEXT_BG_FX_GALAXY_TWINKLE", "TEXT_BG_FX_GALAXY_TWINKLE_HINT", "##galaxy_twinkle", &g->twinkle, 0, 1, column);
  background_blob_percent("TEXT_BG_FX_GALAXY_FLARES", "TEXT_BG_FX_GALAXY_FLARES_HINT", "##galaxy_flares", &g->flares, 0, 1, column);
  background_blob_percent("TEXT_BG_FX_GALAXY_FLARE_SIZE", "TEXT_BG_FX_GALAXY_FLARE_SIZE_HINT", "##galaxy_flare_size", &g->flare_size, .2f, 3, column);
}
// The Galaxy as the game's background, in its background's popup. Its bubbles lead from the settings row (settings.c).
static inline void background_game_galaxy_editor(background_game_galaxy* g) {
  const char* labels[] = {"TEXT_BG_GAME_GALAXY_QUALITY", "TEXT_BG_FX_COLOR", "TEXT_BG_FX_STRENGTH", "TEXT_BG_FX_SPEED", "TEXT_BG_FX_GALAXY_COLOR2", "TEXT_BG_FX_GALAXY_NEBULA", "TEXT_BG_FX_GALAXY_DETAIL", "TEXT_BG_FX_GALAXY_DRIFT", "TEXT_BG_FX_GALAXY_STARS", "TEXT_BG_FX_GALAXY_TWINKLE", "TEXT_BG_FX_GALAXY_FLARES", "TEXT_BG_FX_GALAXY_FLARE_SIZE", "TEXT_BG_FX_SMOKE_REACH", "TEXT_BG_FX_SMOKE_PUSH", "TEXT_BG_FX_SMOKE_CLEAR", "TEXT_BG_FX_SMOKE_SETTLE", "TEXT_BG_FX_SMOKE_SWIRL"};
  float column = 0;
  for (size_t i = 0; i < sizeof(labels) / sizeof(labels[0]); i++) { ImVec2 size; igCalcTextSize(&size, LocalizeText(labels[i]), NULL, false, -1); column = fmaxf(column, size.x); }
  column += igGetStyle()->ItemSpacing.x * 2;
  bool on = g->enabled != 0, quality_fresh = !ui_settings_seen("BACKGROUND_GAME_GALAXY_QUALITY"), interactive_fresh = quality_fresh || !ui_settings_seen("BACKGROUND_GAME_GALAXY_INTERACTIVE"), procedural_fresh = interactive_fresh || !ui_settings_seen("BACKGROUND_GAME_GALAXY_PROCEDURAL"), fresh = procedural_fresh || !ui_settings_seen("BACKGROUND_GAME_GALAXY");
  if (igCheckbox(LocalizeText("TEXT_BG_GAME_GALAXY"), &on)) { g->enabled = on; ui_settings_mark_seen("BACKGROUND_GAME_GALAXY"); }
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_BG_GAME_GALAXY_HINT"));
  if (fresh) { ImVec2 end; igGetItemRectMax(&end); ui_settings_new_bubble_for(end.x + 8, end.y - igGetFrameHeight(), igGetFrameHeight(), "BACKGROUND_GAME_GALAXY"); }
  if (!on) return;
  bool procedural = !g->screen_fixed;
  if (igCheckbox(LocalizeText("TEXT_BG_GAME_GALAXY_PROCEDURAL"), &procedural)) { g->screen_fixed = !procedural; ui_settings_mark_seen("BACKGROUND_GAME_GALAXY_PROCEDURAL"); }
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_BG_GAME_GALAXY_PROCEDURAL_HINT"));
  if (procedural_fresh) { ImVec2 end; igGetItemRectMax(&end); ui_settings_new_bubble_for(end.x + 8, end.y - igGetFrameHeight(), igGetFrameHeight(), "BACKGROUND_GAME_GALAXY_PROCEDURAL"); }
  if (procedural) {
    bool interactive = g->snake.enabled != 0;
    if (igCheckbox(LocalizeText("TEXT_BG_GAME_GALAXY_INTERACTIVE"), &interactive)) { g->snake.enabled = interactive; ui_settings_mark_seen("BACKGROUND_GAME_GALAXY_INTERACTIVE"); }
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_BG_GAME_GALAXY_INTERACTIVE_HINT"));
    if (interactive_fresh) { ImVec2 end; igGetItemRectMax(&end); ui_settings_new_bubble_for(end.x + 8, end.y - igGetFrameHeight(), igGetFrameHeight(), "BACKGROUND_GAME_GALAXY_INTERACTIVE"); }
    if (interactive) {
      background_fx_row(LocalizeText("TEXT_BG_GAME_GALAXY_QUALITY"), column);
      if(quality_fresh)igSetNextItemWidth(fmaxf(48,igCalcItemWidth()-ui_settings_new_bubble_width()-8));
      if(igSliderInt("##galaxy_collision_quality",&g->quality,1,5,"%d / 5",ImGuiSliderFlags_AlwaysClamp))ui_settings_mark_seen("BACKGROUND_GAME_GALAXY_QUALITY");
      if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_BG_GAME_GALAXY_QUALITY_HINT"));
      if(quality_fresh){ImVec2 end;igGetItemRectMax(&end);ui_settings_new_bubble_for(end.x+8,end.y-igGetFrameHeight(),igGetFrameHeight(),"BACKGROUND_GAME_GALAXY_QUALITY");}
      background_blob_percent("TEXT_BG_FX_SMOKE_REACH", "TEXT_BG_GAME_GALAXY_REACH_HINT", "##snake_reach", &g->snake.reach, .05f, .6f, column);
      background_blob_percent("TEXT_BG_FX_SMOKE_PUSH", "TEXT_BG_FX_SMOKE_PUSH_HINT", "##snake_push", &g->snake.push, 0, 1, column);
      background_blob_percent("TEXT_BG_FX_SMOKE_CLEAR", "TEXT_BG_GAME_GALAXY_CLEAR_HINT", "##snake_clear", &g->snake.clear, 0, 1, column);
      background_fx_row(LocalizeText("TEXT_BG_FX_SMOKE_SETTLE"), column);
      igSliderFloat("##snake_settle", &g->snake.settle, .2f, 8, "%.1f s", ImGuiSliderFlags_AlwaysClamp);
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_BG_FX_SMOKE_SETTLE_HINT"));
      background_blob_percent("TEXT_BG_FX_SMOKE_SWIRL", "TEXT_BG_FX_SMOKE_SWIRL_HINT", "##snake_swirl", &g->snake.swirl, 0, 1, column);
    }
  }
  background_fx_row(LocalizeText("TEXT_BG_FX_COLOR"), column);
  igColorEdit3("##game_galaxy_color", g->color, 0);
  background_blob_percent("TEXT_BG_FX_STRENGTH", "TEXT_BG_GAME_GALAXY_STRENGTH_HINT", "##game_galaxy_strength", &g->strength, 0, 1, column);
  background_fx_row(LocalizeText("TEXT_BG_FX_SPEED"), column);
  igSliderFloat("##game_galaxy_speed", &g->speed, BACKGROUND_FX_SPEED_MIN, BACKGROUND_FX_SPEED_MAX, "%.1fx", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
  background_galaxy_cloud_controls(&g->galaxy, column);
  bool stars = g->stars != 0, stars_fresh = !ui_settings_seen("BACKGROUND_GAME_GALAXY_STARS");
  if (igCheckbox(LocalizeText("TEXT_BG_GAME_GALAXY_STARS"), &stars)) { g->stars = stars; ui_settings_mark_seen("BACKGROUND_GAME_GALAXY_STARS"); }
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_BG_GAME_GALAXY_STARS_HINT"));
  if (stars_fresh) { ImVec2 end; igGetItemRectMax(&end); ui_settings_new_bubble_for(end.x + 8, end.y - igGetFrameHeight(), igGetFrameHeight(), "BACKGROUND_GAME_GALAXY_STARS"); }
  if (stars) background_galaxy_star_controls(&g->galaxy, column);
}
// The editor: Single color, Color accent or Color animation, the animation, the accent colour, where it is (dragged
// on a pad shaped like the background, aspect its width over its height), how strong, large and fast it is.
// seen_key: its red "New" bubble, shown by the style's row until something in the editor is clicked (see settings.c).
static inline void background_fx_editor(background_fx* fx, background_blob* blob, background_galaxy* galaxy, background_smoke* smoke, float aspect, ImVec4 base, background_fx_base_painter paint_base, void* context, const char* seen_key, int parts) {
  igPushID_Ptr(fx);
  const char* styles[BACKGROUND_FX_STYLES] = {"TEXT_BG_FX_SINGLE", "TEXT_BG_FX_ACCENT", "TEXT_BG_FX_ANIMATED"};
  const char* style_hints[BACKGROUND_FX_STYLES] = {"TEXT_BG_FX_SINGLE_HINT", "TEXT_BG_FX_ACCENT_HINT", "TEXT_BG_FX_ANIMATED_HINT"};
  const char* animations[BACKGROUND_FX_ANIMATIONS] = {"TEXT_BG_FX_GLOW", "TEXT_BG_FX_WAVE", "TEXT_BG_FX_RIPPLE", "TEXT_BG_FX_FADE", "TEXT_BG_FX_BLOB", "TEXT_BG_FX_GALAXY", "TEXT_BG_FX_GRID", "TEXT_BG_FX_NETWORK"};
  const char* labels[] = {"TEXT_BG_FX_ANIMATION", "TEXT_BG_FX_COLOR", "TEXT_BG_FX_STRENGTH", "TEXT_BG_FX_SIZE", "TEXT_BG_FX_SPEED", "TEXT_BG_FX_BLOB_STRETCH", "TEXT_BG_FX_BLOB_SOFTNESS", "TEXT_BG_FX_BLOB_DEFORM", "TEXT_BG_FX_BLOB_LUMPS", "TEXT_BG_FX_BLOB_DRIFT", "TEXT_BG_FX_BLOB_FOLLOW_SPEED", "TEXT_BG_FX_BLOB_BOUNCE", "TEXT_BG_FX_BLOB_MOTION", "TEXT_BG_FX_GALAXY_COLOR2", "TEXT_BG_FX_GALAXY_NEBULA", "TEXT_BG_FX_GALAXY_DETAIL", "TEXT_BG_FX_GALAXY_STARS", "TEXT_BG_FX_GALAXY_TWINKLE", "TEXT_BG_FX_GALAXY_FLARES", "TEXT_BG_FX_GALAXY_FLARE_SIZE", "TEXT_BG_FX_GALAXY_DRIFT", "TEXT_BG_FX_SMOKE_REACH", "TEXT_BG_FX_SMOKE_PUSH", "TEXT_BG_FX_SMOKE_CLEAR", "TEXT_BG_FX_SMOKE_SETTLE", "TEXT_BG_FX_SMOKE_SWIRL", "TEXT_BG_NETWORK_REACH", "TEXT_BG_NETWORK_COUNT"};
  float column = 0;
  for (size_t i = 0; i < sizeof(labels) / sizeof(labels[0]); i++) { ImVec2 size; igCalcTextSize(&size, LocalizeText(labels[i]), NULL, false, -1); column = fmaxf(column, size.x); }
  column += igGetStyle()->ItemSpacing.x * 2;
  bool fresh = seen_key && !ui_settings_seen(seen_key);
  // The Blob has a key of its own, so its bubble is back for those who had clicked this editor's away. It stays
  // until the Blob has been chosen, or something in its section is clicked.
  char blob_key[64] = "";
  if (seen_key) snprintf(blob_key, sizeof(blob_key), "%s_BLOB", seen_key);
  bool blob_fresh = blob && seen_key && !ui_settings_seen(blob_key);
  char galaxy_key[64] = "";
  if (seen_key) snprintf(galaxy_key, sizeof(galaxy_key), "%s_GALAXY", seen_key);
  char smoke_key[64] = "";
  if (seen_key) snprintf(smoke_key, sizeof(smoke_key), "%s_SMOKE", seen_key);
  bool smoke_fresh = smoke && seen_key && !ui_settings_seen(smoke_key);
  char grid_key[64]="",grid_mode_key[64]="",grid_color_key[64]="",grid_area_key[64]="",grid_cursor_key[64]="",grid_random_key[64]="";
  if(seen_key){snprintf(grid_key,sizeof(grid_key),"%s_GRID",seen_key);snprintf(grid_mode_key,sizeof(grid_mode_key),"%s_GRID_MODE",seen_key);snprintf(grid_color_key,sizeof(grid_color_key),"%s_GRID_COLOR",seen_key);snprintf(grid_area_key,sizeof(grid_area_key),"%s_GRID_AREA",seen_key);snprintf(grid_cursor_key,sizeof(grid_cursor_key),"%s_GRID_MODE_CURSOR",seen_key);snprintf(grid_random_key,sizeof(grid_random_key),"%s_GRID_MODE_RANDOM",seen_key);}
  bool grid_fresh=seen_key&&(!ui_settings_seen(grid_key)||!ui_settings_seen(grid_mode_key)||!ui_settings_seen(grid_color_key)||!ui_settings_seen(grid_area_key)||!ui_settings_seen(grid_cursor_key)||!ui_settings_seen(grid_random_key));
  bool galaxy_fresh = galaxy && seen_key && (!ui_settings_seen(galaxy_key) || smoke_fresh);
  // Network (Social Theme and main menu background): its bubble, its link distance's (the Size slider, which it
  // reads as how far the lines reach) and its dot count's.
  bool network_offered = seen_key != NULL;
  char network_key[64] = "", network_reach_key[64] = "", network_count_key[64] = "";
  if (seen_key) { snprintf(network_key, sizeof(network_key), "%s_NETWORK", seen_key); snprintf(network_reach_key, sizeof(network_reach_key), "%s_NETWORK_REACH", seen_key); snprintf(network_count_key, sizeof(network_count_key), "%s_NETWORK_COUNT", seen_key); }
  bool network_fresh = network_offered && (!ui_settings_seen(network_key) || !ui_settings_seen(network_reach_key) || !ui_settings_seen(network_count_key));
  igBeginGroup();
  if (parts & BACKGROUND_FX_PART_MAIN) {
  igTextUnformatted(LocalizeText("TEXT_BG_FX_SECTION"), NULL);
  if (fresh) { ImVec2 end; igGetItemRectMax(&end); ui_settings_new_bubble_for(end.x + 8, end.y - igGetTextLineHeight(), igGetTextLineHeight(), seen_key); }
  // The styles side by side, the chosen one lit.
  ImVec2 room; igGetContentRegionAvail(&room);
  float each = (room.x - igGetStyle()->ItemSpacing.x * (BACKGROUND_FX_STYLES - 1)) / BACKGROUND_FX_STYLES;
  for (int i = 0; i < BACKGROUND_FX_STYLES; i++) {
    if (i) igSameLine(0, -1);
    bool chosen = fx->style == i;
    if (chosen) igPushStyleColor_Vec4(ImGuiCol_Button, igGetStyle()->Colors[ImGuiCol_ButtonHovered]);
    char label[96]; snprintf(label, sizeof(label), "%s##fx_style%d", LocalizeText(styles[i]), i);
    if (igButton(label, (ImVec2){each, 0})) {
      fx->style = i;
      if (i == BACKGROUND_FX_ACCENT) fx->size = fmaxf(fx->size, BACKGROUND_FX_SIZE_MIN);
    }
    if (chosen) igPopStyleColor(1);
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText(style_hints[i]));
    // The way to the Blob starts here: on the button's top edge, clear of its centred label in a narrow window.
    if ((blob_fresh || galaxy_fresh || grid_fresh || network_fresh) && i == BACKGROUND_FX_ANIMATED) {
      ImVec2 low, high; igGetItemRectMin(&low); igGetItemRectMax(&high); float tall = igGetTextLineHeight();
      ui_settings_new_bubble(high.x - ui_settings_new_bubble_width() - 4, low.y - tall * .5f, tall);
      if (ui_settings_new_bubble_clicked()) { if (blob_fresh) ui_settings_clear_bubble(blob_key); if (galaxy_fresh) ui_settings_clear_bubble(galaxy_key); if(grid_fresh)ui_settings_clear_bubble(grid_key); if (network_fresh) ui_settings_clear_bubble(network_key); }
    }
  }
  }
  if (fx->style != BACKGROUND_FX_SINGLE) {
    bool animated = fx->style == BACKGROUND_FX_ANIMATED, fade = animated && fx->animation == BACKGROUND_FX_FADE, wave = animated && fx->animation == BACKGROUND_FX_WAVE, blobby = animated && blob && fx->animation == BACKGROUND_FX_BLOB, starry = animated && galaxy && fx->animation == BACKGROUND_FX_GALAXY;
    // A galaxy, like the colour fade, covers the whole background.
    fade = fade || starry;
    if ((parts & BACKGROUND_FX_PART_MAIN) && animated) {
      igAlignTextToFramePadding(); igTextUnformatted(LocalizeText("TEXT_BG_FX_ANIMATION"), NULL);
      if (blob_fresh || galaxy_fresh || grid_fresh || network_fresh) {
        ImVec2 label_end, label_start; igGetItemRectMax(&label_end); igGetItemRectMin(&label_start); float badge = ui_settings_new_bubble_width();
        ui_settings_new_bubble(label_start.x + column - badge - 2 > label_end.x ? label_start.x + column - badge - 2 : label_end.x + 2, label_start.y, label_end.y - label_start.y);
        if (ui_settings_new_bubble_clicked()) { if (blob_fresh) ui_settings_clear_bubble(blob_key); if (galaxy_fresh) ui_settings_clear_bubble(galaxy_key); if(grid_fresh)ui_settings_clear_bubble(grid_key); if (network_fresh) ui_settings_clear_bubble(network_key); }
      }
      igSameLine(column, -1); igSetNextItemWidth(-1);
      if (igBeginCombo("##fx_animation", LocalizeText(animations[fx->animation]), 0)) {
        // Offered only where its settings are kept.
        for (int i = 0; i < BACKGROUND_FX_ANIMATIONS; i++) {
          if ((i == BACKGROUND_FX_BLOB && !blob) || (i == BACKGROUND_FX_GALAXY && !galaxy) || (i == BACKGROUND_FX_NETWORK && !network_offered)) continue;
          if (igSelectable_Bool(LocalizeText(animations[i]), fx->animation == i, 0, (ImVec2){0, 0})) {
            // Network's shipped settings (user, 2026-11-05), the website theme's too: strength 50%, link reach 1% (2026-11-29; was 33%),
            // 100 points, speed 1.0x. Taken when Network is picked from another animation.
            if (i == BACKGROUND_FX_NETWORK && fx->animation != i) { fx->strength = .5f; fx->size = BACKGROUND_FX_NETWORK_REACH_MIN; fx->speed = 1; fx->angle = (float)(100 - NETWORK_FEWEST) / (NETWORK_MOST - NETWORK_FEWEST); }
            if (i != BACKGROUND_FX_NETWORK) fx->size = fmaxf(fx->size, BACKGROUND_FX_SIZE_MIN);
            fx->animation = i; if (i == BACKGROUND_FX_BLOB && blob_fresh) ui_settings_mark_seen(blob_key); if (i == BACKGROUND_FX_GALAXY && galaxy_fresh) ui_settings_mark_seen(galaxy_key); if(i==BACKGROUND_FX_GRID){if(fx->angle!=0&&fx->angle!=1)fx->angle=0;ui_settings_mark_seen(grid_key);} }
          if (i == BACKGROUND_FX_NETWORK && fx->animation == i) {
            // Picked: the dot count (kept where its angle would be) is 100 unless set; the way here is seen.
            if (!(fx->angle >= 0 && fx->angle <= 1)) fx->angle = .5f;
            if (!ui_settings_seen(network_key)) { ui_settings_mark_seen(network_key); if (!strcmp(seen_key, "BACKGROUND_FX_MENU")) ui_settings_mark_seen("BACKGROUND_EFFECTS_MENU_NETWORK"); }
          }
          if (i == BACKGROUND_FX_NETWORK && network_fresh) { ImVec2 low, high; igGetItemRectMin(&low); igGetItemRectMax(&high); ui_settings_new_bubble_for(high.x - ui_settings_new_bubble_width() - 4, low.y, high.y - low.y, network_key); }
          if(i==BACKGROUND_FX_GRID&&grid_fresh){ImVec2 low,high;igGetItemRectMin(&low);igGetItemRectMax(&high);ui_settings_new_bubble_for(high.x-ui_settings_new_bubble_width()-4,low.y,high.y-low.y,grid_key);}
          if (i == BACKGROUND_FX_BLOB && blob_fresh) { ImVec2 low, high; igGetItemRectMin(&low); igGetItemRectMax(&high); ui_settings_new_bubble_for(high.x - ui_settings_new_bubble_width() - 4, low.y, high.y - low.y, blob_key); }
          if (i == BACKGROUND_FX_GALAXY && galaxy_fresh) { ImVec2 low, high; igGetItemRectMin(&low); igGetItemRectMax(&high); ui_settings_new_bubble_for(high.x - ui_settings_new_bubble_width() - 4, low.y, high.y - low.y, galaxy_key); }
        }
        igEndCombo();
      }
    }
    if (parts & BACKGROUND_FX_PART_MAIN) { bool grid=animated&&fx->animation==BACKGROUND_FX_GRID;background_fx_row(LocalizeText(grid?"TEXT_BG_GRID_COLOR":"TEXT_BG_FX_COLOR"), column);if(grid&&!ui_settings_seen(grid_color_key)){ImVec2 at;igGetCursorScreenPos(&at);ui_settings_new_bubble_for(at.x-ui_settings_new_bubble_width()-8,at.y,igGetFrameHeight(),grid_color_key);}if(igColorEdit3("##fx_color", fx->color, 0)&&grid)ui_settings_mark_seen(grid_color_key); }
    if ((parts & BACKGROUND_FX_PART_PAD) && !(animated&&(fx->animation==BACKGROUND_FX_GRID||fx->animation==BACKGROUND_FX_NETWORK))) background_fx_pad(fx, blob, galaxy, smoke, aspect, 170, base, paint_base, context);
    if (parts & BACKGROUND_FX_PART_MAIN) {
    int percent = (int)roundf(fx->strength * 100);
    background_fx_row(LocalizeText("TEXT_BG_FX_STRENGTH"), column);
    if (igSliderInt("##fx_strength", &percent, 0, 100, "%d%%", ImGuiSliderFlags_AlwaysClamp)) fx->strength = percent / 100.0f;
    if (!fade) {
      percent = (int)roundf(fx->size * 100);
      bool network = animated && fx->animation == BACKGROUND_FX_NETWORK;
      background_fx_row(LocalizeText(animated&&fx->animation==BACKGROUND_FX_GRID?"TEXT_BG_GRID_AREA":network?"TEXT_BG_NETWORK_REACH":"TEXT_BG_FX_SIZE"), column);
      if (network && !ui_settings_seen(network_reach_key)) { ImVec2 at; igGetCursorScreenPos(&at); ui_settings_new_bubble_for(at.x - ui_settings_new_bubble_width() - 8, at.y, igGetFrameHeight(), network_reach_key); }
      if(animated&&fx->animation==BACKGROUND_FX_GRID&&!ui_settings_seen(grid_area_key)){ImVec2 at;igGetCursorScreenPos(&at);ui_settings_new_bubble_for(at.x-ui_settings_new_bubble_width()-8,at.y,igGetFrameHeight(),grid_area_key);}
      int min_percent = (int)((network ? BACKGROUND_FX_NETWORK_REACH_MIN : BACKGROUND_FX_SIZE_MIN) * 100);
      if (igSliderInt("##fx_size", &percent, min_percent, (int)(BACKGROUND_FX_SIZE_MAX * 100), "%d%%", ImGuiSliderFlags_AlwaysClamp)) {fx->size = percent / 100.0f;if(animated&&fx->animation==BACKGROUND_FX_GRID)ui_settings_mark_seen(grid_area_key);if(network)ui_settings_mark_seen(network_reach_key);}
    }
    if (animated && fx->animation == BACKGROUND_FX_NETWORK) {
      // How many points there are.
      int dots = background_network_count(fx);
      background_fx_row(LocalizeText("TEXT_BG_NETWORK_COUNT"), column);
      if (!ui_settings_seen(network_count_key)) { ImVec2 at; igGetCursorScreenPos(&at); ui_settings_new_bubble_for(at.x - ui_settings_new_bubble_width() - 8, at.y, igGetFrameHeight(), network_count_key); }
      if (igSliderInt("##network_count", &dots, NETWORK_FEWEST, NETWORK_MOST, "%d", ImGuiSliderFlags_AlwaysClamp)) { fx->angle = (float)(dots - NETWORK_FEWEST) / (NETWORK_MOST - NETWORK_FEWEST); ui_settings_mark_seen(network_count_key); }
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_BG_NETWORK_COUNT_HINT"));
    }
    if(animated&&fx->animation==BACKGROUND_FX_GRID){
      background_fx_row(LocalizeText("TEXT_BG_GRID_MOVEMENT"),column);const char* mode=LocalizeText(fx->angle>=.5f?"TEXT_BG_GRID_CURSOR":"TEXT_BG_GRID_RANDOM");
      if(!ui_settings_seen(grid_mode_key)||!ui_settings_seen(grid_cursor_key)||!ui_settings_seen(grid_random_key)){ImVec2 at;igGetCursorScreenPos(&at);ui_settings_new_bubble_for(at.x-ui_settings_new_bubble_width()-8,at.y,igGetFrameHeight(),grid_mode_key);}
      if(igBeginCombo("##grid_movement",mode,0)){for(int k=0;k<2;k++){const char* option_key=k?grid_cursor_key:grid_random_key;if(igSelectable_Bool(LocalizeText(k?"TEXT_BG_GRID_CURSOR":"TEXT_BG_GRID_RANDOM"),(fx->angle>=.5f)==(bool)k,0,(ImVec2){0,0})){fx->angle=k;ui_settings_mark_seen(grid_mode_key);ui_settings_mark_seen(option_key);}if(!ui_settings_seen(option_key)){ImVec2 low,high;igGetItemRectMin(&low);igGetItemRectMax(&high);ui_settings_new_bubble_for(high.x-ui_settings_new_bubble_width()-4,low.y,high.y-low.y,option_key);}}igEndCombo();}
    }
    if (animated) {
      background_fx_row(LocalizeText("TEXT_BG_FX_SPEED"), column);
      igSliderFloat("##fx_speed", &fx->speed, BACKGROUND_FX_SPEED_MIN, BACKGROUND_FX_SPEED_MAX, "%.1fx", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
      if ((blobby || starry) && igIsItemHovered(0)) igSetTooltip("%s", LocalizeText(starry ? "TEXT_BG_FX_GALAXY_SPEED_HINT" : "TEXT_BG_FX_BLOB_SPEED_HINT"));
    }
    }
    if ((parts & BACKGROUND_FX_PART_SHAPE) && starry) {
      igBeginGroup();
      igSpacing(); igSeparator();
      igTextUnformatted(LocalizeText("TEXT_BG_FX_GALAXY_SECTION"), NULL);
      background_galaxy_cloud_controls(galaxy, column);
      background_galaxy_star_controls(galaxy, column);
      igEndGroup();
      if (galaxy_fresh && igIsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && igIsMouseClicked_Bool(ImGuiMouseButton_Left, false)) ui_settings_mark_seen(galaxy_key);
      if (smoke) {
        igBeginGroup();
        bool stirred = smoke->enabled != 0;
        if (igCheckbox(LocalizeText("TEXT_BG_FX_SMOKE"), &stirred)) smoke->enabled = stirred;
        if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_BG_FX_SMOKE_HINT"));
        if (smoke_fresh) { ImVec2 end; igGetItemRectMax(&end); ui_settings_new_bubble_for(end.x + 8, end.y - igGetFrameHeight(), igGetFrameHeight(), smoke_key); }
        if (stirred) {
          background_blob_percent("TEXT_BG_FX_SMOKE_REACH", "TEXT_BG_FX_SMOKE_REACH_HINT", "##smoke_reach", &smoke->reach, .05f, .6f, column);
          background_blob_percent("TEXT_BG_FX_SMOKE_PUSH", "TEXT_BG_FX_SMOKE_PUSH_HINT", "##smoke_push", &smoke->push, 0, 1, column);
          background_blob_percent("TEXT_BG_FX_SMOKE_CLEAR", "TEXT_BG_FX_SMOKE_CLEAR_HINT", "##smoke_clear", &smoke->clear, 0, 1, column);
          background_fx_row(LocalizeText("TEXT_BG_FX_SMOKE_SETTLE"), column);
          igSliderFloat("##smoke_settle", &smoke->settle, .2f, 8, "%.1f s", ImGuiSliderFlags_AlwaysClamp);
          if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_BG_FX_SMOKE_SETTLE_HINT"));
          background_blob_percent("TEXT_BG_FX_SMOKE_SWIRL", "TEXT_BG_FX_SMOKE_SWIRL_HINT", "##smoke_swirl", &smoke->swirl, 0, 1, column);
        }
        igEndGroup();
        if (smoke_fresh && igIsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && igIsMouseClicked_Bool(ImGuiMouseButton_Left, false)) ui_settings_mark_seen(smoke_key);
      }
    }
    if ((parts & BACKGROUND_FX_PART_SHAPE) && blobby) {
      igBeginGroup();
      igSpacing(); igSeparator();
      igTextUnformatted(LocalizeText("TEXT_BG_FX_BLOB_SECTION"), NULL);
      background_blob_percent("TEXT_BG_FX_BLOB_STRETCH", "TEXT_BG_FX_BLOB_STRETCH_HINT", "##blob_stretch", &blob->stretch, .4f, 3, column);
      background_blob_percent("TEXT_BG_FX_BLOB_SOFTNESS", "TEXT_BG_FX_BLOB_SOFTNESS_HINT", "##blob_softness", &blob->softness, 0, 1, column);
      background_blob_percent("TEXT_BG_FX_BLOB_DEFORM", "TEXT_BG_FX_BLOB_DEFORM_HINT", "##blob_deform", &blob->deform, 0, 1, column);
      background_blob_percent("TEXT_BG_FX_BLOB_LUMPS", "TEXT_BG_FX_BLOB_LUMPS_HINT", "##blob_lumps", &blob->lumps, .5f, 6, column);
      background_blob_percent("TEXT_BG_FX_BLOB_DRIFT", "TEXT_BG_FX_BLOB_DRIFT_HINT", "##blob_drift", &blob->drift, 0, 1, column);
      bool follow = blob->follow != 0;
      if (igCheckbox(LocalizeText("TEXT_BG_FX_BLOB_FOLLOW"), &follow)) blob->follow = follow;
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_BG_FX_BLOB_FOLLOW_HINT"));
      if (follow) {
        background_blob_percent("TEXT_BG_FX_BLOB_FOLLOW_SPEED", "TEXT_BG_FX_BLOB_FOLLOW_SPEED_HINT", "##blob_follow_speed", &blob->follow_speed, .2f, 10, column);
        background_blob_percent("TEXT_BG_FX_BLOB_BOUNCE", "TEXT_BG_FX_BLOB_BOUNCE_HINT", "##blob_bounce", &blob->bounce, 0, 1, column);
        background_blob_percent("TEXT_BG_FX_BLOB_MOTION", "TEXT_BG_FX_BLOB_MOTION_HINT", "##blob_motion", &blob->motion, 0, 1, column);
      }
      igEndGroup();
      if (blob_fresh && igIsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && igIsMouseClicked_Bool(ImGuiMouseButton_Left, false)) ui_settings_mark_seen(blob_key);
    }
  }
  igEndGroup();
  if (fresh && igIsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && igIsMouseClicked_Bool(ImGuiMouseButton_Left, false)) ui_settings_mark_seen(seen_key);
  igPopID();
}
#endif
