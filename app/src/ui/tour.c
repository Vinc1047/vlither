#include "tour.h"
#include "settings.h"
#include "../localization.h"
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

// What the features marked this frame.
#define MAX_TARGETS 48
typedef struct { char id[48]; ImVec2 min, max; ImGuiWindow* window; } tour_rect;
static tour_rect targets[MAX_TARGETS];
static int target_count;

// Each feature that offers a tour: when it was last on screen, whether it was just opened (and waits for the
// running tour to end), and whether a replay was asked.
typedef struct { char key[40]; int last_frame; bool waiting, replay; } tour_entry;
static tour_entry entries[48];
static int entry_count;

// The tour running. A lit item clicked can open a part with a tour of its own (tour_offer_sub): the running
// tour waits on the stack meanwhile and goes on at the same step once that part's tour is over or the player
// has left the part. resumed: it came back from such a part, and waits (unseen) while its own feature is not on
// screen instead of ending.
typedef struct {
  bool active, resumed, wait_leave;
  char key[40];
  const tour_step* steps;
  int count, step, offered;
  double missing_since;
  char action[48];
  int action_frame, entered_frame;
  // The last click on a lit item: its frame and the step it was on.
  int hole_click_frame, hole_click_step;
} tour_state;
static tour_state T;
#define MAX_DEPTH 3
static tour_state stack[MAX_DEPTH];
static int depth;
// The part whose tour just ended with Done or Skip, for it to close (tour_part_done).
static char part_done[40];
static int part_done_frame;
// When a part's tour last ended with Done or Skip (any part), for features to close what was opened from it, and
// until when the tour it went back to lifts its lit items' windows to the front (something opened meanwhile could
// still cover them).
static int part_closed_frame = -100, lift_until = -1;
// Last frame's lit rectangles and the tour's own box and bar, for where the mouse goes through.
#define MAX_HOLES 6
static ImVec2 hole_min[MAX_HOLES], hole_max[MAX_HOLES], panel_min[2], panel_max[2];
static int hole_count;
static bool keys_locked;
static ImGuiID tour_owner;
// The tour a replay was asked for (tour_replay), and when: no other tour starts by itself meanwhile.
static char replay_key[40];
static double replay_at;
static bool replay_blocks(const char* key) {
  if (!replay_key[0]) return false;
  if (igGetTime() - replay_at > 3) { replay_key[0] = 0; return false; }
  return strcmp(replay_key, key) != 0;
}

static tour_entry* entry_of(const char* key) {
  for (int i = 0; i < entry_count; i++) if (!strcmp(entries[i].key, key)) return &entries[i];
  if (entry_count >= (int)(sizeof(entries) / sizeof(entries[0]))) return &entries[0];
  tour_entry* e = &entries[entry_count++];
  snprintf(e->key, sizeof(e->key), "%s", key);
  e->last_frame = -10;
  return e;
}
static void seen_key(const char* key, char* out, size_t size) { snprintf(out, size, "TOUR_%s", key); }
static void tour_start(const char* key, const tour_step* steps, int count) {
  memset(&T, 0, sizeof(T));
  T.active = true;
  snprintf(T.key, sizeof(T.key), "%s", key);
  T.steps = steps; T.count = count; T.offered = igGetFrameCount(); T.entered_frame = -1; T.hole_click_frame = -100;
}
// Finished or skipped: remembered either way (used once TOUR_ALWAYS_SHOW is 0). A part's tour hands back to the
// tour it was opened from, which waits until the player has left the part.
static void tour_end(void) {
  char seen[64]; seen_key(T.key, seen, sizeof(seen));
  ui_settings_mark_seen(seen);
  hole_count = 0;
  if (depth > 0) {
    // Back to the tour it came from at once; a part of its own (wait_leave: a window, a screen) is told to
    // close (tour_part_done), so that tour shows where the player left it.
    // Only then does what was opened from the part close too (tour_part_closed), with any list or question still
    // open from it (the tour waits while a popup is open). An inline part (a page of the same window) leaves
    // everything as it is: the tour goes on in the window it is in.
    if (T.wait_leave) {
      snprintf(part_done, sizeof(part_done), "%s", T.key); part_done_frame = igGetFrameCount();
      part_closed_frame = igGetFrameCount(); lift_until = igGetFrameCount() + 12;
      igClosePopupsExceptModals();
    }
    T = stack[--depth];
    T.resumed = true; T.missing_since = 0; T.hole_click_frame = -100;
    return;
  }
  T.active = false;
}
bool tour_part_closed(void) { return igGetFrameCount() - part_closed_frame <= 3; }
bool tour_part_done(const char* key) {
  if (strcmp(part_done, key) || igGetFrameCount() - part_done_frame > 3) return false;
  part_done[0] = 0;
  return true;
}
static tour_state* stacked(const char* key) {
  for (int i = 0; i < depth; i++) if (!strcmp(stack[i].key, key)) return &stack[i];
  return NULL;
}
static void tour_advance(void) {
  if (T.step + 1 < T.count) { T.step++; T.missing_since = 0; T.entered_frame = -1; }
  else tour_end();
}

bool tour_offer(const char* key, const tour_step* steps, int count, bool allowed) {
  tour_entry* e = entry_of(key);
  int frame = igGetFrameCount();
  if (e->last_frame != frame) {
    if (e->last_frame < frame - 1) e->waiting = true;
    e->last_frame = frame;
  }
  if (T.active && !strcmp(T.key, key)) { T.steps = steps; T.count = count; T.offered = frame; return true; }
  // Waiting under a part's tour: still open, not shown.
  tour_state* below = stacked(key);
  if (below) { below->offered = frame; e->waiting = false; return false; }
  // A tour back from a part whose own feature was then closed gives way to another feature's tour.
  if (T.active && T.resumed && !depth && T.offered < frame - 2 && strcmp(T.key, key)) { T.active = false; hole_count = 0; }
  // Not now (in a game, still signing in): it starts once it may, if the feature is still open.
  if (!allowed) return false;
  // Another tour was asked for from Help: this feature does not start its own meanwhile.
  if (!T.active && replay_blocks(key)) { e->waiting = false; return false; }
  if (!T.active && (e->waiting || e->replay) && count > 0) {
    if (e->replay) replay_key[0] = 0;
    char seen[64]; seen_key(key, seen, sizeof(seen));
    if (e->replay || TOUR_ALWAYS_SHOW || !ui_settings_seen(seen)) tour_start(key, steps, count);
    e->waiting = e->replay = false;
  }
  return T.active && !strcmp(T.key, key);
}
bool tour_offer_sub(const char* key, const tour_step* steps, int count, bool opened, bool wait_leave) {
  tour_entry* e = entry_of(key);
  int frame = igGetFrameCount();
  bool just = false;
  if (e->last_frame != frame) { just = e->last_frame < frame - 1; e->last_frame = frame; }
  if (T.active && !strcmp(T.key, key)) { T.steps = steps; T.count = count; T.offered = frame; return true; }
  tour_state* below = stacked(key);
  if (below) { below->offered = frame; return false; }
  // Asked for from Help: shown on its own, the part staying open afterwards.
  if (e->replay && !T.active && count) { e->replay = false; replay_key[0] = 0; tour_start(key, steps, count); return true; }
  // Only when the player got here by clicking a lit item of the running tour's current step, a moment ago.
  if (!T.active || !count || depth >= MAX_DEPTH || !(just || opened)) return false;
  if (T.hole_click_step != T.step || frame - T.hole_click_frame > 30) return false;
  stack[depth++] = T;
  tour_start(key, steps, count);
  T.wait_leave = wait_leave;
  return true;
}
bool tour_running(const char* key) { return T.active && !strcmp(T.key, key); }
bool tour_at(const char* key, const char* step_id) {
  return tour_running(key) && T.step < T.count && !strcmp(T.steps[T.step].id, step_id);
}
bool tour_entered(const char* key, const char* step_id) {
  if (!tour_at(key, step_id)) return false;
  int frame = igGetFrameCount();
  if (T.entered_frame < 0) T.entered_frame = frame;
  return T.entered_frame == frame;
}
bool tour_action(const char* key, const char* step_id) {
  if (strcmp(T.key, key) || strcmp(T.action, step_id) || igGetFrameCount() - T.action_frame > 3) return false;
  T.action[0] = 0;
  return true;
}
void tour_replay(const char* key) {
  if (tour_running(key)) { T.step = 0; T.missing_since = 0; T.entered_frame = -1; return; }
  // Whatever runs now gives way (its feature's tour is the player's to start again from Help).
  if (T.active) { depth = 0; T.active = false; hole_count = 0; }
  entry_of(key)->replay = true;
  snprintf(replay_key, sizeof(replay_key), "%s", key);
  replay_at = igGetTime();
}

// Targets.
static void add_target(const char* id, ImVec2 a, ImVec2 b) {
  ImGuiWindow* window = igGetCurrentWindow();
  if (b.x - a.x < 2 || b.y - a.y < 2) return;
  for (int i = 0; i < target_count; i++)
    if (!strcmp(targets[i].id, id)) {
      targets[i].min = (ImVec2){fminf(targets[i].min.x, a.x), fminf(targets[i].min.y, a.y)};
      targets[i].max = (ImVec2){fmaxf(targets[i].max.x, b.x), fmaxf(targets[i].max.y, b.y)};
      return;
    }
  if (target_count >= MAX_TARGETS) return;
  tour_rect* t = &targets[target_count++];
  snprintf(t->id, sizeof(t->id), "%s", id);
  t->min = a; t->max = b; t->window = window ? window->RootWindow : NULL;
}
static void clip_to_window(ImVec2* a, ImVec2* b) {
  ImVec2 pos, size; igGetWindowPos(&pos); igGetWindowSize(&size);
  a->x = fmaxf(a->x, pos.x); a->y = fmaxf(a->y, pos.y);
  b->x = fminf(b->x, pos.x + size.x); b->y = fminf(b->y, pos.y + size.y);
}
void tour_target_rect(const char* id, ImVec2 min, ImVec2 max) {
  if (!T.active) return;
  clip_to_window(&min, &max);
  add_target(id, min, max);
}
void tour_target_window(const char* id) {
  if (!T.active) return;
  ImVec2 pos, size; igGetWindowPos(&pos); igGetWindowSize(&size);
  add_target(id, pos, (ImVec2){pos.x + size.x, pos.y + size.y});
}
void tour_target(const char* id) {
  if (!T.active) return;
  ImVec2 a, b; igGetItemRectMin(&a); igGetItemRectMax(&b);
  tour_target_rect(id, a, b);
}
static ImVec2 area_at[4];
static float area_width[4];
static int area_depth;
void tour_area_begin(void) {
  if (area_depth < 4) {
    ImVec2 room; igGetCursorScreenPos(&area_at[area_depth]); igGetContentRegionAvail(&room);
    area_width[area_depth] = room.x;
  }
  area_depth++;
}
void tour_area_end(const char* id) {
  if (area_depth <= 0) return;
  area_depth--;
  if (area_depth >= 4) return;
  ImVec2 now; igGetCursorScreenPos(&now);
  ImVec2 a = area_at[area_depth];
  tour_target_rect(id, a, (ImVec2){a.x + area_width[area_depth], now.y - igGetStyle()->ItemSpacing.y});
}

void tour_frame_begin(void) {
  target_count = 0; area_depth = 0;
  if (!T.active || !keys_locked) return;
  // A click on a lit item, known before the features draw: what it opens may have a tour of its own.
  if (igIsMouseClicked_Bool(ImGuiMouseButton_Left, false)) {
    ImVec2 mouse; igGetMousePos(&mouse);
    bool on_panel = false;
    for (int i = 0; i < 2; i++) if (mouse.x >= panel_min[i].x && mouse.x < panel_max[i].x && mouse.y >= panel_min[i].y && mouse.y < panel_max[i].y) on_panel = true;
    for (int i = 0; i < hole_count && !on_panel; i++)
      if (mouse.x >= hole_min[i].x && mouse.x < hole_max[i].x && mouse.y >= hole_min[i].y && mouse.y < hole_max[i].y) { T.hole_click_frame = igGetFrameCount(); T.hole_click_step = T.step; }
  }
  if (!tour_owner) tour_owner = igGetID_Str("##vlither_tour");
  // Escape and Enter are the tour's (Skip, Next) while it shows: the page under it does not get them.
  igSetKeyOwner(ImGuiKey_Escape, tour_owner, ImGuiInputFlags_LockThisFrame);
  igSetKeyOwner(ImGuiKey_Enter, tour_owner, ImGuiInputFlags_LockThisFrame);
  igSetKeyOwner(ImGuiKey_KeypadEnter, tour_owner, ImGuiInputFlags_LockThisFrame);
}

// The window of a lit item, brought to the front when another window covers the item's middle. Never a window that
// stays at the back (the menu screens' full-screen holder): lifting that one hides everything for a moment.
static bool lift_covered(ImGuiWindow* window, ImVec2 a, ImVec2 b) {
  if (!window || (window->Flags & ImGuiWindowFlags_NoBringToFrontOnFocus)) return false;
  // The tour's own blocker is left out of the look.
  ImGuiWindow* blocker = igFindWindowByName("##vlither_tour_blocker");
  ImGuiWindowFlags blocker_flags = blocker ? blocker->Flags : 0;
  if (blocker) blocker->Flags |= ImGuiWindowFlags_NoMouseInputs;
  ImGuiWindow* top = NULL;
  igFindHoveredWindowEx((ImVec2){(a.x + b.x) * .5f, (a.y + b.y) * .5f}, true, &top, NULL);
  if (blocker) blocker->Flags = blocker_flags;
  if (!top || top->RootWindow == window) return false;
  igBringWindowToDisplayFront(window);
  return true;
}
static bool inside(ImVec2 p, ImVec2 a, ImVec2 b) { return p.x >= a.x && p.x < b.x && p.y >= a.y && p.y < b.y; }
static bool overlaps(ImVec2 a0, ImVec2 a1, ImVec2 b0, ImVec2 b1) { return a0.x < b1.x && b0.x < a1.x && a0.y < b1.y && b0.y < a1.y; }

// The screen without the holes, as rectangles: band by band from top to bottom, the gaps between the holes.
static int complement(ImVec2 v0, ImVec2 v1, const ImVec2* a, const ImVec2* b, int n, ImVec2* out_a, ImVec2* out_b, int max) {
  float ys[2 + 2 * MAX_HOLES]; int ny = 0, m = 0;
  ys[ny++] = v0.y; ys[ny++] = v1.y;
  for (int i = 0; i < n; i++) { ys[ny++] = a[i].y; ys[ny++] = b[i].y; }
  for (int i = 1; i < ny; i++) for (int j = i; j > 0 && ys[j] < ys[j - 1]; j--) { float t = ys[j]; ys[j] = ys[j - 1]; ys[j - 1] = t; }
  for (int j = 0; j + 1 < ny; j++) {
    float y0 = ys[j], y1 = ys[j + 1];
    if (y1 <= y0) continue;
    float xs0[MAX_HOLES], xs1[MAX_HOLES]; int k = 0;
    for (int i = 0; i < n; i++) if (a[i].y < y1 && b[i].y > y0) { xs0[k] = a[i].x; xs1[k] = b[i].x; k++; }
    for (int i = 1; i < k; i++) for (int q = i; q > 0 && xs0[q] < xs0[q - 1]; q--) {
      float t = xs0[q]; xs0[q] = xs0[q - 1]; xs0[q - 1] = t; t = xs1[q]; xs1[q] = xs1[q - 1]; xs1[q - 1] = t;
    }
    float x = v0.x;
    for (int i = 0; i < k && m < max; i++) {
      if (xs0[i] > x) { out_a[m] = (ImVec2){x, y0}; out_b[m] = (ImVec2){xs0[i], y1}; m++; }
      x = fmaxf(x, xs1[i]);
    }
    if (x < v1.x && m < max) { out_a[m] = (ImVec2){x, y0}; out_b[m] = (ImVec2){v1.x, y1}; m++; }
  }
  return m;
}
// The dim colour in a hole's rounded corners, so the hole is rounded like its outline.
static void round_corners(ImDrawList* draw, ImVec2 a, ImVec2 b, float r, ImU32 color) {
  const float pi = 3.14159265f;
  struct { ImVec2 corner, center; float from; } c[4] = {
    {a, {a.x + r, a.y + r}, pi}, {{b.x, a.y}, {b.x - r, a.y + r}, pi * 1.5f},
    {b, {b.x - r, b.y - r}, 0}, {{a.x, b.y}, {a.x + r, b.y - r}, pi * .5f}};
  for (int i = 0; i < 4; i++) {
    ImDrawList_PathLineTo(draw, c[i].corner);
    ImDrawList_PathArcTo(draw, c[i].center, r, c[i].from, c[i].from + pi * .5f, 8);
    ImDrawList_PathFillConcave(draw, color);
  }
}
static ImVec2 bezier(ImVec2 p0, ImVec2 p1, ImVec2 p2, float t) {
  float u = 1 - t;
  return (ImVec2){u * u * p0.x + 2 * u * t * p1.x + t * t * p2.x, u * u * p0.y + 2 * u * t * p1.y + t * t * p2.y};
}
// A dashed curved arrow from the box to a lit item.
static void draw_arrow(ImDrawList* draw, ImVec2 from, ImVec2 to, float bend, ImU32 color) {
  ImVec2 d = {to.x - from.x, to.y - from.y};
  float len = sqrtf(d.x * d.x + d.y * d.y);
  if (len < 20) return;
  ImVec2 mid = {(from.x + to.x) * .5f, (from.y + to.y) * .5f}, n = {-d.y / len, d.x / len};
  ImVec2 control = {mid.x + n.x * len * .22f * bend, mid.y + n.y * len * .22f * bend};
  int pieces = (int)fmaxf(8, fminf(40, len / 9));
  for (int i = 0; i < pieces; i += 2) {
    ImVec2 p = bezier(from, control, to, (float)i / pieces), q = bezier(from, control, to, (float)(i + 1) / pieces);
    ImDrawList_AddLine(draw, p, q, color, 2.5f);
  }
  ImVec2 tangent = {to.x - control.x, to.y - control.y};
  float tl = sqrtf(tangent.x * tangent.x + tangent.y * tangent.y);
  if (tl < .001f) return;
  tangent.x /= tl; tangent.y /= tl;
  float head = 13;
  ImVec2 back = {to.x - tangent.x * head, to.y - tangent.y * head}, side = {-tangent.y * head * .55f, tangent.x * head * .55f};
  ImDrawList_AddTriangleFilled(draw, to, (ImVec2){back.x + side.x, back.y + side.y}, (ImVec2){back.x - side.x, back.y - side.y}, color);
}
// One of the bar's buttons, drawn and hit by hand (the blocker window under it takes the click).
static bool bar_button(ImDrawList* draw, ImFont* font, float size, ImVec2 a, ImVec2 b, const char* text, bool primary, ImVec2 mouse, bool click) {
  bool hover = inside(mouse, a, b);
  ImU32 fill = primary ? (hover ? 0xffeb6325 : 0xfff6823b) : (hover ? 0xff54433a : 0xff40322b);
  ImDrawList_AddRectFilled(draw, a, b, fill, 7, 0);
  if (!primary) ImDrawList_AddRect(draw, a, b, 0xff68554a, 7, 0, 1);
  ImVec2 t; ImFont_CalcTextSizeA(&t, font, size, FLT_MAX, 0, text, NULL, NULL);
  ImDrawList_AddText_FontPtr(draw, font, size, (ImVec2){roundf((a.x + b.x - t.x) * .5f), roundf((a.y + b.y - t.y) * .5f)}, 0xffffffff, text, NULL, 0, NULL);
  if (hover) igSetMouseCursor(ImGuiMouseCursor_Hand);
  return hover && click;
}

void tour_frame_end(ImFont* font, ImFont* bold) {
  keys_locked = false;
  if (!T.active) return;
  int frame = igGetFrameCount();
  if (T.offered < frame - 2) {
    // A part's tour whose part was left: back to the tour it came from (the part is gone already).
    if (depth > 0) { T.wait_leave = false; tour_end(); return; }
    // Back from a part, its own feature not on screen (another screen, closed): it waits for it, unseen.
    if (T.resumed) { hole_count = 0; return; }
    // The feature was closed: the tour ends without counting as seen.
    T.active = false; hole_count = 0; return;
  }
  if (T.step >= T.count) { tour_end(); return; }
  // A popup opened from a lit item (a list, a question) is used freely; the tour waits beside it.
  if (igIsPopupOpen_Str("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) { hole_count = 0; return; }
  keys_locked = true;
  if (!font) font = igGetFont();
  if (!bold) bold = font;
  const tour_step* s = &T.steps[T.step];
  ImGuiViewport* viewport = igGetMainViewport();
  ImVec2 v0 = viewport->Pos, v1 = {viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y};
  ImVec2 mouse; igGetMousePos(&mouse);

  // The lit items, a little larger than themselves.
  ImVec2 ha[MAX_HOLES], hb[MAX_HOLES]; int wanted = 0, holes = 0;
  for (int k = 0; k < 6 && s->targets[k]; k++) {
    wanted++;
    for (int i = 0; i < target_count && holes < MAX_HOLES; i++)
      if (!strcmp(targets[i].id, s->targets[k])) {
        ImVec2 a = {fmaxf(v0.x, targets[i].min.x - 6), fmaxf(v0.y, targets[i].min.y - 6)}, b = {fminf(v1.x, targets[i].max.x + 6), fminf(v1.y, targets[i].max.y + 6)};
        if (b.x - a.x > 4 && b.y - a.y > 4) {
          ha[holes] = a; hb[holes] = b; holes++;
          // Back from a part: the window of what this step lights comes over anything still covering it, once,
          // after the windows opened from the part have closed (tour_part_closed).
          if (frame <= lift_until && frame > part_closed_frame + 4 && lift_covered(targets[i].window, a, b)) lift_until = -1;
        }
        break;
      }
  }
  // Not there (not open to this player, or the page is still turning to it): a moment, then the next step.
  bool missing = wanted && !holes;
  if (missing) {
    if (!T.missing_since) T.missing_since = igGetTime();
    else if (igGetTime() - T.missing_since > .6) { tour_advance(); return; }
  } else T.missing_since = 0;

  // The blocker: a window over everything that takes the mouse, except over a lit item (and not over the
  // box or the bar, which are drawn on top of it).
  bool over_hole = false;
  for (int i = 0; i < hole_count; i++) if (inside(mouse, hole_min[i], hole_max[i])) over_hole = true;
  for (int i = 0; i < 2; i++) if (inside(mouse, panel_min[i], panel_max[i])) over_hole = false;
  igSetNextWindowPos(v0, ImGuiCond_Always, (ImVec2){0, 0});
  igSetNextWindowSize(viewport->Size, ImGuiCond_Always);
  igPushStyleVar_Float(ImGuiStyleVar_WindowBorderSize, 0);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding, (ImVec2){0, 0});
  ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove |
                           ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoScrollWithMouse | (over_hole ? ImGuiWindowFlags_NoMouseInputs : 0);
  igBegin("##vlither_tour_blocker", NULL, flags);
  igBringWindowToDisplayFront(igGetCurrentWindow());
  igEnd();
  igPopStyleVar(2);

  ImDrawList* draw = igGetForegroundDrawList_ViewportPtr(viewport);
  const ImU32 dim = 0xc80c0806;
  ImVec2 ra[128], rb[128];
  int pieces = complement(v0, v1, ha, hb, holes, ra, rb, 128);
  for (int i = 0; i < pieces; i++) ImDrawList_AddRectFilled(draw, ra[i], rb[i], dim, 0, 0);
  float pulse = .5f + .5f * sinf((float)igGetTime() * 3.2f);
  for (int i = 0; i < holes; i++) {
    round_corners(draw, ha[i], hb[i], 7, dim);
    ImDrawList_AddRect(draw, (ImVec2){ha[i].x - 3, ha[i].y - 3}, (ImVec2){hb[i].x + 3, hb[i].y + 3}, ((ImU32)(40 + 70 * pulse) << 24) | 0x00ffd08c, 10, 0, 3);
    ImDrawList_AddRect(draw, ha[i], hb[i], 0xffffffff, 7, 0, 2);
  }
  hole_count = holes;
  for (int i = 0; i < holes; i++) { hole_min[i] = ha[i]; hole_max[i] = hb[i]; }
  if (missing) { panel_min[0] = panel_max[0] = panel_min[1] = panel_max[1] = (ImVec2){0, 0}; return; }

  // The bar: Skip tutorial, how far along, Next (Show me on a step that waits for a click, Done on the last).
  float size = font->LegacySize, title_size = bold->LegacySize * 1.15f;
  const char* skip = LocalizeText(depth ? "TEXT_TOUR_SKIP_PART" : "TEXT_TOUR_SKIP");
  const char* next = LocalizeText(s->action ? "TEXT_TOUR_SHOW_ME" : T.step + 1 == T.count ? "TEXT_TOUR_DONE" : "TEXT_TOUR_NEXT");
  ImVec2 skip_size, next_size;
  ImFont_CalcTextSizeA(&skip_size, font, size, FLT_MAX, 0, skip, NULL, NULL);
  ImFont_CalcTextSizeA(&next_size, font, size, FLT_MAX, 0, next, NULL, NULL);
  float bar_h = size + 18, skip_w = skip_size.x + 32, next_w = fmaxf(next_size.x + 40, 110), dot = 8, dots_w = fminf(T.count, 20) * (dot + 6);
  char counter[24]; snprintf(counter, sizeof(counter), "%d / %d", T.step + 1, T.count);
  ImVec2 counter_size; ImFont_CalcTextSizeA(&counter_size, font, size, FLT_MAX, 0, counter, NULL, NULL);
  if (T.count > 20) dots_w = counter_size.x;
  float bar_w = skip_w + 20 + dots_w + 20 + next_w;
  ImVec2 bar_a = {roundf((v0.x + v1.x - bar_w) * .5f), v1.y - 28 - bar_h}, bar_b = {bar_a.x + bar_w, bar_a.y + bar_h};
  // At the top instead when a lit item is where it would be.
  for (int i = 0; i < holes; i++) if (overlaps(bar_a, bar_b, (ImVec2){ha[i].x - 10, ha[i].y - 10}, (ImVec2){hb[i].x + 10, hb[i].y + 10})) { bar_a.y = v0.y + 28; bar_b.y = bar_a.y + bar_h; break; }
  bool bar_top = bar_a.y < (v0.y + v1.y) * .5f;

  // The box: its title, how far along, and what the step says.
  float box_w = fminf(440, fmaxf(280, viewport->Size.x * .27f)), pad = 18, wrap = box_w - pad * 2;
  const char* title = LocalizeText(s->title), *body = LocalizeText(s->body);
  ImVec2 title_ext, body_ext;
  ImFont_CalcTextSizeA(&title_ext, bold, title_size, FLT_MAX, wrap - counter_size.x - 12, title, NULL, NULL);
  ImFont_CalcTextSizeA(&body_ext, font, size, FLT_MAX, wrap, body, NULL, NULL);
  float box_h = pad + title_ext.y + 10 + body_ext.y + pad;
  float top = bar_top ? bar_b.y + 16 : v0.y + 16, bottom = bar_top ? v1.y - 16 : bar_a.y - 16;
  ImVec2 box_a;
  if (!holes) box_a = (ImVec2){roundf((v0.x + v1.x - box_w) * .5f), roundf((v0.y + v1.y - box_h) * .5f - 30)};
  else {
    ImVec2 ua = ha[0], ub = hb[0];
    for (int i = 1; i < holes; i++) { ua.x = fminf(ua.x, ha[i].x); ua.y = fminf(ua.y, ha[i].y); ub.x = fmaxf(ub.x, hb[i].x); ub.y = fmaxf(ub.y, hb[i].y); }
    float gap = 84, cx = (ua.x + ub.x) * .5f, cy = (ua.y + ub.y) * .5f;
    float clamp_x0 = v0.x + 16, clamp_x1 = v1.x - 16 - box_w, clamp_y0 = top, clamp_y1 = fmaxf(top, bottom - box_h);
    // Right, left, below, above: the side with the most room first, the first one free of every lit item.
    struct { float room; ImVec2 at; } sides[4] = {
      {v1.x - 16 - ub.x - gap - box_w, {ub.x + gap, fmaxf(clamp_y0, fminf(clamp_y1, cy - box_h * .5f))}},
      {ua.x - gap - box_w - v0.x - 16, {ua.x - gap - box_w, fmaxf(clamp_y0, fminf(clamp_y1, cy - box_h * .5f))}},
      {bottom - ub.y - gap - box_h, {fmaxf(clamp_x0, fminf(clamp_x1, cx - box_w * .5f)), ub.y + gap}},
      {ua.y - gap - box_h - top, {fmaxf(clamp_x0, fminf(clamp_x1, cx - box_w * .5f)), ua.y - gap - box_h}}};
    int order[4] = {0, 1, 2, 3};
    for (int i = 1; i < 4; i++) for (int j = i; j > 0 && sides[order[j]].room > sides[order[j - 1]].room; j--) { int t = order[j]; order[j] = order[j - 1]; order[j - 1] = t; }
    // Several items side by side: the box above or below them, so no arrow crosses another item; one above
    // the other: beside them.
    if (holes > 1) {
      bool side_by_side = true;
      for (int i = 0; i < holes; i++) for (int j = i + 1; j < holes; j++) if (ha[i].x < hb[j].x && ha[j].x < hb[i].x) side_by_side = false;
      int first[4], n = 0;
      for (int pass = 0; pass < 2; pass++)
        for (int o = 0; o < 4; o++) { bool vertical = order[o] >= 2; if ((vertical == side_by_side) == (pass == 0)) first[n++] = order[o]; }
      for (int o = 0; o < 4; o++) order[o] = first[o];
    }
    int pick = -1;
    for (int o = 0; o < 4 && pick < 0; o++) {
      int i = order[o];
      if (sides[i].room < 0) continue;
      ImVec2 a = sides[i].at, b = {a.x + box_w, a.y + box_h};
      bool free = true;
      for (int h = 0; h < holes; h++) if (overlaps(a, b, ha[h], hb[h])) free = false;
      if (free) pick = i;
    }
    if (pick < 0) {
      // Nowhere free beside them (a lit item fills the screen): in the middle of the largest free corner.
      pick = order[0];
      box_a = (ImVec2){fmaxf(clamp_x0, fminf(clamp_x1, sides[pick].at.x)), fmaxf(clamp_y0, fminf(clamp_y1, sides[pick].at.y))};
    } else box_a = sides[pick].at;
  }
  box_a.x = roundf(box_a.x); box_a.y = roundf(box_a.y);
  ImVec2 box_b = {box_a.x + box_w, box_a.y + box_h};

  // The arrows, one to each lit item.
  for (int i = 0; i < holes && i < 3; i++) {
    ImVec2 c = {(ha[i].x + hb[i].x) * .5f, (ha[i].y + hb[i].y) * .5f}, from;
    if (c.x > box_b.x) from = (ImVec2){box_b.x + 4, fmaxf(box_a.y + 16, fminf(box_b.y - 16, c.y))};
    else if (c.x < box_a.x) from = (ImVec2){box_a.x - 4, fmaxf(box_a.y + 16, fminf(box_b.y - 16, c.y))};
    else if (c.y > box_b.y) from = (ImVec2){fmaxf(box_a.x + 16, fminf(box_b.x - 16, c.x)), box_b.y + 4};
    else from = (ImVec2){fmaxf(box_a.x + 16, fminf(box_b.x - 16, c.x)), box_a.y - 4};
    if (inside(from, ha[i], hb[i])) continue;
    // To the nearest point of the item's edge, stopping just short of it.
    ImVec2 to = {fmaxf(ha[i].x, fminf(hb[i].x, from.x)), fmaxf(ha[i].y, fminf(hb[i].y, from.y))};
    ImVec2 d = {from.x - to.x, from.y - to.y}; float len = sqrtf(d.x * d.x + d.y * d.y);
    if (len > 1) { to.x += d.x / len * 8; to.y += d.y / len * 8; }
    draw_arrow(draw, from, to, i % 2 ? -1 : 1, 0xffffffff);
  }
  ImDrawList_AddRectFilled(draw, box_a, box_b, 0xf4352923, 10, 0);
  ImDrawList_AddRect(draw, box_a, box_b, 0xff68554a, 10, 0, 1.5f);
  ImDrawList_AddRectFilled(draw, box_a, (ImVec2){box_a.x + 5, box_b.y}, 0xfff6823b, 10, ImDrawFlags_RoundCornersLeft);
  ImDrawList_AddText_FontPtr(draw, bold, title_size, (ImVec2){box_a.x + pad, box_a.y + pad}, 0xffffffff, title, NULL, wrap - counter_size.x - 12, NULL);
  ImDrawList_AddText_FontPtr(draw, font, size, (ImVec2){box_b.x - pad - counter_size.x, box_a.y + pad + (title_size - size) * .5f}, 0xffb2a39a, counter, NULL, 0, NULL);
  ImDrawList_AddText_FontPtr(draw, font, size, (ImVec2){box_a.x + pad, box_a.y + pad + title_ext.y + 10}, 0xfff2ece8, body, NULL, wrap, NULL);

  bool click = igIsMouseClicked_Bool(ImGuiMouseButton_Left, false);
  ImVec2 at = bar_a;
  bool skipped = bar_button(draw, font, size, at, (ImVec2){at.x + skip_w, bar_b.y}, skip, false, mouse, click);
  at.x += skip_w + 20;
  if (T.count > 20) ImDrawList_AddText_FontPtr(draw, font, size, (ImVec2){at.x, at.y + (bar_h - counter_size.y) * .5f}, 0xffd8d0c8, counter, NULL, 0, NULL);
  else for (int i = 0; i < T.count; i++)
    ImDrawList_AddCircleFilled(draw, (ImVec2){at.x + 3 + dot * .5f + i * (dot + 6), at.y + bar_h * .5f}, dot * .5f, i == T.step ? 0xffffffff : i < T.step ? 0xffb2a39a : 0xff68554a, 12);
  at.x += dots_w + 20;
  bool advanced = bar_button(draw, font, size, at, (ImVec2){at.x + next_w, bar_b.y}, next, true, mouse, click);
  panel_min[0] = box_a; panel_max[0] = box_b; panel_min[1] = bar_a; panel_max[1] = bar_b;

  if (!tour_owner) tour_owner = igGetID_Str("##vlither_tour");
  if (igIsKeyPressed_InputFlags(ImGuiKey_Escape, ImGuiInputFlags_None, tour_owner)) skipped = true;
  if (igIsKeyPressed_InputFlags(ImGuiKey_Enter, ImGuiInputFlags_None, tour_owner) || igIsKeyPressed_InputFlags(ImGuiKey_KeypadEnter, ImGuiInputFlags_None, tour_owner)) advanced = true;
  // A step that waits for a click: the lit item clicked itself does it too.
  bool clicked_item = false;
  if (s->action && click && !inside(mouse, box_a, box_b) && !inside(mouse, bar_a, bar_b))
    for (int i = 0; i < holes; i++) if (inside(mouse, ha[i], hb[i])) clicked_item = true;
  if (skipped) { tour_end(); return; }
  if (advanced && s->action) { snprintf(T.action, sizeof(T.action), "%s", s->id); T.action_frame = frame; }
  if (advanced || clicked_item) tour_advance();
}
