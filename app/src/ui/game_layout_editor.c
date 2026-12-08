#include "../game/touch_controls.h"
#include "game_layout_editor.h"
#include "game_layout_media.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../game/loop.h"
#include "../localization.h"
#include "popup_utils.h"
#include "setting_preview.h"
#include "settings.h"
#include "social_ui.h"

static game_layout draft;
static bool requested, opened, local_entry, preview_assist;
static int expanded_item = -1;
static int dragging = -1, selected = -1, remove_pressed = -1, preset_index = -1;
static int scroll_to_item = -1;
static int editing_item = -1, restore_pressed = -1;
static char edited_label[GAME_LAYOUT_LABEL_SIZE];
static int edited_rows, edited_extra;
#define CURRENT_CLAN_NEW_KEY "LAYOUT_CURRENT_CLAN"
enum { EDITOR_ITEM_COUNT = HUD_ITEM_COUNT + GAME_LAYOUT_MEDIA_COUNT };
static ImVec2 grab;
static char preset_name[GAME_LAYOUT_NAME_SIZE], import_code[GAME_LAYOUT_MESSAGE_SIZE];
static const char* feedback;

bool ui_game_layout_available(const tenv* env) {
  return env->usr->gdata.conn == DISCONNECTED && env->usr->gdata.curr_screen != PLAYING &&
         !game_singleplayer_active();
}

bool ui_game_layout_editor_active(void) { return requested || opened; }

void ui_game_layout_open(tenv* env, const game_layout* received) {
  if (!ui_game_layout_available(env)) return;
  setting_preview_close(env);
  draft = received ? *received : *game_layout_active();
  if (!received || !draft.has_heading) {
    snprintf(draft.labels[0], sizeof(draft.labels[0]), "%s", env->usr->usrs.leaderboard_heading);
    draft.has_heading = true;
  }
  editing_item = restore_pressed = -1;
  requested = true;
  local_entry = received == NULL;
  preview_assist = env->usr->usrs.hotkeys[HOTKEY_ASSIST].active;
  expanded_item = -1;
  scroll_to_item = -1;
  selected = dragging = remove_pressed = preset_index = -1;
  preset_name[0] = import_code[0] = 0;
  feedback = NULL;
}

static const char* const item_labels[HUD_ITEM_COUNT] = {
  [HUD_TOP_TEN] = "TEXT_TOP_TEN_HEADING",
  [HUD_PLAYER_NAME] = "TEXT_LAYOUT_PLAYER",
  [HUD_SERVER] = "TEXT_LAYOUT_SERVER",
  [HUD_TIMER] = "TEXT_LAYOUT_TIMER",
  [HUD_HOTKEYS] = "TEXT_LAYOUT_HOTKEYS",
  [HUD_KILLS] = "TEXT_CLASSIC_HUD_KILLS",
  [HUD_RANK] = "TEXT_CLASSIC_HUD_RANK",
  [HUD_SCORE] = "TEXT_CLASSIC_HUD_LENGTH",
  [HUD_MINIMAP] = "TEXT_LAYOUT_MINIMAP",
  [HUD_PARTY] = "TEXT_LAYOUT_PARTY",
  [HUD_CONNECTION] = "TEXT_LAYOUT_CONNECTION",
  [HUD_BRANDING] = "TEXT_LAYOUT_VERSION",
  [HUD_CLASSIC_STATS] = "TEXT_LAYOUT_STATS",
  [HUD_NTL_STATS] = "TEXT_LAYOUT_STATS",
  [HUD_NTL_PERFORMANCE] = "TEXT_LAYOUT_PERFORMANCE",
  [HUD_CURRENT_CLAN] = "TEXT_LAYOUT_CURRENT_CLAN"
};

static const char* editor_item_label(int item) {
  if (item < HUD_ITEM_COUNT) return LocalizeText(item_labels[item]);
  static char label[64];
  snprintf(label, sizeof(label), LocalizeText("TEXT_LAYOUT_MEDIA_ITEM"), item - HUD_ITEM_COUNT + 1);
  return label;
}

static bool editor_visible(int item, bool assist) {
  if (item < HUD_ITEM_COUNT) return game_layout_visible(&draft, item, assist);
  const hud_media* media = &draft.media[item - HUD_ITEM_COUNT];
  return media->asset && !(media->hidden & (1u << assist));
}

static hud_position* editor_position(int item) {
  return item < HUD_ITEM_COUNT ? &draft.items[item] : &draft.media[item - HUD_ITEM_COUNT].position;
}

static hud_scale* editor_scale(int item) {
  return item < HUD_ITEM_COUNT ? &draft.scale[item] : &draft.media[item - HUD_ITEM_COUNT].scale;
}

static void editor_restore_item(int item) {
  if (item < HUD_ITEM_COUNT) game_layout_restore_item(&draft, item);
  else {
    hud_media* media = &draft.media[item - HUD_ITEM_COUNT];
    *media = (hud_media){.asset = media->asset};
  }
  feedback = NULL;
}

static void editor_load_layout(const game_layout* layout) {
  char heading[GAME_LAYOUT_LABEL_SIZE];
  snprintf(heading, sizeof(heading), "%s", draft.labels[0]);
  draft = *layout;
  if (!draft.has_heading) {
    draft.has_heading = true;
    snprintf(draft.labels[0], sizeof(draft.labels[0]), "%s", heading);
  }
}

static void scale_vertices(ImDrawList* draw, int first, ImVec2 at, float x, float y) {
  if (x == 1 && y == 1) return;
  for (int i = first; i < draw->VtxBuffer.Size; i++) {
    ImVec2* p = &draw->VtxBuffer.Data[i].pos;
    p->x = at.x + (p->x - at.x) * x;
    p->y = at.y + (p->y - at.y) * y;
  }
}

typedef struct { ImVec2 at, size; } preview_item;

typedef struct { int x, y; } resize_edge;
static struct {
  resize_edge edge;
  ImVec2 mouse, base_size;
  preview_item box;
} resize;

static void preview_graph(ImDrawList* draw, ImVec2 at, ImVec2 size) {
  ImVec2 end = {at.x + size.x, at.y + size.y};
  ImDrawList_AddRectFilled(draw, at, end, 0x60000000, 3, 0);
  for (int i = 0; i < 2; i++) {
    ImVec2 points[30];
    for (int j = 0; j < 30; j++)
      points[j] = (ImVec2){at.x + (j + 1) * size.x / 31,
                          at.y + size.y * (.32f + .36f * i + .11f * sinf(j + 2 * i) + .07f * cosf(j * 2.1f))};
    ImDrawList_AddPolyline(draw, points, 30, i ? 0xff70ce70 : 0xff30d8ff, 0, 1.5f);
  }
}

static ImVec2 sample_text_size(ImFont* font, float size, const char* text) {
  ImVec2 out;
  ImFont_CalcTextSizeA(&out, font, size, FLT_MAX, 0, text, NULL, NULL);
  return out;
}

static void sample_line(ImDrawList* draw, ImFont* font, float size, ImVec2 at, ImU32 color, const char* text) {
  ImDrawList_AddText_FontPtr(draw, font, size, at, color, text, NULL, 0, NULL);
}

static const char connection_sample[] = "144 FPS   31 ms   Ø 34 ms";

static void preview_custom_label(int item, const char* custom, char* out, size_t size) {
  static const char* const values[HUD_ITEM_COUNT][3] = {
    [HUD_PLAYER_NAME] = {"Nova"}, [HUD_SERVER] = {"192.0.2.10"}, [HUD_TIMER] = {"00:12:34"},
    [HUD_KILLS] = {"3","8"}, [HUD_RANK] = {"8","132"}, [HUD_SCORE] = {"6240","10820"},
    [HUD_CONNECTION] = {"144","31","34"}, [HUD_BRANDING] = {APP_VERSION},
    [HUD_CURRENT_CLAN] = {"NOVA", "Nova Squad"}
  };
  game_layout_format_label(item, custom, values[item][0], values[item][1], values[item][2], out, size);
}

static void draw_sample_item(ImDrawList* draw, int item, preview_item box, tenv* env, float scale, int style) {
  tuser_data* usr = env->usr;
  bool classic = style == LAYOUT_CLASSIC, ntl = style == LAYOUT_NTL;
  bool social = !classic && !ntl;
  ImFont* mono = usr->imgui_data.mono_font[usr->usrs.stats_font_size];
  ImFont* stats = classic ? usr->imgui_data.regular_font[usr->usrs.stats_font_size] : mono;
  float font_size = stats->LegacySize * scale;
  float line = (stats->LegacySize + igGetStyle()->ItemSpacing.y) * scale;
  ImVec2 at = box.at;
  ImU32 light = 0xcfffffff;
  if (item == HUD_TOP_TEN) {
    ImFont* font = social ? usr->imgui_data.mono_font[usr->usrs.lb_font_size] : usr->imgui_data.regular_font[usr->usrs.lb_font_size];
    ImFont* bold = social ? usr->imgui_data.mono_font_bold[usr->usrs.lb_font_size] : usr->imgui_data.regular_font_bold[usr->usrs.lb_font_size];
    float text_size = font->LegacySize * scale;
    const char* heading = draft.labels[0][0] ? draft.labels[0] :
        ntl ? LocalizeText("TEXT_NTL_LEADERBOARD") : social ? LocalizeText("TEXT_TOP_TEN_HEADING") : "";
    if (*heading) {
      float heading_size = text_size * (ntl ? 1.75f : 1.5f);
      ImVec2 title_size = sample_text_size(bold, heading_size, heading);
      sample_line(draw, bold, heading_size, (ImVec2){at.x + fmaxf(0, (box.size.x - title_size.x) * .5f), at.y},
                  ntl ? light : 0xff4444ff, heading);
      at.y += heading_size + 4 * scale;
    }
    const char* names[] = {"Orion", "Cirrus", "Jade", "Mistral", "Nova", "Echo", "Comet", "Sage", "Ember", "Iris"};
    float row = ntl ? text_size * 1.5f : text_size + (classic ? 2 : 4) * scale;
    float name_x = at.x + sample_text_size(font, text_size, "999.").x + 8 * scale;
    int rows = game_layout_leaderboard_rows(&draft);
    bool own_row = game_layout_leaderboard_extra(&draft, 24);
    for (int i = 0; i < rows + own_row; i++, at.y += row) {
      bool own = i == rows;
      char rank[8], score[16];
      snprintf(rank, sizeof(rank), "%2d.", own ? 24 : i + 1);
      snprintf(score, sizeof(score), "%d", own ? 6240 : 26380 - i * 1780);
      ImFont* face = own ? bold : font;
      sample_line(draw, face, text_size, at, light, rank);
      sample_line(draw, face, text_size, (ImVec2){name_x, at.y}, 0xffdbdbc8,
                  own ? LocalizeText("TEXT_LAYOUT_YOUR_ROW") : names[i]);
      ImVec2 score_size = sample_text_size(font, text_size, score);
      sample_line(draw, font, text_size, (ImVec2){box.at.x + box.size.x - score_size.x, at.y}, light, score);
    }
  } else if (item == HUD_MINIMAP) {
    float radius = fminf(box.size.x, box.size.y) * .44f;
    ImVec2 center = {at.x + box.size.x * .5f, at.y + radius * 1.12f};
    ImDrawList_AddCircleFilled(draw, center, radius, 0xa8474352, 48);
    ImDrawList_AddCircle(draw, center, radius, 0xa0c9c5d7, 48, 1);
    if (!social || usr->usrs.classic_minimap) {
      ImDrawList_AddLine(draw, (ImVec2){center.x - radius, center.y}, (ImVec2){center.x + radius, center.y}, 0x65ffffff, 1);
      ImDrawList_AddLine(draw, (ImVec2){center.x, center.y - radius}, (ImVec2){center.x, center.y + radius}, 0x65ffffff, 1);
    }
    ImDrawList_AddCircleFilled(draw, (ImVec2){center.x + radius * .23f, center.y - radius * .25f}, 3 * scale, 0xffffffff, 12);
    ImDrawList_AddCircleFilled(draw, (ImVec2){center.x - radius * .46f, center.y + radius * .32f}, 2 * scale, 0xff78cdd3, 12);
    if (social) sample_line(draw, mono, font_size, (ImVec2){center.x - font_size * 2.2f, at.y + box.size.y - line}, light, "54°  36%");
  } else if (item == HUD_HOTKEYS) {
    // Show the current bindings, including the conditional rows, as a single item.
    ImVec2 spacing = igGetStyle()->ItemSpacing;
    igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing, (ImVec2){spacing.x * scale, spacing.y * scale});
    bool assist = usr->usrs.hotkeys[HOTKEY_ASSIST].active;
    usr->usrs.hotkeys[HOTKEY_ASSIST].active = preview_assist;
    display_hotkeys(usr, 0, usr->usrs.stats_font_size, scale);
    usr->usrs.hotkeys[HOTKEY_ASSIST].active = assist;
    igPopStyleVar(1);
  } else if (item == HUD_PARTY) {
    ImVec2 end = {at.x + box.size.x, at.y + box.size.y};
    ImDrawList_AddRectFilled(draw, at, end, 0x60000000, 6, 0);
    ImDrawList_AddRect(draw, at, end, 0x99ffffff, 6, 0, 1);
    sample_line(draw, mono, font_size, (ImVec2){at.x + 8 * scale, at.y + 7 * scale}, 0xff78cdd3, LocalizeText("TEXT_LAYOUT_PARTY"));
    sample_line(draw, mono, font_size, (ImVec2){at.x + 8 * scale, at.y + 7 * scale + line}, light, "Nova     6,240");
    sample_line(draw, mono, font_size, (ImVec2){at.x + 8 * scale, at.y + 7 * scale + 2 * line}, light, "Echo     3,800");
  } else if (item == HUD_CONNECTION || item == HUD_NTL_PERFORMANCE) {
    const char* custom = game_layout_label(&draft, item);
    char formatted[256];
    if (*custom) preview_custom_label(item, custom, formatted, sizeof(formatted));
    sample_line(draw, mono, font_size, at, light, *custom ? formatted : social ? connection_sample : "00:12:34");
    if (!usr->usrs.hide_perf_graph) preview_graph(draw, (ImVec2){at.x, at.y + line}, (ImVec2){box.size.x, box.size.y - line});
  } else if (item == HUD_CLASSIC_STATS || item == HUD_NTL_STATS) {
    const char* keys[] = {"TEXT_CLASSIC_HUD_FPS", "TEXT_CLASSIC_HUD_KILLS", "TEXT_CLASSIC_HUD_LENGTH", "TEXT_CLASSIC_HUD_RANK"};
    const char* values[] = {"144", "3", "6240", "8/132"};
    if (ntl) {
      sample_line(draw, mono, font_size, at, light, "00:12:34");
      at.y += line;
    }
    for (int i = 0; i < 4; i++, at.y += line) {
      char text[128];
      snprintf(text, sizeof(text), "%s %s", LocalizeText(keys[i]), values[i]);
      sample_line(draw, stats, font_size, at, light, text);
    }
  } else {
    const char* text = "";
    switch (item) {
      case HUD_PLAYER_NAME: text = "\ue971  Nova"; break;
      case HUD_SERVER: text = "\ueaec  192.0.2.10"; break;
      case HUD_TIMER: text = "\ue952  00:12:34"; break;
      case HUD_KILLS: text = "\ueaeb  3 (8)"; break;
      case HUD_RANK: text = "\ue9d9  8 / 132"; break;
      case HUD_SCORE: text = "\ue99e  6240 (10820)"; break;
      case HUD_BRANDING: text = "Vlither-Social  v" APP_VERSION; light = 0xe860ab2b; break;
      case HUD_CURRENT_CLAN: {
        static char clan_sample[160];
        snprintf(clan_sample, sizeof(clan_sample), "\ue972  %s", LocalizeText("TEXT_HUD_CURRENT_CLAN"));
        char filled[160];
        game_layout_format_label(HUD_CURRENT_CLAN, clan_sample, "NOVA", "Nova Squad", NULL, filled, sizeof(filled));
        snprintf(clan_sample, sizeof(clan_sample), "%s", filled);
        text = clan_sample;
        break;
      }
      default: break;
    }
    const char* custom = game_layout_label(&draft, item);
    char formatted[256];
    if (*custom) preview_custom_label(item, custom, formatted, sizeof(formatted));
    sample_line(draw, stats, font_size, at, light, *custom ? formatted : text);
  }
}

static ImVec2 hotkey_extent;

static void sample_boxes(tenv* env, ImVec2 start, ImVec2 span, preview_item boxes[],
                         ImVec2 base_sizes[], float scale, int style) {
  tuser_data* usr = env->usr;
  bool classic = style == LAYOUT_CLASSIC, ntl = style == LAYOUT_NTL;
  bool social = !classic && !ntl;
  ImGuiStyle* ui = igGetStyle();
  ImFont* mono = usr->imgui_data.mono_font[usr->usrs.stats_font_size];
  ImFont* rankings = social ? usr->imgui_data.mono_font[usr->usrs.lb_font_size] :
                              usr->imgui_data.regular_font[usr->usrs.lb_font_size];
  float stats = mono->LegacySize * scale;
  float line = stats + ui->ItemSpacing.y * scale;
  float lb = rankings->LegacySize * scale;
  float edge = 8 * scale, right = span.x - edge, bottom = span.y - edge;
  float w = ntl ? 21.25f * lb : (classic ? 20 : 25) * lb;
  float heading = classic && !draft.labels[0][0] ? 0 : lb * 1.6f + 4 * scale;
  if (draft.labels[0][0]) w = fmaxf(w, sample_text_size(rankings, lb * 1.75f, draft.labels[0]).x);
  int rows = game_layout_leaderboard_rows(&draft) + game_layout_leaderboard_extra(&draft, 24);
  float h = heading + rows * (ntl ? lb * 1.5f : lb + (classic ? 2 : 4) * scale);
  float map = fminf(usr->usrs.minimap_size * scale, span.y * .48f);
  float stats_width = stats * 14, stats_height = line * (classic ? 4 : 5);
  float party_height = line * 3 + 14 * scale;
  float bottom_rows = bottom - 3 * line;
  float perf_width = ntl ? fminf(500 * scale, span.x * .3f) :
                          fmaxf(220 * scale, sample_text_size(mono, stats, connection_sample).x);
  float perf_height = usr->usrs.hide_perf_graph ? line : ntl ? (perf_width * .2f + line) : (line * 2 + 38 * scale);
  float ntl_map_bottom = bottom - stats_height - 12 * scale;
  float hot_width = hotkey_extent.x > 0 ? hotkey_extent.x : stats * 17;
  float hot_height = hotkey_extent.y > 0 ? hotkey_extent.y : line * (NUM_HOTKEYS + 4);
  #define BOX(id, left, top, width, height) boxes[id] = (preview_item){{left, top}, {fminf(span.x - 2 * edge, width), fminf(span.y - 2 * edge, height)}}
  BOX(HUD_TOP_TEN, fmaxf(edge, right - w), edge, w, h);
  BOX(HUD_HOTKEYS, edge, edge + (social ? 4 * line : 0), hot_width, hot_height);
  BOX(HUD_MINIMAP, right - map, (ntl ? ntl_map_bottom : bottom - (social ? line : 0)) - map,
      map, map + (social ? line : 0));
  // Under the Top 10, centred on it (its default spot in a game since 2026-12-07).
  BOX(HUD_PARTY, fmaxf(edge, right - w * .5f - stats * 6), edge + h + 6 * scale, stats * 12, party_height);
  if (social) {
    BOX(HUD_CURRENT_CLAN, edge, edge, stats * 20, line);
    BOX(HUD_PLAYER_NAME, edge, edge + line, stats * 6, line);
    BOX(HUD_SERVER, edge, edge + 2 * line, stats * 9, line);
    BOX(HUD_TIMER, edge, edge + 3 * line, stats * 8, line);
    BOX(HUD_KILLS, edge, bottom_rows, stats * 6, line);
    BOX(HUD_RANK, edge, bottom_rows + line, stats * 7, line);
    BOX(HUD_SCORE, edge, bottom_rows + 2 * line, stats * 9, line);
    BOX(HUD_CONNECTION, (span.x - perf_width) / 2, edge, perf_width, perf_height);
    BOX(HUD_BRANDING, (span.x - stats * 14) / 2, bottom - line, stats * 14, line);
  } else if (classic) {
    BOX(HUD_CLASSIC_STATS, edge, bottom - stats_height, stats_width, stats_height);
  } else {
    BOX(HUD_NTL_STATS, right - stats_width, bottom - stats_height, stats_width, stats_height);
    BOX(HUD_NTL_PERFORMANCE, edge, bottom - perf_height, perf_width, perf_height);
  }
  for (int slot = 0; slot < GAME_LAYOUT_MEDIA_COUNT; slot++) {
    const hud_media* media = &draft.media[slot];
    if (!media->asset) continue;
    ImVec2 size = ui_layout_media_size(env, slot, media->asset);
    size.x *= scale;
    size.y *= scale;
    BOX(HUD_ITEM_COUNT + slot, (span.x - size.x) * .5f, (span.y - size.y) * .5f, size.x, size.y);
  }
  #undef BOX
  for (int i = 0; i < EDITOR_ITEM_COUNT; i++) {
    preview_item* box = &boxes[i];
    if (box->size.x <= 0 || box->size.y <= 0) continue;
    if (i < HUD_ITEM_COUNT && i != HUD_TOP_TEN) {
      const char* custom = game_layout_label(&draft, i);
      if (*custom) {
        char formatted[256];
        preview_custom_label(i, custom, formatted, sizeof(formatted));
        box->size.x = fmaxf(box->size.x, sample_text_size(mono, stats, formatted).x);
      }
    }
    base_sizes[i] = box->size;
    hud_scale item_scale = *editor_scale(i);
    box->size.x = fminf(span.x - 2 * edge, box->size.x * game_layout_scale(item_scale.x));
    box->size.y = fminf(span.y - 2 * edge, box->size.y * game_layout_scale(item_scale.y));
    hud_position pos = *editor_position(i);
    float left = fminf(span.x - edge - box->size.x, fmaxf(edge, box->at.x));
    float top = fminf(span.y - edge - box->size.y, fmaxf(edge, box->at.y));
    box->at.x = game_layout_axis(pos.x, start.x + edge, span.x - 2 * edge, box->size.x, start.x + left);
    box->at.y = game_layout_axis(pos.y, start.y + edge, span.y - 2 * edge, box->size.y, start.y + top);
  }
}

static ImVec2 remove_center(preview_item box, ImVec2 canvas_end, float radius) {
  return (ImVec2){fminf(box.at.x + box.size.x, canvas_end.x - radius - 1),
                  box.at.y + 3};
}

static void open_label_editor(int item) {
  editing_item = item;
  snprintf(edited_label, sizeof(edited_label), "%s", game_layout_label(&draft, item));
  edited_rows = game_layout_leaderboard_rows(&draft);
  edited_extra = draft.leaderboard_extra;
  igOpenPopup_Str("###layout_label_edit", 0);
}

static void label_editor(void) {
  if (editing_item < 0) return;
  const char* label = editing_item == HUD_TOP_TEN ? LocalizeText("TEXT_TOP_TEN_TITLE_LABEL") : editor_item_label(editing_item);
  char title[160];
  snprintf(title, sizeof(title), "%s###layout_label_edit", label);
  if (!ui_glow_popup_begin(title, 0)) {
    editing_item = -1;
    return;
  }

  ui_settings_mark_seen("LAYOUT_ITEM_EDITOR");
  char tokens[64];
  game_layout_label_tokens(editing_item, tokens, sizeof(tokens));
  if (*tokens) {
    igSeparatorText(LocalizeText("TEXT_LAYOUT_LABEL_FORMATTING"));
    igTextWrapped(LocalizeText("TEXT_LAYOUT_LIVE_VALUE"), tokens);
  }
  if (igIsWindowAppearing()) igSetKeyboardFocusHere(0);
  igSetNextItemWidth(-1);
  bool entered = igInputTextWithHint("##label_text", LocalizeText("TEXT_LAYOUT_DEFAULT_LABEL"), edited_label,
                                    sizeof(edited_label), ImGuiInputTextFlags_EnterReturnsTrue, NULL, NULL);
  if (editing_item == HUD_TOP_TEN) {
    igSetNextItemWidth(150);
    igSliderInt(LocalizeLabel("TEXT_LAYOUT_LEADERBOARD_ROWS"), &edited_rows, 1, 10, "%d", ImGuiSliderFlags_AlwaysClamp);
    const char* choices[] = {LocalizeText("TEXT_LAYOUT_RANK_IF_OUTSIDE"), LocalizeText("TEXT_LAYOUT_RANK_ALWAYS"),
                             LocalizeText("TEXT_LAYOUT_RANK_NEVER")};
    igTextUnformatted(LocalizeText("TEXT_LAYOUT_LEADERBOARD_OWN"), NULL);
    igSetNextItemWidth(-1);
    igCombo_Str_arr("##layout_rank_row", &edited_extra, choices, 3, -1);
  }
  int button = ui_glow_popup_buttons(GLOW_KEY("TEXT_OK_565339BC"), 1, true, GLOW_KEY("TEXT_CANCEL_19766ED6"));
  if (button == 1 || entered) {
    int index = game_layout_label_index(editing_item);
    snprintf(draft.labels[index], sizeof(draft.labels[index]), "%s", edited_label);
    if (editing_item == HUD_TOP_TEN) {
      draft.has_heading = true;
      draft.leaderboard_rows = edited_rows == 10 ? 0 : edited_rows;
      draft.leaderboard_extra = edited_extra;
    }
    feedback = NULL;
  }
  if (button || entered) igCloseCurrentPopup();
  ui_dismiss_popup_outside();
  ui_glow_popup_end();
}

static bool has_resize_edge(resize_edge edge) {
  return edge.x || edge.y;
}

static resize_edge resize_hit(preview_item box, ImVec2 mouse) {
  float x = mouse.x - box.at.x, y = mouse.y - box.at.y;
  float mx = fminf(5, box.size.x * .24f), my = fminf(5, box.size.y * .24f);
  if (x < -mx || x > box.size.x + mx || y < -my || y > box.size.y + my)
    return (resize_edge){0};
  return (resize_edge){x <= mx ? -1 : x >= box.size.x - mx ? 1 : 0,
                       y <= my ? -1 : y >= box.size.y - my ? 1 : 0};
}

static ImGuiMouseCursor resize_cursor(resize_edge edge) {
  if (edge.x && edge.y) return edge.x == edge.y ? ImGuiMouseCursor_ResizeNWSE : ImGuiMouseCursor_ResizeNESW;
  return edge.x ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS;
}

static void resize_axis(int edge, float delta, float at, float size, float base, float start, float span,
                        uint8_t* scale, unsigned short* position) {
  if (!edge) return;
  float fixed = edge < 0 ? at + size : at;
  float available = edge < 0 ? fixed - start : start + span - fixed;
  int limit = (int)floorf(100 * available / base);
  if (limit > LAYOUT_SCALE_MAX) limit = LAYOUT_SCALE_MAX;
  if (limit < LAYOUT_SCALE_MIN) limit = LAYOUT_SCALE_MIN;
  int percent = (int)lroundf(100 * (size + edge * delta) / base);
  percent = percent < LAYOUT_SCALE_MIN ? LAYOUT_SCALE_MIN : percent > limit ? limit : percent;
  float extent = fminf(span, base * percent / 100.f);
  float left = edge < 0 ? fixed - extent : fixed;
  *scale = percent == LAYOUT_SCALE_DEFAULT ? 0 : (uint8_t)percent;
  *position = game_layout_coordinate(left, start, span, extent);
}

static void draw_resize_handles(ImDrawList* draw, ImVec2 lo, ImVec2 hi, ImU32 color) {
  float radius = fminf(2.5f, (hi.y - lo.y) * .15f);
  for (int y = 0; y <= 2; y++)
    for (int x = 0; x <= 2; x++) {
      if (x == 1 && y == 1) continue;
      ImVec2 p = {lo.x + (hi.x - lo.x) * x * .5f, lo.y + (hi.y - lo.y) * y * .5f};
      ImDrawList_AddRectFilled(draw, (ImVec2){p.x-radius,p.y-radius}, (ImVec2){p.x+radius,p.y+radius}, color, 1, 0);
    }
}

static void draw_restore_glyph(ImDrawList* draw, ImVec2 p, float radius, bool hot) {
  ImDrawList_AddCircleFilled(draw, p, radius, hot ? 0xff9b7952 : 0xff624a37, 20);
  float r = radius * .47f;
  ImDrawList_PathArcTo(draw, p, r, -1.6f, 3.6f, 14);
  ImDrawList_PathStroke(draw, 0xffffffff, 0, 1.3f);
  ImDrawList_AddTriangleFilled(draw, (ImVec2){p.x-r-1,p.y-r-1},
      (ImVec2){p.x-r+4,p.y-r-1}, (ImVec2){p.x-r+1,p.y-r+3}, 0xffffffff);
}

static void editor_canvas(tenv* env, ImVec2 room, int style) {
  ImVec2 at;
  if (room.x < 70 || room.y < 70) {
    igDummy((ImVec2){fmaxf(1, room.x), fmaxf(1, room.y)});
    return;
  }
  igGetCursorScreenPos(&at);
  if (ui_social_begin_child("##layout_canvas", room, 0, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
    igGetCursorScreenPos(&at);
    igGetContentRegionAvail(&room);
    ImVec2 end = {at.x + room.x, at.y + room.y};
    setting_preview_embed(env, "TEXT_GAME_LAYOUT_EDITOR", preview_assist, room.x, room.y);
    igSetCursorScreenPos(at);
    igInvisibleButton("##layout_surface", room, 0);
    touch_controls_canvas(false);
    bool hovered = igIsItemHovered(0);
    ImVec2 end_cursor;
    igGetCursorScreenPos(&end_cursor);
    float scale = fminf(1, room.y / 650);
    preview_item boxes[EDITOR_ITEM_COUNT] = {0};
    ImVec2 base_sizes[EDITOR_ITEM_COUNT];
    sample_boxes(env, at, room, boxes, base_sizes, scale, style);
    ImVec2 mouse = igGetIO_Nil()->MousePos;
    int hot = -1;
    bool hot_remove = false, hot_restore = false;
    resize_edge hot_edge = {0};
    float radius = fmaxf(8, fminf(11, igGetFontSize() * .6f));
    if (hovered) for (int order = EDITOR_ITEM_COUNT; order >= 0; order--) {
      int i = order == EDITOR_ITEM_COUNT ? selected : order;
      if (i < 0 || (order != EDITOR_ITEM_COUNT && i == selected) || !editor_visible(i, preview_assist)) continue;
      preview_item box = boxes[i];
      if (box.size.x <= 0 || box.size.y <= 0) continue;
      ImVec2 x = remove_center(box, end, radius);
      bool over_remove = fabsf(mouse.x - x.x) <= radius && fabsf(mouse.y - x.y) <= radius;
      bool over_restore = fabsf(mouse.x - (x.x - radius * 2.3f)) <= radius && fabsf(mouse.y - x.y) <= radius;
      resize_edge edge = resize_hit(box, mouse);
      if (over_remove || over_restore || has_resize_edge(edge) || (mouse.x >= box.at.x && mouse.y >= box.at.y &&
                          mouse.x <= box.at.x + box.size.x && mouse.y <= box.at.y + box.size.y)) {
        hot = i;
        hot_remove = over_remove;
        hot_restore = over_restore;
        hot_edge = over_remove || over_restore ? (resize_edge){0} : edge;
        break;
      }
    }
    if (hot >= 0 && igIsMouseClicked_Bool(0, false)) {
      if (hot_remove) remove_pressed = hot;
      else if (hot_restore) restore_pressed = hot;
      else {
        dragging = selected = scroll_to_item = hot;
        expanded_item = hot;
        if (hot == HUD_CURRENT_CLAN) ui_settings_mark_seen(CURRENT_CLAN_NEW_KEY);
        resize.edge = hot_edge;
        resize.mouse = mouse;
        if (hot < HUD_ITEM_COUNT && game_layout_label_index(hot) >= 0 && igIsMouseDoubleClicked_Nil(0)) {
          dragging = -1;
          open_label_editor(hot);
        } else if (has_resize_edge(hot_edge)) {
          resize.box = boxes[hot];
          resize.base_size = base_sizes[hot];
        }
        grab = (ImVec2){mouse.x - boxes[hot].at.x, mouse.y - boxes[hot].at.y};
      }
    }
    if (igIsMouseReleased_Nil(0)) {
      if (hot_remove && hot == remove_pressed) {
        if (hot < HUD_ITEM_COUNT) {
          draft.items[hot] = (hud_position){0};
          game_layout_set_visible(&draft, hot, false, false);
          game_layout_set_visible(&draft, hot, true, false);
        } else draft.media[hot - HUD_ITEM_COUNT] = (hud_media){0};
        if (selected == hot) selected = -1;
        hot = -1;
        feedback = NULL;
        ui_settings_mark_seen("TEXT_LAYOUT_PLACE_ITEMS");
      }
      if (hot_restore && hot == restore_pressed) {
        editor_restore_item(hot);
        ui_settings_mark_seen("LAYOUT_ITEM_EDITOR");
        sample_boxes(env, at, room, boxes, base_sizes, scale, style);
      }
      remove_pressed = restore_pressed = -1;
    }
    if (hot >= 0 && !hot_remove && !hot_restore && igIsMouseClicked_Bool(1, false)) {
      *editor_position(hot) = (hud_position){0};
      feedback = NULL;
      sample_boxes(env, at, room, boxes, base_sizes, scale, style);
    }
    bool moved_on_release = igIsMouseReleased_Nil(0) &&
                            (mouse.x != resize.mouse.x || mouse.y != resize.mouse.y);
    if (dragging >= 0 && (igIsMouseDragging(0, 0) || moved_on_release)) {
      float edge = 8 * scale;
      hud_position* position = editor_position(dragging);
      if (has_resize_edge(resize.edge)) {
        hud_scale* item_scale = editor_scale(dragging);
        resize_axis(resize.edge.x, mouse.x - resize.mouse.x, resize.box.at.x, resize.box.size.x,
                    resize.base_size.x, at.x + edge, room.x - 2 * edge, &item_scale->x, &position->x);
        resize_axis(resize.edge.y, mouse.y - resize.mouse.y, resize.box.at.y, resize.box.size.y,
                    resize.base_size.y, at.y + edge, room.y - 2 * edge, &item_scale->y, &position->y);
        if (!ui_settings_seen("LAYOUT_EDGE_RESIZE")) ui_settings_mark_seen("LAYOUT_EDGE_RESIZE");
      } else {
        preview_item box = boxes[dragging];
        *position = (hud_position){
          game_layout_coordinate(mouse.x - grab.x, at.x + edge, room.x - 2 * edge, box.size.x),
          game_layout_coordinate(mouse.y - grab.y, at.y + edge, room.y - 2 * edge, box.size.y)};
      }
      feedback = NULL;
      sample_boxes(env, at, room, boxes, base_sizes, scale, style);
    }
    if (!igIsMouseDown_Nil(0)) dragging = -1;
    resize_edge cursor_edge = dragging >= 0 ? resize.edge : hot_edge;
    if (has_resize_edge(cursor_edge)) igSetMouseCursor(resize_cursor(cursor_edge));
    else if (dragging >= 0 || (hot >= 0 && !hot_remove && !hot_restore)) igSetMouseCursor(ImGuiMouseCursor_ResizeAll);
    else if (hot >= 0) igSetMouseCursor(ImGuiMouseCursor_Hand);
    ImDrawList* draw = igGetWindowDrawList();
    igPushClipRect(at, end, true);
    for (int order = 0; order <= EDITOR_ITEM_COUNT; order++) {
      int i = order == EDITOR_ITEM_COUNT ? selected : order;
      if (i < 0 || (order != EDITOR_ITEM_COUNT && i == selected) || !editor_visible(i, preview_assist)) continue;
      preview_item box = boxes[i];
      if (box.size.x <= 0 || box.size.y <= 0) continue;
      ImVec2 last = {box.at.x + box.size.x, box.at.y + box.size.y};
      ImU32 border = i == selected || i == hot ? 0xffd3bc75 : 0x5ac2d6ea;
      ImDrawList_AddRectFilled(draw, box.at, last, 0x52090910, 4, 0);
      if (i == HUD_HOTKEYS) {
        // Measure the real list so its drag rectangle includes all bindings.
        igSetCursorScreenPos(box.at);
        igBeginGroup();
      }
      igPushClipRect(box.at, last, true);
      if (i >= HUD_ITEM_COUNT) {
        int slot = i - HUD_ITEM_COUNT;
        if (!ui_layout_media_draw(env, draw, slot, draft.media[slot].asset, box.at, box.size))
          ImDrawList_AddText_Vec2(draw, (ImVec2){box.at.x + 4, box.at.y + 8}, 0xffd8e0ef,
                                 LocalizeText("TEXT_LAYOUT_MEDIA_UNAVAILABLE"), NULL);
      } else {
        hud_scale item_scale = *editor_scale(i);
        float sx = game_layout_scale(item_scale.x), sy = game_layout_scale(item_scale.y);
        preview_item unscaled = {box.at, {box.size.x / sx, box.size.y / sy}};
        int first = draw->VtxBuffer.Size;
        draw_sample_item(draw, i, unscaled, env, scale, style);
        scale_vertices(draw, first, box.at, sx, sy);
      }
      igPopClipRect();
      if (i == HUD_HOTKEYS) {
        igEndGroup();
        igGetItemRectSize(&hotkey_extent);
      }
      ImDrawList_AddRect(draw, box.at, last, border, 4, 0, i == selected ? 2 : 1);
      if (i == selected) draw_resize_handles(draw, box.at, last, border);
      ImVec2 x = remove_center(box, end, radius);
      draw_restore_glyph(draw, (ImVec2){x.x-radius*2.3f,x.y}, radius, i == hot && hot_restore);
      float arm = radius * .35f;
      ImDrawList_AddCircleFilled(draw, x, radius, i == hot && hot_remove ? 0xff5353e7 : 0xff4949ac, 20);
      ImDrawList_AddLine(draw, (ImVec2){x.x-arm,x.y-arm}, (ImVec2){x.x+arm,x.y+arm}, 0xffffffff, 1.5f);
      ImDrawList_AddLine(draw, (ImVec2){x.x-arm,x.y+arm}, (ImVec2){x.x+arm,x.y-arm}, 0xffffffff, 1.5f);
    }
    igPopClipRect();
    igSetCursorScreenPos(end_cursor);
    igDummy((ImVec2){0, 0});
    if (hot >= 0 && dragging < 0) {
      if (hot_remove) igSetTooltip(LocalizeText("TEXT_LAYOUT_REMOVE_ITEM"), editor_item_label(hot));
      else if (hot_restore) igSetTooltip("%s", LocalizeText("TEXT_LAYOUT_RESTORE_ITEM"));
      else if (!has_resize_edge(hot_edge)) igSetTooltip("%s", editor_item_label(hot));
    }
    label_editor();
  }
  igEndChild();
}

static void preset_dialog_position(void) {
  ImGuiViewport* viewport = igGetMainViewport();
  ImVec2 center = {viewport->Pos.x + viewport->Size.x * .5f, viewport->Pos.y + viewport->Size.y * .5f};
  igSetNextWindowPos(center, ImGuiCond_Appearing, (ImVec2){.5f, .5f});
}

static float layout_button_width(const char* key) {
  ImVec2 text;
  igCalcTextSize(&text, LocalizeText(key), NULL, false, -1);
  return text.x + 2 * igGetStyle()->FramePadding.x + 8;
}

static void layout_presets(float load_width, float save_width, float reset_width) {
  const char* picked = game_layout_preset_name(preset_index);
  static int load_index = -1;
  static bool confirming_delete, delete_failed, save_failed;
  if (igButton(LocalizeLabel("TEXT_PRESET_LOAD"), (ImVec2){load_width, 0})) {
    load_index = preset_index;
    confirming_delete = delete_failed = false;
    igOpenPopup_Str("###layout_load", 0);
  }
  igSameLine(0, -1);
  if (ui_social_theme_button(LocalizeLabel("TEXT_PRESET_SAVE"), (ImVec2){save_width, 0})) {
    snprintf(preset_name, sizeof(preset_name), "%s", picked ? picked : "");
    save_failed = false;
    igOpenPopup_Str("###layout_save", 0);
  }

  if (picked && igIsItemHovered(0)) {
    if (memcmp(game_layout_preset(preset_index), &draft, sizeof(draft)))
      igSetTooltip(LocalizeText("TEXT_LAYOUT_PRESET_MODIFIED"), picked);
    else igSetTooltip("%s", picked);
  }
  igSameLine(0, -1);
  if (igButton(LocalizeLabel("TEXT_RESET_DAEE7606"), (ImVec2){reset_width, 0})) {
    draft = (game_layout){.has_heading = true};
    dragging = selected = remove_pressed = preset_index = -1;
    feedback = NULL;
  }
  char title[128];
  snprintf(title, sizeof(title), "%s###layout_load", LocalizeText("TEXT_LAYOUT_LOAD_PRESET"));
  preset_dialog_position();
  if (ui_glow_popup_begin(title, 0)) {
    int count = game_layout_preset_count();
    if (ui_social_begin_child("##saved_layouts", (ImVec2){360, igGetFrameHeightWithSpacing() * 6},
                              ImGuiChildFlags_Borders, 0)) {
      if (!count) igTextDisabled("%s", LocalizeText("TEXT_LAYOUT_NO_PRESETS"));
      for (int i = 0; i < count; i++) {
        igPushID_Int(i);
        if (igSelectable_Bool("##layout", load_index == i, 0, (ImVec2){0, igGetFrameHeight()})) {
          load_index = i;
          confirming_delete = delete_failed = false;
        }
        ImVec2 at;
        igGetItemRectMin(&at);
        ImDrawList_AddText_Vec2(igGetWindowDrawList(),
            (ImVec2){at.x + 5, at.y + igGetStyle()->FramePadding.y},
            igGetColorU32_Col(ImGuiCol_Text, 1), game_layout_preset_name(i), NULL);
        igPopID();
      }
    }
    igEndChild();
    const game_layout* choice = game_layout_preset(load_index);
    if (confirming_delete && choice) {
      char prompt[200];
      snprintf(prompt, sizeof(prompt), LocalizeText("TEXT_LAYOUT_DELETE_ASK"), game_layout_preset_name(load_index));
      ui_glow_popup_text(prompt, (ImVec4){1,.68f,.62f,1});
      int answer = ui_glow_popup_buttons(GLOW_KEY("TEXT_LAYOUT_DELETE_PRESET"), 2, true, GLOW_KEY("TEXT_CANCEL_19766ED6"));
      if (answer == 1) {
        if (game_layout_preset_delete(load_index)) {
          if (preset_index == load_index) preset_index = -1;
          else if (preset_index > load_index) preset_index--;
          load_index = -1;
          feedback = "TEXT_LAYOUT_DELETED";
        } else delete_failed = true;
      }
      if (answer) confirming_delete = false;
    } else {
      if (delete_failed) ui_glow_popup_text(LocalizeText("TEXT_PRESET_DELETE_FAILED"), (ImVec4){1,.4f,.4f,1});
      igBeginDisabled(!choice);
      if (igSmallButton(LocalizeLabel("TEXT_LAYOUT_DELETE_PRESET"))) confirming_delete = true;
      igEndDisabled();
      int answer = ui_glow_popup_buttons(GLOW_KEY("TEXT_PRESET_LOAD_ACTION"), 1, choice != NULL, GLOW_KEY("TEXT_CANCEL_19766ED6"));
      if (answer == 1 && choice) {
        preset_index = load_index;
        editor_load_layout(choice);
        dragging = selected = remove_pressed = -1;
        feedback = NULL;
      }
      if (answer) igCloseCurrentPopup();
    }
    ui_dismiss_popup_outside();
    ui_glow_popup_end();
  }

  snprintf(title, sizeof(title), "%s###layout_save", LocalizeText("TEXT_PRESET_SAVE"));
  preset_dialog_position();
  if (ui_glow_popup_begin(title, 0)) {
    ui_glow_popup_text(LocalizeText("TEXT_LAYOUT_SAVE_EXPLAIN"), (ImVec4){.7f,.77f,.84f,1});
    igSetNextItemWidth(360);
    if (igIsWindowAppearing()) igSetKeyboardFocusHere(0);
    bool entered = igInputTextWithHint("##layout_name", LocalizeText("TEXT_PRESET_NAME"), preset_name,
                                      sizeof(preset_name), ImGuiInputTextFlags_EnterReturnsTrue, NULL, NULL);
    int existing = -1;
    for (int i = 0; i < game_layout_preset_count(); i++)
      if (!strcmp(preset_name, game_layout_preset_name(i))) existing = i;
    if (existing >= 0) ui_glow_popup_text(LocalizeText("TEXT_PRESET_REPLACES"), (ImVec4){1,.74f,.4f,1});
    if (save_failed) ui_glow_popup_text(LocalizeText("TEXT_LAYOUT_SAVE_FAILED"), (ImVec4){1,.4f,.4f,1});
    bool valid = game_layout_name_valid(preset_name);
    int answer = ui_glow_popup_buttons(GLOW_KEY("TEXT_SAVE_1509F561"), 1, valid, GLOW_KEY("TEXT_CANCEL_19766ED6"));
    if ((entered || answer == 1) && valid) {
      save_failed = !game_layout_preset_save(preset_name, &draft);
      if (!save_failed) {
        preset_index = existing < 0 ? game_layout_preset_count() - 1 : existing;
        feedback = "TEXT_LAYOUT_SAVED";
        igCloseCurrentPopup();
      }
    } else if (answer == 2) igCloseCurrentPopup();
    ui_dismiss_popup_outside();
    ui_glow_popup_end();
  }
}

static bool item_in_style(hud_item item, int style) {
  switch (item) {
    case HUD_TOP_TEN: case HUD_MINIMAP: case HUD_PARTY: case HUD_HOTKEYS: return true;
    case HUD_CLASSIC_STATS: return style == LAYOUT_CLASSIC;
    case HUD_NTL_STATS: case HUD_NTL_PERFORMANCE: return style == LAYOUT_NTL;
    default: return style != LAYOUT_CLASSIC && style != LAYOUT_NTL;
  }
}

static void set_item_visibility(int item, bool assist, bool visible) {
  if (item < HUD_ITEM_COUNT) game_layout_set_visible(&draft, item, assist, visible);
  else {
    hud_media* media = &draft.media[item - HUD_ITEM_COUNT];
    if (visible) media->hidden &= ~(1u << assist);
    else media->hidden |= 1u << assist;
  }
  if (assist == preview_assist) {
    if (visible) selected = item;
    else if (selected == item) selected = -1;
  }
  feedback = NULL;
  ui_settings_mark_seen("TEXT_LAYOUT_VISIBILITY");
}

static void layout_scale_controls(int item) {
  hud_scale* scale = editor_scale(item);
  int x = scale->x ? scale->x : LAYOUT_SCALE_DEFAULT;
  int y = scale->y ? scale->y : LAYOUT_SCALE_DEFAULT;
  int both = (x + y) / 2;
  igSetNextItemWidth(igGetTextLineHeight() * 4.7f);
  if (igDragInt(LocalizeLabel("TEXT_LAYOUT_SCALE_X"), &x, 1, LAYOUT_SCALE_MIN, LAYOUT_SCALE_MAX, "%d%%", ImGuiSliderFlags_AlwaysClamp))
    scale->x = x == LAYOUT_SCALE_DEFAULT ? 0 : x;
  igSetNextItemWidth(igGetTextLineHeight() * 4.7f);
  if (igDragInt(LocalizeLabel("TEXT_LAYOUT_SCALE_Y"), &y, 1, LAYOUT_SCALE_MIN, LAYOUT_SCALE_MAX, "%d%%", ImGuiSliderFlags_AlwaysClamp))
    scale->y = y == LAYOUT_SCALE_DEFAULT ? 0 : y;
  igSetNextItemWidth(igGetTextLineHeight() * 4.7f);
  if (igDragInt(LocalizeLabel("TEXT_LAYOUT_SCALE_XY"), &both, 1, LAYOUT_SCALE_MIN, LAYOUT_SCALE_MAX, "%d%%", ImGuiSliderFlags_AlwaysClamp))
    scale->x = scale->y = both == LAYOUT_SCALE_DEFAULT ? 0 : both;
}

static void layout_items(tenv* env, int style) {
  igTextUnformatted(LocalizeText("TEXT_LAYOUT_ITEMS"), NULL);
  ImVec2 low, high, room;
  igGetItemRectMin(&low);
  igGetItemRectMax(&high);
  const char* discovery = !ui_settings_seen("TEXT_LAYOUT_PLACE_ITEMS") ? "TEXT_LAYOUT_PLACE_ITEMS" :
                          !ui_settings_seen("TEXT_LAYOUT_VISIBILITY") ? "TEXT_LAYOUT_VISIBILITY" : "LAYOUT_ITEM_EDITOR";
  if (!ui_settings_seen(discovery)) {
    igGetContentRegionAvail(&room);
    float bubble = ui_settings_new_bubble_width();
    ui_settings_new_bubble_for(fmaxf(low.x, low.x + room.x - bubble), low.y, high.y-low.y, discovery);
  }
  igSeparator();
  igTextUnformatted(LocalizeText("TEXT_LAYOUT_PREVIEW_MODE"), NULL);
  igGetContentRegionAvail(&room);
  float spacing = igGetStyle()->ItemSpacing.x;
  ImVec2 mode_size = {(room.x - spacing) * .5f, 0};
  for (int mode = 0; mode < 2; mode++) {
    if (mode) igSameLine(0, spacing);
    bool assist = mode != 0;
    const char* label = LocalizeLabel(assist ? "TEXT_ASSIST_AC9E2CAC" : "TEXT_NORMAL_A7248EEB");
    bool changed = assist == preview_assist ? ui_settings_mode_button(label, mode_size, assist) :
                                              igButton(label, mode_size);
    if (changed && assist != preview_assist) {
      preview_assist = assist;
      selected = dragging = remove_pressed = scroll_to_item = -1;
    }
  }
  igSeparator();

  igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding, (ImVec2){4, 3});
  for (int i = 0; i < EDITOR_ITEM_COUNT; i++) {
    if (i < HUD_ITEM_COUNT ? !item_in_style(i, style) : !draft.media[i - HUD_ITEM_COUNT].asset) continue;
    igPushID_Int(i);
    igBeginGroup();
    bool normal = editor_visible(i, false);
    bool assist = editor_visible(i, true);
    bool both = normal && assist;
    bool expanded = expanded_item == i;
    igGetContentRegionAvail(&room);
    float left = igGetCursorPosX();
    float side = igGetFrameHeight();
    float arrow_x = left + room.x - side;
    if (i == selected) {
      ImVec2 row;
      igGetCursorScreenPos(&row);
      ImDrawList_AddRectFilled(igGetWindowDrawList(), (ImVec2){row.x - 3, row.y},
          (ImVec2){row.x + room.x, row.y + side}, igGetColorU32_Col(ImGuiCol_Header, 1), 4, 0);
    }
    igPushItemFlag(ImGuiItemFlags_MixedValue, normal != assist);
    bool toggled = igCheckbox("##item_visibility", &both);
    igPopItemFlag();
    if (toggled) {
      set_item_visibility(i, false, both);
      set_item_visibility(i, true, both);
      normal = assist = both;
      ui_settings_mark_seen("TEXT_LAYOUT_PLACE_ITEMS");
    }

    igSameLine(0, spacing);
    igAlignTextToFramePadding();
    ImVec2 at;
    igGetCursorScreenPos(&at);
    float label_width = fmaxf(0, arrow_x - igGetCursorPosX() - spacing);
    igPushClipRect(at, (ImVec2){at.x + label_width, at.y + side}, true);
    const char* label = editor_item_label(i);
    igTextUnformatted(label, NULL);
    igPopClipRect();
    ImVec2 label_size;
    igCalcTextSize(&label_size, label, NULL, false, -1);
    if (label_size.x > label_width && igIsItemHovered(0)) igSetTooltip("%s", label);
    // Current Clan came after the editor shipped: its own New bubble until its row is used.
    if (i == HUD_CURRENT_CLAN && !ui_settings_seen(CURRENT_CLAN_NEW_KEY)) {
      float bubble = ui_settings_new_bubble_width();
      ui_settings_new_bubble_for(fminf(at.x + label_size.x + spacing, arrow_x - bubble - spacing), at.y, side, CURRENT_CLAN_NEW_KEY);
    }
    if (i == HUD_CURRENT_CLAN && toggled) ui_settings_mark_seen(CURRENT_CLAN_NEW_KEY);

    igSameLine(0, 0);
    igSetCursorPosX(arrow_x);
    bool expand_clicked = igArrowButton("##item_modes", expanded ? ImGuiDir_Up : ImGuiDir_Down);
    if (expand_clicked) {
      expanded_item = expanded ? -1 : i;
      expanded = !expanded;
    }
    if (expanded) {
      igIndent(side + spacing);
      if (igCheckbox(LocalizeLabel("TEXT_LAYOUT_SHOW_ASSIST"), &assist)) set_item_visibility(i, true, assist);
      if (igCheckbox(LocalizeLabel("TEXT_LAYOUT_SHOW_NORMAL"), &normal)) set_item_visibility(i, false, normal);
      layout_scale_controls(i);
      igUnindent(side + spacing);
      if (expand_clicked) ui_settings_mark_seen("TEXT_LAYOUT_VISIBILITY");
      if (expand_clicked && i == HUD_CURRENT_CLAN) ui_settings_mark_seen(CURRENT_CLAN_NEW_KEY);
    }
    igEndGroup();
    if (i == scroll_to_item) {
      ImVec2 clip_min, clip_max, item_min, item_max;
      ImDrawList_GetClipRectMin(&clip_min, igGetWindowDrawList());
      ImDrawList_GetClipRectMax(&clip_max, igGetWindowDrawList());
      igGetItemRectMin(&item_min);
      igGetItemRectMax(&item_max);
      if (item_min.y < clip_min.y || item_max.y > clip_max.y) igSetScrollHereY(.5f);
      scroll_to_item = -1;
    }
    igPopID();
  }
  igPopStyleVar(1);
#ifdef _WIN32
  igSeparator();
  int slot = 0;
  while (slot < GAME_LAYOUT_MEDIA_COUNT && draft.media[slot].asset) slot++;
  char button[128];
  snprintf(button, sizeof(button), "  %s###layout_media_import", LocalizeText("TEXT_LAYOUT_IMPORT_IMAGE"));
  igBeginDisabled(slot == GAME_LAYOUT_MEDIA_COUNT);
  if (igButton(button, (ImVec2){-1,0})) {
    uint64_t asset;
    int result = ui_layout_media_import(env, slot, &asset);
    if (result > 0) {
      draft.media[slot] = (hud_media){.asset = asset};
      selected = expanded_item = scroll_to_item = HUD_ITEM_COUNT + slot;
      feedback = NULL;
      ui_settings_mark_seen("TEXT_LAYOUT_IMPORT_IMAGE");
    } else if (result < 0) feedback = "TEXT_LAYOUT_MEDIA_FAILED";
  }
  igEndDisabled();
  if (!ui_settings_seen("TEXT_LAYOUT_IMPORT_IMAGE")) {
    igGetItemRectMin(&low);
    igGetItemRectMax(&high);
    ui_settings_new_bubble_for(high.x - ui_settings_new_bubble_width(), low.y, high.y-low.y, "TEXT_LAYOUT_IMPORT_IMAGE");
  }
#else
  (void)env;
#endif
}

static void layout_codes(float preview_width) {
  float copy_width = layout_button_width("TEXT_LAYOUT_COPY");
  float import_width = layout_button_width("TEXT_LAYOUT_IMPORT");
  float total = copy_width + import_width + igGetStyle()->ItemSpacing.x;
  igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (preview_width - total) * .5f));
  if (igButton(LocalizeLabel("TEXT_LAYOUT_COPY"), (ImVec2){copy_width, 0})) {
    char code[GAME_LAYOUT_CODE_SIZE];
    game_layout_encode(&draft, code);
    igSetClipboardText(code);
    feedback = "TEXT_LAYOUT_COPIED";
  }
  igSameLine(0, -1);
  if (igButton(LocalizeLabel("TEXT_LAYOUT_IMPORT"), (ImVec2){import_width, 0})) {
    import_code[0] = 0;
    igOpenPopup_Str("##layout_import", 0);
  }
  if (igBeginPopup("##layout_import", 0)) {
    igSetNextItemWidth(fminf(480, igGetMainViewport()->Size.x * .75f));
    igInputTextWithHint("##layout_code", LocalizeText("TEXT_LAYOUT_CODE"), import_code, sizeof(import_code), 0, NULL, NULL);
    game_layout received;
    char name[GAME_LAYOUT_NAME_SIZE];
    bool valid = game_layout_read_message(import_code, &received, name);
    if (*import_code && !valid) igTextUnformatted(LocalizeText("TEXT_LAYOUT_INVALID_CODE"), NULL);
    igBeginDisabled(!valid);
    if (igButton(LocalizeLabel("TEXT_PRESET_LOAD_ACTION"), (ImVec2){0, 0})) {
      editor_load_layout(&received);
      dragging = selected = remove_pressed = preset_index = -1;
      feedback = NULL;
      igCloseCurrentPopup();
    }
    igEndDisabled();
    igEndPopup();
  }
}

static bool layout_finish_buttons(tenv* env, float apply_width, float cancel_width) {
  igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.12f,.42f,.22f,1});
  igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){.16f,.53f,.27f,1});
  igPushStyleColor_Vec4(ImGuiCol_ButtonActive, (ImVec4){.10f,.34f,.18f,1});
  bool apply = igButton(LocalizeLabel("TEXT_ACTION_APPLY_CHANGES"), (ImVec2){apply_width, 0});
  igPopStyleColor(3);
  igSameLine(0, -1);
  bool close = igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"), (ImVec2){cancel_width, 0});
  if (apply) {
    if (game_layout_apply(&draft)) {
      if (draft.has_heading && strcmp(env->usr->usrs.leaderboard_heading, draft.labels[0])) {
        snprintf(env->usr->usrs.leaderboard_heading, sizeof(env->usr->usrs.leaderboard_heading), "%s", draft.labels[0]);
        save_user_settings(&env->usr->usrs);
      }
      close = true;
    }
    else feedback = "TEXT_LAYOUT_SAVE_FAILED";
  }
  return close;
}

static bool layout_workspace(tenv* env) {
  ImVec2 room;
  igGetContentRegionAvail(&room);
  float spacing = igGetStyle()->ItemSpacing.x;
  float side = fminf(290, fmaxf(190, room.x * .27f));
  float preview_width = room.x - side - spacing;
  layout_codes(preview_width);
  if (!feedback && !ui_settings_seen("LAYOUT_EDGE_RESIZE")) {
    ImVec2 at;
    igGetCursorScreenPos(&at);
    float width = ui_settings_new_bubble_width();
    igSetCursorPosX(igGetCursorPosX() + width + spacing);
    ui_settings_new_bubble_for(at.x, at.y, igGetTextLineHeight(), "LAYOUT_EDGE_RESIZE");
  }
  igTextWrapped("%s", LocalizeText(feedback ? feedback : "TEXT_LAYOUT_DRAG_HINT"));
  igGetContentRegionAvail(&room);

  float apply = layout_button_width("TEXT_ACTION_APPLY_CHANGES");
  float cancel = layout_button_width("TEXT_CANCEL_19766ED6");
  float load = layout_button_width("TEXT_PRESET_LOAD");
  float save = layout_button_width("TEXT_PRESET_SAVE");
  float reset = layout_button_width("TEXT_RESET_DAEE7606");
  float finish_width = apply + cancel + spacing;
  float preset_width = load + save + reset + 2 * spacing;
  float center_x = fmaxf(0, (room.x - finish_width) * .5f);
  float preset_x = fmaxf(0, room.x - preset_width);
  bool separate_rows = center_x + finish_width + spacing > preset_x;
  float height = fmaxf(1, room.y - igGetFrameHeightWithSpacing() * (separate_rows ? 2 : 1));
  int style = user_settings_classic_look_in(&env->usr->usrs, preview_assist) ? LAYOUT_CLASSIC : env->usr->usrs.layout_style;
  editor_canvas(env, (ImVec2){preview_width,height}, style);
  igSameLine(0, spacing);
  if (ui_social_begin_child("##layout_sidebar", (ImVec2){side,height}, ImGuiChildFlags_Borders, 0))
    layout_items(env, style);
  igEndChild();

  float left = igGetCursorPosX();
  if (separate_rows) {
    igSetCursorPosX(left + preset_x);
    layout_presets(load, save, reset);
  }
  igSetCursorPosX(left + center_x);
  bool close = layout_finish_buttons(env, apply, cancel);
  if (!separate_rows) {
    igSameLine(0, 0);
    igSetCursorPosX(left + preset_x);
    layout_presets(load, save, reset);
  }
  return close;
}

static bool layout_header(void) {
  char back[96];
  snprintf(back, sizeof(back), "\xee\xa9\x80  %s###layout_editor_back", LocalizeText("TEXT_BACK_76900F1B"));
  bool close = igButton(back, (ImVec2){0, 0});
  if (close) ui_settings_mark_seen("LAYOUT_EDITOR_BACK");
  float spacing = 16;
  if (!ui_settings_seen("LAYOUT_EDITOR_BACK")) {
    ImVec2 low, high;
    igGetItemRectMin(&low);
    igGetItemRectMax(&high);
    spacing += ui_settings_new_bubble_for(high.x + 5, low.y, high.y - low.y, "LAYOUT_EDITOR_BACK");
  }
  igSameLine(0, spacing);
  igAlignTextToFramePadding();
  igTextUnformatted(LocalizeText("TEXT_GAME_LAYOUT_EDITOR"), NULL);
  return close;
}

void ui_game_layout_editor(tenv* env) {
  if (!ui_game_layout_editor_active()) return;
  if (requested) {
    requested = false;
    opened = true;
    hotkey_extent = (ImVec2){0};
    igOpenPopup_Str("###game_layout_editor", 0);
  }
  ImGuiViewport* viewport = igGetMainViewport();
  igSetNextWindowPos(viewport->Pos, ImGuiCond_Always, (ImVec2){0, 0});
  igSetNextWindowSize(viewport->Size, ImGuiCond_Always);
  ImGuiStyle theme = ui_social_theme_begin();
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding, ui_social_window_padding((ImVec2){12,12}));
  if (igBeginPopupModal("###game_layout_editor", NULL, ImGuiWindowFlags_NoDecoration |
                        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove)) {
    if (local_entry) {
      ui_settings_mark_seen("TEXT_GAME_LAYOUT_EDITOR");
      local_entry = false;
    }
    bool can_edit = ui_game_layout_available(env);
    ImFont* font = env->usr->imgui_data.regular_font[env->usr->usrs.ui_font_size];
    igPushFont(font, font->LegacySize);
    bool close = layout_header() || !can_edit;
    if (!close) close = layout_workspace(env);
    if (close) {
      opened = false;
      setting_preview_close(env);
      igCloseCurrentPopup();
    }
    igPopFont();
    igEndPopup();
  } else {
    opened = false;
    setting_preview_close(env);
  }
  igPopStyleVar(1);
  ui_social_theme_end(theme);
}
