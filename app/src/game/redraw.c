#include "../network/server.h"
#include "food_shape.h"
#include "fun_background.h"
#include "../localization.h"
#include "redraw.h"
#include "touch_controls.h"

#include "../user.h"
#include "../ui/social_ui.h"
#include "../ui/picture_atlas.h"
#include "../killcam/killcam.h"
#include "../imgui_setup.h"
#include "../ui/background_fx.h"
#include "recording_skin.h"
#include "skin_colors.h"

void lerp_minimap_float(float* dst, const uint8_t* src, int mmsz, float alpha) {
  int stride = MAX_MINIMAP_SIZE;

  for (int y = 0; y < mmsz; y++) {
    for (int x = 0; x < mmsz; x++) {
      int i = y * stride + x;
      float target = (float)src[i];
      dst[i] += alpha * (target - dst[i]);
    }
  }
}

void minimap_float_to_u8(const float* src, uint8_t* dst, int mmsz) {
  int stride = MAX_MINIMAP_SIZE;

  for (int y = 0; y < mmsz; y++) {
    for (int x = 0; x < mmsz; x++) {
      int i = y * stride + x;
      float v = src[i];
      dst[i] = (uint8_t)(v + 0.5f);
    }
  }
}

int arp(snake* o, int q, float xx, float yy) {
  if (q < tdarray_length(o->gptz)) {
    int gpo_i = q;
    o->gptz[gpo_i].xx = xx;
    o->gptz[gpo_i].yy = yy;
    return gpo_i;
  } else {
    gpt gpo = {.xx = xx, .yy = yy};
    tdarray_push(&o->gptz, &gpo);
    int gptz_len = tdarray_length(o->gptz);
    return gptz_len - 1;
  }
}

// Cosmetic Fun draws with two shapes, both in screen pixels: a bar with round ends from one point to
// another (see bar() in bp.slang), and a plain disc.
static void fun_bar(tuser_data* usr, float ax, float ay, float bx, float by, float radius, vec4s color) {
  float dx = bx - ax, dy = by - ay, half = (sqrtf(dx * dx + dy * dy) * .5f + radius) / .9f;
  if (!(half > 0)) return;
  bp_renderer_push(usr->r->bpr, &(bp_instance){{(ax + bx) * .5f - half, (ay + by) * .5f - half, half * 2, atan2f(dy, dx)},
                                               {0, radius / half, -1, 1}, color});
}
static void fun_dot(tuser_data* usr, float x, float y, float radius, vec4s color) {
  bp_renderer_push(usr->r->bpr, &(bp_instance){{x - radius, y - radius, radius * 2, 0}, usr->gdata.cg_uvs[BLANK_UV], color});
}

// The point `gone` world units down a snake's body from its head, along the bp points built for it, and
// the way the body runs there (towards the tail). The last point when the body is shorter.
static void body_point(game_data* gdata, int bp, float gone, float* x, float* y, float* angle) {
  for (int s = 1; s < bp; s++) {
    float step_x = gdata->data.pbx[s] - gdata->data.pbx[s - 1], step_y = gdata->data.pby[s] - gdata->data.pby[s - 1];
    float step = sqrtf(step_x * step_x + step_y * step_y);
    if (gone > step && s + 1 < bp) { gone -= step; continue; }
    float part = step > 0 ? fminf(1, gone / step) : 0;
    *x = gdata->data.pbx[s - 1] + step_x * part;
    *y = gdata->data.pby[s - 1] + step_y * part;
    *angle = atan2f(step_y, step_x);
    return;
  }
  *x = gdata->data.pbx[0];
  *y = gdata->data.pby[0];
  *angle = gdata->data.pba[0];
}

// Snake Limbs, at the head (hx, hy; going fx, fy; body half as wide as `body`): the two claws of a crab or
// the two arms of the human kinds. Drawn before the body, so that it lies over the shoulders.
// eating (0 to 1): the snake is eating. The hand on that side takes hold of the food that is on its way
// in and furthest off (grab, at grab_ahead and grab_out from the head, in pixels; out is to the snake's
// right), and goes with it to the mouth; the other waits at the mouth. One food at a time.
// killed (0 to 1): it has just killed a snake; the hands show the middle finger, the claws snap fast.
// The kill comes first: what is left of `eating` is only what the kill does not take.
// Otherwise the claws snap twice every few seconds, and the hands, which swing with the running, now and
// then make a sign (a fist, peace, thumbs up, a pointing finger).
static void limb_arms(tuser_data* usr, snake* o, int style, float hx, float hy, float fx, float fy, float body, float size, float eating, float killed, bool grab, float grab_ahead, float grab_out, float a) {
  int id = o->id;
  float run = o->limb_phase;
  double now = glfwGetTime() + (id & 1023) * .37;
  eating *= 1 - killed;
  bool crab = style == LIMB_CRAB;
  float upper_length = size * (crab ? 1.5f : 1.2f), lower_length = size * (crab ? 1.3f : 1.25f);
  // A direction turned out from the way the snake goes, by an angle, on one side.
#define ARM_DIR(angle, x, y) float x = fx * cosf(angle) + nx * sinf(angle), y = fy * cosf(angle) + ny * sinf(angle)
  for (int side = -1; side <= 1; side += 2) {
    float nx = -fy * side, ny = fx * side;
    // The shoulder, ahead of the head's middle and out from it, in body widths.
    const float shoulder_ahead = -.35f, shoulder_out = .45f;
    float sx = hx + (fx * shoulder_ahead + nx * shoulder_out) * body, sy = hy + (fy * shoulder_ahead + ny * shoulder_out) * body;
    // Where the hand is wanted while eating, from the head's middle in body widths: on the food, or at the
    // mouth. It goes there quickly but not at once, so that it reaches out for each food it takes.
    bool holds = grab && (grab_out >= 0) == (side > 0);
    float want_ahead = holds ? grab_ahead / body : .9f, want_out = holds ? fabsf(grab_out) / body : .12f;
    float* hand = o->hand_at[side > 0];
    if (!o->hands_set || !(eating > 0)) { hand[0] = .9f; hand[1] = .12f; }
    float quick = 1 - expf(-usr->gdata.data.vfr * .3f);
    hand[0] += (want_ahead - hand[0]) * quick;
    hand[1] += (want_out - hand[1]) * quick;
    float to_ahead = (hand[0] - shoulder_ahead) * body, to_out = (hand[1] - shoulder_out) * body;
    // The arm's two angles that put the hand there (the elbow kept to the outside), as far as it reaches.
    float span = sqrtf(to_ahead * to_ahead + to_out * to_out);
    span = fminf(fmaxf(span, fabsf(upper_length - lower_length) + size * .05f), (upper_length + lower_length) * .98f);
    float towards = atan2f(to_out, to_ahead);
    float shovel_upper = towards + acosf(fminf(1, fmaxf(-1, (upper_length * upper_length + span * span - lower_length * lower_length) / (2 * upper_length * span))));
    float shovel_lower = atan2f(span * sinf(towards) - upper_length * sinf(shovel_upper), span * cosf(towards) - upper_length * cosf(shovel_upper));
    // How far from the mouth the hand is, 0 to 1: a claw is open out there and shuts as it comes in.
    float away = fminf(1, sqrtf((hand[0] - .9f) * (hand[0] - .9f) + (hand[1] - .12f) * (hand[1] - .12f)) / 1.2f);
    if (crab) {
      // Open most of the time; two quick snaps at the end of every round, one claw after the other.
      float at = (float)fmod(now + side * .8, 3.2), open = .6f;
      if (at > 2.6f) open *= fabsf(cosf((at - 2.6f) / .6f * PI2));
      // After a kill they snap fast, held up ahead; with food they shut on it as they bring it in.
      open += (.6f * fabsf(cosf((float)now * 16 + side)) - open) * killed;
      open += (.55f * away - open) * eating;
      float upper = 1.0f - .3f * killed, lower = .12f - .2f * killed;
      upper += (shovel_upper - upper) * eating;
      lower += (shovel_lower - lower) * eating;
      vec4s shell = {.86f, .3f, .14f, a}, dark = {.74f, .22f, .1f, a};
      ARM_DIR(upper, ux, uy);
      float elbow_x = sx + ux * upper_length, elbow_y = sy + uy * upper_length;
      ARM_DIR(lower, lx, ly);
      float claw_x = elbow_x + lx * lower_length, claw_y = elbow_y + ly * lower_length;
      fun_bar(usr, sx, sy, elbow_x, elbow_y, size * .2f, dark);
      fun_bar(usr, elbow_x, elbow_y, claw_x, claw_y, size * .24f, shell);
      fun_dot(usr, claw_x, claw_y, size * .46f, shell);
      // The big finger outside, which stays, and the small one inside, which shuts on it.
      ARM_DIR(lower + .18f, bx, by);
      ARM_DIR(lower - open, mx, my);
      fun_bar(usr, claw_x + bx * size * .2f, claw_y + by * size * .2f, claw_x + bx * size * 1.15f, claw_y + by * size * 1.15f, size * .24f, shell);
      fun_bar(usr, claw_x + mx * size * .2f, claw_y + my * size * .2f, claw_x + mx * size * 1.05f, claw_y + my * size * 1.05f, size * .15f, dark);
      continue;
    }
    // The hands are open and swing with the running; for a while in every round they make a sign.
    const float round_time = 5.5f, sign_time = 2;
    float at = (float)fmod(now, round_time), sign = at < round_time - sign_time ? 0 : fminf(1, fminf(at - (round_time - sign_time), round_time - at) / .25f);
    unsigned pick = (unsigned)(now / round_time) * 2654435761u + (unsigned)id * 40503u;
    // Index, middle, ring and little finger, then the thumb: how far out each is in every sign.
    // The middle finger is kept for a kill; the last is the cupped hand that shovels.
    static const float signs[6][5] = {{0, 0, 0, 0, 0}, {1, 1, 0, 0, 0}, {0, 0, 0, 0, 1.5f}, {1.1f, 0, 0, 0, 0}, {0, 1.25f, 0, 0, 0}, {.55f, .55f, .55f, .55f, .3f}};
    const float* made = signs[(pick >> 8) % 4];
    if (killed > 0) {
      // From whatever sign was being made to the finger.
      if (sign <= 0) made = signs[4];
      else if (killed > .5f) made = signs[4];
      sign = fmaxf(sign, killed);
    }
    float swing = sinf(run + (side > 0 ? PI : 0)) * (1 - sign) * (1 - eating);
    float upper = 1.05f + swing * .35f - sign * .3f, lower = .45f + swing * .45f - sign * .4f;
    upper += (shovel_upper - upper) * eating;
    lower += (shovel_lower - lower) * eating;
    vec4s skin = {.95f, .76f, .62f, a}, shade = {.9f, .7f, .56f, a};
    ARM_DIR(upper, ux, uy);
    float elbow_x = sx + ux * upper_length, elbow_y = sy + uy * upper_length;
    ARM_DIR(lower, lx, ly);
    float hand_x = elbow_x + lx * lower_length, hand_y = elbow_y + ly * lower_length;
    // The human legs wear trousers, so their arms have sleeves.
    fun_bar(usr, sx, sy, elbow_x, elbow_y, size * .21f, style == LIMB_LEGS ? (vec4s){.86f, .87f, .9f, a} : shade);
    fun_bar(usr, elbow_x, elbow_y, hand_x, hand_y, size * .18f, shade);
    for (int finger = 0; finger < 5; finger++) {
      float out = 1 + (made[finger] - 1) * sign;
      out += (signs[5][finger] - out) * eating;
      // The thumb is on the inside, well apart from the fingers.
      float turn = finger == 4 ? lower - 1.25f : lower + (finger - 1.5f) * .3f;
      float length = size * (finger == 4 ? .14f + .4f * out : .16f + .58f * out);
      ARM_DIR(turn, dx, dy);
      fun_bar(usr, hand_x + dx * size * .28f, hand_y + dy * size * .28f, hand_x + dx * (size * .28f + length), hand_y + dy * (size * .28f + length), size * .12f, skin);
    }
    fun_dot(usr, hand_x, hand_y, size * .42f, skin);
  }
#undef ARM_DIR
  o->hands_set = true;
}

// Gore: what a dead snake leaves where it died. Its body as it lay (the first point is the head), how thick
// it was, and the drops that flew from its head.
#define GORE_REMAINS 24
#define GORE_POINTS 40
#define GORE_DROPS 30
typedef struct gore_remains {
  bool used, own;
  double died;
  int count;
  float radius;
  float x[GORE_POINTS], y[GORE_POINTS], blot[GORE_POINTS];
  float drop_angle[GORE_DROPS], drop_reach[GORE_DROPS], drop_size[GORE_DROPS];
} gore_remains;
static gore_remains gore_all[GORE_REMAINS];
static int gore_next;

static void gore_note(const game_data* gdata, const snake* o, int points, float radius) {
  gore_remains* g = &gore_all[gore_next++ % GORE_REMAINS];
  g->used = true;
  g->own = o->id == gdata->data.snake_id;
  g->died = glfwGetTime();
  g->radius = radius;
  g->count = points < GORE_POINTS ? points : GORE_POINTS;
  for (int k = 0; k < g->count; k++) {
    int s = g->count > 1 ? k * (points - 1) / (g->count - 1) : 0;
    g->x[k] = gdata->data.pbx[s];
    g->y[k] = gdata->data.pby[s];
    g->blot[k] = .6f + rand() % 70 / 100.0f;
  }
  for (int k = 0; k < GORE_DROPS; k++) {
    g->drop_angle[k] = rand() % 6283 / 1000.0f;
    g->drop_reach[k] = 1.5f + rand() % 550 / 100.0f;
    g->drop_size[k] = .12f + rand() % 34 / 100.0f;
  }
}

// Drawn before the snakes, which go over it. which: the gameplay mode whose settings count.
static void gore_draw(tenv* env, int which, float mww2, float mhh2) {
  tuser_data* usr = env->usr;
  game_data* gdata = &usr->gdata;
  user_settings* usrs = &usr->usrs;
  // Another game: nothing of the last one lies in it.
  static void* seen_connection;
  if (seen_connection != (void*)gdata->connection) { seen_connection = (void*)gdata->connection; memset(gore_all, 0, sizeof(gore_all)); }
  if (!usrs->gore[which]) return;
  double now = glfwGetTime();
  float lasts = usrs->gore_fade[which], zoom = gdata->data.gsc;
  for (int i = 0; i < GORE_REMAINS; i++) {
    gore_remains* g = &gore_all[i];
    if (!g->used) continue;
    float age = (float)(now - g->died);
    if (age < 0 || age >= lasts) { g->used = false; continue; }
    // Gone over the last third of its time.
    float left = fminf(1, (lasts - age) / (lasts * .33f)), r = g->radius * zoom;
#define GORE_X(wx) (mww2 + ((wx) - gdata->data.view_xx) * zoom)
#define GORE_Y(wy) (mhh2 + ((wy) - gdata->data.view_yy) * zoom)
#define GORE_SEEN(sx, sy) (fabsf((sx) - mww2) < mww2 + r * 8 && fabsf((sy) - mhh2) < mhh2 + r * 8)
    float hx = GORE_X(g->x[0]), hy = GORE_Y(g->y[0]);
    if (usrs->gore_decals[which]) {
      // Blood along where the body lay, soaking in over the first moments, and a pool under the head.
      float soaked = fminf(1, age / .6f);
      for (int k = 0; k < g->count; k++) {
        float sx = GORE_X(g->x[k]), sy = GORE_Y(g->y[k]);
        if (GORE_SEEN(sx, sy)) fun_dot(usr, sx + (g->blot[k] - .95f) * r, sy + (g->blot[(k + 7) % g->count] - .95f) * r, r * g->blot[k] * (.5f + .5f * soaked), (vec4s){.4f, .015f, .03f, .5f * left});
      }
      if (GORE_SEEN(hx, hy)) fun_dot(usr, hx, hy, r * 1.9f * (.4f + .6f * soaked), (vec4s){.45f, .02f, .035f, .6f * left});
    }
    if (usrs->gore_splatter[which] && g->own && GORE_SEEN(hx, hy)) {
      // The player's own head: drops fly out of it and stay where they land.
      float flown = 1 - expf(-age * 6);
      for (int k = 0; k < GORE_DROPS; k++)
        fun_dot(usr, hx + cosf(g->drop_angle[k]) * g->drop_reach[k] * r * flown, hy + sinf(g->drop_angle[k]) * g->drop_reach[k] * r * flown,
                r * g->drop_size[k], (vec4s){.62f, .03f, .05f, .85f * left});
    }
    if (usrs->gore_skeletons[which] && g->count >= 2) {
      // The skeleton shows as the snake itself fades: a spine, ribs on both sides, a skull.
      float shown = fminf(1, fmaxf(0, (age - .25f) / .5f)) * left;
      vec4s bone = {.93f, .91f, .83f, shown};
      for (int k = 1; k < g->count; k++) {
        float ax = GORE_X(g->x[k - 1]), ay = GORE_Y(g->y[k - 1]), bx = GORE_X(g->x[k]), by = GORE_Y(g->y[k]);
        if (!GORE_SEEN(bx, by)) continue;
        fun_bar(usr, ax, ay, bx, by, r * .13f, bone);
        if (k % 2 || k + 1 >= g->count) continue;
        float tx = bx - ax, ty = by - ay, length = sqrtf(tx * tx + ty * ty);
        if (length < .001f) continue;
        tx /= length; ty /= length;
        // Shorter towards the tail.
        float rib = r * (.85f - .35f * k / g->count);
        for (int side = -1; side <= 1; side += 2)
          fun_bar(usr, bx, by, bx - ty * side * rib + tx * rib * .3f, by + tx * side * rib + ty * rib * .3f, r * .09f, bone);
      }
      if (GORE_SEEN(hx, hy)) {
        float fx = hx - GORE_X(g->x[1]), fy = hy - GORE_Y(g->y[1]), length = sqrtf(fx * fx + fy * fy);
        if (length < .001f) { fx = 1; fy = 0; } else { fx /= length; fy /= length; }
        fun_dot(usr, hx, hy, r * .82f, bone);
        fun_dot(usr, hx + fx * r * .62f, hy + fy * r * .62f, r * .5f, bone);
        for (int side = -1; side <= 1; side += 2)
          fun_dot(usr, hx + fx * r * .25f - fy * side * r * .36f, hy + fy * r * .25f + fx * side * r * .36f, r * .24f, (vec4s){.08f, .05f, .05f, shown});
      }
    }
#undef GORE_X
#undef GORE_Y
#undef GORE_SEEN
  }
}

// The head marker's style (HEAD_MARKER_* in user_settings.h). Auto shows it while another snake is close, held a
// moment after so it does not blink at the edge of that. Smart colours it: white, unless a race is on, which is
// another snake (not a clanmate or a party member) going the same way with the front of its body against the
// front of the player's, its head neither far ahead nor far behind: green while the player's head is ahead,
// orange while they are level, red while it is behind. A race ends a moment after that stops being true.
enum { RACE_NONE, RACE_AHEAD, RACE_LEVEL, RACE_BEHIND };
#define MARKER_FRONT_POINTS 24
static float marker_near_until = -1;
static int race_snake = -1, race_state = RACE_NONE;
static float race_until = -1;

// A snake's head and the body points behind it, back to length (world units), as a line from the head.
static int marker_front(snake* o, float length, float* xs, float* ys) {
  xs[0] = o->xx + o->fx; ys[0] = o->yy + o->fy;
  int n = 1; float run = 0;
  for (int j = (int)tdarray_length(o->pts) - 1; j >= 0 && n < MARKER_FRONT_POINTS && run < length; j--) {
    const body_part* po = o->pts + j;
    if (po->dying) continue;
    xs[n] = po->xx + po->fx; ys[n] = po->yy + po->fy;
    run += hypotf(xs[n] - xs[n - 1], ys[n] - ys[n - 1]);
    n++;
  }
  return n;
}

static float marker_line_distance(float x, float y, const float* xs, const float* ys, int n) {
  float best = hypotf(x - xs[0], y - ys[0]);
  for (int i = 1; i < n; i++) {
    float ax = xs[i - 1], ay = ys[i - 1], bx = xs[i] - ax, by = ys[i] - ay, l = bx * bx + by * by;
    float t = l > 0 ? ((x - ax) * bx + (y - ay) * by) / l : 0;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    float d = hypotf(x - ax - bx * t, y - ay - by * t);
    if (d < best) best = d;
  }
  return best;
}

// Whether any other snake is within reach of the player's head.
static bool marker_snake_near(game_data* gdata, snake* me) {
  float hx = me->xx + me->fx, hy = me->yy + me->fy;
  float reach = 300 + 6 * 14.5f * me->sc, reach2 = reach * reach;
  int snakes_len = tdarray_length(gdata->data.snakes);
  for (int i = 0; i < snakes_len; i++) {
    snake* o = gdata->data.snakes + i;
    if(gdata->data.local_world&&o->local_dormant)continue;
    if (o->id == me->id || o->dead || !o->iiv) continue;
    float dx = o->xx + o->fx - hx, dy = o->yy + o->fy - hy;
    if (dx * dx + dy * dy < reach2) return true;
    for (int j = (int)tdarray_length(o->pts) - 1; j >= 0; j--) {
      const body_part* po = o->pts + j;
      dx = po->xx + po->fx - hx; dy = po->yy + po->fy - hy;
      if (!po->dying && dx * dx + dy * dy < reach2) return true;
    }
  }
  return false;
}

// The race the player is in, as RACE_*, with the snake raced in race_snake. It starts with the other head's tip
// no more than race_reach_along ahead or behind and the bodies' fronts race_reach_side apart (user_settings.h);
// a snake already racing is kept on half again as much.
static int marker_race(tenv* env, game_data* gdata, snake* me, const user_settings* usrs) {
  float rm = 14.5f * me->sc;
  float mdx = cosf(me->ehang), mdy = sinf(me->ehang);
  float mtx = me->xx + me->fx + mdx * 15 * me->sc, mty = me->yy + me->fy + mdy * 15 * me->sc;
  float mxs[MARKER_FRONT_POINTS], mys[MARKER_FRONT_POINTS], oxs[MARKER_FRONT_POINTS], oys[MARKER_FRONT_POINTS];
  int best = -1; float best_along = 0, best_score = 1e30f;
  int snakes_len = tdarray_length(gdata->data.snakes);
  for (int i = 0; i < snakes_len; i++) {
    snake* o = gdata->data.snakes + i;
    if (o->id == me->id || o->dead || !o->iiv) continue;
    bool kept = o->id == race_snake && race_state != RACE_NONE;
    float ro = 14.5f * o->sc, width = rm + ro;
    // Heading the same way: within 35 degrees to start, 55 to go on.
    if (cosf(o->ehang - me->ehang) < (kept ? 0.57f : 0.82f)) continue;
    // Where its head's tip (between the eyes, where the marker is) is along the player's way: ahead when positive.
    float otx = o->xx + o->fx + cosf(o->ehang) * 15 * o->sc, oty = o->yy + o->fy + sinf(o->ehang) * 15 * o->sc;
    float along = (otx - mtx) * mdx + (oty - mty) * mdy;
    if (fabsf(along) > (kept ? 1.5f : 1) * usrs->race_reach_along * width) continue;
    // The fronts of the two bodies touch: either head is against the other's front.
    float span = 2 * usrs->race_reach_along * width;
    int mn = marker_front(me, span, mxs, mys), on = marker_front(o, span, oxs, oys);
    float touch = fminf(marker_line_distance(mxs[0], mys[0], oxs, oys, on), marker_line_distance(oxs[0], oys[0], mxs, mys, mn));
    if (touch > (kept ? 1.5f : 1) * usrs->race_reach_side * width) continue;
    if (ui_social_clanmate_snake(env, o->id)) continue;
    float score = kept ? -1 : touch;
    if (score < best_score) { best_score = score; best = o->id; best_along = along / width; }
  }
  float now = gdata->data.ctm;
  if (best < 0) {
    if (race_state != RACE_NONE && now > race_until) { race_state = RACE_NONE; race_snake = -1; }
    return race_state;
  }
  if (best != race_snake) race_state = RACE_NONE;
  race_snake = best;
  race_until = now + 250;
  // Level within race_level of the two heads' width; once level, half again as much is needed to be out of it.
  float level = usrs->race_level * (race_state == RACE_LEVEL ? 1.5f : 1);
  race_state = fabsf(best_along) < level ? RACE_LEVEL : best_along < 0 ? RACE_AHEAD : RACE_BEHIND;
  return race_state;
}

// Race hints: whether a swipe at o kills it. The player's head turns towards o as fast as the snake can turn, up to
// 100 degrees off o's way, both going on at the speed they have and o straight on. What collides is a head's tip,
// between the eyes (15 of the snake's scale ahead of the head's middle, where the marker is), with another body.
// The swipe is lost once the player's tip comes within race_death_reach of o's body (o's head's middle and what
// lies behind it on its way); it kills once the player's body is within race_kill_reach of o's way while o's tip
// is still no further than race_head_share of the player's head past its middle (user_settings.h).
#define SWIPE_STEP 0.25f    // frame units (8 ms each)
#define SWIPE_TIME 300.0f   // about two and a half seconds
// In o's terms, o's tip starting at 0 on its way: the player's head's middle u along that way, v off it towards the
// player, heading a off o's way (positive towards it). r: the bodies' radii; mv, ov: the speeds in a frame unit;
// mturn: how far the player turns in one.
static bool swipe_kills(float u, float v, float a, float rm, float ro, float mv, float ov, float mturn, const user_settings* usrs) {
  float tm = rm * 15 / 14.5f, to = ro * 15 / 14.5f;
  u -= usrs->race_margin * (rm + ro);
  for (float t = 0; t < SWIPE_TIME; t += SWIPE_STEP) {
    float ot = ov * t, oc = ot - to;
    float tu = u + cosf(a) * tm, tv = v - sinf(a) * tm;
    float death = tu <= oc ? fabsf(tv) : hypotf(tu - oc, tv);
    if (death < usrs->race_death_reach * ro) return false;
    if (v < usrs->race_kill_reach * rm) return ot <= u + usrs->race_head_share * rm;
    if (a < 1.75f) a = fminf(1.75f, a + mturn * SWIPE_STEP);
    u += cosf(a) * mv * SWIPE_STEP;
    v -= sinf(a) * mv * SWIPE_STEP;
  }
  return false;
}

static bool marker_swipe_kills(game_data* gdata, snake* me, snake* o, const user_settings* usrs) {
  float odx = cosf(o->ehang), ody = sinf(o->ehang);
  float rx = me->xx + me->fx - (o->xx + o->fx), ry = me->yy + me->fy - (o->yy + o->fy);
  float cross = rx * ody - ry * odx;
  // The player's heading off o's, positive when turned towards o's way: from o's right (cross < 0) that is
  // anticlockwise on the screen.
  float a = remainderf(me->ehang - o->ehang, 2 * (float)M_PI) * (cross < 0 ? -1.0f : 1.0f);
  return swipe_kills(rx * odx + ry * ody - 15 * o->sc, fabsf(cross), a, 14.5f * me->sc, 14.5f * o->sc,
                     me->sp / 4, o->sp / 4, gdata->data.mamu * me->scang * fminf(me->spang, 1), usrs);
}

float race_hint_lead_needed(const user_settings* usrs, float apart) {
  // Two small snakes at the usual speed, side by side, apart widths between their middles: the least lead of the
  // tips, in widths, that the hint takes for a kill.
  float r = 14.5f, width = 2 * r, sp = 5.78f;
  for (float lead = -1.5f; lead <= 3; lead += 0.01f)
    if (swipe_kills(lead * width - 15, apart * width, 0, r, r, sp / 4, sp / 4, 0.033f, usrs)) return lead;
  return NAN;
}

// Whether the snake can turn that way (turn 1 to the right of its head, -1 to its left): its head is led along
// the turn (as fast as the snake turns, at its speed) for SWIPE_CLEAR_RUN body widths, and every body it would pass
// must stay room widths further than touching. A rival's front (SWIPE_RIVAL_FRONT of its widths back from its head)
// does not count, when there is one: a swipe is meant to cross it. The rest of it does, such as the tail of a snake
// that circles round next to the player.
#define SWIPE_CLEAR_RUN 3.0f
#define SWIPE_RIVAL_FRONT 3.0f
#define SWIPE_ROOM 1.0f    // race hints: a body width to spare
#define DANGER_ROOM 0.25f  // danger hints: a quarter of one, so that only a turn into a body is shown
static bool marker_turn_clear(game_data* gdata, snake* me, snake* rival, int turn, float room_widths) {
  float rm = 14.5f * me->sc, step = me->sp / 4, mturn = gdata->data.mamu * me->scang * fminf(me->spang, 1);
  float x = me->xx + me->fx, y = me->yy + me->fy, a = me->ehang, run = 0, length = SWIPE_CLEAR_RUN * 2 * rm;
  int snakes_len = tdarray_length(gdata->data.snakes);
  while (run < length && step > 0) {
    a += turn * mturn;
    x += cosf(a) * step; y += sinf(a) * step; run += step;
    for (int i = 0; i < snakes_len; i++) {
      snake* o = gdata->data.snakes + i;
      if (o == me || o->dead) continue;
      float ro = 14.5f * o->sc, room = rm + ro + room_widths * 2 * rm, room2 = room * room;
      // From the head back: the rival's front is passed over until its length is behind.
      float behind = 0, px = o->xx + o->fx, py = o->yy + o->fy;
      for (int j = (int)tdarray_length(o->pts) - 1; j >= 0; j--) {
        const body_part* po = o->pts + j;
        if (po->dying) continue;
        float qx = po->xx + po->fx, qy = po->yy + po->fy;
        behind += hypotf(qx - px, qy - py); px = qx; py = qy;
        if (o == rival && behind < SWIPE_RIVAL_FRONT * 2 * ro) continue;
        float dx = qx - x, dy = qy - y;
        if (dx * dx + dy * dy < room2) return false;
      }
    }
  }
  return true;
}

// A small arrow beside the head marker, pointing to one side (1 the right of the head, -1 its left), with the
// dot's black outline.
static void marker_arrow(snake* me, int side, float marker_x, float marker_y, float marker_radius, float marker_outline, ImU32 color) {
  float dx = -sinf(me->ehang) * side, dy = cosf(me->ehang) * side;
  float size = marker_radius * 1.3f + marker_outline, gap = marker_radius + marker_outline + size * 0.9f;
  ImVec2 c = {marker_x + dx * gap, marker_y + dy * gap};
  ImVec2 tip = {c.x + dx * size, c.y + dy * size};
  ImVec2 left = {c.x - dx * size * 0.6f - dy * size * 0.85f, c.y - dy * size * 0.6f + dx * size * 0.85f};
  ImVec2 right = {c.x - dx * size * 0.6f + dy * size * 0.85f, c.y - dy * size * 0.6f - dx * size * 0.85f};
  ImDrawList_AddTriangleFilled(igGetWindowDrawList(), tip, left, right, color);
  ImDrawList_AddTriangle(igGetWindowDrawList(), tip, left, right, 0xff000000, marker_outline * 0.8f);
}

// The boost effects' beat (1: as always; Pulse Interval scales it) and the colour each segment's glow takes: its own
// with Boost Segment Colours, the first segment's for the whole snake otherwise.
static float boost_pulse_speed(const user_settings* usrs, const gameplay_mode* mode) {
  int m = mode == usrs->modes ? 0 : 1;
  return effect_speed(usrs->boost_pulse_interval[m], BOOST_PULSE_DEFAULT, BOOST_PULSE_MIN, BOOST_PULSE_MAX);
}
// Classic Look's food: vlither 1.6's, with the Solid food shader and no neon glow (fd.slang draws it when
// global.classic is 2). Its small core sits in a faint glow, much wider than the usual food: 1.6's own sizes.
static bool classic_food_on(const user_settings* usrs, const gameplay_mode* mode) {
  int m = mode != usrs->modes;
  return user_settings_classic_look_in(usrs, m) && mode->food_type == FD_SOLID && !(m ? usrs->assist_food_neon : usrs->normal_food_neon);
}
static float classic_food_size(int cv2) { return ceilf((cv2 + 2.8f) * 2.5f + 28); }
static float classic_prey_size(int cv2) { return ceilf((cv2 + 3) * 2.0f + 38) * 1.2f; }
// Classic Look's body parts and their shadows, drawn by rule in bp.slang: a negative width, and 2 or 3 for which.
static const vec4s CLASSIC_BODY_RECT = {{0, 0, -1, 2}}, CLASSIC_SHADOW_RECT = {{0, 0, -1, 3}};
// Smooth Skin: body part j (inst as it would be drawn, a round part) drawn instead as a capsule reaching to part
// j - 1 (towards the head), so the parts join into one tube with straight sides (bp.slang, 4). shade 1 darkens
// its sides like a tube, 0 keeps the colour flat (Solid, Flat and their outline). The head's part is already
// covered by the round end of the part behind it; one whose neighbour is not drawn is a plain round end.
// Without Smooth Skin, inst is drawn as it is.
static void push_part(tuser_data* usr, bool smooth, int j, bp_instance inst, float shade) {
  game_data* gdata = &usr->gdata;
  if (!smooth) { bp_renderer_push(usr->r->bpr, &inst); return; }
  if (j == 0 && gdata->data.pbu[1] >= 1) return;
  float radius = inst.circle.z * 0.5f, fix = inst.circle.x + radius, fiy = inst.circle.y + radius;
  float cx = fix, cy = fiy, length = 0, angle = inst.circle.w;
  if (j > 0 && gdata->data.pbu[j - 1] >= 1) {
    float nx = fix + (gdata->data.pbx[j - 1] - gdata->data.pbx[j]) * gdata->data.gsc;
    float ny = fiy + (gdata->data.pby[j - 1] - gdata->data.pby[j]) * gdata->data.gsc;
    length = hypotf(nx - fix, ny - fiy);
    if (length > 0.001f) angle = atan2f(ny - fiy, nx - fix);
    cx = (fix + nx) * 0.5f;
    cy = (fiy + ny) * 0.5f;
  }
  inst.circle = (vec4s){{cx - radius, cy - radius, 2 * radius, angle}};
  inst.uv_rect = (vec4s){{radius > 0 ? length / (2 * radius) : 0, shade, -1, 4}};
  bp_renderer_push(usr->r->bpr, &inst);
}
// A textured (or Classic Look) snake's part with Smooth Skin: its skin segment's colour, shaded like a tube.
static void smooth_part(tuser_data* usr, int j, float fix, float fiy, float radius, int cg_id, float alpha, float depth) {
  vec3s* cg_col = usr->gdata.cg_colors + cg_id;
  push_part(usr, true, j, (bp_instance){{{fix - radius, fiy - radius, 2 * radius, usr->gdata.data.pba[j]}}, {{0}},
                                        {{cg_col->r, cg_col->g, cg_col->b, alpha}}, depth}, 1);
}
static int boost_color_at(game_data* gdata, const user_settings* usrs, const gameplay_mode* mode, const snake* o, int j) {
  bool own = usrs->boost_segment_colors[mode == usrs->modes ? 0 : 1];
  if (o->cusk) return o->cusk_data[own && o->cusk_len > 0 ? j % o->cusk_len : 0];
  int length = gdata->default_skins[o->cv][0];
  return gdata->default_skins[o->cv][1 + (own && length > 0 ? j % length : 0)];
}
// The Galaxy as the game's background: its clouds on a small texture, which the bilinear sampling keeps soft, redone
// twenty times a second normally (20–60 Hz for interaction quality). Procedural Galaxy: they lie on the map, so the camera flies across them
// and zooms out of them as it does the world, and a place keeps its clouds. Otherwise by the screen's pixels: the zoom
// does not scale them, a larger window shows more, and they drift along a little with the camera.
enum { GAME_GALAXY_W = 160, GAME_GALAXY_H = 100 };
#define GAME_GALAXY_SPAN 1.25f
#define GAME_GALAXY_WORLD 733.0f  // world units to one unit of the clouds: 1100 pixels at the first zoom of a game
#include "galaxy_flow.h"
static galaxy_flow galaxy_clouds;
typedef struct {const background_galaxy* galaxy;float tau;} galaxy_cloud_source;
static void galaxy_cloud_at(void* context,float x,float y,float* mass,float* mix){galaxy_cloud_source* source=context;background_galaxy_cloud(source->galaxy,x/GAME_GALAXY_WORLD,y/GAME_GALAXY_WORLD,source->tau,mass,mix);}
static void galaxy_snakes_push(game_data* gdata,const background_smoke* s){
 for(int i=0;i<(int)tdarray_length(gdata->data.snakes);i++){
  const snake* o=&gdata->data.snakes[i];if(o->dead)continue;
  float ax=o->xx+o->fx,ay=o->yy+o->fy,radius=14.5f*o->sc;
  galaxy_flow_push(&galaxy_clouds,ax,ay,ax,ay,radius,s->reach*1000,s->push,s->clear,s->swirl);
  for(int j=(int)tdarray_length(o->pts)-1;j>=0;j--){const body_part* p=&o->pts[j];if(p->dying)continue;float bx=p->xx+p->fx,by=p->yy+p->fy;
   // A discontinuity is a respawn/teleport, never a capsule spanning the map.
   if(hypotf(bx-ax,by-ay)<1000)galaxy_flow_push(&galaxy_clouds,ax,ay,bx,by,radius,s->reach*1000,s->push,s->clear,s->swirl);
   ax=bx;ay=by;
  }
 }
}
static void game_galaxy_update(renderer* r, tcontext* ctx, const user_settings* usrs, game_data* gdata) {
  static uint8_t pixels[GAME_GALAXY_H * GAME_GALAXY_W * 4];
  static double clock, last;
  static float made[2], made_zoom = 1;
  const background_game_galaxy* g = &usrs->game_galaxy;
  bool on_map = !g->screen_fixed;
  double now = igGetTime();
  clock += igGetIO_Nil()->DeltaTime * g->speed;
  float tau = (float)fmod(clock, 100000.0), zoom = fmaxf(.01f, r->global.zoom), width = r->global.viewport[0], height = r->global.viewport[1];
  // Where the texture's middle is: the camera on the map, in world units, or how far the screen has drifted, in pixels.
  float place[2] = {r->global.view[0], r->global.view[1]};
  if (!on_map) { place[0] *= .15f; place[1] *= .15f; }
  r->global.star_density = g->stars ? g->galaxy.stars : 0;
  r->global.star_twinkle = g->galaxy.twinkle;
  r->global.star_flares = g->stars ? g->galaxy.flares : 0;
  r->global.star_size = g->galaxy.flare_size;
  r->global.star_time = tau;
  // Stars by the first zoom's pixels on the map, by the screen's otherwise.
  r->global.star_scale = on_map ? DEFAULT_ZOOM / zoom : 1;
  r->global.star_x = r->global.view[0] * (on_map ? DEFAULT_ZOOM : .3f);
  r->global.star_y = r->global.view[1] * (on_map ? DEFAULT_ZOOM : .3f);
  r->global.bg_span = GAME_GALAXY_SPAN;
  r->global.bg_ratio = on_map ? made_zoom / zoom : 1;
  r->global.bg_shift_x = (place[0] - made[0]) * (on_map ? made_zoom : 1);
  r->global.bg_shift_y = (place[1] - made[1]) * (on_map ? made_zoom : 1);
  // Sooner when a fast camera nears the edge of what the texture has beyond the screen, or the zoom has gone past it.
  float margin = (GAME_GALAXY_SPAN - 1) * .25f * fminf(width, height), ratio = r->global.bg_ratio;
  double since = now - last;
  double refresh = on_map && g->snake.enabled ? 1.0 / (10 + 10 * (g->quality < 1 ? 1 : g->quality > 5 ? 5 : g->quality)) : .05;
  if (since < refresh && since >= 0 && fabsf(r->global.bg_shift_x) < margin && fabsf(r->global.bg_shift_y) < margin && ratio < 1.08f && ratio > .92f) return;
  last = now;
  made[0] = place[0]; made[1] = place[1]; made_zoom = zoom;
  r->global.bg_shift_x = r->global.bg_shift_y = 0; r->global.bg_ratio = 1;
  bool stirred = on_map && g->snake.enabled;
  static background_galaxy source_config;
  static bool flowing;
  static unsigned strip;
  if(stirred){
    if(!flowing||since>.5||memcmp(&source_config,&g->galaxy,sizeof(source_config))){galaxy_flow_reset(&galaxy_clouds);source_config=g->galaxy;}
    galaxy_cloud_source source={&g->galaxy,tau};
    float span=fmaxf(width,height)*GAME_GALAXY_SPAN/zoom+2*(g->snake.reach*1000+300);
    galaxy_flow_prepare(&galaxy_clouds,g->quality,place[0],place[1],span,galaxy_cloud_at,&source);
    galaxy_flow_refresh(&galaxy_clouds,strip++,galaxy_cloud_at,&source);
    galaxy_snakes_push(gdata,&g->snake);
    galaxy_flow_step(&galaxy_clouds,(float)fmin(fmax(since,0),.2),g->snake.settle);
  }
  flowing=stirred;
  float base[3] = {.02f, .03f, .06f};
  if (!usrs->game_default_background && usrs->custom_game_background) for (int c = 0; c < 3; c++) base[c] = usrs->game_background[c];
  uint8_t* at = pixels;
  for (int y = 0; y < GAME_GALAXY_H; y++) for (int x = 0; x < GAME_GALAXY_W; x++, at += 4) {
    float sx = (x / (float)(GAME_GALAXY_W - 1) - .5f) * GAME_GALAXY_SPAN * width, sy = (y / (float)(GAME_GALAXY_H - 1) - .5f) * GAME_GALAXY_SPAN * height, px, py, thick, mix;
    if (on_map) {
      float wx = place[0] + sx / zoom, wy = place[1] + sy / zoom;
      px = wx / GAME_GALAXY_WORLD; py = wy / GAME_GALAXY_WORLD;
      background_galaxy_cloud(&g->galaxy,px,py,tau,&thick,&mix);
      if(stirred)galaxy_flow_detail_sample(&galaxy_clouds,wx,wy,&thick,&mix);
    } else { px = (sx + width * .5f + place[0]) / 1100; py = (sy + height * .5f + place[1]) / 1100;background_galaxy_cloud(&g->galaxy,px,py,tau,&thick,&mix); }
    for (int c = 0; c < 3; c++) {
      float cloud = g->color[c] + (g->galaxy.color2[c] - g->color[c]) * mix, v = base[c] + (cloud - base[c]) * thick * g->strength;
      at[c] = (uint8_t)(fminf(1, fmaxf(0, v)) * 255 + .5f);
    }
    at[3] = 255;
  }
  renderer_upload_background(r, ctx, pixels);
}
float redraw_camera_offset_y;

void redraw(tenv* env) {
  tuser_data* usr = env->usr;
  tcontext* ctx = env->ctx;
  game_data* gdata = &usr->gdata;
  user_settings* usrs = &usr->usrs;


  float mww2 = ctx->size[0] / 2.0f;
  float mhh2 = ctx->size[1] / 2.0f;

  float mwwp50 = ctx->size[0] + 50;
  float mhhp50 = ctx->size[1] + 50;

  gameplay_mode* mode = usrs->modes + usrs->hotkeys[HOTKEY_ASSIST].active;

  if (!gdata->data.dead) {
    if (gdata->data.follow_view) {
      int snakes_len = tdarray_length(gdata->data.snakes);
      if (snakes_len) {
        snake* me = get_snake(gdata,gdata->data.snake_id);
        if (!me) me=gdata->data.snakes+(snakes_len-1);
        gdata->data.view_xx = me->xx + me->fx;
        gdata->data.view_yy = me->yy + me->fy;
        // Behind Pepe Run the snake sits in the preview at the bottom of the screen, not in the middle.
        if (redraw_camera_offset_y != 0 && gdata->data.gsc > 0) gdata->data.view_yy -= redraw_camera_offset_y / gdata->data.gsc;
      }
    }

    gdata->data.bpx1 = gdata->data.view_xx - (mww2 / gdata->data.gsc + 84);
    gdata->data.bpy1 = gdata->data.view_yy - (mhh2 / gdata->data.gsc + 84);
    gdata->data.bpx2 = gdata->data.view_xx + (mww2 / gdata->data.gsc + 84);
    gdata->data.bpy2 = gdata->data.view_yy + (mhh2 / gdata->data.gsc + 84);
    gdata->data.fpx1 = gdata->data.view_xx - (mww2 / gdata->data.gsc + 24);
    gdata->data.fpy1 = gdata->data.view_yy - (mhh2 / gdata->data.gsc + 24);
    gdata->data.fpx2 = gdata->data.view_xx + (mww2 / gdata->data.gsc + 24);
    gdata->data.fpy2 = gdata->data.view_yy + (mhh2 / gdata->data.gsc + 24);
  }

  // Local visibility mirrors the finite sectors sent by online servers.
  if(gdata->data.local_world){
    float r=gdata->data.local_vision_radius;
    // Zoom changes scale, not the amount of world the local server reveals.
    gdata->data.bpx1=fmaxf(gdata->data.bpx1,gdata->data.view_xx-r);gdata->data.bpx2=fminf(gdata->data.bpx2,gdata->data.view_xx+r);
    gdata->data.bpy1=fmaxf(gdata->data.bpy1,gdata->data.view_yy-r);gdata->data.bpy2=fminf(gdata->data.bpy2,gdata->data.view_yy+r);
    gdata->data.fpx1=fmaxf(gdata->data.fpx1,gdata->data.view_xx-r);gdata->data.fpx2=fminf(gdata->data.fpx2,gdata->data.view_xx+r);
    gdata->data.fpy1=fmaxf(gdata->data.fpy1,gdata->data.view_yy-r);gdata->data.fpy2=fminf(gdata->data.fpy2,gdata->data.view_yy+r);
  }

  // draw foods and preys:
  int foods_len = tdarray_length(gdata->data.foods);
  int preys_len = tdarray_length(gdata->data.preys);
  
  float food_scale = mode->const_food_scale ? 1.0f : gdata->data.gsc;

  const int food_mode = mode != usrs->modes;
  const bool classic_food = classic_food_on(usrs, mode);
  const food_color_range* range = &usrs->food_colors[food_mode];
  const bool sync_colors = range->enabled && !range->random && range->count >= 1 && range->count <= FOOD_COLOR_LIMIT;
  const float food_speed = effect_speed(usrs->food_flicker_interval[food_mode], FOOD_FLICKER_DEFAULT, FOOD_FLICKER_MIN, FOOD_FLICKER_MAX);
  const double shared_phase = (double)gdata->data.fr / 13 * food_speed;
  vec3s shared_food_color = {0};
  if (sync_colors) food_color_sample(range, 0, shared_phase / PI2, shared_food_color.raw);
  const float shared_food_flash = sync_colors ? .5 + .5 * cos(shared_phase) : 0;
  {
    for (int i = foods_len - 1; i >= 0; i--) {
      food* fo = gdata->data.foods + i;

      if (!(server_incognito()&&server_incognito_view_stage()==2)&&user_settings_food_hidden(usrs->hide_food[food_mode],fo->sz)) continue;
      if (usrs->hotkeys[HOTKEY_BIG_FOOD].active && fo->sz < 10) continue;

      if (fo->rx >= gdata->data.fpx1 && fo->ry >= gdata->data.fpy1 &&
          fo->rx <= gdata->data.fpx2 && fo->ry <= gdata->data.fpy2) {
        float d =
            (classic_food ? classic_food_size(fo->cv2) : gdata->fsz[fo->cv2]) * food_scale * fo->rad * mode->food_scale;
        vec3s c = mode->uniform_food_color ? (vec3s){mode->food_color[0], mode->food_color[1], mode->food_color[2]} : gdata->cg_colors[fo->cv];
        if (sync_colors) c = shared_food_color;
        else food_color_sample(range, (uint32_t)fo->id, 0, c.raw);

        float fx =
            mww2 + gdata->data.gsc * (fo->rx - gdata->data.view_xx) - d * 0.5;
        float fy =
            mhh2 + gdata->data.gsc * (fo->ry - gdata->data.view_yy) - d * 0.5;

        fd_renderer_push(usr->r->fdr,
                         &(fd_instance){{fx, fy, d},
                                        (vec4s){c.r, c.g, c.b, fo->fr * usrs->food_opacity[mode != usrs->modes]},
                                        mode->food_flicker *
                                            (sync_colors ? shared_food_flash : .5f + .5f * cosf(fo->gfr / 13 * food_speed)),
                                        usrs->food_rotation[food_mode]?food_shape_rotation((uint32_t)fo->id):0,
                                        mode->food_type==FD_CUSTOM?(float)food_shape_library_tile((uint32_t)fo->id):-1});
      }
    }
  }

  for (int i = preys_len - 1; i >= 0; i--) {
    prey* pr = gdata->data.preys + i;
    if(user_settings_food_hidden(usrs->hide_food[food_mode],pr->sz))continue;
    float tx = pr->xx + pr->fx;
    float ty = pr->yy + pr->fy;
    float px = mww2 + gdata->data.gsc * (tx - gdata->data.view_xx);
    float py = mhh2 + gdata->data.gsc * (ty - gdata->data.view_yy);
    if (px >= -50 && py >= -50 && px <= mwwp50 && py <= mhhp50) {
      if (pr->eaten) {
        snake* o = get_snake(gdata, pr->ebid);
        float k = powf(pr->eaten_fr, 2);
        tx += (o->xx + o->fx + cosf(o->ang + o->fa) * (43 - k * 24) * (1 - k) -
               tx) *
              k;
        ty += (o->yy + o->fy + sinf(o->ang + o->fa) * (43 - k * 24) * (1 - k) -
               ty) *
              k;
        px = mww2 + gdata->data.gsc * (tx - gdata->data.view_xx);
        py = mhh2 + gdata->data.gsc * (ty - gdata->data.view_yy);
      }

      float d = (classic_food ? classic_prey_size(pr->cv2) : gdata->psz[pr->cv2]) * gdata->data.gsc * pr->rad;
      vec3s c = gdata->cg_colors[pr->cv];
      float fx = px - d * 0.5f;
      float fy = py - d * 0.5f;

      fd_renderer_push_p(usr->r->fdr,
                         &(fd_instance){{fx, fy, d},
                                        (vec4s){c.r, c.g, c.b, pr->fr * 0.75f},
                                        .5 + .5 * cosf(pr->gfr / 13),
                                        usrs->food_rotation[food_mode]?food_shape_rotation((uint32_t)pr->id):0,
                                        mode->food_type==FD_CUSTOM?(float)food_shape_library_tile((uint32_t)pr->id):-1});
    }
  }

  // draw snakes:
  int snakes_len = tdarray_length(gdata->data.snakes);
  for (int i = snakes_len - 1; i >= 0; i--) {
    snake* o = gdata->data.snakes + i;
    if(gdata->data.local_world&&o->local_dormant)continue;
    snake_skin_sanitize(o); // Includes legacy replay data before any palette lookup.
    int iiv = false;

    int pts_len = tdarray_length(o->pts);
    for (int j = pts_len - 1; j >= 0; j--) {
      body_part* po = o->pts + j;
      float px = po->xx + po->fx;
      float py = po->yy + po->fy;

      if (px >= gdata->data.bpx1 && py >= gdata->data.bpy1 &&
          px <= gdata->data.bpx2 && py <= gdata->data.bpy2) {
        iiv = true;
        break;
      }
    }
    if (o->iiv != iiv) {
      o->iiv = iiv;
      if (iiv) o->ehang = o->wehang = o->ang;
    }
  }

  // The gameplay mode whose Cosmetic Fun settings count: 0 Normal, 1 Assist.
  int fun_mode = mode == usrs->modes ? 0 : 1;
  gore_draw(env, fun_mode, mww2, mhh2);
  igPushFont(
      usr->imgui_data.mono_font[usrs->snake_names_font_size],
      usr->imgui_data.mono_font[usrs->snake_names_font_size]->LegacySize);
  for (int i = snakes_len - 1; i >= 0; i--) {
    snake* actual = gdata->data.snakes + i;
    const char* recording_skin=actual->id==gdata->data.snake_id?killcam_recording_skin(env):NULL;
    snake recorded;
    bool replace_skin=false;
    if(recording_skin)replace_skin=recording_skin_copy(gdata,usrs,actual,&recorded);
    for(int skin_pass=0;skin_pass<(replace_skin?2:1);skin_pass++) {
    // Work on a copy for capture; live snake state and network identity stay intact.
    snake* o=skin_pass?&recorded:actual;
    if(replace_skin){usr->r->recording_skin=true;renderer_recording_mode(usr->r,skin_pass?2:1);}
    ImDrawList* skin_draw=igGetWindowDrawList();int skin_first=skin_draw->VtxBuffer.Size;
    int sct = o->sct + o->rsc;

    if (o->iiv) {
      float hx = o->xx + o->fx;
      float hy = o->yy + o->fy;
      float px = hx;
      float py = hy;
      float a = o->alive_amt * (1 - o->dead_amt);

      bool is_friend = user_settings_friend_matches(usrs, o->nk);
      bool is_clanmate = ui_social_clanmate_snake(env,o->id);
      char social_tag[80];
      bool fake_self = o->id == gdata->data.snake_id && server_incognito() && server_incognito_view_stage() == 2;
      bool social_tagged = !fake_self && ui_social_snake_tag(env,o->id,social_tag,sizeof(social_tag));
      // Marked with the Fake Detected or Attack clan signal: a purple [FAKE] or a red [TARGET]
      // before the name, shown whatever the name settings.
      int clan_marks=ui_social_snake_marks(env,o->id);bool is_fake=clan_marks!=0;
    bool is_enemy = user_settings_enemy_matches(usrs, o->nk);
    // old render method: names were drawn whenever these held; Hide UI now takes them off too.
    // if (usrs->hotkeys[HOTKEY_SHOW_NAMES].active || is_friend || is_clanmate || social_tagged) {
    if ((!usrs->hide_ui_hotkey.active || usrs->hide_ui_hotkey.mode == HIDE_UI_PARTLY) && (usrs->hotkeys[HOTKEY_SHOW_NAMES].active || is_friend || is_clanmate || social_tagged || is_fake)) {
        int score = game_score(gdata, sct, o->fam);
        score = GLM_MIN(GLM_MAX(score, 0), 999999);
        double score_rep = score / 1000.0;
        bool multi_color = false;
        if (o->cusk && o->cusk_len > 1)
          for (int c = 1; c < o->cusk_len; c++)
            if (o->cusk_data[c] != o->cusk_data[0]) multi_color = true;
        size_t nick_len = strlen(o->nk);
        // Server-name sanitizing represents the safe "(bot)" suffix as "?bot?".
        bool bot_named = nick_len >= 5 &&
                         (strcmp(o->nk + nick_len - 5, "(bot)") == 0 ||
                          strcmp(o->nk + nick_len - 5, "?bot?") == 0);
        if (usrs->bot_detection && o->id != gdata->data.snake_id &&
            bot_named && o->tsp > o->fsp && multi_color)
          o->fake_bot_detected = true;
        bool fake_bot = o->fake_bot_detected;
        char display_name[MAX_NICKNAME_LEN + 5] = {0};
        snprintf(display_name, sizeof(display_name), "%s%s",
                 fake_bot ? "[!] " : "", o->nk);
        if(strspn(display_name," \t")==strlen(display_name))display_name[0]=0;
        char nk_label_buff[MAX_NICKNAME_LEN + 1 + 7 + 5] = {0};
        char score_rep_str[9] = {0};
        sprintf(score_rep_str, "%s%.1fK", display_name[0]?" ":"", score_rep);
        sprintf(nk_label_buff, "%s%s", display_name, score_rep_str);

        if (o->id != gdata->data.snake_id) {
          float ntx = o->xx + o->fx;
          float nty = o->yy + o->fy;

          ImVec2 tsize;
          ImVec2 nsize;
          igCalcTextSize(&nsize, display_name, NULL, false, -1);
          igCalcTextSize(&tsize, nk_label_buff, NULL, false, -1);
          ImVec2 tag_size={0,0};if(social_tagged)igCalcTextSize(&tag_size,social_tag,NULL,false,-1);
          float tag_gap=social_tagged&&(display_name[0]||usrs->snake_scores)?4:0;
          const char* mark_tags[2]={LocalizeText("TEXT_SIGNAL_FAKE_TAG"),LocalizeText("TEXT_SIGNAL_TARGET_TAG")};
          ImVec2 mark_sizes[2]={{0,0},{0,0}},fake_size={0,0};const float fake_gap=8;
          for(int k=0;k<2;k++)if(clan_marks&1<<k){igCalcTextSize(&mark_sizes[k],mark_tags[k],NULL,false,-1);fake_size.x+=mark_sizes[k].x+fake_gap;}

          ntx = mww2 + (ntx - gdata->data.view_xx) * gdata->data.gsc;
          nty = mhh2 + (nty - gdata->data.view_yy) * gdata->data.gsc;

          vec3s* scolor =
              gdata->cg_colors +
              (o->cusk ? o->cusk_data[0] : gdata->default_skins[o->cv][1]);

          vec3 ncolor;
          glm_vec3_lerp((float*)scolor, (vec3){1, 1, 1}, mode->player_names_outline ? 0.7f : 0.6f, ncolor);
          vec3 lcolor;
          glm_vec3_lerp((float*)scolor, (vec3){1, 1, 1}, mode->player_names_outline ? 0.8f : 0.7f, lcolor);
          if (usrs->uniform_nick_color)
            glm_vec3_copy(usrs->uniform_nick_color_value, ncolor);
          if (is_friend&&!social_tagged) glm_vec3_copy((vec3){0.35f, 1.0f, 0.35f}, ncolor);
          else if (is_enemy) glm_vec3_copy((vec3){1.0f, 0.25f, 0.25f}, ncolor);

          ntx = ntx - ((usrs->snake_scores ? tsize.x : nsize.x)+tag_size.x+tag_gap+fake_size.x) * 0.5f;
          nty = nty + 32 + 11 * o->sc * gdata->data.gsc;
          for(int k=0;k<2;k++)if(clan_marks&1<<k){
            // In the signal's own colour (Fake Detected purple, Attack red), as every other signal mark (2026-11-23).
            uint32_t packed=ui_social_signal_color(k?5:4);ImVec4 colour={(packed&255)/255.f,((packed>>8)&255)/255.f,((packed>>16)&255)/255.f,1}; // ABGR
            const ImVec4 back[2]={{colour.x*.45f,colour.y*.45f,colour.z*.45f,.6f*a},{colour.x*.45f,colour.y*.45f,colour.z*.45f,.6f*a}},front[2]={{colour.x,colour.y,colour.z,a},{colour.x,colour.y,colour.z,a}};
            ImDrawList_AddRectFilled(igGetWindowDrawList(),(ImVec2){ntx-3,nty-2},(ImVec2){ntx+mark_sizes[k].x+3,nty+mark_sizes[k].y+2},igColorConvertFloat4ToU32(back[k]),3,0);
            ImDrawList_AddText_Vec2(igGetWindowDrawList(),(ImVec2){ntx,nty},igColorConvertFloat4ToU32(front[k]),mark_tags[k],NULL);ntx+=mark_sizes[k].x+fake_gap;
          }
          if(social_tagged){
            ImDrawList_AddRectFilled(igGetWindowDrawList(),(ImVec2){ntx-3,nty-2},(ImVec2){ntx+tag_size.x,nty+tag_size.y+2},igColorConvertFloat4ToU32((ImVec4){.05f,.45f,.12f,.45f*a}),3,0);
            ImDrawList_AddText_Vec2(igGetWindowDrawList(),(ImVec2){ntx,nty},igColorConvertFloat4ToU32((ImVec4){.3f,1,.4f,a}),social_tag,NULL);ntx+=tag_size.x+tag_gap;
          }

          if (mode->player_names_outline) {
            for (int x = -1; x <= 1; x++) {
              for (int y = -1; y <= 1; y++) {
                if (x == 0 && y == 0) continue;
                ImDrawList_AddText_Vec2(
                    igGetWindowDrawList(), (ImVec2){ntx + x, nty + y},
                    igColorConvertFloat4ToU32((ImVec4){0, 0, 0, a}), display_name,
                    NULL);
              }
            }

            if (usrs->snake_scores) {
              for (int x = -1; x <= 1; x++) {
                for (int y = -1; y <= 1; y++) {
                  ImDrawList_AddText_Vec2(
                      igGetWindowDrawList(),
                      (ImVec2){ntx + nsize.x + x, nty + y},
                      igColorConvertFloat4ToU32((ImVec4){0, 0, 0, a}),
                      score_rep_str, NULL);
                }
              }
            }
          }

          if (fake_bot) {
            ImVec2 warning_size;
            igCalcTextSize(&warning_size, "[!] ", NULL, false, -1);
            ImDrawList_AddText_Vec2(
                igGetWindowDrawList(), (ImVec2){ntx, nty},
                igColorConvertFloat4ToU32(
                    (ImVec4){1.0f, 0.2f, 0.2f,
                              mode->player_names_outline ? a : 0.5f * a}),
                "[!] ", NULL);
            ImDrawList_AddText_Vec2(
                igGetWindowDrawList(), (ImVec2){ntx + warning_size.x, nty},
                igColorConvertFloat4ToU32(
                    (ImVec4){ncolor[0], ncolor[1], ncolor[2],
                              mode->player_names_outline ? a : 0.5f * a}),
                o->nk, NULL);
          } else {
            ImDrawList_AddText_Vec2(
                igGetWindowDrawList(), (ImVec2){ntx, nty},
                igColorConvertFloat4ToU32(
                    (ImVec4){ncolor[0], ncolor[1], ncolor[2],
                              mode->player_names_outline ? a : 0.5f * a}),
                display_name, NULL);
          }

          if (usrs->snake_scores) {
            igPushFont(
                usr->imgui_data.mono_font_bold[usrs->snake_names_font_size],
                usr->imgui_data.mono_font_bold[usrs->snake_names_font_size]
                    ->LegacySize);
            ImDrawList_AddText_Vec2(
                igGetWindowDrawList(), (ImVec2){ntx + nsize.x, nty},
                igColorConvertFloat4ToU32(
                    (ImVec4){lcolor[0], lcolor[1], lcolor[2], mode->player_names_outline ? a : 0.7f * a}),
                score_rep_str, NULL);
            igPopFont();
          }
        }
      }

      // Names remain readable; transparency applies only to the snake.
      bool assist_active = usrs->hotkeys[HOTKEY_ASSIST].active;
      float transparency = assist_active ? usrs->assist_skin_transparency
                                         : usrs->normal_skin_transparency;
      int transparency_mode = assist_active ? usrs->assist_transparency_mode
                                             : usrs->normal_transparency_mode;
      bool is_me = o->id == gdata->data.snake_id;
      // Decided by the setting alone: the spawn/death fade also lowers alpha
      // and must not switch how a snake is drawn for those few frames.
      bool uniform_alpha = false;
      if (transparency_mode == 2 ||
          (transparency_mode == 0 && !is_me) ||
          (transparency_mode == 1 && is_me)) {
        a *= transparency;
        uniform_alpha = transparency < 0.999f;
      }

      if (sct >= 2) {
        float fang = o->ehang;
        float ssc = o->sc;
        float lsz = 29 * ssc;
        float rl = o->cfl;
        int pts_len = tdarray_length(o->pts);
        int po_i = pts_len - 1;

        lsz *= .5;
        float ix1 = 0, iy1 = 0, ix2 = 0, iy2 = 0, ax1 = 0, ay1 = 0, ax2 = 0,
              ay2 = 0, cx2 = 0, cy2 = 0, pax1 = 0, pay1 = 0;
        int bp = 0;
        px = hx;
        py = hy;
        ax2 = px;
        ay2 = py;
        float ax = px;
        float ay = py;
        bp = 0;
        float px2 = 0, py2 = 0;
        float px3 = 0, py3 = 0;
        int po2_i = 0, po3_i = 0;
        int lpo_i = 0;
        float d = 0, d2 = 0;
        float dx = 0, dy = 0;
        float d3 = 0;
        float tx = 0, ty = 0;
        float ox = 0, oy = 0;
        float rx = 0, ry = 0;
        tx = 0;
        ty = 0;
        float j = 0, k = 0, l = 0, m = 0;
        float j2 = 0;
        float k2 = 0;
        float irl = 0;
        float wk = 0;
        float wwk = 0;
        float nkr = 0;
        float msl = o->msl;
        float mct = 6 / (mode->qsm * o->sep / 6.0f);

        float omct = mct;
        float rmct = 1 / mct;
        float sep = msl / mct;
        int ll = 0;
        po_i = pts_len - 1;
        px = o->pts[po_i].xx + o->pts[po_i].fx;
        py = o->pts[po_i].yy + o->pts[po_i].fy;
        d = sqrtf(powf(hx - px, 2) + powf(hy - py, 2));
        dx = (hx - px) / d;
        dy = (hy - py) / d;
        nkr = d / msl;
        int gpt_i, lgpt_i;
        int gpt2_i, lgpt2_i;
        int gpo_i;
        int q = 0;
        po3_i = pts_len - 2;
        po2_i = pts_len - 1;
        px = hx;
        py = hy;
        px2 = o->pts[po2_i].xx + o->pts[po2_i].fx;
        py2 = o->pts[po2_i].yy + o->pts[po2_i].fy;

        if (po3_i >= 0) {
          px3 = o->pts[po3_i].xx + o->pts[po3_i].fx;
          py3 = o->pts[po3_i].yy + o->pts[po3_i].fy;
        }
        if (d > msl) {
          px = px2 + dx * msl;
          py = py2 + dy * msl;
        }
        ax1 = px + (px2 - px) * .5;
        ay1 = py + (py2 - py) * .5;
        if (nkr < 1) {
          ax1 += (px - ax1) * (1 - nkr);
          ay1 += (py - ay1) * (1 - nkr);
        }
        ax2 = px3 + (px2 - px3) * .5;
        ay2 = py3 + (py2 - py3) * .5;
        d2 = sqrtf(powf(hx - ax1, 2) + powf(hy - ay1, 2));
        k = sep;
        m = 1;
        gpt_i = arp(o, q, hx, hy);
        q++;
        o->gptz[gpt_i].d = 0;
        lgpt_i = gpt_i;
        wk++;
        while (k < d2) {
          tx = hx - m * dx * sep;
          ty = hy - m * dy * sep;
          gpt_i = arp(o, q, tx, ty);
          q++;
          d = sep;
          o->gptz[gpt_i].d = d;
          lgpt_i = gpt_i;
          wk++;
          if (ll == 1) {
            ll = 2;
            break;
          }
          rl -= rmct;
          if (rl <= 0) {
            ll = 1;
            m += (rmct + rl) / rmct;
            k += sep * (rmct + rl) / rmct;
          } else {
            m++;
            k += sep;
          }
        }
        irl = (k - d2) / msl;
        if (ll <= 1) {
          if (rl >= -1E-4 && rl <= 0) rl = 0;
          if (rl >= 0 || ll == 1) {
            if (nkr < 1) {
              px2 += (ax2 - px2) * .5 * (1 - nkr);
              py2 += (ay2 - py2) * .5 * (1 - nkr);
            }
            m = .5 + nkr - d2 / msl;
            while (irl >= 0 && irl < m) {
              k = irl / m;
              ix1 = ax1 + (px2 - ax1) * k;
              iy1 = ay1 + (py2 - ay1) * k;
              ix2 = px2 + (ax2 - px2) * k;
              iy2 = py2 + (ay2 - py2) * k;
              rx = ix1 + (ix2 - ix1) * k;
              ry = iy1 + (iy2 - iy1) * k;
              gpt_i = arp(o, q, rx, ry);
              q++;
              d = sqrtf(powf(o->gptz[gpt_i].xx - o->gptz[lgpt_i].xx, 2) +
                        powf(o->gptz[gpt_i].yy - o->gptz[lgpt_i].yy, 2));
              o->gptz[gpt_i].d = d;
              lgpt_i = gpt_i;
              wk++;
              if (ll == 1) {
                ll = 2;
                break;
              }
              rl -= rmct;
              if (rl <= 0) {
                ll = 1;
                irl += rmct + rl;
                rl = 0;
              } else
                irl += rmct;
            }
            irl -= m;
          }
          if (rl >= -1E-4 && rl <= 0) rl = 0;
        }
        int lj = tdarray_length(o->pts);
        pts_len = tdarray_length(o->pts);
        bool wsirl = false;
        if (ll <= 1) {
          wsirl = false;
          if (rl >= 0 || ll == 1) {
            float rmr = 0;
            po_i = lj - 1;
            for (j = pts_len - 1; j >= 2; j--) {
              lj = j;
              lpo_i = po_i;
              po3_i = (int)(j - 2);
              po2_i = (int)(j - 1);
              po_i = (int)j;
              px = o->pts[po_i].xx + o->pts[po_i].fx;
              py = o->pts[po_i].yy + o->pts[po_i].fy;
              px2 = o->pts[po2_i].xx + o->pts[po2_i].fx;
              py2 = o->pts[po2_i].yy + o->pts[po2_i].fy;
              px3 = o->pts[po3_i].xx + o->pts[po3_i].fx;
              py3 = o->pts[po3_i].yy + o->pts[po3_i].fy;
              ax1 = px + (px2 - px) * .5;
              ay1 = py + (py2 - py) * .5;
              ax2 = px2 + (px3 - px2) * .5;
              ay2 = py2 + (py3 - py2) * .5;
              m = o->pts[po_i].ltn + o->pts[po_i].fltn;
              wwk = omct * 2 + 2;
              if (o->pts[po_i].smu != o->pts[lpo_i].smu ||
                  o->pts[po_i].fsmu != o->pts[lpo_i].fsmu) {
                irl *= (o->pts[lpo_i].smu + o->pts[lpo_i].fsmu) /
                       (o->pts[po_i].smu + o->pts[po_i].fsmu);
                mct = omct * (o->pts[po_i].smu + o->pts[po_i].fsmu);
                rmct = 1 / mct;
                sep = msl / mct;
              }
              rl -= rmr * rmct;
              while (irl < m) {
                k = irl / m;
                ix1 = ax1 + (px2 - ax1) * k;
                iy1 = ay1 + (py2 - ay1) * k;
                ix2 = px2 + (ax2 - px2) * k;
                iy2 = py2 + (ay2 - py2) * k;
                rx = ix1 + (ix2 - ix1) * k;
                ry = iy1 + (iy2 - iy1) * k;
                gpt_i = arp(o, q, rx, ry);
                q++;
                if (wk <= wwk) {
                  d = sqrtf(powf(o->gptz[gpt_i].xx - o->gptz[lgpt_i].xx, 2) +
                            powf(o->gptz[gpt_i].yy - o->gptz[lgpt_i].yy, 2));
                  o->gptz[gpt_i].d = d;
                  lgpt_i = gpt_i;
                  wk++;
                }
                if (ll == 1) {
                  ll = 2;
                  j = -9999;
                  break;
                }
                rl -= rmct;
                if (rl <= 0) {
                  ll = 1;
                  irl += rmct + rl;
                } else
                  irl += rmct;
              }
              irl -= m;
              rmr = irl / rmct;
              rl += irl;
              wsirl = true;
            }
          }
          if (wsirl) rl -= irl;
        }
        if (ll <= 1) {
          if (rl >= -1E-4 && rl <= 0) rl = 0;
          if (rl >= 0 || ll == 1) {
            po_i = (int)(lj - 1);
            po2_i = (int)(lj - 2);
            if (po_i >= 0) {
              px = o->pts[po_i].xx + o->pts[po_i].fx;
              py = o->pts[po_i].yy + o->pts[po_i].fy;
            }
            px2 = o->pts[po2_i].xx + o->pts[po2_i].fx;
            py2 = o->pts[po2_i].yy + o->pts[po2_i].fy;
            while (rl >= 0 || ll == 1) {
              rx = px2 - (px - px2) * (irl - .5);
              ry = py2 - (py - py2) * (irl - .5);
              gpt_i = arp(o, q, rx, ry);
              q++;
              if (wk <= wwk) {
                d = sqrtf(powf(o->gptz[gpt_i].xx - o->gptz[lgpt_i].xx, 2) +
                          powf(o->gptz[gpt_i].yy - o->gptz[lgpt_i].yy, 2));
                o->gptz[gpt_i].d = d;
                lgpt_i = gpt_i;
                wk++;
              }
              if (ll == 1) {
                ll = 2;
                j = -9999;
                break;
              }
              rl -= rmct;
              if (rl <= 0) {
                ll = 1;
                irl += rmct + rl;
              } else
                irl += rmct;
              if (rl >= -1E-4 && rl <= 0) rl = 0;
            }
          }
        }
        k = wk - 1;
        int gptz_len = tdarray_length(o->gptz);
        if (k >= gptz_len) k = gptz_len;

        if (k >= 3) {
          d3 = 0;
          for (j = 0; j < k - 1; j++) {
            gpt_i = j;
            d3 += o->gptz[gpt_i].d;
          }
          lgpt_i = 0;
          lgpt2_i = 0;
          m = d3 / (k - 2);
          j = 1;
          j2 = 1;
          float v = m;
          for (j = 0; j < k; j++) {
            o->gptz[(int)j].ox = o->gptz[(int)j].xx;
            o->gptz[(int)j].oy = o->gptz[(int)j].yy;
          }
          for (j = 1; j < k; j++) {
            gpt_i = j;
            while (true) {
              gpt2_i = j2;
              if (v < o->gptz[gpt2_i].d) {
                o->gptz[gpt_i].xx = o->gptz[lgpt2_i].ox +
                                    (o->gptz[gpt2_i].ox - o->gptz[lgpt2_i].ox) *
                                        v / o->gptz[gpt2_i].d;
                o->gptz[gpt_i].yy = o->gptz[lgpt2_i].oy +
                                    (o->gptz[gpt2_i].oy - o->gptz[lgpt2_i].oy) *
                                        v / o->gptz[gpt2_i].d;
                o->gptz[gpt_i].xx +=
                    (o->gptz[gpt_i].ox - o->gptz[gpt_i].xx) * powf(j / k, 2);
                o->gptz[gpt_i].yy +=
                    (o->gptz[gpt_i].oy - o->gptz[gpt_i].yy) * powf(j / k, 2);
                v += m;
                break;
              } else {
                v -= o->gptz[gpt2_i].d;
                lgpt2_i = gpt2_i;
                j2++;
                if (j2 >= k) {
                  j = k + 1;
                  break;
                }
              }
            }
            lgpt_i = gpt_i;
          }
        }

        float lpx = 0, lpy = 0;
        for (j = 0; j < q; j++) {
          px = o->gptz[(int)j].xx;
          py = o->gptz[(int)j].yy;
          gdata->data.pbx[bp] = px;
          gdata->data.pby[bp] = py;
          gdata->data.pba[bp] = 0;

          // old render method: a segment in view was flagged and the flag
          // was never cleared, so every index once seen stayed "visible" for
          // the rest of the game and segments far off screen were still built
          // and submitted.
          // if (px >= gdata->data.bpx1 && py >= gdata->data.bpy1 &&
          //     px <= gdata->data.bpx2 && py <= gdata->data.bpy2)
          //   gdata->data.pbu[bp] = 2;
          // The flag is now set either way. The view's margin (84) suits a
          // small snake; a big one's body, shadow and boost glow reach
          // further, so the margin grows with the snake's size.
          float reach = 40 * o->sc;
          gdata->data.pbu[bp] =
              px >= gdata->data.bpx1 - reach && py >= gdata->data.bpy1 - reach &&
                      px <= gdata->data.bpx2 + reach && py <= gdata->data.bpy2 + reach
                  ? 2
                  : 0;

          if (bp >= 1) {
            tx = px - lpx;
            ty = py - lpy;
            gdata->data.pba[bp] = atan2f(ty, tx);
          }
          lpx = px;
          lpy = py;
          bp++;
        }

        if (q >= 2) {
          gdata->data.pba[0] = gdata->data.pba[1];
          o->wehang = gdata->data.pba[1] + PI;
        } else
          o->wehang = o->ang;

        // The spine: a white line from the centre of each drawn segment to
        // the next, over the body. Only the stretches on screen are stroked.
        bool own_snake = o->id == gdata->data.snake_id;
        bool assist_mode = usrs->hotkeys[HOTKEY_ASSIST].active;
        int spine_targets = assist_mode ? usrs->assist_spine_targets : usrs->normal_spine_targets;
        if ((assist_mode ? usrs->assist_snake_spine : usrs->normal_snake_spine) &&
            (spine_targets == SNAKE_SPINE_EVERYONE ||
             (spine_targets == SNAKE_SPINE_ME) == own_snake)) {
          ImDrawList* spine = igGetWindowDrawList();
          const float* spine_rgb=assist_mode?usrs->assist_spine_color:usrs->normal_spine_color;
          ImU32 spine_color = igColorConvertFloat4ToU32((ImVec4){spine_rgb[0],spine_rgb[1],spine_rgb[2],a});
          float spine_width = fmaxf(1.5f, gdata->data.gsc * lsz * .12f);
          bool stroking = false;
          // A margin of one body width keeps a line that enters the screen from starting at its edge.
          float spine_margin = gdata->data.gsc * lsz * 4 + 8;
          for (int s = 0; s < bp; s++) {
            float sx = ((gdata->data.pbx[s] - gdata->data.view_xx) * gdata->data.gsc) + mww2;
            float sy = ((gdata->data.pby[s] - gdata->data.view_yy) * gdata->data.gsc) + mhh2;
            if (fabsf(sx - mww2) <= mww2 + spine_margin && fabsf(sy - mhh2) <= mhh2 + spine_margin) {
              ImDrawList_PathLineTo(spine, (ImVec2){sx, sy});
              stroking = true;
            } else if (stroking) {
              ImDrawList_PathStroke(spine, spine_color, 0, spine_width);
              stroking = false;
            }
          }
          if (stroking) ImDrawList_PathStroke(spine, spine_color, 0, spine_width);
        }

        // Custom snake tag: the picture its player wears hangs from a rope tied behind the head, as NTL MOD
        // hangs its tags: the rope is TAG_ROPE_POINTS points that each pull outwards from the one before, on a
        // spring and with drag, never further apart than a step, so it trails behind and swings as the snake
        // turns; the picture hangs from its end, turns after it and casts a soft shadow. Its author set how far
        // back it hangs, its size and how it is turned; unturned, the picture's right side looks towards the
        // head. Shown with the accessories.
        float tag_turn = 0, tag_scale = 1, tag_back = 3.4f;
        // Show Snake Tags, under Show Accessories, for this mode.
        bool tags_shown = mode->show_accessories && usrs->show_snake_tags[mode == usrs->modes ? 0 : 1];
        const uint32_t* tag_pixels = tags_shown && bp >= 3 ? ui_social_snake_custom_tag(env, o->id, &tag_turn, &tag_scale, &tag_back) : NULL;
        // Or the NTL MOD tag its skin data names, on a rope in that tag's own two colours.
        unsigned rope_rgb = 0x73e6db, rope_inner = 0xf0fffd;
        if (!tag_pixels && tags_shown && bp >= 3 && o->ntl_tag >= 0) {
          tag_pixels = ui_ntl_tag_pixels(o->ntl_tag, &rope_rgb);
          rope_inner = ui_ntl_tag_rope_inner(o->ntl_tag);
          tag_turn = 0;
          tag_scale = NTL_TAG_SCALE / 100.0f;
          tag_back = 3.4f;
        }
        if (!tag_pixels) o->tag_rope_set = false;
        if (tag_pixels) {
          enum { N = TAG_ROPE_POINTS };
          float zoom = gdata->data.gsc, side = lsz * 1.5f * tag_scale, knot_x, knot_y, angle;
          // The knot 8 of the snake's scale behind the head's middle (NTL's), the rope long enough for the
          // picture's centre to lie tag_back body widths behind the head.
          float knot_at = 8 * ssc, length = fmaxf(lsz * tag_back - side * .5f - knot_at, lsz * .6f), seg = length / (N - 1);
          body_point(gdata, bp, knot_at, &knot_x, &knot_y, &angle);
          float* rx = o->tag_rope_x, *ry = o->tag_rope_y, *vx = o->tag_rope_vx, *vy = o->tag_rope_vy;
          // Laid out straight along the body at first, and again after a jump (a new view, a respawn).
          float jump_x = knot_x - rx[0], jump_y = knot_y - ry[0];
          if (!o->tag_rope_set || jump_x * jump_x + jump_y * jump_y > (length * 4) * (length * 4)) {
            for (int j = 0; j < N; j++) {
              float bx, by, ba;
              body_point(gdata, bp, knot_at + j * seg, &bx, &by, &ba);
              rx[j] = o->tag_shown_x[j] = bx;
              ry[j] = o->tag_shown_y[j] = by;
              vx[j] = vy[j] = 0;
            }
            o->tag_picture_turn = angle;
            o->tag_rope_time = 0;
            o->tag_rope_set = true;
          }
          rx[0] = knot_x;
          ry[0] = knot_y;
          // Stepped 60 times a second (NTL's constants for a 16.7 ms frame), at most 4 steps a frame.
          float frame_ms = gdata->data.vfr * 8;
          o->tag_rope_time = fminf(o->tag_rope_time + frame_ms, 4 * 16.667f);
          while (o->tag_rope_time >= 16.667f) {
            o->tag_rope_time -= 16.667f;
            for (int j = 1; j < N; j++) {
              float dx = rx[j] - rx[j - 1], dy = ry[j] - ry[j - 1], a = atan2f(dy, dx);
              float goal_x = rx[j - 1] + cosf(a) * seg * .833f, goal_y = ry[j - 1] + sinf(a) * seg * .833f;
              vx[j] += .0833f * (goal_x - rx[j]);
              vy[j] += .0833f * (goal_y - ry[j]);
              rx[j] += vx[j];
              ry[j] += vy[j];
              vx[j] *= .838f;
              vy[j] *= .838f;
              dx = rx[j] - rx[j - 1];
              dy = ry[j] - ry[j - 1];
              float apart = sqrtf(dx * dx + dy * dy);
              if (apart > seg) {
                rx[j] = rx[j - 1] + dx * seg / apart;
                ry[j] = ry[j - 1] + dy * seg / apart;
              }
            }
          }
          // Eased for drawing, so that it moves smoothly between steps at any frame rate.
          float ease = 1 - powf(1 - .248f, frame_ms / 16.667f);
          o->tag_shown_x[0] = rx[0];
          o->tag_shown_y[0] = ry[0];
          for (int j = 1; j < N; j++) {
            o->tag_shown_x[j] += (rx[j] - o->tag_shown_x[j]) * ease;
            o->tag_shown_y[j] += (ry[j] - o->tag_shown_y[j]) * ease;
          }
          float* sx = o->tag_shown_x, *sy = o->tag_shown_y;
          // The picture turns after the rope's end, away from the head.
          float end_angle = atan2f(sy[N - 1] - sy[N - 2], sx[N - 1] - sx[N - 2]), behind = end_angle - o->tag_picture_turn;
          while (behind > PI) behind -= PI2;
          while (behind < -PI) behind += PI2;
          o->tag_picture_turn += behind * (1 - powf(1 - .15f, frame_ms / 16.667f));
          float tag_angle = o->tag_picture_turn;
          float tag_x = sx[N - 1] + cosf(tag_angle) * side * .45f, tag_y = sy[N - 1] + sinf(tag_angle) * side * .45f;
          float cx = mww2 + (tag_x - gdata->data.view_xx) * zoom, cy = mhh2 + (tag_y - gdata->data.view_yy) * zoom;
          float reach = (length + side * 2) * zoom;
          if (fabsf(cx - mww2) <= mww2 + reach && fabsf(cy - mhh2) <= mhh2 + reach) {
            ImDrawList* tag_draw = igGetWindowDrawList();
            // The rope: smoothed through its points, an outer line in its colour and, over it, the inner
            // colour at half strength, thinner and thinner (NTL's 5, 4, 3 and 2 of the snake's scale).
            float unit = ssc * zoom;
            ImU32 outer = igColorConvertFloat4ToU32((ImVec4){(rope_rgb >> 16 & 255) / 255.f, (rope_rgb >> 8 & 255) / 255.f, (rope_rgb & 255) / 255.f, a});
            ImU32 inner = igColorConvertFloat4ToU32((ImVec4){(rope_inner >> 16 & 255) / 255.f, (rope_inner >> 8 & 255) / 255.f, (rope_inner & 255) / 255.f, a * .5f});
#define TAG_ROPE_AT(j) ((ImVec2){mww2 + (sx[j] - gdata->data.view_xx) * zoom, mhh2 + (sy[j] - gdata->data.view_yy) * zoom})
            for (int layer = 0; layer < 4; layer++) {
              ImDrawList_PathLineTo(tag_draw, TAG_ROPE_AT(N - 1));
              for (int j = N - 2; j >= 1; j--) {
                ImVec2 p = TAG_ROPE_AT(j), q = TAG_ROPE_AT(j - 1);
                ImDrawList_PathBezierQuadraticCurveTo(tag_draw, p, (ImVec2){(p.x + q.x) * .5f, (p.y + q.y) * .5f}, 0);
              }
              ImDrawList_PathLineTo(tag_draw, TAG_ROPE_AT(0));
              ImDrawList_PathStroke(tag_draw, layer ? inner : outer, 0, fmaxf(layer ? 1 : 1.5f, (5 - layer) * unit));
            }
            ImDrawList_AddCircleFilled(tag_draw, TAG_ROPE_AT(0), fmaxf(1.5f, 2.5f * unit), outer, 0);
#undef TAG_ROPE_AT
            // Turned as the author chose; the picture's lower side to the right of where it looks.
            tag_angle += tag_turn * (PI / 180);
            float fx = -cosf(tag_angle), fy = -sinf(tag_angle), dx = -fy, dy = fx, half = side * zoom * .5f;
            // A soft black shadow around it (NTL draws its tags with a blurred shadow), then the picture.
            for (int layer = 3; layer >= 0; layer--) {
              float grow = layer ? 1 + layer * .06f : 1, h = half * grow;
              ImU32 tint = layer ? igColorConvertFloat4ToU32((ImVec4){0, 0, 0, a * .16f}) : igColorConvertFloat4ToU32((ImVec4){1, 1, 1, a});
              picture_atlas_draw_quad(tag_draw, tag_pixels, 64, 64,
                                      (ImVec2){cx - fx * h - dx * h, cy - fy * h - dy * h}, (ImVec2){cx + fx * h - dx * h, cy + fy * h - dy * h},
                                      (ImVec2){cx + fx * h + dx * h, cy + fy * h + dy * h}, (ImVec2){cx - fx * h + dx * h, cy - fy * h + dy * h}, tint);
            }
          }
        }

        // Gore: where this snake dies, its remains stay.
        if (o->dead && !o->gore_marked && bp >= 2) {
          o->gore_marked = true;
          if (usrs->gore[fun_mode]) gore_note(gdata, o, bp, lsz);
        }
        // Limbs: pairs of legs along the body, drawn first so that the body lies over where they join it.
        // Each swings forwards and back, the two of a pair in turn and every pair a little after the one
        // before it, at the pace the snake is going.
        if (usrs->limbs[fun_mode] && bp >= 3) {
          o->limb_phase += gdata->data.vfr * o->sp * .011f * usrs->limb_speed[fun_mode];
          if (o->limb_phase > PI2 * 64) o->limb_phase -= PI2 * 64;
          int style = usrs->limb_style[fun_mode];
          float zoom = gdata->data.gsc, size = lsz * usrs->limb_size[fun_mode] * zoom;
          // The first pair a little behind the head, the next ones limb_spacing body widths apart.
          float gone = 0, next = lsz * 2.4f, apart = usrs->limb_spacing[fun_mode] * lsz * 2;
          int pairs = 0;
          for (int s = 1; s < bp && pairs < usrs->limb_pairs[fun_mode]; s++) {
            float step_x = gdata->data.pbx[s] - gdata->data.pbx[s - 1], step_y = gdata->data.pby[s] - gdata->data.pby[s - 1];
            gone += sqrtf(step_x * step_x + step_y * step_y);
            if (gone < next) continue;
            next += apart;
            pairs++;
            if (gdata->data.pbu[s] < 1) continue;
            // Towards the head, and to the snake's side.
            float fx = -cosf(gdata->data.pba[s]), fy = -sinf(gdata->data.pba[s]);
            float px0 = mww2 + (gdata->data.pbx[s] - gdata->data.view_xx) * zoom, py0 = mhh2 + (gdata->data.pby[s] - gdata->data.view_yy) * zoom;
            for (int side = -1; side <= 1; side += 2) {
              float nx = -fy * side, ny = fx * side;
              float phase = o->limb_phase + pairs * 1.3f + (side > 0 ? PI : 0), swing = sinf(phase) * .65f;
              // The leg points to the side, swung towards the head or the tail.
              float dx = nx * cosf(swing) + fx * sinf(swing), dy = ny * cosf(swing) + fy * sinf(swing);
              float hip_x = px0 + nx * lsz * zoom * .45f, hip_y = py0 + ny * lsz * zoom * .45f;
              // The lower half goes on from the knee, turned back towards the tail by the knee's bend.
#define LIMB_TURN(bend) float ex = nx * cosf(swing - (bend)) + fx * sinf(swing - (bend)), ey = ny * cosf(swing - (bend)) + fy * sinf(swing - (bend))
              if (style == LIMB_WHEELS) {
                // A wheel lying beside the body on a short axle, its spokes turning as the snake goes.
                float wx = hip_x + nx * size * .95f, wy = hip_y + ny * size * .95f, spin = o->limb_phase * 2;
                fun_bar(usr, hip_x, hip_y, wx, wy, size * .13f, (vec4s){.45f, .46f, .5f, a});
                fun_dot(usr, wx, wy, size * .8f, (vec4s){.09f, .09f, .1f, a});
                fun_dot(usr, wx, wy, size * .54f, (vec4s){.74f, .76f, .8f, a});
                for (int spoke = 0; spoke < 3; spoke++) {
                  float sx = cosf(spin + spoke * PI / 3) * size * .46f, sy = sinf(spin + spoke * PI / 3) * size * .46f;
                  fun_bar(usr, wx - sx, wy - sy, wx + sx, wy + sy, size * .06f, (vec4s){.25f, .26f, .3f, a});
                }
                fun_dot(usr, wx, wy, size * .15f, (vec4s){.2f, .2f, .23f, a});
              } else if (style == LIMB_CRAB) {
                // A crab's: out to a high knee, then sharply down to a point.
                float knee_x = hip_x + dx * size * 1.5f, knee_y = hip_y + dy * size * 1.5f;
                LIMB_TURN(1.45f + .3f * cosf(phase));
                fun_bar(usr, hip_x, hip_y, knee_x, knee_y, size * .2f, (vec4s){.86f, .3f, .14f, a});
                fun_bar(usr, knee_x, knee_y, knee_x + ex * size * 1.1f, knee_y + ey * size * 1.1f, size * .15f, (vec4s){.8f, .25f, .12f, a});
                fun_bar(usr, knee_x + ex * size * 1.1f, knee_y + ey * size * 1.1f, knee_x + ex * size * 1.75f, knee_y + ey * size * 1.75f, size * .08f, (vec4s){.62f, .16f, .08f, a});
              } else if (style == LIMB_ANT) {
                // Thin and brown, with a joint: out, then back and down.
                float knee_x = hip_x + dx * size * 1.6f, knee_y = hip_y + dy * size * 1.6f;
                LIMB_TURN(1.35f + .3f * cosf(phase));
                vec4s dark = {.4f, .25f, .14f, a};
                fun_bar(usr, hip_x, hip_y, knee_x, knee_y, size * .13f, dark);
                fun_bar(usr, knee_x, knee_y, knee_x + ex * size * 1.8f, knee_y + ey * size * 1.8f, size * .1f, dark);
              } else if (style == LIMB_LEGS) {
                // A leg in trousers that bends at the knee as it comes forwards, and a shoe.
                float knee_x = hip_x + dx * size * 1.35f, knee_y = hip_y + dy * size * 1.35f;
                LIMB_TURN(.95f + .65f * cosf(phase));
                float foot_x = knee_x + ex * size * 1.2f, foot_y = knee_y + ey * size * 1.2f;
                fun_bar(usr, hip_x, hip_y, knee_x, knee_y, size * .3f, (vec4s){.2f, .32f, .62f, a});
                fun_bar(usr, knee_x, knee_y, foot_x, foot_y, size * .26f, (vec4s){.18f, .29f, .57f, a});
                fun_bar(usr, foot_x - fx * size * .15f, foot_y - fy * size * .15f, foot_x + fx * size * .75f, foot_y + fy * size * .75f, size * .32f, (vec4s){.75f, .2f, .15f, a});
              } else {
                // A bare leg with a knee, and a foot that points the way the snake is going, toes a little out.
                float knee_x = hip_x + dx * size * 1.05f, knee_y = hip_y + dy * size * 1.05f;
                LIMB_TURN(.85f + .6f * cosf(phase));
                float ankle_x = knee_x + ex * size * .95f, ankle_y = knee_y + ey * size * .95f;
                float toe_x = fx * .94f + nx * .34f, toe_y = fy * .94f + ny * .34f;
                vec4s skin = {.95f, .76f, .62f, a};
                fun_bar(usr, hip_x, hip_y, knee_x, knee_y, size * .22f, (vec4s){.9f, .7f, .56f, a});
                fun_bar(usr, knee_x, knee_y, ankle_x, ankle_y, size * .19f, (vec4s){.88f, .68f, .54f, a});
                fun_bar(usr, ankle_x - toe_x * size * .2f, ankle_y - toe_y * size * .2f, ankle_x + toe_x * size * .7f, ankle_y + toe_y * size * .7f, size * .3f, skin);
                // Toes: three small ones at the front of the foot.
                for (int toe = -1; toe <= 1; toe++)
                  fun_dot(usr, ankle_x + toe_x * size * 1.02f - toe_y * toe * size * .2f, ankle_y + toe_y * size * 1.02f + toe_x * toe * size * .2f, size * .12f, skin);
              }
#undef LIMB_TURN
            }
          }
          // At the head: a crab's claws, or the hands of the human kinds.
          if (gdata->data.pbu[0] >= 1 && (style == LIMB_CRAB || style == LIMB_FEET || style == LIMB_LEGS)) {
            float head_fx = -cosf(gdata->data.pba[0]), head_fy = -sinf(gdata->data.pba[0]);
            // The food on its way into this snake that is furthest from its head: the one a hand takes.
            bool grab = false;
            float grab_ahead = 0, grab_out = 0, furthest = -1;
            int food_count = o->mouth_ate && o->mouth_since < 60 ? (int)tdarray_length(gdata->data.foods) : 0;
            for (int k = 0; k < food_count; k++) {
              food* fo = gdata->data.foods + k;
              if (!fo->eaten || fo->ebid != o->id) continue;
              float away_x = fo->rx - gdata->data.pbx[0], away_y = fo->ry - gdata->data.pby[0], far_off = away_x * away_x + away_y * away_y;
              if (far_off <= furthest) continue;
              furthest = far_off;
              grab = true;
              grab_ahead = (away_x * head_fx + away_y * head_fy) * zoom;
              grab_out = (away_y * head_fx - away_x * head_fy) * zoom;
            }
            limb_arms(usr, o, style, mww2 + (gdata->data.pbx[0] - gdata->data.view_xx) * zoom, mhh2 + (gdata->data.pby[0] - gdata->data.view_yy) * zoom,
                      head_fx, head_fy, lsz * zoom, size,
                      // The hands stay at the mouth a moment after the last bite; the finger for some three seconds after a kill.
                      o->mouth_ate ? fminf(1, fmaxf(0, (60 - o->mouth_since) / 20)) : 0,
                      o->kill_shown ? fminf(1, fmaxf(0, fminf(o->kill_since, 380 - o->kill_since) / 25)) : 0, grab, grab_ahead, grab_out, a);
          }
        }

        // Classic Look: the textured snake's way, its parts shaded as vlither 1.6 did instead (CLASSIC_BODY_RECT),
        // whatever the render mode.
        bool classic = user_settings_classic_look_in(usrs, mode != usrs->modes);
        int render_mode = classic ? 0 : mode->render_mode;
        // Smooth Skin, in every render mode: capsules instead of round parts (push_part).
        bool smooth = usrs->smooth_skin[mode != usrs->modes];
        float shsz = gdata->data.gsc * lsz * 1.5f;
        // Flat mode must use the configured transparency once. Squaring it
        // here and again per segment made overlap rings excessively visible.
        float flat_alpha = a;
        a *= a;

        float om = 0;
        float mr = 0;

        if (uniform_alpha) {
          // Overlapping see-through sprites would add up and reveal every
          // segment. Depth-tested passes cover each pixel once instead: solid
          // interiors head first (the head side wins, as when painting tail
          // first), then the soft rims, then the outline of the flat modes.
          float layer = bp_renderer_next_layer(usr->r->bpr);
          int passes = render_mode != 0 && mode->show_shadows ? 3 : 2;
          for (int pass = 0; pass < passes; pass++)
            for (int s = 0; s < bp; s++) {
              if (gdata->data.pbu[s] < 1) continue;
              float fix =
                  ((gdata->data.pbx[s] - gdata->data.view_xx) * gdata->data.gsc) + mww2;
              float fiy =
                  ((gdata->data.pby[s] - gdata->data.view_yy) * gdata->data.gsc) + mhh2;
              float radius = gdata->data.gsc * lsz + (pass == 2 ? 1 : 0);
              int skin_at = render_mode == 2 ? 0 : s;
              int cg_id = o->cusk
                              ? o->cusk_data[skin_at % o->cusk_len]
                              : gdata->default_skins[o->cv]
                                    [1 + skin_at % gdata->default_skins[o->cv][0]];
              if (smooth && pass < 2 && render_mode == 0) {
                smooth_part(usr, s, fix, fiy, radius, cg_id, flat_alpha, pass ? -layer : layer);
                continue;
              }
              vec4s uv = gdata->cg_uvs[BLANK_UV];
              vec4s color = {{0, 0, 0, flat_alpha}};
              if (pass == 2) {
              } else if (classic) {
                vec3s* cg_col = gdata->cg_colors + cg_id;
                uv = CLASSIC_BODY_RECT;
                color = (vec4s){{cg_col->r, cg_col->g, cg_col->b, flat_alpha}};
              } else if (render_mode == 0) {
                float se = o->cusk || usrs->high_visibility[mode != usrs->modes] ? 1 : gdata->worm_effect[s % WORM_EFFECT_LEN];
                uv = gdata->cg_uvs[cg_id];
                color = (vec4s){{se, se, se, flat_alpha}};
              } else {
                vec3s* cg_col = gdata->cg_colors + cg_id;
                color = (vec4s){{cg_col->r, cg_col->g, cg_col->b, flat_alpha}};
              }
              push_part(usr, smooth, s,
                        (bp_instance){{{fix - radius, fiy - radius,
                                        2 * radius, gdata->data.pba[s]}},
                                      uv, color,
                                      pass ? -layer : layer}, 0);
            }
        } else if (render_mode == 0) {
          // Classic Look's shadow is vlither 1.6's: darker, fading out from the middle (bp.slang).
          float shadow_strength = classic ? 0.9f : 0.25f;
          vec4s shadow_uv = classic ? CLASSIC_SHADOW_RECT : gdata->SHADOW_UV;

          if (mode->show_shadows) {
            // draw last 4 body parts' shadow:
            int start = bp >= 4 ? bp - 4 : 0;
            for (j = start; j < bp; j++) {
              if (gdata->data.pbu[(int)j] >= 1) {
                px = gdata->data.pbx[(int)j];
                py = gdata->data.pby[(int)j];

                float fix =
                    ((px - gdata->data.view_xx) * gdata->data.gsc) + mww2;
                float fiy =
                    ((py - gdata->data.view_yy) * gdata->data.gsc) + mhh2;

                bp_renderer_push(
                    usr->r->bpr,
                    &(bp_instance){{fix - shsz, fiy - shsz, 2 * shsz,
                                    gdata->data.pba[(int)j]},
                                   shadow_uv,
                                   {0, 0, 0, shadow_strength * a}});
              }
            }
          }

          // draw body parts:
          if (o->cusk) {
            for (j = bp - 1; j >= 0; j--)
              if (gdata->data.pbu[(int)j] >= 1) {
                px = gdata->data.pbx[(int)j];
                py = gdata->data.pby[(int)j];

                if (j >= 4 && mode->show_shadows) {
                  k = j - 4;
                  if (gdata->data.pbu[(int)k] == 2) {
                    ox = tx;
                    oy = ty;
                    tx = gdata->data.pbx[(int)k];
                    ty = gdata->data.pby[(int)k];
                    float fix =
                        ((tx - gdata->data.view_xx) * gdata->data.gsc) + mww2;
                    float fiy =
                        ((ty - gdata->data.view_yy) * gdata->data.gsc) + mhh2;

                    bp_renderer_push(
                        usr->r->bpr,
                        &(bp_instance){{fix - shsz, fiy - shsz, 2 * shsz,
                                        gdata->data.pba[(int)j]},
                                       shadow_uv,
                                       {0, 0, 0, shadow_strength * a}});
                  }
                }

                float fix =
                    ((px - gdata->data.view_xx) * gdata->data.gsc) + mww2;
                float fiy =
                    ((py - gdata->data.view_yy) * gdata->data.gsc) + mhh2;

                int cg_id = o->cusk_data[(int)j % o->cusk_len];
                vec3s* cg_col = gdata->cg_colors + cg_id;

                if (smooth) { smooth_part(usr, (int)j, fix, fiy, gdata->data.gsc * lsz, cg_id, a, 0); continue; }
                bp_renderer_push(usr->r->bpr,
                                 &(bp_instance){{fix - (gdata->data.gsc * lsz),
                                                 fiy - (gdata->data.gsc * lsz),
                                                 gdata->data.gsc * 2 * lsz,
                                                 gdata->data.pba[(int)j]},
                                                classic ? CLASSIC_BODY_RECT : gdata->cg_uvs[cg_id],
                                                classic ? (vec4s){{cg_col->r, cg_col->g, cg_col->b, a}} : (vec4s){{1, 1, 1, a}}});
              }
          } else {
            for (j = bp - 1; j >= 0; j--)
              if (gdata->data.pbu[(int)j] >= 1) {
                px = gdata->data.pbx[(int)j];
                py = gdata->data.pby[(int)j];

                if (j >= 4 && mode->show_shadows) {
                  k = j - 4;
                  if (gdata->data.pbu[(int)k] == 2) {
                    ox = tx;
                    oy = ty;
                    tx = gdata->data.pbx[(int)k];
                    ty = gdata->data.pby[(int)k];
                    float fix =
                        ((tx - gdata->data.view_xx) * gdata->data.gsc) + mww2;
                    float fiy =
                        ((ty - gdata->data.view_yy) * gdata->data.gsc) + mhh2;

                    bp_renderer_push(
                        usr->r->bpr,
                        &(bp_instance){{fix - shsz, fiy - shsz, 2 * shsz,
                                        gdata->data.pba[(int)j]},
                                       shadow_uv,
                                       {0, 0, 0, shadow_strength * a}});
                  }
                }

                float fix =
                    ((px - gdata->data.view_xx) * gdata->data.gsc) + mww2;
                float fiy =
                    ((py - gdata->data.view_yy) * gdata->data.gsc) + mhh2;

                int default_skin_len = gdata->default_skins[o->cv][0];
                int cg_id =
                    gdata
                        ->default_skins[o->cv][1 + ((int)j % default_skin_len)];
                float se = usrs->high_visibility[mode != usrs->modes] ? 1 : gdata->worm_effect[(int)j % WORM_EFFECT_LEN];
                vec3s* cg_col = gdata->cg_colors + cg_id;

                if (smooth) { smooth_part(usr, (int)j, fix, fiy, gdata->data.gsc * lsz, cg_id, a, 0); continue; }
                bp_renderer_push(usr->r->bpr,
                                 &(bp_instance){{fix - (gdata->data.gsc * lsz),
                                                 fiy - (gdata->data.gsc * lsz),
                                                 gdata->data.gsc * 2 * lsz,
                                                 gdata->data.pba[(int)j]},
                                                classic ? CLASSIC_BODY_RECT : gdata->cg_uvs[cg_id],
                                                classic ? (vec4s){{cg_col->r, cg_col->g, cg_col->b, a}} : (vec4s){{se, se, se, a}}});
              }
          }
        } else if (render_mode == 1) {
          if (mode->show_shadows) {
            // draw last 4 body parts' shadow:
            int start = bp >= 4 ? bp - 4 : 0;
            for (j = start; j < bp; j++) {
              if (gdata->data.pbu[(int)j] >= 1) {
                px = gdata->data.pbx[(int)j];
                py = gdata->data.pby[(int)j];

                float fix =
                    ((px - gdata->data.view_xx) * gdata->data.gsc) + mww2;
                float fiy =
                    ((py - gdata->data.view_yy) * gdata->data.gsc) + mhh2;

                push_part(
                    usr, smooth, (int)j,
                    (bp_instance){{fix - (lsz * gdata->data.gsc + 1),
                                    fiy - (lsz * gdata->data.gsc + 1),
                                    (lsz * gdata->data.gsc + 1) * 2,
                                    gdata->data.pba[(int)j]},
                                   gdata->cg_uvs[BLANK_UV],
                                   {0, 0, 0, flat_alpha}}, 0);
              }
            }
          }

          // draw body parts:
          if (o->cusk) {
            for (j = bp - 1; j >= 0; j--)
              if (gdata->data.pbu[(int)j] >= 1) {
                px = gdata->data.pbx[(int)j];
                py = gdata->data.pby[(int)j];

                if (j >= 4 && mode->show_shadows) {
                  k = j - 4;
                  if (gdata->data.pbu[(int)k] == 2) {
                    ox = tx;
                    oy = ty;
                    tx = gdata->data.pbx[(int)k];
                    ty = gdata->data.pby[(int)k];
                    float fix =
                        ((tx - gdata->data.view_xx) * gdata->data.gsc) + mww2;
                    float fiy =
                        ((ty - gdata->data.view_yy) * gdata->data.gsc) + mhh2;

                    push_part(
                    usr, smooth, (int)k,
                    (bp_instance){{fix - (lsz * gdata->data.gsc + 1),
                                        fiy - (lsz * gdata->data.gsc + 1),
                                        (lsz * gdata->data.gsc + 1) * 2,
                                        gdata->data.pba[(int)j]},
                                       gdata->cg_uvs[BLANK_UV],
                                       {0, 0, 0, flat_alpha}}, 0);
                  }
                }

                float fix =
                    ((px - gdata->data.view_xx) * gdata->data.gsc) + mww2;
                float fiy =
                    ((py - gdata->data.view_yy) * gdata->data.gsc) + mhh2;

                int cg_id = o->cusk_data[(int)j % o->cusk_len];
                vec3s* cg_col = gdata->cg_colors + cg_id;

                push_part(
                    usr, smooth, (int)j,
                    (bp_instance){
                        {fix - (gdata->data.gsc * lsz),
                         fiy - (gdata->data.gsc * lsz),
                         gdata->data.gsc * 2 * lsz, gdata->data.pba[(int)j]},
                        gdata->cg_uvs[BLANK_UV],
                        {cg_col->r, cg_col->g, cg_col->b, a}}, 0);
              }
          } else {
            for (j = bp - 1; j >= 0; j--)
              if (gdata->data.pbu[(int)j] >= 1) {
                px = gdata->data.pbx[(int)j];
                py = gdata->data.pby[(int)j];

                if (j >= 4 && mode->show_shadows) {
                  k = j - 4;
                  if (gdata->data.pbu[(int)k] == 2) {
                    ox = tx;
                    oy = ty;
                    tx = gdata->data.pbx[(int)k];
                    ty = gdata->data.pby[(int)k];
                    float fix =
                        ((tx - gdata->data.view_xx) * gdata->data.gsc) + mww2;
                    float fiy =
                        ((ty - gdata->data.view_yy) * gdata->data.gsc) + mhh2;

                    push_part(
                    usr, smooth, (int)k,
                    (bp_instance){{fix - (lsz * gdata->data.gsc + 1),
                                        fiy - (lsz * gdata->data.gsc + 1),
                                        (lsz * gdata->data.gsc + 1) * 2,
                                        gdata->data.pba[(int)j]},
                                       gdata->cg_uvs[BLANK_UV],
                                       {0, 0, 0, flat_alpha}}, 0);
                  }
                }

                float fix =
                    ((px - gdata->data.view_xx) * gdata->data.gsc) + mww2;
                float fiy =
                    ((py - gdata->data.view_yy) * gdata->data.gsc) + mhh2;

                int default_skin_len = gdata->default_skins[o->cv][0];
                int cg_id =
                    gdata
                        ->default_skins[o->cv][1 + ((int)j % default_skin_len)];
                vec3s* cg_col = gdata->cg_colors + cg_id;

                push_part(
                    usr, smooth, (int)j,
                    (bp_instance){
                        {fix - (gdata->data.gsc * lsz),
                         fiy - (gdata->data.gsc * lsz),
                         gdata->data.gsc * 2 * lsz, gdata->data.pba[(int)j]},
                        gdata->cg_uvs[BLANK_UV],
                        {cg_col->r, cg_col->g, cg_col->b, a}}, 0);
              }
          }
        } else if (render_mode == 2) {
          if (mode->show_shadows) {
            // draw last 4 body parts' shadow:
            int start = bp >= 4 ? bp - 4 : 0;
            for (j = start; j < bp; j++) {
              if (gdata->data.pbu[(int)j] >= 1) {
                px = gdata->data.pbx[(int)j];
                py = gdata->data.pby[(int)j];

                float fix =
                    ((px - gdata->data.view_xx) * gdata->data.gsc) + mww2;
                float fiy =
                    ((py - gdata->data.view_yy) * gdata->data.gsc) + mhh2;

                push_part(
                    usr, smooth, (int)j,
                    (bp_instance){{fix - (lsz * gdata->data.gsc + 1),
                                    fiy - (lsz * gdata->data.gsc + 1),
                                    (lsz * gdata->data.gsc + 1) * 2,
                                    gdata->data.pba[(int)j]},
                                   gdata->cg_uvs[BLANK_UV],
                                   {0, 0, 0, a * a}}, 0);
              }
            }
          }

          // draw body parts:
          if (o->cusk) {
            for (j = bp - 1; j >= 0; j--)
              if (gdata->data.pbu[(int)j] >= 1) {
                px = gdata->data.pbx[(int)j];
                py = gdata->data.pby[(int)j];

                if (j >= 4 && mode->show_shadows) {
                  k = j - 4;
                  if (gdata->data.pbu[(int)k] == 2) {
                    ox = tx;
                    oy = ty;
                    tx = gdata->data.pbx[(int)k];
                    ty = gdata->data.pby[(int)k];
                    float fix =
                        ((tx - gdata->data.view_xx) * gdata->data.gsc) + mww2;
                    float fiy =
                        ((ty - gdata->data.view_yy) * gdata->data.gsc) + mhh2;

                    push_part(
                    usr, smooth, (int)k,
                    (bp_instance){{fix - (lsz * gdata->data.gsc + 1),
                                        fiy - (lsz * gdata->data.gsc + 1),
                                        (lsz * gdata->data.gsc + 1) * 2,
                                        gdata->data.pba[(int)j]},
                                       gdata->cg_uvs[BLANK_UV],
                                       {0, 0, 0, a * a}}, 0);
                  }
                }

                float fix =
                    ((px - gdata->data.view_xx) * gdata->data.gsc) + mww2;
                float fiy =
                    ((py - gdata->data.view_yy) * gdata->data.gsc) + mhh2;

                int cg_id = o->cusk_data[0];
                vec3s* cg_col = gdata->cg_colors + cg_id;

                push_part(
                    usr, smooth, (int)j,
                    (bp_instance){
                        {fix - (gdata->data.gsc * lsz),
                         fiy - (gdata->data.gsc * lsz),
                         gdata->data.gsc * 2 * lsz, gdata->data.pba[(int)j]},
                        gdata->cg_uvs[BLANK_UV],
                        {cg_col->r, cg_col->g, cg_col->b, a * a}}, 0);
              }
          } else {
            for (j = bp - 1; j >= 0; j--)
              if (gdata->data.pbu[(int)j] >= 1) {
                px = gdata->data.pbx[(int)j];
                py = gdata->data.pby[(int)j];

                if (j >= 4 && mode->show_shadows) {
                  k = j - 4;
                  if (gdata->data.pbu[(int)k] == 2) {
                    ox = tx;
                    oy = ty;
                    tx = gdata->data.pbx[(int)k];
                    ty = gdata->data.pby[(int)k];
                    float fix =
                        ((tx - gdata->data.view_xx) * gdata->data.gsc) + mww2;
                    float fiy =
                        ((ty - gdata->data.view_yy) * gdata->data.gsc) + mhh2;

                    push_part(
                    usr, smooth, (int)k,
                    (bp_instance){{fix - (lsz * gdata->data.gsc + 1),
                                        fiy - (lsz * gdata->data.gsc + 1),
                                        (lsz * gdata->data.gsc + 1) * 2,
                                        gdata->data.pba[(int)j]},
                                       gdata->cg_uvs[BLANK_UV],
                                       {0, 0, 0, a}}, 0);
                  }
                }

                float fix =
                    ((px - gdata->data.view_xx) * gdata->data.gsc) + mww2;
                float fiy =
                    ((py - gdata->data.view_yy) * gdata->data.gsc) + mhh2;

                int default_skin_len = gdata->default_skins[o->cv][0];
                int cg_id = gdata->default_skins[o->cv][1];
                vec3s* cg_col = gdata->cg_colors + cg_id;

                push_part(
                    usr, smooth, (int)j,
                    (bp_instance){
                        {fix - (gdata->data.gsc * lsz),
                         fiy - (gdata->data.gsc * lsz),
                         gdata->data.gsc * 2 * lsz, gdata->data.pba[(int)j]},
                        gdata->cg_uvs[BLANK_UV],
                        {cg_col->r, cg_col->g, cg_col->b, a}}, 0);
              }
          }
        }

        // debugging
        // for (int bpi = pts_len - 1; bpi >= 0; bpi--) {
        //   body_part* po = o->pts + bpi;
        //   float fix = ((po->xx - gdata->data.view_xx) * gdata->data.gsc) +
        //   mww2; float fiy = ((po->yy - gdata->data.view_yy) *
        //   gdata->data.gsc) + mhh2;

        //   ImDrawList_AddCircleFilled(igGetWindowDrawList(), (ImVec2){fix,
        //   fiy}, 5, UINT32_MAX, 10);
        // }

        // if (o->id == gdata->data.snake_id) {
        //   ImDrawList_AddLine(igGetWindowDrawList(), (ImVec2){mww2, mhh2},
        //   (ImVec2){mww2 + 120 * cosf(o->ang), mhh2 + 120 * sinf(o->ang)},
        //   igColorConvertFloat4ToU32((ImVec4){1, 0, 0, 1}), 2);
        //   ImDrawList_AddLine(igGetWindowDrawList(), (ImVec2){mww2, mhh2},
        //   (ImVec2){mww2 + 120 * cosf(o->wang), mhh2 + 120 * sinf(o->wang)},
        //   igColorConvertFloat4ToU32((ImVec4){0, 1, 0, 1}), 2);
        //   ImDrawList_AddLine(igGetWindowDrawList(), (ImVec2){mww2, mhh2},
        //   (ImVec2){mww2 + 120 * cosf(o->pts[pts_len - 1].iang), mhh2 + 120 *
        //   sinf(o->pts[pts_len - 1].iang)},
        //   igColorConvertFloat4ToU32((ImVec4){0.3f, 0.3f, 1, 1}), 2);
        // }

        if (mode->death_effect && o->dead) {
          float falf = (.15 + .15 * fabsf(sinf(5 * PI * o->dead_amt))) *
                       sinf(PI * o->dead_amt);
          float dsz = gdata->data.gsc * lsz;

          for (j = bp - 1; j >= 0; j--)
            if (gdata->data.pbu[(int)j] == 2) {
              ox = tx;
              oy = ty;
              tx = gdata->data.pbx[(int)j];
              ty = gdata->data.pby[(int)j];
              if (tx > ox)
                d2 = tx - ox;
              else
                d2 = ox - tx;
              if (ty > oy)
                d2 += ty - oy;
              else
                d2 += oy - ty;
              d2 /= 6;
              if (d2 > 1) d2 = 1;
              px = gdata->data.pbx[(int)j];
              py = gdata->data.pby[(int)j];
              float alpha =
                  d2 * falf * (.6 + .4 * cosf(j / 4 - 15 * o->dead_amt));

              float fix = ((px - gdata->data.view_xx) * gdata->data.gsc) + mww2;
              float fiy = ((py - gdata->data.view_yy) * gdata->data.gsc) + mhh2;

              bp_renderer_push(
                  usr->r->bpr,
                  &(bp_instance){{fix - dsz, fiy - dsz, dsz * 2, 0},
                                 gdata->cg_uvs[BLANK_UV],
                                 {1, 1, 1, alpha * 0.5f}});
            }
        }

#ifdef __ANDROID__
        // A narrow pass with screen-space spacing keeps overlapping glow from filling the same pixels repeatedly.
        if (mode->show_boost && o->tsp > o->fsp) {
          float radius = lsz * gdata->data.gsc * (mode->boost_type >= 2 ? 1.85f : 1.35f);
          float spacing = radius * .72f, last_x = -1e6f, last_y = -1e6f;
          float speed = boost_pulse_speed(usrs, mode);
          float strength = a * mode->boost_strength * fminf(1, (o->tsp - o->fsp) / fmaxf(1, o->msp - o->fsp));
          for (int k = bp - 1; k >= 0; k--) {
            if (gdata->data.pbu[k] != 2) continue;
            float x = (gdata->data.pbx[k] - gdata->data.view_xx) * gdata->data.gsc + mww2;
            float y = (gdata->data.pby[k] - gdata->data.view_yy) * gdata->data.gsc + mhh2;
            float dx = x - last_x, dy = y - last_y;
            if (dx * dx + dy * dy < spacing * spacing) continue;
            last_x = x; last_y = y;
            vec3s* color = gdata->cg_glow_colors + boost_color_at(gdata, usrs, mode, o, k);
            float alpha = strength * (.42f + .25f * cosf(k * .25f - o->sfr * speed));
            bst_renderer_push(usr->r->bsta, &(bst_instance){{x - radius, y - radius, radius * 2},
                                                            {color->r, color->g, color->b, alpha}});
          }
        }
#else
        if (mode->show_boost && mode->boost_type >= 2) {
          // Neon glow: a bright core under the body and a wide halo around it, beating three times a second. Neon
          // Glow takes the colour of the first segment for the whole snake, its beat running down the body from the
          // head as a wave; Neon Glow Full gives every segment's glow its own colour, and the whole snake pulses.
          if (o->tsp > o->fsp) {
            m = a * fmaxf(0, fminf(1, (o->tsp - o->ssp) / (o->msp - o->ssp)));
            mr = powf(m, .5);
            float halo = (3.1f + mr) * gdata->data.gsc * lsz;
            float core = 1.7f * gdata->data.gsc * lsz;
            bool full = mode->boost_type == 3;
            float beat = fmodf(gdata->data.ctm * .003f * boost_pulse_speed(usrs, mode), 1.0f);
            for (j = bp - 1; j >= 0; j--)
              if (gdata->data.pbu[(int)j] == 2) {
                ox = tx;
                oy = ty;
                tx = gdata->data.pbx[(int)j];
                ty = gdata->data.pby[(int)j];
                d2 = fabsf(tx - ox) + fabsf(ty - oy);
                d2 /= 6;
                if (d2 > 1) d2 = 1;

                float fix = (tx - gdata->data.view_xx) * gdata->data.gsc + mww2;
                float fiy = (ty - gdata->data.view_yy) * gdata->data.gsc + mhh2;

                // Neon Glow: a crest every 20 points, moving towards the tail at 60 points a second, three beats a
                // second. Neon Glow Full: the whole snake beating at once.
                float wave = .5f + .5f * cosf(6.2831853f * (full ? beat : beat - j / 20.0f));
                wave *= wave;
                int cg_id = boost_color_at(gdata, usrs, mode, o, (int)j);
                vec3s* shc = gdata->cg_glow_colors + cg_id;
                float alpha = mode->boost_strength * d2 * a * mr * (.18f + .82f * wave);

                bst_renderer_push(
                    usr->r->bstb,
                    &(bst_instance){{fix - halo, fiy - halo, 2 * halo},
                                    {shc->r, shc->g, shc->b, alpha * .8f}});
                // The core: the same colour, lighter.
                bst_renderer_push(
                    usr->r->bstb,
                    &(bst_instance){{fix - core, fiy - core, 2 * core},
                                    {shc->r * .55f + .45f, shc->g * .55f + .45f, shc->b * .55f + .45f, alpha * .72f}});
              }
          }
        } else if (mode->show_boost) {
          if (render_mode == 2) {
            if (o->tsp > o->fsp) {
              m = a * fmaxf(0, fminf(1, (o->tsp - o->ssp) / (o->msp - o->ssp)));
              om = m * .37;
              mr = powf(m, .5);
              float glsz = (1 + mode->boost_type + mr) * gdata->data.gsc * lsz;
              float strength = 1 + mode->boost_type * mode->boost_strength;

              if (o->cusk) {
                for (j = bp - 1; j >= 0; j--)
                  if (gdata->data.pbu[(int)j] == 2) {
                    ox = tx;
                    oy = ty;
                    tx = gdata->data.pbx[(int)j];
                    ty = gdata->data.pby[(int)j];
                    if (tx > ox)
                      d2 = tx - ox;
                    else
                      d2 = ox - tx;
                    if (ty > oy)
                      d2 += ty - oy;
                    else
                      d2 += oy - ty;
                    d2 /= 6;
                    if (d2 > 1) d2 = 1;

                    float fix =
                        (tx - gdata->data.view_xx) * gdata->data.gsc + mww2;
                    float fiy =
                        (ty - gdata->data.view_yy) * gdata->data.gsc + mhh2;

                    float alpha = strength * d2 * a * mr * .38 *
                                  (.6 + .4 * cosf(j / 4 - 1.15 * o->sfr * boost_pulse_speed(usrs, mode)));
                    int cg_id = boost_color_at(gdata, usrs, mode, o, (int)j);
                    vec3s* shc = gdata->cg_glow_colors + cg_id;

                    bst_renderer_push(
                        usr->r->bstb,
                        &(bst_instance){{fix - glsz, fiy - glsz, 2 * glsz},
                                        {shc->r, shc->g, shc->b, alpha}});
                  }
              } else {
                for (j = bp - 1; j >= 0; j--)
                  if (gdata->data.pbu[(int)j] == 2) {
                    ox = tx;
                    oy = ty;
                    tx = gdata->data.pbx[(int)j];
                    ty = gdata->data.pby[(int)j];
                    if (tx > ox)
                      d2 = tx - ox;
                    else
                      d2 = ox - tx;
                    if (ty > oy)
                      d2 += ty - oy;
                    else
                      d2 += oy - ty;
                    d2 /= 6;
                    if (d2 > 1) d2 = 1;

                    float fix =
                        (tx - gdata->data.view_xx) * gdata->data.gsc + mww2;
                    float fiy =
                        (ty - gdata->data.view_yy) * gdata->data.gsc + mhh2;

                    float alpha = strength * d2 * a * mr * .38 *
                                  (.6 + .4 * cosf(j / 4 - 1.15 * o->sfr * boost_pulse_speed(usrs, mode)));

                    int default_skin_len = gdata->default_skins[o->cv][0];
                    int cg_id = boost_color_at(gdata, usrs, mode, o, (int)j);
                    vec3s* shc = gdata->cg_glow_colors + cg_id;

                    bst_renderer_push(
                        usr->r->bstb,
                        &(bst_instance){{fix - glsz, fiy - glsz, 2 * glsz},
                                        {shc->r, shc->g, shc->b, alpha}});
                  }
              }
            }
            // boost effect 2:
            if (mode->boost_type == 0 && o->tsp > o->fsp) {
              float glsz = lsz * 3 * gdata->data.gsc;
              float strength = 0.7f * mode->boost_strength;

              if (o->cusk) {
                for (j = bp - 1; j >= 0; j--)
                  if (gdata->data.pbu[(int)j] == 2) {
                    ox = tx;
                    oy = ty;
                    tx = gdata->data.pbx[(int)j];
                    ty = gdata->data.pby[(int)j];
                    if (tx > ox)
                      d2 = tx - ox;
                    else
                      d2 = ox - tx;
                    if (ty > oy)
                      d2 += ty - oy;
                    else
                      d2 += oy - ty;
                    d2 /= 6;
                    if (d2 > 1) d2 = 1;

                    float fix =
                        (tx - gdata->data.view_xx) * gdata->data.gsc + mww2;
                    float fiy =
                        (ty - gdata->data.view_yy) * gdata->data.gsc + mhh2;

                    float alpha = strength * d2 * a * om *
                                  (.5 + .5 * cosf(j / 4 - o->sfr * boost_pulse_speed(usrs, mode)));
                    int cg_id = boost_color_at(gdata, usrs, mode, o, (int)j);
                    vec3s* shc = gdata->cg_glow_colors + cg_id;

                    bst_renderer_push(
                        usr->r->bsta,
                        &(bst_instance){{fix - glsz, fiy - glsz, 2 * glsz},
                                        {shc->r, shc->g, shc->b, alpha}});
                  }
              } else {
                for (j = bp - 1; j >= 0; j--)
                  if (gdata->data.pbu[(int)j] == 2) {
                    ox = tx;
                    oy = ty;
                    tx = gdata->data.pbx[(int)j];
                    ty = gdata->data.pby[(int)j];
                    if (tx > ox)
                      d2 = tx - ox;
                    else
                      d2 = ox - tx;
                    if (ty > oy)
                      d2 += ty - oy;
                    else
                      d2 += oy - ty;
                    d2 /= 6;
                    if (d2 > 1) d2 = 1;

                    float fix =
                        (tx - gdata->data.view_xx) * gdata->data.gsc + mww2;
                    float fiy =
                        (ty - gdata->data.view_yy) * gdata->data.gsc + mhh2;

                    float alpha = strength * d2 * a * om *
                                  (.5 + .5 * cosf(j / 4 - o->sfr * boost_pulse_speed(usrs, mode)));

                    int default_skin_len = gdata->default_skins[o->cv][0];
                    int cg_id = boost_color_at(gdata, usrs, mode, o, (int)j);
                    vec3s* shc = gdata->cg_glow_colors + cg_id;

                    bst_renderer_push(
                        usr->r->bsta,
                        &(bst_instance){{fix - glsz, fiy - glsz, 2 * glsz},
                                        {shc->r, shc->g, shc->b, alpha}});
                  }
              }
            }
          } else {
            // boost effect 1:
            if (o->tsp > o->fsp) {
              m = a * fmaxf(0, fminf(1, (o->tsp - o->ssp) / (o->msp - o->ssp)));
              om = m * .37;
              mr = powf(m, .5);
              float glsz = (1 + mode->boost_type + mr) * gdata->data.gsc * lsz;
              float strength = 1 + mode->boost_type * mode->boost_strength;

              if (o->cusk) {
                for (j = bp - 1; j >= 0; j--)
                  if (gdata->data.pbu[(int)j] == 2) {
                    ox = tx;
                    oy = ty;
                    tx = gdata->data.pbx[(int)j];
                    ty = gdata->data.pby[(int)j];
                    if (tx > ox)
                      d2 = tx - ox;
                    else
                      d2 = ox - tx;
                    if (ty > oy)
                      d2 += ty - oy;
                    else
                      d2 += oy - ty;
                    d2 /= 6;
                    if (d2 > 1) d2 = 1;

                    float fix =
                        (tx - gdata->data.view_xx) * gdata->data.gsc + mww2;
                    float fiy =
                        (ty - gdata->data.view_yy) * gdata->data.gsc + mhh2;

                    float alpha = strength * d2 * a * mr * .38 *
                                  (.6 + .4 * cosf(j / 4 - 1.15 * o->sfr * boost_pulse_speed(usrs, mode)));
                    int cg_id = boost_color_at(gdata, usrs, mode, o, (int)j);
                    vec3s* shc = gdata->cg_glow_colors + cg_id;

                    bst_renderer_push(
                        usr->r->bstb,
                        &(bst_instance){{fix - glsz, fiy - glsz, 2 * glsz},
                                        {shc->r, shc->g, shc->b, alpha}});
                  }
              } else {
                for (j = bp - 1; j >= 0; j--)
                  if (gdata->data.pbu[(int)j] == 2) {
                    ox = tx;
                    oy = ty;
                    tx = gdata->data.pbx[(int)j];
                    ty = gdata->data.pby[(int)j];
                    if (tx > ox)
                      d2 = tx - ox;
                    else
                      d2 = ox - tx;
                    if (ty > oy)
                      d2 += ty - oy;
                    else
                      d2 += oy - ty;
                    d2 /= 6;
                    if (d2 > 1) d2 = 1;

                    float fix =
                        (tx - gdata->data.view_xx) * gdata->data.gsc + mww2;
                    float fiy =
                        (ty - gdata->data.view_yy) * gdata->data.gsc + mhh2;

                    float alpha = strength * d2 * a * mr * .38 *
                                  (.6 + .4 * cosf(j / 4 - 1.15 * o->sfr * boost_pulse_speed(usrs, mode)));

                    int default_skin_len = gdata->default_skins[o->cv][0];
                    int cg_id = boost_color_at(gdata, usrs, mode, o, (int)j);
                    vec3s* shc = gdata->cg_glow_colors + cg_id;

                    bst_renderer_push(
                        usr->r->bstb,
                        &(bst_instance){{fix - glsz, fiy - glsz, 2 * glsz},
                                        {shc->r, shc->g, shc->b, alpha}});
                  }
              }
            }
            // boost effect 2:
            if (mode->boost_type == 0 && o->tsp > o->fsp) {
              float glsz = lsz * 3 * gdata->data.gsc;
              float strength = 0.7f * mode->boost_strength;

              if (o->cusk) {
                for (j = bp - 1; j >= 0; j--)
                  if (gdata->data.pbu[(int)j] == 2) {
                    ox = tx;
                    oy = ty;
                    tx = gdata->data.pbx[(int)j];
                    ty = gdata->data.pby[(int)j];
                    if (tx > ox)
                      d2 = tx - ox;
                    else
                      d2 = ox - tx;
                    if (ty > oy)
                      d2 += ty - oy;
                    else
                      d2 += oy - ty;
                    d2 /= 6;
                    if (d2 > 1) d2 = 1;

                    float fix =
                        (tx - gdata->data.view_xx) * gdata->data.gsc + mww2;
                    float fiy =
                        (ty - gdata->data.view_yy) * gdata->data.gsc + mhh2;

                    float alpha = strength * d2 * a * om *
                                  (.5 + .5 * cosf(j / 4 - o->sfr * boost_pulse_speed(usrs, mode)));
                    int cg_id = boost_color_at(gdata, usrs, mode, o, (int)j);
                    vec3s* shc = gdata->cg_glow_colors + cg_id;

                    bst_renderer_push(
                        usr->r->bsta,
                        &(bst_instance){{fix - glsz, fiy - glsz, 2 * glsz},
                                        {shc->r, shc->g, shc->b, alpha}});
                  }
              } else {
                for (j = bp - 1; j >= 0; j--)
                  if (gdata->data.pbu[(int)j] == 2) {
                    ox = tx;
                    oy = ty;
                    tx = gdata->data.pbx[(int)j];
                    ty = gdata->data.pby[(int)j];
                    if (tx > ox)
                      d2 = tx - ox;
                    else
                      d2 = ox - tx;
                    if (ty > oy)
                      d2 += ty - oy;
                    else
                      d2 += oy - ty;
                    d2 /= 6;
                    if (d2 > 1) d2 = 1;

                    float fix =
                        (tx - gdata->data.view_xx) * gdata->data.gsc + mww2;
                    float fiy =
                        (ty - gdata->data.view_yy) * gdata->data.gsc + mhh2;

                    float alpha = strength * d2 * a * om *
                                  (.5 + .5 * cosf(j / 4 - o->sfr * boost_pulse_speed(usrs, mode)));

                    int default_skin_len = gdata->default_skins[o->cv][0];
                    int cg_id = boost_color_at(gdata, usrs, mode, o, (int)j);
                    vec3s* shc = gdata->cg_glow_colors + cg_id;

                    bst_renderer_push(
                        usr->r->bsta,
                        &(bst_instance){{fix - glsz, fiy - glsz, 2 * glsz},
                                        {shc->r, shc->g, shc->b, alpha}});
                  }
              }
            }
          }
        }

#endif

        // draw eyes:
        float ed = 6 * ssc;   // o->ed
        float esp = 6 * ssc;  // o->esp
        float er = 6;         // o->er
        default_skin_data* dfs = gdata->dfs + ((1 - o->cusk) * (1 + o->cv));
        float pr = dfs->pr;
        float iris_r = er * ssc * gdata->data.gsc;
        float pupil_r = pr * ssc * gdata->data.gsc;

        float ex = cosf(fang) * ed + cosf(fang - PI / 2) * (esp + .5);
        float ey = sinf(fang) * ed + sinf(fang - PI / 2) * (esp + .5);

        // Skin transparency affects the body only; eyes remain fully opaque.
        float ea = 1.0f;

        bp_renderer_push(
            usr->r->bpr,
            &(bp_instance){
                {(mww2 + (ex + hx - gdata->data.view_xx) * gdata->data.gsc) -
                     iris_r,
                 (mhh2 + (ey + hy - gdata->data.view_yy) * gdata->data.gsc) -
                     iris_r,
                 iris_r * 2, 0},
                gdata->cg_uvs[BLANK_UV],
                {dfs->ec.r, dfs->ec.g, dfs->ec.b, ea}});

        ex = cosf(fang) * ed + cosf(fang + PI / 2) * (esp + .5);
        ey = sinf(fang) * ed + sinf(fang + PI / 2) * (esp + .5);

        bp_renderer_push(
            usr->r->bpr,
            &(bp_instance){
                {(mww2 + (ex + hx - gdata->data.view_xx) * gdata->data.gsc) -
                     iris_r,
                 (mhh2 + (ey + hy - gdata->data.view_yy) * gdata->data.gsc) -
                     iris_r,
                 iris_r * 2, 0},
                gdata->cg_uvs[BLANK_UV],
                {dfs->ec.r, dfs->ec.g, dfs->ec.b, ea}});

        ex = cosf(fang) * (ed + .5) + o->rex * ssc + cosf(fang - PI / 2) * esp;
        ey = sinf(fang) * (ed + .5) + o->rey * ssc + sinf(fang - PI / 2) * esp;

        bp_renderer_push(
            usr->r->bpr,
            &(bp_instance){
                {(mww2 + (ex + hx - gdata->data.view_xx) * gdata->data.gsc) -
                     pupil_r,
                 (mhh2 + (ey + hy - gdata->data.view_yy) * gdata->data.gsc) -
                     pupil_r,
                 pupil_r * 2, 0},
                gdata->cg_uvs[BLANK_UV],
                {dfs->ppc.r, dfs->ppc.g, dfs->ppc.b, ea}});

        ex = cosf(fang) * (ed + .5) + o->rex * ssc + cosf(fang + PI / 2) * esp;
        ey = sinf(fang) * (ed + .5) + o->rey * ssc + sinf(fang + PI / 2) * esp;

        bp_renderer_push(
            usr->r->bpr,
            &(bp_instance){
                {(mww2 + (ex + hx - gdata->data.view_xx) * gdata->data.gsc) -
                     pupil_r,
                 (mhh2 + (ey + hy - gdata->data.view_yy) * gdata->data.gsc) -
                     pupil_r,
                 pupil_r * 2, 0},
                gdata->cg_uvs[BLANK_UV],
                {dfs->ppc.r, dfs->ppc.g, dfs->ppc.b, ea}});

        // Emotions: an eyebrow behind each eye. What the snake feels sets how they slant, how far they are
        // raised and how they arch; they move there over a few frames rather than jump.
        int emotion_mode = mode == usrs->modes ? 0 : 1;
        if (usrs->emotions[emotion_mode]) {
          int shown = usrs->emotion_mask[emotion_mode];
          float slant = 0, lift = 0, arch = 0, skew = 0;
          // Of the player's own snake more is known: its kills, its place, who is steering.
          bool own = o->id == gdata->data.snake_id;
          // Smug for a few seconds after a kill; the count starts again with every game.
          static int kills_seen;
          static float smug_left;
          if (own) {
            if (gdata->data.kills > kills_seen) smug_left = 500;
            kills_seen = gdata->data.kills;
            if (smug_left > 0) smug_left -= gdata->data.vfr;
          }
          if (o->dead && (shown & 1 << EMOTION_SAD)) { slant = -1; lift = .15f; arch = -.3f; }
          else if (o->threatened && (shown & 1 << EMOTION_SCARED)) { slant = -.8f; lift = 1; arch = .5f; }
          else if (own && smug_left > 0 && (shown & 1 << EMOTION_SMUG)) { slant = .35f; lift = .45f; arch = .4f; skew = 1; }
          else if (o->tsp > o->fsp && (shown & 1 << EMOTION_ANGRY)) { slant = 1; }
          else if (o->mouth_ate && o->mouth_since < 60 && (shown & 1 << EMOTION_HAPPY)) { lift = .7f; arch = 1; }
          else if (own && gdata->data.rank == 1 && (shown & 1 << EMOTION_PROUD)) { slant = .2f; lift = 1; arch = .6f; }
          else if (own && (usrs->hotkeys[HOTKEY_BOT].active || usrs->hotkeys[HOTKEY_ASSIST].active) && (shown & 1 << EMOTION_DETERMINED)) { slant = .55f; lift = .1f; }
          float step = o->brows_set ? fminf(1, .12f * gdata->data.vfr) : 1;
          o->brows_set = true;
          o->brow_slant += (slant - o->brow_slant) * step;
          o->brow_lift += (lift - o->brow_lift) * step;
          o->brow_arch += (arch - o->brow_arch) * step;
          o->brow_skew += (skew - o->brow_skew) * step;
          // Angry brows press down onto the eyes; raised ones move away from them, towards the back.
          float brow_r = 5.6f * ssc * gdata->data.gsc;
          for (int side = -1; side <= 1; side += 2) {
            // Smug: the snake's right brow goes up and flat, its left one down and slanted.
            float side_lift = fmaxf(0, o->brow_lift + side * o->brow_skew * .55f);
            float side_slant = o->brow_slant * (1 - side * o->brow_skew * .9f);
            float ahead = (-6.6f + usrs->brow_forward[emotion_mode] - 2.6f * side_lift + 2.8f * fmaxf(side_slant, 0)) * ssc, turn = side_slant * .5f;
            // Along the brow from its inner end to its outer one: sideways, slanted so that the inner end
            // is the one towards the snout when angry.
            float bx = side * cosf(turn) * cosf(fang + PI / 2) - sinf(turn) * cosf(fang);
            float by = side * cosf(turn) * sinf(fang + PI / 2) - sinf(turn) * sinf(fang);
            ex = cosf(fang) * (ed + ahead) + cosf(fang + PI / 2) * side * (esp + .5f);
            ey = sinf(fang) * (ed + ahead) + sinf(fang + PI / 2) * side * (esp + .5f);
            // The arch bends towards the quad's own y: turned so that it always bulges to the back.
            bp_renderer_push(
                usr->r->bpr,
                &(bp_instance){
                    {(mww2 + (ex + hx - gdata->data.view_xx) * gdata->data.gsc) - brow_r,
                     (mhh2 + (ey + hy - gdata->data.view_yy) * gdata->data.gsc) - brow_r,
                     brow_r * 2, atan2f(by, bx)},
                    {side * o->brow_arch, .2f * usrs->brow_thickness[emotion_mode], -1, 1},
                    {.13f, .08f, .06f, ea}});
          }
        }

        // The mouth: in front of the eyes and between them. Wide open while food is on its way in, then
        // a few chews that end with it shut, and shut it stays until the snake eats again.
        int mouth_mode = mode == usrs->modes ? 0 : 1;
        if (usrs->mouth[mouth_mode]) {
          float open = 0;
          if (o->mouth_ate) {
            // A chew at the usual pace takes 30 frames (about a quarter of a second).
            const float hold = 14, chews = 2.5f;
            float chew = 30 / usrs->mouth_chew_speed[mouth_mode];
            float since = o->mouth_since - hold;
            if (since <= 0) open = 1;
            else if (since < chew * chews) open = .5f + .5f * cosf(PI2 * since / chew);
          }
          // A larger mouth grows towards the snout: its flat side stays where it is, clear of the eyes.
          float mouth_units = 3.8f * usrs->mouth_scale[mouth_mode];
          float mouth_r = mouth_units * ssc * gdata->data.gsc;
          float mouth_ahead = ed + (4.7f + .5f * mouth_units + usrs->mouth_forward[mouth_mode]) * ssc;
          float mouth_aside = usrs->mouth_sideways[mouth_mode] * ssc;
          ex = cosf(fang) * mouth_ahead + cosf(fang + PI / 2) * mouth_aside;
          ey = sinf(fang) * mouth_ahead + sinf(fang + PI / 2) * mouth_aside;
          bp_renderer_push(
              usr->r->bpr,
              &(bp_instance){
                  {(mww2 + (ex + hx - gdata->data.view_xx) * gdata->data.gsc) - mouth_r,
                   (mhh2 + (ey + hy - gdata->data.view_yy) * gdata->data.gsc) - mouth_r,
                   mouth_r * 2, fang},
                  {open, (float)usrs->mouth_shape[mouth_mode], -1, 0},
                  {.36f, .07f, .1f, ea}});
        }

        // accessory:
        if (mode->show_accessories && o->accessory < NUM_ACCESSORIES) {
          accessory_data* acc = gdata->accessories + o->accessory;
          ex = acc->of * cosf(fang) * ed;
          ey = acc->of * sinf(fang) * ed;
          m = lsz * gdata->data.gsc * acc->sc;
          float acx = mww2 + (ex + hx - gdata->data.view_xx) * gdata->data.gsc;
          float acy = mhh2 + (ey + hy - gdata->data.view_yy) * gdata->data.gsc;

          bp_renderer_push(
              usr->r->bpr,
              &(bp_instance){
                  {acx - m, acy - m, m * 2, fang}, acc->uv, {1, 1, 1, ea}});
        }

        // ex = cosf(fang) * lsz;
        // ey = sinf(fang) * lsz;
        // float sz = 2 * gdata->data.gsc;

        // bp_renderer_push(
        //     usr->r->astr,
        //     &(bp_instance){
        //         {(mww2 + (ex + hx - gdata->data.view_xx) * gdata->data.gsc)
        //         -
        //              (sz + 2),
        //          (mhh2 + (ey + hy - gdata->data.view_yy) * gdata->data.gsc)
        //          -
        //              (sz + 2),
        //          (sz + 2) * 2, 0},
        //         gdata->cg_uvs[BLANK_UV],
        //         {0, 0, 0, a}});

        // bp_renderer_push(
        //     usr->r->astr,
        //     &(bp_instance){
        //         {(mww2 + (ex + hx - gdata->data.view_xx) * gdata->data.gsc)
        //         -
        //              sz,
        //          (mhh2 + (ey + hy - gdata->data.view_yy) * gdata->data.gsc)
        //          -
        //              sz,
        //          sz * 2, 0},
        //         gdata->cg_uvs[BLANK_UV],
        //         {1, 1, 1, a}});
      }
    }
    if(replace_skin)imgui_recording_range(skin_draw,skin_first,skin_pass!=0);
    renderer_recording_mode(usr->r,0);
    }
    if(replace_skin)tdarray_destroy(recorded.gptz);
  }
  igPopFont();

  usr->r->global.view[0] = gdata->data.view_xx;
  usr->r->global.view[1] = gdata->data.view_yy;
  usr->r->global.zoom = gdata->data.gsc;
  usr->r->global.grd = gdata->data.grd;
  // A world-space ground marker, independent of the chosen background and HUD.
  for(int i=0;i<4;i++)usr->r->global.map_center_color[i]=usrs->map_center_color[i];
  if(!usrs->map_center_enabled||gdata->conn!=CONNECTED||!(gdata->data.grd>0))usr->r->global.map_center_color[3]=0;
  usr->r->global.map_center_radius=usrs->map_center_radius;
  // Classic Look's food and minimap (fd.slang, mm.slang); its snakes are marked one by one (CLASSIC_BODY_RECT).
  usr->r->global.classic = !user_settings_classic_look_in(usrs, mode != usrs->modes) ? 0 : classic_food_on(usrs, mode) ? 2 : 1;

  usr->r->global.bd_radius = gdata->data.flux_grd;
  usr->r->global.bd_color[0] = usrs->bd_color[0];
  usr->r->global.bd_color[1] = usrs->bd_color[1];
  usr->r->global.bd_color[2] = usrs->bd_color[2];
  usr->r->global.bg_scale = mode->bg_scale;
  usr->r->global.bg_opacity = 1;
  usr->r->global.bd_opacity = 0.8f;
  usr->r->global.minimap_data_size = gdata->data.mmsz;
  usr->r->global.minimap_player_hidden = 0;

  // While touch steers (a phone), the crosshair stands a little ahead of the snake, or under the steering finger.
  float crosshair[2] = {env->ms->pos[0], env->ms->pos[1]};
  touch_controls_aim(env, crosshair);
  if (mode->show_crosshair)
    spr_renderer_push(usr->r->cr,
                      &(spr_instance){{crosshair[0], crosshair[1],
                                       usrs->cursor_size, usrs->cursor_size},
                                      gdata->CURSOR_UV,
                                      {2, 2, 2, 1}});

  usr->r->global.bg_color[0] = usr->r->global.bg_color[1] =
      usr->r->global.bg_color[2] = mode->show_background;
  // The player's own game background: their image tiled in place of the
  // default one, or their colour, which is the clear colour left showing by
  // not drawing a background at all.
  // The Food Village (Cosmetic Fun) goes before either: a picture that comes with the game, in the modes
  // that have it switched on.
  // The Galaxy goes before the player's picture and colour, only in the modes that show a background at all.
  static bool game_image_wanted, game_image_shown, village_wanted, village_shown, galaxy_wanted, galaxy_shown;
  static unsigned game_image_revision;
  // Classic Look has vlither 1.6's background, the game's own hexagons, in place of any of these.
  bool classic_bg = user_settings_classic_look_in(usrs, mode != usrs->modes);
  bool village = !classic_bg && usrs->village[mode == usrs->modes ? 0 : 1];
  bool galaxy = !classic_bg && !village && !usrs->game_default_background && usrs->game_galaxy.enabled && mode->show_background;
  bool image_wanted = !classic_bg && !usrs->game_default_background && usrs->game_background_image;
  if (galaxy != galaxy_wanted || village != village_wanted || (!village && !galaxy && (image_wanted != game_image_wanted ||
      (game_image_wanted && game_image_revision != usrs->game_background_revision)))) {
    village_wanted = village;
    game_image_wanted = image_wanted;
    game_image_revision = usrs->game_background_revision;
    galaxy_wanted = galaxy;
    village_shown = village && fun_village_ensure() && renderer_set_background(usr->r, env->ctx, FUN_VILLAGE_FILE);
    galaxy_shown = galaxy && renderer_set_background_generated(usr->r, env->ctx, GAME_GALAXY_W, GAME_GALAXY_H);
    game_image_shown = !village_shown && !galaxy_shown && renderer_set_background(
        usr->r, env->ctx, game_image_wanted ? "app/res/user/game-background.image" : NULL);
  }
  if (!village_shown && !galaxy_shown && game_image_wanted) game_image_shown = renderer_update_background(usr->r, env->ctx);
  if (village_shown) {
    // Its own size and colours, whatever the game background is set to.
    usr->r->global.bg_scale = mode->bg_scale;
    game_image_shown = false;
  }
  if (game_image_shown) usr->r->global.bg_scale *= usrs->game_background_scale;
  else {
    const float* segment_color = mode == usrs->modes ? usrs->normal_segment_color : usrs->assist_segment_color;
    for (int i = 0; i < 3; i++) usr->r->global.bg_color[i] *= segment_color[i];
  }
  if (!classic_bg && !usrs->game_default_background && usrs->custom_game_background && !game_image_shown && !village_shown && mode->show_background)
    usr->r->global.bg_opacity = 0;
  if (classic_bg) {
    // 1.6 tiled its 599 x 519 picture a texel to a world unit, untinted (black with the background hidden).
    usr->r->global.bg_scale = 599.0f / usr->r->global.bg_size[0];
    for (int i = 0; i < 3; i++) usr->r->global.bg_color[i] = mode->show_background;
  }
  usr->r->global.bg_screen = 0;
  if (galaxy_shown) {
    game_galaxy_update(usr->r, env->ctx, usrs, gdata);
    usr->r->global.bg_screen = 1;
    usr->r->global.bg_opacity = 1;
    for (int i = 0; i < 3; i++) usr->r->global.bg_color[i] = 1;
  }
  int food_type = mode->food_type >= 0 && mode->food_type < FD_TYPES ? mode->food_type : 0;
  // The Scared Face is a drawing as the player's own is, and drawn the same way.
  bool food_face = food_type == FD_TYPE_FACE;
  usr->r->fdr->pipeline_idx = food_face ? FD_CUSTOM : food_type;
  usr->r->global.food_brightness = usrs->food_brightness[mode == usrs->modes ? 0 : 1];
  usr->r->fdr->neon = mode == usrs->modes ? usrs->normal_food_neon : usrs->assist_food_neon;
  // The player's own food shape is given to the renderer when it is first drawn with, and again whenever
  // it was saved since. Without it (the file could not be written or read) the food is solid.
  if (usr->r->fdr->pipeline_idx == FD_CUSTOM) {
    static unsigned shape_revision;
    static bool shape_shown;
    static int shape_face = -1;
    // Also when the drawing wanted is the other of the two, as it is when the modes differ in it.
    if (shape_face != food_face || (!food_face && shape_revision != food_shape_revision())) {
      shape_shown = (food_face ? food_shape_face_ensure() : food_shape_ensure()) &&
                    renderer_set_food_shape(usr->r, env->ctx, food_face ? FOOD_FACE_FILE : FOOD_SHAPE_ATLAS_FILE);
      shape_face = food_face;
      shape_revision = food_shape_revision();
    }
    if (!shape_shown) usr->r->fdr->pipeline_idx = FD_SOLID;
  }
  usr->r->global.food_shader = (float)usr->r->fdr->pipeline_idx;

  lerp_minimap_float(gdata->data.mm_data_follow, gdata->data.mm_data,
                     gdata->data.mmsz, 0.05f * gdata->data.vfr);

  minimap_float_to_u8(gdata->data.mm_data_follow, usr->r->mmr->minimap,
                      gdata->data.mmsz);

  gdata->data.frames++;

  if (gdata->data.fps_etm >= usrs->ui_update_rate_ms) {
    // fps_etm follows the configurable refresh interval, so normalize the
    // frame count to one second instead of reporting frames-per-update.
    gdata->data.fps = gdata->data.fps_etm > 0
                          ? (int)roundf(gdata->data.frames * 1000.0f /
                                        gdata->data.fps_etm)
                          : 0;
    gdata->data.frames = 0;
    gdata->data.fps_ltm = gdata->data.ctm;
  }

  // Keep a rolling average for the HUD without treating unfilled samples as
  // zero-latency measurements.
  float sum = 0;
  for (int i = 0; i < gdata->data.ping_samples; i++) {
    sum += gdata->data.pings[i];
  }
  if (gdata->data.ping_samples > 0) {
    sum /= gdata->data.ping_samples;
    gdata->data.ping_average = (int)roundf(sum);
  } else {
    sum = GOOD_PING;
    gdata->data.ping_average = 0;
  }

  gdata->data.ping_follow = glm_lerp(gdata->data.ping_follow,
                                     GLM_MAX(GOOD_PING, GLM_MIN(sum, BAD_PING)),
                                     0.1f * gdata->data.vfr);
  if (usrs->head_marker_hotkey.active &&
      !gdata->data.dead) {
    snake* me = get_snake(gdata, gdata->data.snake_id);
    bool marker_shown = me != NULL;
    uint32_t marker_color = 0xffffffff;
    // Race hints: the side a swipe kills on, 1 the right of the head, -1 its left, 0 none.
    int swipe = 0;
    if (marker_shown && usrs->head_marker_style == HEAD_MARKER_AUTO) {
      if (marker_snake_near(gdata, me)) marker_near_until = gdata->data.ctm + 600;
      marker_shown = gdata->data.ctm <= marker_near_until;
    } else if (marker_shown && usrs->head_marker_style == HEAD_MARKER_SMART && usrs->race_detection) {
      // Green, orange and red, as ImGui colours (ABGR).
      switch (marker_race(env, gdata, me, usrs)) {
        case RACE_AHEAD: marker_color = 0xff3cdc3c; break;
        case RACE_LEVEL: marker_color = 0xff0096ff; break;
        case RACE_BEHIND: marker_color = 0xff2828eb; break;
      }
      snake* rival = race_state != RACE_NONE ? get_snake(gdata, race_snake) : NULL;
      if (usrs->race_hints && rival != NULL && !rival->dead) {
        // o is on the right of the head when it lies along (-sin, cos) of its heading (the screen's y goes down).
        float side = -(rival->xx + rival->fx - me->xx - me->fx) * sinf(me->ehang) + (rival->yy + rival->fy - me->yy - me->fy) * cosf(me->ehang);
        int turn = side >= 0 ? 1 : -1;
        // Only with room for it: no body (the rival's front aside) along the way the swipe would go.
        if (marker_swipe_kills(gdata, me, rival, usrs) && marker_turn_clear(gdata, me, rival, turn, SWIPE_ROOM)) swipe = turn;
      }
    } else {
      race_state = RACE_NONE; race_snake = -1;
    }
    // Danger hints (Smart, race or not): the sides the snake cannot turn to without running into a body. The side
    // a swipe was found clear for is not one of them.
    bool danger[2] = {false, false};  // [0] the left of the head, [1] its right
    if (marker_shown && usrs->head_marker_style == HEAD_MARKER_SMART && usrs->danger_hints && !me->dead)
      for (int k = 0; k < 2; k++) {
        int turn = k ? 1 : -1;
        danger[k] = turn != swipe && !marker_turn_clear(gdata, me, NULL, turn, DANGER_ROOM);
      }
    if (marker_shown) {
      float head_edge = 15.0f * me->sc;
      float marker_x = mww2 + (me->xx + me->fx + cosf(me->ehang) * head_edge -
                                gdata->data.view_xx) * gdata->data.gsc;
      float marker_y = mhh2 + (me->yy + me->fy + sinf(me->ehang) * head_edge -
                                gdata->data.view_yy) * gdata->data.gsc;
      // A dot (white, or Smart's colour) with a black outline, so it shows on a light skin as well as on a
      // dark one. Both grow with the snake and the zoom: the outline is a share of the
      // dot's radius, and the circles take as many corners as their size needs.
      float marker_radius = fmaxf(3.0f, 1.5f * me->sc * gdata->data.gsc);
      float marker_outline = fmaxf(1.5f, marker_radius * 0.35f);
      ImDrawList_AddCircleFilled(igGetWindowDrawList(), (ImVec2){marker_x, marker_y},
                                 marker_radius + marker_outline, 0xff000000, 0);
      ImDrawList_AddCircleFilled(igGetWindowDrawList(), (ImVec2){marker_x, marker_y},
                                 marker_radius, marker_color, 0);
      // The arrows: green to the side a swipe kills on, red to each side not safe to turn to.
      if (swipe) marker_arrow(me, swipe, marker_x, marker_y, marker_radius, marker_outline, 0xff3cdc3c);
      for (int k = 0; k < 2; k++)
        if (danger[k]) marker_arrow(me, k ? 1 : -1, marker_x, marker_y, marker_radius, marker_outline, 0xff2828eb);
    }
  }
}
