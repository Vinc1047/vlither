#include "../network/server.h"
#include "../imgui_setup.h"
#include "../localization.h"
#include "ui_overlay.h"
#include "touch_controls.h"
#include "game_layout.h"
#include "loop.h"

#include <stdio.h>
#include <time.h>

#include "../user.h"
#include "../ui/social_ui.h"
#include "../ui/game_layout_media.h"
#include "../killcam/killcam.h"

// Dynamic text groups keep their most recent extent so their right/bottom edges
// stay on screen when they are positioned against those edges.
static ImVec2 hud_extent[HUD_ITEM_COUNT];

static bool hud_visible(const tenv* env, hud_item item) {
  return game_layout_visible(game_layout_active(), item, env->usr->usrs.hotkeys[HOTKEY_ASSIST].active);
}

static ImVec2 hud_size_scale(hud_item item) {
  hud_scale scale = game_layout_active()->scale[item];
  return (ImVec2){game_layout_scale(scale.x), game_layout_scale(scale.y)};
}

typedef struct { ImDrawList* draw; ImVec2 at, scale; int first; unsigned first_private; } hud_drawing;

static hud_drawing hud_start_drawing(hud_item item, ImVec2 at, bool local) {
  ImDrawList* draw = igGetWindowDrawList();
  if (local) {
    ImVec2 window;
    igGetWindowPos(&window);
    at.x += window.x;
    at.y += window.y;
  }
  return (hud_drawing){draw, at, hud_size_scale(item), draw->VtxBuffer.Size, imgui_recording_private_region_count()};
}

static void hud_scale_drawing(hud_drawing d) {
  if (d.scale.x == 1 && d.scale.y == 1) return;
  for (int i = d.first; i < d.draw->VtxBuffer.Size; i++) {
    ImVec2* p = &d.draw->VtxBuffer.Data[i].pos;
    p->x = d.at.x + (p->x - d.at.x) * d.scale.x;
    p->y = d.at.y + (p->y - d.at.y) * d.scale.y;
  }
  imgui_recording_scale_private_regions(d.first_private, d.at.x, d.at.y, d.scale.x, d.scale.y);
}

static ImVec2 hud_place(tenv* env, hud_item item, ImVec2 original, ImVec2 size) {
  hud_position p = game_layout_active()->items[item];
  ImVec2 scale = hud_size_scale(item);
  size.x *= scale.x;
  size.y *= scale.y;
  if (scale.x != 1) original.x = fminf(original.x, fmaxf(8, env->ctx->size[0] - size.x - 8));
  if (scale.y != 1) original.y = fminf(original.y, fmaxf(8, env->ctx->size[1] - size.y - 8));
  return (ImVec2){game_layout_axis(p.x, 8, env->ctx->size[0] - 16, size.x, original.x),
                  game_layout_axis(p.y, 8, env->ctx->size[1] - 16, size.y, original.y)};
}

static hud_drawing group_drawing;
static void hud_group_begin(tenv* env, hud_item item, ImVec2 original) {
  ImVec2 at = hud_place(env, item, original, hud_extent[item]);
  group_drawing = hud_start_drawing(item, at, true);
  igSetCursorPos(at);
  igBeginGroup();
}

static void hud_group_end(hud_item item) {
  igEndGroup();
  igGetItemRectSize(&hud_extent[item]);
  hud_scale_drawing(group_drawing);
}

// The laser of this frame, when it is to be drawn after the recorder's copy.
static struct { bool waiting; ImVec2 from, to; ImU32 color; float thickness; } late_laser;
bool ui_overlay_take_laser(float from[2], float to[2], unsigned* color, float* thickness) {
  if (!late_laser.waiting) return false;
  late_laser.waiting = false;
  from[0] = late_laser.from.x;
  from[1] = late_laser.from.y;
  to[0] = late_laser.to.x;
  to[1] = late_laser.to.y;
  *color = late_laser.color;
  *thickness = late_laser.thickness;
  return true;
}

// What holds the frame rate back (main.c): 0 CPU, 1 GPU, 2 memory, 3 VSync.
int vlither_bottleneck(void);

// The last half minute of the FPS and the ping, four samples a second, for the HUD's graph.
enum { PERF_SAMPLES = 120 };
#define PERF_PING_COLOR 0xe060e860
#define PERF_FPS_COLOR 0xe030d8ff
static float fps_history[PERF_SAMPLES], ping_history[PERF_SAMPLES];
static int perf_sample_count;
static void sample_perf(game_data* gdata) {
  static double sampled_at;
  if (igGetTime() < sampled_at) sampled_at = 0;
  if (igGetTime() - sampled_at < .25) return;
  sampled_at = igGetTime();
  if (perf_sample_count == PERF_SAMPLES) {
    memmove(fps_history, fps_history + 1, sizeof(float) * (PERF_SAMPLES - 1));
    memmove(ping_history, ping_history + 1, sizeof(float) * (PERF_SAMPLES - 1));
    perf_sample_count--;
  }
  fps_history[perf_sample_count] = (float)gdata->data.fps;
  ping_history[perf_sample_count++] = (float)gdata->data.ping;
}
// Both lines inside the box, each scaled to its own highest value: FPS in yellow, ping in green (or the colours given).
static void draw_perf_lines_in(ImDrawList* draw, ImVec2 min, ImVec2 max, ImU32 fps_color, ImU32 ping_color) {
  const float* series[2] = {ping_history, fps_history};
  const ImU32 colors[2] = {ping_color, fps_color};
  float width = max.x - min.x, height = max.y - min.y;
  for (int line = 0; line < 2 && perf_sample_count > 1; line++) {
    float highest = 1;
    for (int i = 0; i < perf_sample_count; i++)
      if (series[line][i] > highest) highest = series[line][i];
    ImVec2 points[PERF_SAMPLES];
    for (int i = 0; i < perf_sample_count; i++) {
      points[i].x = max.x - 3 - (perf_sample_count - 1 - i) * (width - 6) / (PERF_SAMPLES - 1);
      points[i].y = max.y - 3 - series[line][i] / highest * (height - 6);
    }
    ImDrawList_AddPolyline(draw, points, perf_sample_count, colors[line], 0, 1.5f);
  }
}
static void draw_perf_lines(ImDrawList* draw, ImVec2 min, ImVec2 max) { draw_perf_lines_in(draw, min, max, PERF_FPS_COLOR, PERF_PING_COLOR); }

// The top ten, at the top right: its title, the ten rows and the player's own rank when it is
// lower. with_clan: the clan's panel under it, as the full overlay has it.
static int top10_anchor_frame=-1;
static float top10_anchor_x,top10_anchor_y;

static void mark_top10_anchor(float x,float y) {
  ImVec2 window;
  igGetWindowPos(&window);
  top10_anchor_x=window.x+x;
  top10_anchor_y=window.y+y;
  top10_anchor_frame=igGetFrameCount();
}

bool ui_overlay_top10_anchor(float* x,float* y) {
  if(top10_anchor_frame!=igGetFrameCount()) return false;
  *x=top10_anchor_x;
  *y=top10_anchor_y;
  return true;
}

static void draw_leaderboard(tenv* env, bool with_clan) {
  tuser_data* usr = env->usr;
  tcontext* ctx = env->ctx;
  game_data* gdata = &usr->gdata;
  user_settings* usrs = &usr->usrs;
  ImGuiStyle* style = igGetStyle();
  if (gdata->data.gotlb) {
    const game_layout* layout = game_layout_active();
    int rows = game_layout_leaderboard_rows(layout);
    bool own_row = game_layout_leaderboard_extra(layout, gdata->data.rank);
    igPushFont(usr->imgui_data.mono_font[usrs->lb_font_size],
               usr->imgui_data.mono_font[usrs->lb_font_size]->LegacySize);
    ImVec2 psize;
    igCalcTextSize(&psize, "999.", NULL, false, -1);

    ImVec2 nksize;
    char tmp[MAX_NICKNAME_LEN + 1] = {0};
    memset(tmp, (int)'a', MAX_NICKNAME_LEN);
    igCalcTextSize(&nksize, tmp, NULL, false, -1);
    nksize.x *= 1.25f;

    ImVec2 scsize;
    igCalcTextSize(&scsize, "999999", NULL, false, -1);
    igPopFont();

    float tb_width =
        psize.x + nksize.x + scsize.x + (style->CellPadding.x * 2 * 3);
    const char* heading=usrs->leaderboard_heading[0]?usrs->leaderboard_heading:LocalizeText("TEXT_TOP_TEN_HEADING");
    // Larger and red. It is an ordinary item above the table, so the list
    // starts below it whatever its size; a long title stays on screen.
    ImFont* heading_font=usr->imgui_data.mono_font_bold[usrs->lb_font_size];igPushFont(heading_font,heading_font->LegacySize*1.5f);
    ImVec2 heading_size;igCalcTextSize(&heading_size,heading,NULL,false,-1);
    float heading_right=ctx->size[0]-style->WindowPadding.x;
    const float heading_x=fmaxf(style->WindowPadding.x,fminf(heading_right-tb_width+(tb_width-heading_size.x)*.5f,heading_right-heading_size.x));
    float table_x = heading_right - tb_width;
    if (!hud_visible(env, HUD_TOP_TEN)) {
      igPopFont();
      if (with_clan) {
        igSetCursorPos((ImVec2){table_x, style->WindowPadding.y});
        ui_social_clan_overlay(env, false);
      }
      return;
    }
    float left = fminf(table_x, heading_x);
    float width = fmaxf(heading_size.x + heading_x, heading_right) - left;
    float row_height = usr->imgui_data.mono_font[usrs->lb_font_size]->LegacySize + 2 * style->CellPadding.y;
    ImVec2 at = hud_place(env, HUD_TOP_TEN, (ImVec2){left, style->WindowPadding.y},
                         (ImVec2){width, heading_size.y + style->ItemSpacing.y + row_height * (rows + own_row)});
    table_x += at.x - left;
    hud_drawing drawing = hud_start_drawing(HUD_TOP_TEN, at, true);
    mark_top10_anchor(at.x, at.y);
    igSetCursorPos((ImVec2){heading_x + at.x - left, at.y});
    igTextColored((ImVec4){1,.2f,.2f,1},"%s",heading);
    igPopFont();
    igSetCursorPosX(table_x);

    ImGuiTableFlags flags = ImGuiTableFlags_NoHostExtendX;
    if (drawing.scale.x != 1 || drawing.scale.y != 1) flags |= ImGuiTableFlags_NoClip;
    if (igBeginTable("leaderboard_table", 3, flags,
                     (ImVec2){}, 0)) {
      igTableSetupColumn("##position", ImGuiTableColumnFlags_WidthFixed,
                         psize.x, 0);
      igTableSetupColumn("##nickname", ImGuiTableColumnFlags_WidthFixed,
                         nksize.x, 0);
      igTableSetupColumn("##score", ImGuiTableColumnFlags_WidthFixed,
                         scsize.x, 0);

      // Clanmates and party members in the Top 10: their roster colour and a dot before the place.
      ImU32 marks[NUM_LEADERBOARD_ENTRIES];
      ui_social_top10_colors(env, marks, NUM_LEADERBOARD_ENTRIES);
      for (int row = 0; row < rows; row++) {
        bool is_my_snake = gdata->data.lb_pos == (row + 1);
        vec3s* scolor = gdata->cg_colors + gdata->data.lb.entries[row].cv;
        vec3 tcolor;
        glm_vec3_lerp((float*)scolor, (vec3){1, 1, 1}, 0.4f, tcolor);
        ImVec4 itcolor = {tcolor[0], tcolor[1], tcolor[2], 1};
        if (is_my_snake) {
          igPushFont(
              usr->imgui_data.mono_font_bold[usrs->lb_font_size],
              usr->imgui_data.mono_font_bold[usrs->lb_font_size]->LegacySize);
        } else {
          igPushFont(
              usr->imgui_data.mono_font[usrs->lb_font_size],
              usr->imgui_data.mono_font[usrs->lb_font_size]->LegacySize);
          itcolor.w = 0.6f;  // .7f * (.3f + .7f * (1 - (1 + row) / 10.0f));
        }

        if (marks[row]) { igColorConvertU32ToFloat4(&itcolor, marks[row]); itcolor.w = 1; }
        igTableNextRow(ImGuiTableRowFlags_None, 0);
        igTableSetColumnIndex(0);
        if (marks[row]) { ImVec2 at; igGetCursorScreenPos(&at); ui_social_top10_mark(igGetWindowDrawList(), at, igGetTextLineHeight(), row, marks[row]); }
        igTextColored((ImVec4){1, 1, 1, itcolor.w}, "%3d.", row + 1);
        igTableSetColumnIndex(1);
        imgui_recording_text(gdata->data.lb.entries[row].nickname, is_my_snake ? killcam_recording_nick(env) : NULL, itcolor.x,itcolor.y,itcolor.z,itcolor.w);
        igTableSetColumnIndex(2);
        igTextColored(itcolor, "%d", gdata->data.lb.entries[row].score);

        igPopFont();
      }

      // Keep the player's live rank visible even outside the server top ten.
      if (own_row) {
        igPushFont(
            usr->imgui_data.mono_font_bold[usrs->lb_font_size],
            usr->imgui_data.mono_font_bold[usrs->lb_font_size]->LegacySize);
        ImVec4 mine_color = {1, 1, 1, 0.9f};
        igTableNextRow(ImGuiTableRowFlags_None, 0);
        igTableSetColumnIndex(0);
        igTextColored(mine_color, "%3d.", gdata->data.rank);
        igTableSetColumnIndex(1);
        imgui_recording_text(server_view_nickname(usrs->nickname), killcam_recording_nick(env), mine_color.x,mine_color.y,mine_color.z,mine_color.w);
        igTableSetColumnIndex(2);
        igTextColored(mine_color, "%d", gdata->data.score);
        igPopFont();
      }
      igEndTable();
    }
    hud_scale_drawing(drawing);
    // The cursor is only moved for the clan's panel that follows. Moved with nothing drawn after it
    // (Hide UI's second press shows the top ten alone), ImGui's check at the window's end aborted the game.
    if (with_clan) {
      igSetCursorPosX(table_x);
      ui_social_clan_overlay(env,false);
    }
  }
}

// The hours 12, 3, 6 and 9 around the minimap, in yellow on small dark round badges just outside the map's ring,
// and a white cross through the map: the vlither 1.6 layout's minimap, and Classic Minimap in the others.
// The map's disc ends at 90% of the minimap's box (mm.slang's SHADOW); a soft glow fills the rest.
static float hour_badge_size(tuser_data* usr) {
  ImFont* font = usr->imgui_data.regular_font[FONT_SIZE_SMALL];
  ImVec2 widest;
  ImFont_CalcTextSizeA(&widest, font, font->LegacySize, FLT_MAX, 0, "12", NULL, NULL);
  return fmaxf(widest.x, widest.y) * .5f + 4;
}
#define HOUR_BADGE_GAP 3
// How far the badges reach past the minimap's box on each side.
static float hour_badge_room(tuser_data* usr) {
  return hour_badge_size(usr) * 2 + HOUR_BADGE_GAP + 4 - usr->usrs.minimap_size * .05f;
}
static void hour_badges(tenv* env) {
  tuser_data* usr = env->usr;
  const char* labels[4] = {"12", "3", "6", "9"};
  ImFont* font = usr->imgui_data.regular_font[FONT_SIZE_SMALL];
  igPushFont(font, font->LegacySize);
  float badge = hour_badge_size(usr);
  const float* circle = usr->r->global.minimap_circ;
  hud_drawing drawing = hud_start_drawing(HUD_MINIMAP, (ImVec2){circle[0],circle[1]}, false);
  float radius = usr->usrs.minimap_size * .5f, ring = radius * .9f + 1;
  ImVec2 center = {circle[0] + radius, circle[1] + radius};
  ImDrawList* draw = igGetWindowDrawList();
  ImDrawList_AddLine(draw, (ImVec2){center.x, center.y - ring}, (ImVec2){center.x, center.y + ring}, 0x80ffffff, 1);
  ImDrawList_AddLine(draw, (ImVec2){center.x - ring, center.y}, (ImVec2){center.x + ring, center.y}, 0x80ffffff, 1);
  float reach = ring + HOUR_BADGE_GAP + badge;
  const ImVec2 at[4] = {{center.x, center.y - reach}, {center.x + reach, center.y}, {center.x, center.y + reach}, {center.x - reach, center.y}};
  for (int i = 0; i < 4; i++) {
    ImVec2 text;
    igCalcTextSize(&text, labels[i], NULL, false, -1);
    ImDrawList_AddCircleFilled(draw, at[i], badge, 0xd0141414, 24);
    ImDrawList_AddText_Vec2(draw, (ImVec2){at[i].x - text.x * .5f, at[i].y - text.y * .5f}, 0xff00ffff, labels[i], NULL);
  }
  igPopFont();
  hud_scale_drawing(drawing);
}
// Classic Minimap, so a place on the map can be called out ("food at 3 o'clock"). The minimap moves in by
// classic_minimap_room so the badges stay on screen.
// Classic Look brings them too: vlither 1.6's minimap had them.
static bool classic_minimap_on(tuser_data* usr) { return usr->usrs.classic_minimap || user_settings_classic_look(&usr->usrs); }
static void draw_classic_minimap(tenv* env) {
  if (classic_minimap_on(env->usr)) hour_badges(env);
}
static float classic_minimap_room(tuser_data* usr) {
  return classic_minimap_on(usr) ? fmaxf(0, hour_badge_room(usr)) : 0;
}

// ---- Layouts (LAYOUT_*): the HUD as vlither 1.6 and the NTL mod had it. ----

// What every layout keeps at the top left: the hotkeys' list with Always Show Hotkeys on, and the Social button under it.
static void layout_hotkey_menu(tenv* env, float y) {
  tuser_data* usr = env->usr;
  user_settings* usrs = &usr->usrs;
  float entry_y = y;
#ifdef __ANDROID__
  // The Menu button; with a keyboard attached the PC's list follows under it.
  y = entry_y = touch_controls_menu(env, y);
  if (touch_controls_keyboard() && hud_visible(env, HUD_HOTKEYS) && usrs->always_show_hotkeys) {
#else
  if (hud_visible(env, HUD_HOTKEYS) && usrs->always_show_hotkeys) {
#endif
    hud_group_begin(env, HUD_HOTKEYS, (ImVec2){igGetStyle()->WindowPadding.x, y});
    igPushFont(usr->imgui_data.mono_font[usrs->stats_font_size], usr->imgui_data.mono_font[usrs->stats_font_size]->LegacySize);
    display_hotkeys(usr, 0, usrs->stats_font_size, 1);
    igPopFont();
    hud_group_end(HUD_HOTKEYS);
    if (!game_layout_active()->items[HUD_HOTKEYS].x) entry_y = igGetCursorPosY();
  }
  ui_social_set_entry_y(entry_y + 6);
}

static int hud_layout(const user_settings* usrs);

static void place_minimap(tenv* env, float x, float y) {
  float* circle = env->usr->r->global.minimap_circ;
  float size = env->usr->usrs.minimap_size;
  ImVec2 scale = hud_size_scale(HUD_MINIMAP);
  circle[2] = size * scale.x;
  circle[3] = size * scale.y;
  float pad = hud_layout(&env->usr->usrs) == LAYOUT_NTL ? 7 : fmaxf(0, classic_minimap_room(env->usr));
  float footer = hud_layout(&env->usr->usrs) != LAYOUT_CLASSIC &&
                 hud_layout(&env->usr->usrs) != LAYOUT_NTL ?
      env->usr->imgui_data.mono_font[env->usr->usrs.stats_font_size]->LegacySize + igGetStyle()->ItemSpacing.y : 0;
  ImVec2 pos = hud_place(env, HUD_MINIMAP, (ImVec2){x - pad, y - pad},
                        (ImVec2){size + 2 * pad, size + 2 * pad + footer});
  circle[0] = pos.x + pad * scale.x;
  circle[1] = pos.y + pad * scale.y;
  env->usr->r->global.minimap_opacity = 1;
}

// vlither 1.6: the minimap in the bottom right corner, with room for its hours around it.
static void classic_minimap(tenv* env, bool place) {
  tuser_data* usr = env->usr;
  float size = usr->usrs.minimap_size, room = hour_badge_room(usr);
  if (place) place_minimap(env, env->ctx->size[0] - size - room, env->ctx->size[1] - size - room);
  hour_badges(env);
}

// vlither 1.6's top ten: the place in white, the name and the score in the snake's colour, the player's own row in
// bold. Below the ten, the player's place when it is lower.
static void classic_leaderboard(tenv* env, bool with_clan) {
  tuser_data* usr = env->usr;
  tcontext* ctx = env->ctx;
  game_data* gdata = &usr->gdata;
  user_settings* usrs = &usr->usrs;
  ImGuiStyle* style = igGetStyle();
  if (!gdata->data.gotlb) return;
  const game_layout* layout = game_layout_active();
  int rows = game_layout_leaderboard_rows(layout);
  bool own_row = game_layout_leaderboard_extra(layout, gdata->data.rank);
  ImFont* font = usr->imgui_data.regular_font[usrs->lb_font_size];
  ImFont* bold = usr->imgui_data.regular_font_bold[usrs->lb_font_size];
  igPushFont(font, font->LegacySize);
  ImVec2 size;
  igCalcTextSize(&size, "999", NULL, false, -1);
  float place_width = size.x;
  igCalcTextSize(&size, "ABCDEFGHIJKLMNOPQRSTUVWX", NULL, false, -1);
  float name_width = size.x;
  igCalcTextSize(&size, "9999999", NULL, false, -1);
  float score_width = size.x;
  float width = place_width + name_width + score_width + style->CellPadding.x * 6;
  float x = ctx->size[0] - width - style->WindowPadding.x - 4;
  if (!hud_visible(env, HUD_TOP_TEN)) {
    igPopFont();
    if (with_clan) {
      igSetCursorPos((ImVec2){x, style->WindowPadding.y});
      ui_social_clan_overlay(env, false);
    }
    return;
  }
  float left = x, heading_x = x, height = 0;
  ImVec2 heading_size = {0};
  // 1.6 had no title over its top ten: the player's own one only (Settings -> General -> Interface), larger and
  // red as in Vlither-Social's layout, centred over the table and kept on screen when long.
  if (usrs->leaderboard_heading[0]) {
    ImFont* heading_font = bold;
    igPushFont(heading_font, heading_font->LegacySize * 1.5f);
    igCalcTextSize(&heading_size, usrs->leaderboard_heading, NULL, false, -1);
    heading_x = fmaxf(style->WindowPadding.x, fminf(x+(width-heading_size.x)*.5f,ctx->size[0]-style->WindowPadding.x-heading_size.x));
    left = fminf(x, heading_x);
    height = heading_size.y + style->ItemSpacing.y;
    igPopFont();
  }
  ImVec2 at = hud_place(env, HUD_TOP_TEN, (ImVec2){left, style->WindowPadding.y},
                       (ImVec2){fmaxf(x + width, heading_x + heading_size.x) - left,
                                height + (font->LegacySize + 2 * fmaxf(0, style->CellPadding.y - 2)) * (rows + own_row)});
  x += at.x - left;
  hud_drawing drawing = hud_start_drawing(HUD_TOP_TEN, at, true);
  mark_top10_anchor(at.x, at.y);
  igSetCursorPos((ImVec2){heading_x + at.x - left, at.y});
  if (usrs->leaderboard_heading[0]) {
    igPushFont(bold, bold->LegacySize * 1.5f);
    igTextColored((ImVec4){1, .2f, .2f, 1}, "%s", usrs->leaderboard_heading);
    igPopFont();
  }
  igSetCursorPosX(x);
  igPushStyleVar_Vec2(ImGuiStyleVar_CellPadding, (ImVec2){style->CellPadding.x, fmaxf(0, style->CellPadding.y - 2)});
  ImGuiTableFlags flags = ImGuiTableFlags_NoHostExtendX;
  if (drawing.scale.x != 1 || drawing.scale.y != 1) flags |= ImGuiTableFlags_NoClip;
  if (igBeginTable("classic_leaderboard", 3, flags, (ImVec2){width, 0}, 0)) {
    igTableSetupColumn("##place", ImGuiTableColumnFlags_WidthFixed, place_width, 0);
    igTableSetupColumn("##name", ImGuiTableColumnFlags_WidthFixed, name_width, 0);
    igTableSetupColumn("##score", ImGuiTableColumnFlags_WidthFixed, score_width, 0);
    ImU32 marks[NUM_LEADERBOARD_ENTRIES];
    ui_social_top10_colors(env, marks, NUM_LEADERBOARD_ENTRIES);
    for (int row = 0; row < rows; row++) {
      const vec3s* group = gdata->cg_colors + gdata->data.lb.entries[row].cv;
      bool mine = gdata->data.lb_pos == row + 1;
      ImVec4 color = {group->x, group->y, group->z, mine ? 1 : .8f};
      if (marks[row]) { igColorConvertU32ToFloat4(&color, marks[row]); color.w = 1; }
      if (mine) igPushFont(bold, bold->LegacySize);
      igTableNextRow(ImGuiTableRowFlags_None, 0);
      igTableSetColumnIndex(0);
      if (marks[row]) { ImVec2 at; igGetCursorScreenPos(&at); ui_social_top10_mark(igGetWindowDrawList(), at, igGetTextLineHeight(), row, marks[row]); }
      igText("%d", row + 1);
      igTableSetColumnIndex(1);
      if (gdata->data.lb.entries[row].nickname[0]) imgui_recording_text(gdata->data.lb.entries[row].nickname, mine ? killcam_recording_nick(env) : NULL, color.x,color.y,color.z,color.w);
      igTableSetColumnIndex(2);
      igTextColored(color, "%d", gdata->data.lb.entries[row].score);
      if (mine) igPopFont();
    }
    if (own_row) {
      igPushFont(bold, bold->LegacySize);
      igTableNextRow(ImGuiTableRowFlags_None, 0);
      igTableSetColumnIndex(0);
      igText("%d", gdata->data.rank);
      igTableSetColumnIndex(1);
      imgui_recording_text(server_view_nickname(usrs->nickname), killcam_recording_nick(env), 1,1,1,1);
      igTableSetColumnIndex(2);
      igText("%d", gdata->data.score);
      igPopFont();
    }
    igEndTable();
  }
  igPopStyleVar(1);
  igPopFont();
  hud_scale_drawing(drawing);
  if (with_clan) {
    igSetCursorPosX(x);
    if (drawing.scale.y != 1)
      igSetCursorPosY(at.y + (igGetCursorPosY() - at.y) * drawing.scale.y);
    ui_social_clan_overlay(env, false);
  }
}

// One line of vlither 1.6's statistics: the label, then its value in bold.
static void classic_stat(tenv* env, float x, float y, const char* label, ImVec4 value_color, const char* value) {
  tuser_data* usr = env->usr;
  int size = usr->usrs.stats_font_size;
  igSetCursorPos((ImVec2){x, y});
  igPushFont(usr->imgui_data.regular_font[size], usr->imgui_data.regular_font[size]->LegacySize);
  igTextColored((ImVec4){1, 1, 1, .5f}, "%s", label);
  igSameLine(0, -1);
  igPopFont();
  igPushFont(usr->imgui_data.regular_font_bold[size], usr->imgui_data.regular_font_bold[size]->LegacySize);
  igTextColored(value_color, "%s", value);
  igPopFont();
}

// vlither 1.6's HUD: FPS, kills, length and rank in the bottom left corner, the top ten in the top right one,
// and the minimap with its compass in the bottom right one.
static void draw_classic_hud(tenv* env) {
  tuser_data* usr = env->usr;
  tcontext* ctx = env->ctx;
  game_data* gdata = &usr->gdata;
  user_settings* usrs = &usr->usrs;
  ImGuiStyle* style = igGetStyle();
  layout_hotkey_menu(env, style->WindowPadding.y);

  igPushFont(usr->imgui_data.regular_font[usrs->stats_font_size], usr->imgui_data.regular_font[usrs->stats_font_size]->LegacySize);
  float line = igGetTextLineHeightWithSpacing();
  igPopFont();
  float default_bottom = ctx->size[1] - 2;
  if (hud_visible(env, HUD_CLASSIC_STATS)) {
    char value[48];
    ImVec2 stats = hud_place(env, HUD_CLASSIC_STATS, (ImVec2){4, default_bottom - line * 4},
                             (ImVec2){hud_extent[HUD_CLASSIC_STATS].x, line * 4});
    float bottom = stats.y + line * 4;
    group_drawing = hud_start_drawing(HUD_CLASSIC_STATS, stats, true);
    igSetCursorPos(stats);
    igBeginGroup();
    snprintf(value, sizeof(value), "%d/%d", gdata->data.rank, gdata->data.slither_count);
    classic_stat(env, stats.x, bottom - line, LocalizeText("TEXT_CLASSIC_HUD_RANK"), (ImVec4){1, 1, 1, .6f}, value);
    snprintf(value, sizeof(value), "%d", gdata->data.score);
    classic_stat(env, stats.x, bottom - line * 2, LocalizeText("TEXT_CLASSIC_HUD_LENGTH"), (ImVec4){1, 1, 1, .8f}, value);
    snprintf(value, sizeof(value), "%d", gdata->data.kills);
    classic_stat(env, stats.x, bottom - line * 3, LocalizeText("TEXT_CLASSIC_HUD_KILLS"), (ImVec4){1, 1, 1, .8f}, value);
    snprintf(value, sizeof(value), "%d", gdata->data.fps);
    classic_stat(env, stats.x, bottom - line * 4, LocalizeText("TEXT_CLASSIC_HUD_FPS"), (ImVec4){1, 1, .6f, .8f}, value);
    // The party list goes under the Top 10; above these statistics only when there is none.
    hud_group_end(HUD_CLASSIC_STATS);
  }
  ui_social_party_list(env, default_bottom - line * 4 - 6);

  classic_leaderboard(env, true);
  if (hud_visible(env, HUD_MINIMAP)) {
    classic_minimap(env, true);
    ui_social_clan_overlay(env, true);
  }
  ui_social_event_progress(env, ctx->size[1] - style->WindowPadding.y - line);
  igDummy((ImVec2){0, 0});
}

// A line of the NTL mod's statistics, in pieces of their own colour and font, ending at right. Returns its height.
typedef struct ntl_piece { const char* text; ImU32 color; ImFont* font; float size; } ntl_piece;
static float ntl_line(float right, float bottom, const ntl_piece* pieces, int count, bool visible) {
  float width = 0, height = 0;
  ImVec2 sizes[8];
  for (int i = 0; i < count; i++) {
    ImFont_CalcTextSizeA(&sizes[i], pieces[i].font, pieces[i].size, FLT_MAX, 0, pieces[i].text, NULL, NULL);
    width += sizes[i].x;
    height = fmaxf(height, sizes[i].y);
  }
  if (!visible) return height;
  ImDrawList* draw = igGetWindowDrawList();
  float x = right - width;
  for (int i = 0; i < count; i++) {
    // Each piece sits on the line's baseline, so a larger one does not lift the rest.
    ImDrawList_AddText_FontPtr(draw, pieces[i].font, pieces[i].size, (ImVec2){x, bottom - sizes[i].y}, pieces[i].color, pieces[i].text, NULL, 0, NULL);
    x += sizes[i].x;
  }
  return height;
}

// Where the NTL statistics in the bottom right corner begin, the frame before: the minimap sits above them.
static float ntl_stats_top = -1;
// The NTL minimap: in the bottom right corner, 16 pixels from the right edge and above the statistics, over a dark disc with a shadow, two
// quarters lighter than the others and a cross through it.
static void ntl_minimap(tenv* env, bool place) {
  tcontext* ctx = env->ctx;
  float size = env->usr->usrs.minimap_size;
  float stats_top = ntl_stats_top > 0 ? ntl_stats_top : ctx->size[1] - 120;
  if (place) place_minimap(env, ctx->size[0] - size - 16, stats_top - size - 12);
  const float* circle = env->usr->r->global.minimap_circ;
  hud_drawing drawing = hud_start_drawing(HUD_MINIMAP, (ImVec2){circle[0],circle[1]}, false);
  float radius = size * .5f;
  ImVec2 center = {circle[0] + radius, circle[1] + radius};
  ImDrawList* draw = igGetWindowDrawList();
  ImDrawList_AddCircleFilled(draw, (ImVec2){center.x, center.y + 3}, radius + 4, 0x50000000, 48);
  ImDrawList_AddCircleFilled(draw, center, radius, 0x33685848, 48);
  for (int quarter = 0; quarter < 2; quarter++) {
    float from = quarter * (float)M_PI;
    ImDrawList_PathLineTo(draw, center);
    ImDrawList_PathArcTo(draw, center, radius, from, from + (float)M_PI * .5f, 16);
    ImDrawList_PathFillConvex(draw, 0x33908070);
  }
  ImDrawList_AddLine(draw, (ImVec2){center.x, center.y - radius}, (ImVec2){center.x, center.y + radius}, 0x80302620, 1);
  ImDrawList_AddLine(draw, (ImVec2){center.x - radius, center.y}, (ImVec2){center.x + radius, center.y}, 0x80302620, 1);
  hud_scale_drawing(drawing);
}

// The NTL top ten: a box in the top right corner headed "Leaderboard", with the place, the name and the score in
// faint white, the player's own row bright and bold. Below the ten, the player's place when it is lower.
static void ntl_leaderboard(tenv* env, bool with_clan) {
  tuser_data* usr = env->usr;
  tcontext* ctx = env->ctx;
  game_data* gdata = &usr->gdata;
  user_settings* usrs = &usr->usrs;
  if (!gdata->data.gotlb) return;
  const game_layout* layout = game_layout_active();
  int rows = game_layout_leaderboard_rows(layout);
  bool own_row = game_layout_leaderboard_extra(layout, gdata->data.rank);
  ImFont* font = usr->imgui_data.regular_font[usrs->lb_font_size];
  ImFont* bold = usr->imgui_data.regular_font_bold[usrs->lb_font_size];
  float text = font->LegacySize, k = text / 12, row = text * 1.5f;
  float width = 255 * k, right = ctx->size[0] - 4, left = right - width, top = 4;
  if (!hud_visible(env, HUD_TOP_TEN)) {
    if (with_clan) {
      igSetCursorScreenPos((ImVec2){left, top});
      ui_social_clan_overlay(env, false);
    }
    return;
  }
  ImDrawList* draw = igGetWindowDrawList();
  const char* heading = usrs->leaderboard_heading[0] ? usrs->leaderboard_heading : LocalizeText("TEXT_NTL_LEADERBOARD");
  ImVec2 size;
  ImFont_CalcTextSizeA(&size, bold, text * 1.75f, FLT_MAX, 0, heading, NULL, NULL);
  float heading_x=left+(width-size.x)*.5f;
  float extent_left = fminf(left, heading_x);
  ImVec2 at = hud_place(env, HUD_TOP_TEN, (ImVec2){extent_left, top},
                        (ImVec2){fmaxf(right, heading_x + size.x) - extent_left, 29 * k + row * (rows + own_row)});
  float dx = at.x - extent_left;
  heading_x += dx;
  left += dx;
  right += dx;
  top = at.y;
  hud_drawing drawing = hud_start_drawing(HUD_TOP_TEN, at, false);
  mark_top10_anchor(at.x, at.y);
  ImDrawList_AddText_FontPtr(draw, bold, text * 1.75f, (ImVec2){heading_x, top}, 0x80ffffff, heading, NULL, 0, NULL);
  float y = top + 29 * k;
  ImU32 marks[NUM_LEADERBOARD_ENTRIES];
  ui_social_top10_colors(env, marks, NUM_LEADERBOARD_ENTRIES);
  for (int i = 0; i < rows + own_row; i++, y += row) {
    bool extra = i == rows;
    bool mine = extra || gdata->data.lb_pos == i + 1;
    ImFont* face = mine ? bold : font;
    ImU32 mark = extra ? 0 : marks[i];
    ImU32 color = mark ? mark | 0xff000000 : mine ? 0xffffffff : 0xb3ffffff;
    char place[16], score[16];
    snprintf(place, sizeof(place), "%d", extra ? gdata->data.rank : i + 1);
    snprintf(score, sizeof(score), "%d", extra ? gdata->data.score : gdata->data.lb.entries[i].score);
    const char* name = extra ? server_view_nickname(usrs->nickname) : gdata->data.lb.entries[i].nickname;
    ImFont_CalcTextSizeA(&size, face, text, FLT_MAX, 0, place, NULL, NULL);
    ImDrawList_AddText_FontPtr(draw, face, text, (ImVec2){left + 30 * k - size.x, y}, color, place, NULL, 0, NULL);
    ui_social_top10_mark(draw, (ImVec2){left + 30 * k - size.x, y}, text, extra ? -1 : i, mark);
    ImFont_CalcTextSizeA(&size, face, text, FLT_MAX, 0, score, NULL, NULL);
    ImDrawList_AddText_FontPtr(draw, face, text, (ImVec2){right - 4 * k - size.x, y}, color, score, NULL, 0, NULL);
    ImVec4 clip = {left + 38 * k, y, right - 58 * k, y + row};
    int identity_first = draw->VtxBuffer.Size;
    ImDrawList_AddText_FontPtr(draw, face, text, (ImVec2){clip.x, y}, color, name, NULL, 0, &clip);
    imgui_recording_replace(draw, identity_first, mine ? killcam_recording_nick(env) : NULL, face, text, clip.x, y, color, (float*)&clip);
  }
  hud_scale_drawing(drawing);
  if (with_clan) {
    igSetCursorScreenPos((ImVec2){left, top + (y - top) * drawing.scale.y + 6});
    ui_social_clan_overlay(env, false);
  }
}

// The NTL mod's HUD: the top ten boxed in the top right corner; its statistics right-aligned in faint Consolas above
// the minimap (version with FPS and ping, the server, time and length rate, rank and length, kills and kill rate);
// the clock and the FPS and ping graph in the bottom left corner.
static void draw_ntl_hud(tenv* env) {
  tuser_data* usr = env->usr;
  tcontext* ctx = env->ctx;
  game_data* gdata = &usr->gdata;
  user_settings* usrs = &usr->usrs;
  ImGuiStyle* style = igGetStyle();
  layout_hotkey_menu(env, style->WindowPadding.y);
  ntl_leaderboard(env, true);

  ImFont* mono = usr->imgui_data.mono_font[usrs->stats_font_size];
  ImFont* mono_bold = usr->imgui_data.mono_font_bold[usrs->stats_font_size];
  float text = mono->LegacySize;
  const ImU32 label = 0x80ffffff, value = 0xc0ffffff, cyan = 0xffffff00;
  float right = ctx->size[0] - 30, bottom = ctx->size[1] - 8;
  float stats_height = 5.2f * text + 16;
  float stats_width = 20 * text;
  ImVec2 stats = hud_place(env, HUD_NTL_STATS, (ImVec2){right - stats_width, bottom - stats_height},
                          (ImVec2){stats_width, stats_height});
  right = stats.x + stats_width;
  bottom = stats.y + stats_height;
  int seconds = (int)gdata->data.play_etm;
  float minutes = seconds / 60.0f;
  char version[48], fps[16], ping[16], line[96], time_text[24], number[16];
  snprintf(version, sizeof(version), "Vlither-Social v%s ", APP_VERSION);
  snprintf(fps, sizeof(fps), "%d", gdata->data.fps);
  snprintf(ping, sizeof(ping), "%d", gdata->data.ping);
  snprintf(time_text, sizeof(time_text), "%02d:%02d:%02d", seconds / 3600, seconds % 3600 / 60, seconds % 60);

  bool stats_visible = hud_visible(env, HUD_NTL_STATS);
  hud_drawing stats_drawing = hud_start_drawing(HUD_NTL_STATS, stats, false);
  snprintf(line, sizeof(line), LocalizeText("TEXT_NTL_HUD_KILLS"), gdata->data.kills,
           gdata->data.kills ? roundf(gdata->data.score / (float)gdata->data.kills / 100) / 10 : 0.0f);
  bottom -= ntl_line(right, bottom, (ntl_piece[]){{line, label, mono, text}}, 1, stats_visible) + 4;
  snprintf(line, sizeof(line), LocalizeText("TEXT_NTL_HUD_RANK"), gdata->data.rank, gdata->data.slither_count);
  snprintf(number, sizeof(number), "%d", gdata->data.score);
  bottom -= ntl_line(right, bottom, (ntl_piece[]){{line, label, mono, text}, {" ", label, mono, text}, {number, value, mono_bold, text * 1.2f}}, 3, stats_visible) + 4;
  char rate[96];
  snprintf(rate, sizeof(rate), LocalizeText("TEXT_NTL_HUD_TIME"), time_text, minutes >= .5f ? gdata->data.score / minutes / 1000 : 0.0f);
  bottom -= ntl_line(right, bottom, (ntl_piece[]){{rate, label, mono, text}}, 1, stats_visible) + 4;
  bottom -= ntl_line(right, bottom, (ntl_piece[]){{LocalizeText("TEXT_NTL_HUD_IP"), label, mono, text}, {" ", label, mono, text}, {usrs->ipv4, value, mono_bold, text}}, 3, stats_visible) + 4;
  bottom -= ntl_line(right, bottom, (ntl_piece[]){{version, cyan, mono, text * .8f}, {"FPS: ", label, mono, text}, {fps, cyan, mono, text},
                                                  {" @ ", label, mono, text}, {ping, cyan, mono, text}, {" ms", label, mono, text}}, 6, stats_visible);
  if (stats_visible) hud_scale_drawing(stats_drawing);
  ntl_stats_top = bottom - stats.y + ctx->size[1] - 8 - stats_height;
  if (hud_visible(env, HUD_MINIMAP)) {
    ntl_minimap(env, true);
    ui_social_clan_overlay(env, true);
  }

  // The bottom left corner: the clock, and the graph above it.
  time_t now = time(NULL);
  struct tm* local = localtime(&now);
  char clock_text[16] = "";
  if (local) strftime(clock_text, sizeof(clock_text), "%H:%M:%S", local);
  ImVec2 clock_size;
  ImFont_CalcTextSizeA(&clock_size, mono, text, FLT_MAX, 0, clock_text, NULL, NULL);
  ImDrawList* draw = igGetWindowDrawList();
  float graph_width = fminf(500, ctx->size[0] * .3f), graph_height = graph_width * .2f;
  float block_top = usrs->hide_perf_graph ? ctx->size[1] - 5 - clock_size.y : ctx->size[1] - 40 - graph_height;
  if (hud_visible(env, HUD_NTL_PERFORMANCE)) {
    ImVec2 perf = hud_place(env, HUD_NTL_PERFORMANCE, (ImVec2){4, block_top},
                            (ImVec2){usrs->hide_perf_graph ? clock_size.x + 6 : graph_width, ctx->size[1] - 5 - block_top});
    hud_drawing drawing = hud_start_drawing(HUD_NTL_PERFORMANCE, perf, false);
    ImDrawList_AddText_FontPtr(draw, mono, text, (ImVec2){perf.x + 6, perf.y + ctx->size[1] - 5 - clock_size.y - block_top}, 0x60ffffff, clock_text, NULL, 0, NULL);
    if (!usrs->hide_perf_graph) {
      sample_perf(gdata);
      ImVec2 min = perf, max = {perf.x + graph_width, perf.y + graph_height};
      ImDrawList_AddRectFilled(draw, min, max, 0x38000000, 4, 0);
      ImDrawList_AddRect(draw, min, max, 0x24ffffff, 4, 0, 1);
      draw_perf_lines_in(draw, min, max, 0xffd9c636, 0xff57d66c);
    }
    hud_scale_drawing(drawing);
  }
  // The party list goes under the Top 10; above the graph (or the clock) only when there is none.
  ui_social_party_list(env, block_top - 8);
  ui_social_event_progress(env, ctx->size[1] - style->WindowPadding.y - text);
  igDummy((ImVec2){0, 0});
}

// The layout of the HUD in a game: vlither 1.6's with Classic Look on, the player's own otherwise. The menus keep
// the player's layout either way.
static int hud_layout(const user_settings* usrs) { return user_settings_classic_look(usrs) ? LAYOUT_CLASSIC : usrs->layout_style; }

// Hide UI, second press: the minimap and the top ten alone, where the full overlay puts them.
void ui_overlay_minimap_only(tenv* env) {
  int layout = hud_layout(&env->usr->usrs);
  env->usr->r->global.minimap_opacity = 0;
  if (layout == LAYOUT_CLASSIC || layout == LAYOUT_NTL) {
    if (hud_visible(env, HUD_MINIMAP)) {
      if (layout == LAYOUT_CLASSIC) classic_minimap(env, true);
      else ntl_minimap(env, true);
      ui_social_clan_overlay(env, true);
    }
    if (layout == LAYOUT_CLASSIC) classic_leaderboard(env, false);
    else ntl_leaderboard(env, false);
    igDummy((ImVec2){0, 0});
    return;
  }
  tuser_data* usr = env->usr;
  tcontext* ctx = env->ctx;
  user_settings* usrs = &usr->usrs;
  ImGuiStyle* style = igGetStyle();
  if (hud_visible(env, HUD_MINIMAP)) {
    // The row under it, for the position line the overlay writes there, is one line of the statistics font.
    igPushFont(usr->imgui_data.mono_font[usrs->stats_font_size], usr->imgui_data.mono_font[usrs->stats_font_size]->LegacySize);
    float line_height = igGetTextLineHeightWithSpacing();
    igPopFont();
    float room = classic_minimap_room(usr);
    place_minimap(env, ctx->size[0] - usrs->minimap_size - style->WindowPadding.x - room,
                  ctx->size[1] - usrs->minimap_size - style->WindowPadding.y - line_height - room);
    draw_classic_minimap(env);
    ui_social_clan_overlay(env, true);
  }
  draw_leaderboard(env, false);
  // Whatever moved the cursor last, something is drawn after it: ImGui aborts at the window's end otherwise.
  igDummy((ImVec2){0, 0});
}

// The Assist laser, from the head to the cursor: drawn by the overlay, and on its own while Hide UI hides the rest,
// as it is aimed with and has its own hotkey.
void ui_overlay_laser(tenv* env) {
  game_data* gdata = &env->usr->gdata;
  user_settings* usrs = &env->usr->usrs;
#ifdef __ANDROID__
  // A phone has a laser setting per mode (Settings -> General -> Mobile).
  if (!usrs->touch_laser[usrs->hotkeys[HOTKEY_ASSIST].active ? 1 : 0]) return;
#else
  if (!usrs->hotkeys[HOTKEY_ASSIST].active) return;
#endif
  // By id: the player's own snake is not always the last one in the list.
  snake* me = tdarray_length(gdata->data.snakes) ? get_snake(gdata, gdata->data.snake_id) : NULL;
  if (!me) return;
  float a = me->alive_amt * (1 - me->dead_amt);
  float mww2 = env->ctx->size[0] / 2.0f, mhh2 = env->ctx->size[1] / 2.0f;
  float hx = me->xx + me->fx, hy = me->yy + me->fy;
  ImVec2 from = {mww2 + (hx - gdata->data.view_xx) * gdata->data.gsc,
                 mhh2 + (hy - gdata->data.view_yy) * gdata->data.gsc};
  ImVec2 to = {env->ms->pos[0], env->ms->pos[1]};
  float aim[2];
  if (touch_controls_aim(env, aim)) to = (ImVec2){aim[0], aim[1]};
  ImU32 color = igColorConvertFloat4ToU32(
      (ImVec4){usrs->laser_color[0], usrs->laser_color[1],
               usrs->laser_color[2], usrs->laser_color[3] * a});
  // With Record Laser off, a recorded game draws it after the recorder
  // has taken the frame: it is only noted here for then.
  if (killcam_keeps_out_laser()) {
    late_laser.waiting = true;
    late_laser.from = from;
    late_laser.to = to;
    late_laser.color = color;
    late_laser.thickness = usrs->laser_thickness;
  } else {
    ImDrawList_AddLine(igGetWindowDrawList(), from, to, color,
                       usrs->laser_thickness);
  }
}

void ui_overlay(tenv* env) {
  tuser_data* usr = env->usr;
  tcontext* ctx = env->ctx;
  game_data* gdata = &usr->gdata;
  user_settings* usrs = &usr->usrs;
  ui_social_set_entry_y(8);
  ui_social_set_request_y(igGetMainViewport()->WorkPos.y+8);

  int snakes_len = tdarray_length(gdata->data.snakes);
  if (snakes_len) {
    snake* me = gdata->data.snakes + (snakes_len - 1);

    if (gdata->data.snake_id == me->id) {
      int sct = me->sct + me->rsc;
      gdata->data.score = game_score(gdata, sct, me->fam);
    }
  }
  ui_overlay_laser(env);

  usr->r->global.minimap_opacity = 0;
  if (usrs->hotkeys[HOTKEY_HUD].active) ui_layout_media_live(env, game_layout_active());
  if (usrs->hotkeys[HOTKEY_HUD].active && hud_layout(usrs) == LAYOUT_CLASSIC) {
    draw_classic_hud(env);
  } else if (usrs->hotkeys[HOTKEY_HUD].active && hud_layout(usrs) == LAYOUT_NTL) {
    draw_ntl_hud(env);
  } else if (usrs->hotkeys[HOTKEY_HUD].active) {
    ImGuiStyle* style = igGetStyle();
    igPushFont(usr->imgui_data.mono_font[usrs->stats_font_size],
               usr->imgui_data.mono_font[usrs->stats_font_size]->LegacySize);

    float left_hud_y = style->WindowPadding.y;
    const game_layout* layout = game_layout_active();

    if (hud_visible(env, HUD_CONNECTION)) {
      char fps_text[256];
      char ping_text[32];
      char average_ping_text[32];
      snprintf(fps_text, sizeof(fps_text), LocalizeText("TEXT_FPS_09CDCEA7"), gdata->data.fps);
      snprintf(ping_text, sizeof(ping_text), LocalizeText("TEXT_MS_1BBB401D"), gdata->data.ping);
      snprintf(average_ping_text, sizeof(average_ping_text), LocalizeText("TEXT_MS_3CAF0DDC"),
               gdata->data.ping_average);

      const char* custom_connection = game_layout_label(layout, HUD_CONNECTION);
      if (*custom_connection) {
        char fps[16], ping[16], average[16];
        snprintf(fps, sizeof(fps), "%d", gdata->data.fps);
        snprintf(ping, sizeof(ping), "%d", gdata->data.ping);
        snprintf(average, sizeof(average), "%d", gdata->data.ping_average);
        game_layout_format_label(HUD_CONNECTION, custom_connection, fps, ping, average, fps_text, sizeof(fps_text));
        ping_text[0] = average_ping_text[0] = 0;
      }
      ImVec4 ping_color = {1, 1, 1, 0.8f};
      if (gdata->data.ping_trend > 0) {
        ping_color = (ImVec4){1, 0.35f, 0.35f, 0.9f};
      } else if (gdata->data.ping_trend < 0) {
        ping_color = (ImVec4){0.35f, 1, 0.35f, 0.9f};
      }

      ImVec2 fps_size;
      ImVec2 ping_size;
      ImVec2 average_ping_size;
      igCalcTextSize(&fps_size, fps_text, NULL, false, -1);
      igCalcTextSize(&ping_size, ping_text, NULL, false, -1);
      igCalcTextSize(&average_ping_size, average_ping_text, NULL, false, -1);
      float perf_width = fps_size.x + ping_size.x + average_ping_size.x +
                         style->ItemSpacing.x * 2;
      float graph_width = fmaxf(perf_width, 220);
      float perf_height = igGetTextLineHeight();
      if (!usrs->hide_perf_graph) perf_height += 45 + perf_height * 1.4f;
      float perf_extent = usrs->hide_perf_graph ? perf_width : graph_width;
      ImVec2 perf = hud_place(env, HUD_CONNECTION, (ImVec2){(ctx->size[0] - perf_extent) * .5f, style->WindowPadding.y},
                              (ImVec2){perf_extent, perf_height});
      hud_drawing drawing = hud_start_drawing(HUD_CONNECTION, perf, true);
      float perf_center = perf.x + perf_extent * .5f;
      igSetCursorPos((ImVec2){perf_center - perf_width * .5f, perf.y});
      igTextColored((ImVec4){1, 1, 1, 0.7f}, "%s", fps_text);
      if (!*custom_connection) {
        igSameLine(0, -1);
        igTextColored(ping_color, "%s", ping_text);
        igSameLine(0, -1);
        igTextColored((ImVec4){1, 1, 1, 0.7f}, "%s", average_ping_text);
      }
      ImVec2 perf_bottom;igGetItemRectMax(&perf_bottom);
      if (!usrs->hide_perf_graph) {
        sample_perf(gdata);
        float graph_height = 36;
        ImVec2 graph_min = {perf_center - graph_width * .5f, perf_bottom.y + 4};
        ImVec2 graph_max = {graph_min.x + graph_width, graph_min.y + graph_height};
        ImDrawList* graph = igGetWindowDrawList();
        ImDrawList_AddRectFilled(graph, graph_min, graph_max, 0x50000000, 3, 0);
        draw_perf_lines(graph, graph_min, graph_max);
        const ImU32 colors[2] = {PERF_PING_COLOR, PERF_FPS_COLOR};
        // Under it, small: which line is which.
        igPushFont(igGetFont(), igGetFontSize() * 0.7f);
        const char* names[2] = {LocalizeText("TEXT_GRAPH_FPS"), LocalizeText("TEXT_GRAPH_PING")};
        const ImU32 dots[2] = {colors[1], colors[0]};
        ImVec2 name_size[2], bar_size;
        igCalcTextSize(&name_size[0], names[0], NULL, false, -1);
        igCalcTextSize(&name_size[1], names[1], NULL, false, -1);
        igCalcTextSize(&bar_size, "|", NULL, false, -1);
        float dot = name_size[0].y * 0.3f, gap = name_size[0].y * 0.4f;
        float legend_width = name_size[0].x + name_size[1].x + bar_size.x + dot * 4 + gap * 4;
        ImVec2 at = {perf_center - legend_width * .5f, graph_max.y + 3};
        for (int i = 0; i < 2; i++) {
          ImDrawList_AddCircleFilled(graph, (ImVec2){at.x + dot, at.y + name_size[0].y * 0.5f}, dot, dots[i], 12);
          at.x += dot * 2 + gap;
          ImDrawList_AddText_Vec2(graph, at, 0xb3ffffff, names[i], NULL);
          at.x += name_size[i].x + gap;
          if (i == 0) {
            ImDrawList_AddText_Vec2(graph, at, 0x66ffffff, "|", NULL);
            at.x += bar_size.x + gap;
          }
        }
        perf_bottom.y = graph_max.y + 3 + name_size[0].y;
        // And under that: what holds the frame rate back right now.
        {
          static const char* const names[4] = {"CPU", "GPU", "MEM", "VSync"};
          // Blue for the CPU, yellow for the GPU, orange for memory.
          static const ImU32 tints[4] = {0xffff9a40, 0xff30d8ff, 0xff30a0ff, 0xb3ffffff};
          int which = vlither_bottleneck();
          if (which < 0 || which > 3) which = 0;
          const char* heading = LocalizeText("TEXT_GRAPH_BOTTLENECK");
          ImVec2 heading_size, value_size;
          igCalcTextSize(&heading_size, heading, NULL, false, -1);
          igCalcTextSize(&value_size, names[which], NULL, false, -1);
          ImVec2 line = {perf_center - (heading_size.x + gap + value_size.x) * .5f, perf_bottom.y + 2};
          ImDrawList_AddText_Vec2(graph, line, 0xb3ffffff, heading, NULL);
          ImDrawList_AddText_Vec2(graph, (ImVec2){line.x + heading_size.x + gap, line.y}, tints[which], names[which], NULL);
          perf_bottom.y = line.y + heading_size.y;
        }
        igPopFont();
      }
      hud_scale_drawing(drawing);
      if (game_layout_active()->items[HUD_CONNECTION].x)
        ui_social_set_request_y(style->WindowPadding.y + perf_height + 8);
      else ui_social_set_request_y(perf_bottom.y + 8);
    }
    float line_height = igGetTextLineHeightWithSpacing();
    ImVec2 icon_sz;
    igCalcTextSize(&icon_sz, "\ue971", NULL, false, -1);
    ImVec2 char_sz;
    igCalcTextSize(&char_sz, "-", NULL, false, -1);
    // The active clan goes above the player name.
    if (hud_visible(env, HUD_CURRENT_CLAN)) {
      hud_group_begin(env, HUD_CURRENT_CLAN, (ImVec2){style->WindowPadding.x, left_hud_y});
      igTextColored((ImVec4){1, 1, 1, 0.3}, "\ue972");
      igSameLine(0, -1);
      char tag[64], name[96], formatted[320];
      bool hidden_clan = server_incognito() && server_incognito_view_stage() == 2;
      if (!hidden_clan && ui_social_current_clan(tag, sizeof(tag), name, sizeof(name))) {
        const char* custom = game_layout_label(layout, HUD_CURRENT_CLAN);
        game_layout_format_label(HUD_CURRENT_CLAN, *custom ? custom : LocalizeText("TEXT_HUD_CURRENT_CLAN"),
                                 tag, name, NULL, formatted, sizeof(formatted));
        igTextColored((ImVec4){1, 1, 1, 0.5f}, "%s", formatted);
      } else igTextColored((ImVec4){1, 1, 1, 0.35f}, "%s", LocalizeText("TEXT_HUD_NO_ACTIVE_CLAN"));
      hud_group_end(HUD_CURRENT_CLAN);
    }
    left_hud_y += line_height;

    if (hud_visible(env, HUD_PLAYER_NAME)) {
      hud_group_begin(env, HUD_PLAYER_NAME, (ImVec2){style->WindowPadding.x, left_hud_y});
      igTextColored((ImVec4){1, 1, 1, 0.3}, "\ue971");
      igSameLine(0, -1);
      // The tag of the activated clan comes before the name.
      char clan_tag[80];
      char live_name[192];
      if (!(server_incognito() && server_incognito_view_stage() == 2) &&
          ui_social_snake_tag(env, gdata->data.snake_id, clan_tag, sizeof(clan_tag)))
        snprintf(live_name, sizeof(live_name), "%s %s", clan_tag, server_view_nickname(usrs->nickname));
      else snprintf(live_name, sizeof(live_name), "%s", server_view_nickname(usrs->nickname));
      const char* custom = game_layout_label(layout, HUD_PLAYER_NAME);
      char formatted[320];
      if (*custom) game_layout_format_label(HUD_PLAYER_NAME, custom, live_name, NULL, NULL, formatted, sizeof(formatted));
      imgui_recording_text(*custom ? formatted : live_name, killcam_recording_nick(env), 1,1,1,.5f);
      hud_group_end(HUD_PLAYER_NAME);
    }

    if (hud_visible(env, HUD_SERVER)) {
      hud_group_begin(env, HUD_SERVER, (ImVec2){style->WindowPadding.x, left_hud_y + line_height});
      igTextColored((ImVec4){1, 1, 1, 0.3}, "\ueaec");
      igSameLine(0, -1);
      const char* custom = game_layout_label(layout, HUD_SERVER);
      const char* address = game_singleplayer_active() ? LocalizeText("TEXT_PLAY_SINGLEPLAYER") : usrs->ipv4;
      char formatted[256];
      if (*custom) game_layout_format_label(HUD_SERVER, custom, address, NULL, NULL, formatted, sizeof(formatted));
      igTextColored((ImVec4){1, 1, 1, 0.5}, "%s", *custom ? formatted : address);

      hud_group_end(HUD_SERVER);
    }
    int tot_sec = (int)gdata->data.play_etm;
    int hours = tot_sec / 3600;
    int minutes = (tot_sec % 3600) / 60;
    int seconds = tot_sec % 60;

    if (hud_visible(env, HUD_TIMER)) {
      hud_group_begin(env, HUD_TIMER, (ImVec2){style->WindowPadding.x, left_hud_y + line_height * 2});
      igTextColored((ImVec4){1, 1, 1, 0.5f}, "\ue952");
      igSameLine(0, -1);
      const char* custom = game_layout_label(layout, HUD_TIMER);
      char time_text[32], formatted[160];
      snprintf(time_text, sizeof(time_text), "%02d:%02d:%02d", hours, minutes, seconds);
      if (*custom) game_layout_format_label(HUD_TIMER, custom, time_text, NULL, NULL, formatted, sizeof(formatted));
      igTextColored((ImVec4){1,1,1,.7f}, "%s", *custom ? formatted : time_text);
      hud_group_end(HUD_TIMER);
    }
    // The clan line took the free line above the hotkeys, so they stay where they were.
    float hotkey_y = left_hud_y + line_height * 3;
    float entry_y = hotkey_y;

#ifdef __ANDROID__
    // A phone has none of the keys: a Menu button with what they do (pc-port/android_touch.c). With a keyboard
    // attached the PC's list follows under it.
    hotkey_y = entry_y = touch_controls_menu(env, hotkey_y);
    if (touch_controls_keyboard() && hud_visible(env, HUD_HOTKEYS) && (usrs->hotkeys[HOTKEY_MENU].active || usrs->always_show_hotkeys)) {
#else
    if (hud_visible(env, HUD_HOTKEYS) && (usrs->hotkeys[HOTKEY_MENU].active || usrs->always_show_hotkeys)) {
#endif
      hud_group_begin(env, HUD_HOTKEYS, (ImVec2){style->WindowPadding.x, hotkey_y});
      display_hotkeys(usr, (icon_sz.x - char_sz.x) * 0.5f, usrs->stats_font_size, 1);
      hud_group_end(HUD_HOTKEYS);
      if (!game_layout_active()->items[HUD_HOTKEYS].x) entry_y = igGetCursorPosY();
    }
    ui_social_set_entry_y(entry_y + 6);

    float bottom_labels = ctx->size[1] - line_height * 3 - style->WindowPadding.y;
    ui_social_party_list(env, bottom_labels - 6);

    if (hud_visible(env, HUD_KILLS)) {
      hud_group_begin(env, HUD_KILLS, (ImVec2){style->WindowPadding.x, bottom_labels});
      igTextColored((ImVec4){1, 1, 1, 0.3}, "\ueaeb");
      igSameLine(0, -1);
      const char* custom = game_layout_label(layout, HUD_KILLS);
      if (*custom) {
        char value[16], other[16], formatted[256];
        snprintf(value, sizeof(value), "%d", gdata->data.kills);
        snprintf(other, sizeof(other), "%d", usrs->top_kills);
        game_layout_format_label(HUD_KILLS, custom, value, other, NULL, formatted, sizeof(formatted));
        igTextColored((ImVec4){1,1,1,.7f}, "%s", formatted);
      }
      else {
        igTextColored((ImVec4){1, 1, 1, 0.7}, "%d (%d)", gdata->data.kills,
                      usrs->top_kills);
      }
      hud_group_end(HUD_KILLS);
    }

    if (hud_visible(env, HUD_RANK)) {
      hud_group_begin(env, HUD_RANK, (ImVec2){style->WindowPadding.x, bottom_labels + line_height});
      igTextColored((ImVec4){1, 1, 1, 0.3}, "\ue9d9");
      igSameLine(0, -1);
      const char* custom = game_layout_label(layout, HUD_RANK);
      if (*custom) {
        char value[16], other[16], formatted[256];
        snprintf(value, sizeof(value), "%d", gdata->data.rank);
        snprintf(other, sizeof(other), "%d", gdata->data.slither_count);
        game_layout_format_label(HUD_RANK, custom, value, other, NULL, formatted, sizeof(formatted));
        igTextColored((ImVec4){1,1,1,.7f}, "%s", formatted);
      }
      else {
        // igPushFont(
        //     usr->imgui_data.mono_font_bold[usrs->stats_font_size],
        //     usr->imgui_data.mono_font_bold[usrs->stats_font_size]->LegacySize);
        igTextColored((ImVec4){1, 1, 1, 0.7}, "%d", gdata->data.rank);
        // igPopFont();
        igSameLine(0, 0);
        igTextColored((ImVec4){1, 1, 1, 0.5}, " / %d", gdata->data.slither_count);
      }
      hud_group_end(HUD_RANK);
    }

    if (hud_visible(env, HUD_SCORE)) {
      hud_group_begin(env, HUD_SCORE, (ImVec2){style->WindowPadding.x, bottom_labels + line_height * 2});
      igTextColored((ImVec4){1, 1, 1, 0.3}, "\ue99e");
      igSameLine(0, -1);
      const char* custom = game_layout_label(layout, HUD_SCORE);
      if (*custom) {
        char value[16], other[16], formatted[256];
        snprintf(value, sizeof(value), "%d", gdata->data.score);
        snprintf(other, sizeof(other), "%d", usrs->top_score);
        game_layout_format_label(HUD_SCORE, custom, value, other, NULL, formatted, sizeof(formatted));
        igTextColored((ImVec4){1,1,1,.7f}, "%s", formatted);
      }
      else {
        igPushFont(
            usr->imgui_data.mono_font_bold[usrs->stats_font_size],
            usr->imgui_data.mono_font_bold[usrs->stats_font_size]->LegacySize);
        igTextColored((ImVec4){1, 1, 1, 0.7}, "%d (%d)", gdata->data.score,
                      usrs->top_score);
        igPopFont();
      }
      hud_group_end(HUD_SCORE);
    }

    igPopFont();

    draw_leaderboard(env, true);
    if (hud_visible(env, HUD_MINIMAP)) {
      float px = (((gdata->data.view_xx - gdata->data.grd) * 2) /
                  ((gdata->data.flux_grd) * 2));
      float py = (((gdata->data.view_yy - gdata->data.grd) * 2) /
                  ((gdata->data.flux_grd) * 2));
      int pang = (int)roundf(glm_deg(atan2f(-py, px)));
      if (pang < 0) pang += 360;
      int dst = (int)roundf(sqrtf(px * px + py * py) * 100.0f);

      float map_room = classic_minimap_room(usr);
      float map_y = ctx->size[1] - usrs->minimap_size - style->WindowPadding.y - line_height - map_room;
      place_minimap(env, ctx->size[0] - usrs->minimap_size - style->WindowPadding.x - map_room, map_y);
      draw_classic_minimap(env);
      ui_social_clan_overlay(env,true);

      igPushFont(usr->imgui_data.mono_font[usrs->stats_font_size],
                 usr->imgui_data.mono_font[usrs->stats_font_size]->LegacySize);
      ImVec2 lctxtsz;
      igCalcTextSize(&lctxtsz, "--360° 100%", NULL, false, -1);

      const float* map = usr->r->global.minimap_circ;
      ImVec2 map_scale = hud_size_scale(HUD_MINIMAP);
      float gap = ctx->size[1] - style->WindowPadding.y - line_height - map_y - usrs->minimap_size;
      ImVec2 footer = {map[0] + map[2] * .5f - lctxtsz.x * map_scale.x * .5f,
                       map[1] + map[3] + gap * map_scale.y};
      hud_drawing drawing = hud_start_drawing(HUD_MINIMAP, footer, true);
      igSetCursorPos(footer);

      igTextColored((ImVec4){1, 1, 1, 0.3f}, "\ue947");
      igSameLine(0, -1);
      igTextColored((ImVec4){1, 1, 1, 0.7f}, LocalizeText("TEXT__12581307"), pang, dst);
      igPopFont();
      hud_scale_drawing(drawing);
    }

    char branding[256];
    const char* custom_branding = game_layout_label(layout, HUD_BRANDING);
    if (*custom_branding)
      game_layout_format_label(HUD_BRANDING, custom_branding, APP_VERSION, NULL, NULL, branding, sizeof(branding));
    else snprintf(branding, sizeof(branding), LocalizeText("TEXT_V_A8EDF200"), APP_VERSION);
    igPushFont(usr->imgui_data.mono_font[usrs->stats_font_size],
               usr->imgui_data.mono_font[usrs->stats_font_size]->LegacySize);
    ImVec2 branding_size;
    igCalcTextSize(&branding_size, branding, NULL, false, -1);
    float branding_y = ctx->size[1] - style->WindowPadding.y - branding_size.y;
    ui_social_event_progress(env, branding_y);
    if (hud_visible(env, HUD_BRANDING)) {
      ImVec2 at = hud_place(env, HUD_BRANDING, (ImVec2){(ctx->size[0] - branding_size.x) * .5f, branding_y}, branding_size);
      hud_drawing drawing = hud_start_drawing(HUD_BRANDING, at, true);
      igSetCursorPos(at);
      igTextColored((ImVec4){0.168f, 0.668f, 0.375f, 0.9f}, "%s", branding);
      hud_scale_drawing(drawing);
    }
    igPopFont();
    igDummy((ImVec2){0, 0});
  }
}
