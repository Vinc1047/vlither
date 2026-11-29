#include "debug_menu.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../localization.h"
#include "social_ui.h"
#include "../social/social_service.h"
#ifndef igButton
#define igButton ui_social_theme_button
#endif
#include "settings.h"
#include "../game/ai_training.h"
#include "pepe_run.h"
#include <ctype.h>
#include "../game/ai_dev_tools.h"

// ---- the history file -------------------------------------------------------
// "VSH1", then one record after the other, oldest first. Records older than 30
// days are dropped when the game starts, and the oldest half when the file has
// reached 1 GB (far more than 30 days of play come to).
#define HISTORY_FILE "app/res/user/stats_history.bin"
#define HISTORY_MAGIC "VSH1"
#define HISTORY_SECONDS (30 * 86400)
#define HISTORY_BYTES (1024ll * 1024 * 1024)
// A game's score is noted at most this often; unchanged counters once in this long.
#define SCORE_SECONDS 5
#define IDLE_SECONDS 600

enum { STAT_DEATHS, STAT_TOTAL_KILLS, STAT_BEST_KILLS, STAT_BEST_SCORE, STAT_DOME_KILLS, STAT_DOME_DEATHS, STAT_GAME_SCORE, STAT_GAME_KILLS, STATS };
// The first of them are the account's, as the server holds them, and only ever grow.
#define ACCOUNT_STATS STAT_GAME_SCORE
static const char* const stat_names[STATS] = {"TEXT_DEBUG_STAT_DEATHS", "TEXT_DEBUG_STAT_TOTAL_KILLS", "TEXT_DEBUG_STAT_BEST_KILLS", "TEXT_DEBUG_STAT_BEST_SCORE",
                                              "TEXT_DEBUG_STAT_DOME_KILLS", "TEXT_DEBUG_STAT_DOME_DEATHS", "TEXT_DEBUG_GAME_SCORE", "TEXT_DEBUG_GAME_KILLS"};

typedef struct stat_record {
  int64_t time;
  uint32_t account;
  int32_t values[STATS];
} stat_record;

// What the window shows, once it has been opened: this account's records.
static stat_record* shown;
static size_t shown_count, shown_room;
static uint32_t shown_account;
static bool shown_loaded;

static void shown_add(const stat_record* record) {
  if (shown_count == shown_room) {
    size_t room = shown_room ? shown_room * 2 : 1024;
    stat_record* grown = realloc(shown, room * sizeof(*shown));
    if (!grown) return;
    shown = grown;
    shown_room = room;
  }
  shown[shown_count++] = *record;
}

// Drops what is too old, or too much, from the front of the file.
static void history_trim(void) {
  FILE* file = fopen(HISTORY_FILE, "rb");
  if (!file) return;
  char magic[4];
  stat_record record;
  long long size = 0;
  bool valid = fread(magic, 1, 4, file) == 4 && !memcmp(magic, HISTORY_MAGIC, 4);
  if (valid && !fseek(file, 0, SEEK_END)) size = ftell(file);
  long long count = valid && size > 4 ? (size - 4) / (long long)sizeof(record) : 0, first = 0;
  int64_t oldest = (int64_t)time(NULL) - HISTORY_SECONDS;
  if (size >= HISTORY_BYTES) first = count / 2;
  // The records are in time order: the first one young enough is found by halving.
  for (long long low = first, high = count; low < high;) {
    long long middle = low + (high - low) / 2;
    if (fseek(file, (long)(4 + middle * (long long)sizeof(record)), SEEK_SET) || fread(&record, sizeof(record), 1, file) != 1) break;
    if (record.time < oldest) low = first = middle + 1;
    else high = middle;
  }
  if (!valid) {
    // Not a history file: it starts over.
    fclose(file);
    remove(HISTORY_FILE);
    return;
  }
  if (first <= 0) {
    fclose(file);
    return;
  }
  FILE* kept = fopen(HISTORY_FILE ".tmp", "wb");
  bool copied = kept && fwrite(HISTORY_MAGIC, 1, 4, kept) == 4 && !fseek(file, (long)(4 + first * (long long)sizeof(record)), SEEK_SET);
  static char block[65536];
  for (size_t got; copied && (got = fread(block, 1, sizeof(block), file)) > 0;) copied = fwrite(block, 1, got, kept) == got;
  fclose(file);
  if (kept && fclose(kept)) copied = false;
  if (copied) {
    remove(HISTORY_FILE);
    rename(HISTORY_FILE ".tmp", HISTORY_FILE);
  } else {
    remove(HISTORY_FILE ".tmp");
  }
}

static void history_append(const stat_record* record) {
  static bool trimmed;
  if (!trimmed) {
    trimmed = true;
    history_trim();
  }
  FILE* file = fopen(HISTORY_FILE, "ab");
  if (!file) return;
  if (!fseek(file, 0, SEEK_END) && ftell(file) == 0) fwrite(HISTORY_MAGIC, 1, 4, file);
  fwrite(record, sizeof(*record), 1, file);
  fclose(file);
  if (shown_loaded && record->account == shown_account) shown_add(record);
}

static void history_load(uint32_t account) {
  shown_count = 0;
  shown_account = account;
  shown_loaded = true;
  FILE* file = fopen(HISTORY_FILE, "rb");
  if (!file) return;
  char magic[4];
  stat_record record;
  int64_t oldest = (int64_t)time(NULL) - HISTORY_SECONDS;
  if (fread(magic, 1, 4, file) == 4 && !memcmp(magic, HISTORY_MAGIC, 4))
    while (fread(&record, sizeof(record), 1, file) == 1)
      if (record.account == account && record.time >= oldest) shown_add(&record);
  fclose(file);
}

void debug_stats_tick(tenv* env) {
  static double checked = -10;
  static stat_record last;
  static bool have_last;
  double now = igGetTime();
  if (now - checked < 1) return;
  checked = now;
  uint32_t account = 0;
  int own[ACCOUNT_STATS];
  if (!ui_social_own_stats(&account, own) || !account) return;
  stat_record record = {.time = (int64_t)time(NULL), .account = account};
  for (int i = 0; i < ACCOUNT_STATS; i++) record.values[i] = own[i];
  const game_data* game = &env->usr->gdata;
  if (game->conn == CONNECTED && game->data.snake_id > 0) {
    record.values[STAT_GAME_SCORE] = game->data.score;
    record.values[STAT_GAME_KILLS] = game->data.kills;
  }
  bool counters = !have_last || last.account != account || memcmp(last.values, record.values, ACCOUNT_STATS * sizeof(int32_t));
  bool score = memcmp(last.values + ACCOUNT_STATS, record.values + ACCOUNT_STATS, (STATS - ACCOUNT_STATS) * sizeof(int32_t)) != 0;
  int64_t age = record.time - last.time;
  if (!counters && !(score && age >= SCORE_SECONDS) && age < IDLE_SECONDS) return;
  last = record;
  have_last = true;
  history_append(&record);
}

// ---- the window -----------------------------------------------------------
static bool menu_open;
static int graph_stat, graph_span = 1;
static const struct { int seconds; const char* name; } spans[] = {{3600, "TEXT_DEBUG_SPAN_HOUR"}, {86400, "TEXT_DEBUG_SPAN_DAY"}, {7 * 86400, "TEXT_DEBUG_SPAN_WEEK"}, {HISTORY_SECONDS, "TEXT_DEBUG_SPAN_MONTH"}};
#define SPANS ((int)(sizeof(spans) / sizeof(spans[0])))
#define GRAPH_COLUMNS 4096

static void stamp(int64_t when, char* out, size_t size) {
  time_t value = (time_t)when;
  struct tm* local = localtime(&value);
  if (local) strftime(out, size, "%d/%m/%Y %H:%M:%S", local);
  else snprintf(out, size, "?");
}

// One counter over the chosen span: a stepped line, a column of the picture for each
// stretch of time, with the drops of a counter that should only grow marked red.
static void stats_graph(float width, float height) {
  static float low[GRAPH_COLUMNS], high[GRAPH_COLUMNS], last[GRAPH_COLUMNS];
  static bool used[GRAPH_COLUMNS], dropped[GRAPH_COLUMNS];
  static int64_t at[GRAPH_COLUMNS];
  int columns = (int)width;
  if (columns > GRAPH_COLUMNS) columns = GRAPH_COLUMNS;
  if (columns < 16) return;
  memset(used, 0, sizeof(used));
  memset(dropped, 0, sizeof(dropped));
  int64_t end = (int64_t)time(NULL), start = end - spans[graph_span].seconds;
  bool grows = graph_stat < ACCOUNT_STATS, carried = false;
  float carry = 0, least = 0, most = 0;
  int drops = 0, samples = 0;
  int64_t last_drop = 0;
  for (size_t i = 0; i < shown_count; i++) {
    const stat_record* record = &shown[i];
    float value = (float)record->values[graph_stat];
    if (record->time < start) {
      carry = value;
      carried = true;
      continue;
    }
    if (record->time > end) continue;
    int column = (int)((double)(record->time - start) / (double)(end - start) * (columns - 1));
    bool drop = grows && i > 0 && record->values[graph_stat] < shown[i - 1].values[graph_stat];
    if (drop) {
      dropped[column] = true;
      drops++;
      last_drop = record->time;
    }
    if (!used[column]) {
      used[column] = true;
      low[column] = high[column] = value;
    }
    low[column] = fminf(low[column], value);
    high[column] = fmaxf(high[column], value);
    last[column] = value;
    at[column] = record->time;
    if (!samples && !carried) least = most = value;
    else if (!samples) least = fminf(carry, value), most = fmaxf(carry, value);
    least = fminf(least, value);
    most = fmaxf(most, value);
    samples++;
  }
  if (!samples && carried) least = most = carry;

  ImVec2 pos;
  igGetCursorScreenPos(&pos);
  igInvisibleButton("##stats_graph", (ImVec2){width, height}, 0);
  bool hovered = igIsItemHovered(0);
  ImDrawList* draw = igGetWindowDrawList();
  ImVec2 max = {pos.x + width, pos.y + height};
  ImDrawList_AddRectFilled(draw, pos, max, 0xff15181c, 4, 0);
  ImDrawList_AddRect(draw, pos, max, 0x30ffffff, 4, 0, 1);
  if (!samples && !carried) {
    const char* none = LocalizeText("TEXT_DEBUG_NO_DATA");
    ImVec2 size;
    igCalcTextSize(&size, none, NULL, false, -1);
    ImDrawList_AddText_Vec2(draw, (ImVec2){pos.x + (width - size.x) * .5f, pos.y + (height - size.y) * .5f}, 0x90ffffff, none, NULL);
    return;
  }
  // A little room above and below, and a flat line in the middle.
  float room = (most - least) * .1f;
  if (room < 1) room = 1;
  float bottom = least - room, top = most + room;
  const float pad = 6;
#define GRAPH_Y(value) (max.y - pad - ((value) - bottom) / (top - bottom) * (height - pad * 2))
  for (int line = 0; line <= 4; line++) {
    float y = pos.y + pad + (height - pad * 2) * line / 4;
    ImDrawList_AddLine(draw, (ImVec2){pos.x + 1, y}, (ImVec2){max.x - 1, y}, 0x18ffffff, 1);
  }
  const ImU32 line_color = 0xffffc878;
  float x_step = (width - 1) / (columns - 1), before_x = pos.x, before_y = carried ? GRAPH_Y(carry) : 0;
  bool drawing = carried;
  for (int column = 0; column < columns; column++) {
    if (!used[column]) continue;
    float x = pos.x + column * x_step;
    if (dropped[column]) ImDrawList_AddRectFilled(draw, (ImVec2){x - 1, pos.y + 1}, (ImVec2){x + 2, max.y - 1}, 0x603030ff, 0, 0);
    if (drawing) ImDrawList_AddLine(draw, (ImVec2){before_x, before_y}, (ImVec2){x, before_y}, line_color, 1.5f);
    float from = drawing ? fminf(before_y, GRAPH_Y(high[column])) : GRAPH_Y(high[column]), to = drawing ? fmaxf(before_y, GRAPH_Y(low[column])) : GRAPH_Y(low[column]);
    if (to - from >= 1) ImDrawList_AddLine(draw, (ImVec2){x, from}, (ImVec2){x, to}, dropped[column] ? 0xff4040ff : line_color, 1.5f);
    else ImDrawList_AddCircleFilled(draw, (ImVec2){x, GRAPH_Y(last[column])}, 1.5f, line_color, 6);
    before_x = x;
    before_y = GRAPH_Y(last[column]);
    drawing = true;
  }
  if (drawing) ImDrawList_AddLine(draw, (ImVec2){before_x, before_y}, (ImVec2){max.x - 1, before_y}, line_color, 1.5f);
#undef GRAPH_Y
  char text[96];
  snprintf(text, sizeof(text), "%.0f", most);
  ImDrawList_AddText_Vec2(draw, (ImVec2){pos.x + 6, pos.y + 4}, 0xb0ffffff, text, NULL);
  snprintf(text, sizeof(text), "%.0f", least);
  ImDrawList_AddText_Vec2(draw, (ImVec2){pos.x + 6, max.y - igGetTextLineHeight() - 4}, 0xb0ffffff, text, NULL);
  // Under the mouse: the time there, and the value the counter had by then.
  if (hovered) {
    ImVec2 mouse;
    igGetMousePos(&mouse);
    int column = (int)((mouse.x - pos.x) / x_step + .5f), found = -1;
    if (column >= columns) column = columns - 1;
    for (int k = column; k >= 0 && found < 0; k--)
      if (used[k]) found = k;
    ImDrawList_AddLine(draw, (ImVec2){mouse.x, pos.y + 1}, (ImVec2){mouse.x, max.y - 1}, 0x50ffffff, 1);
    char when[40];
    stamp(start + (int64_t)((double)column / (columns - 1) * (double)(end - start)), when, sizeof(when));
    if (found >= 0) {
      char since[40];
      stamp(at[found], since, sizeof(since));
      igSetTooltip(LocalizeText("TEXT_DEBUG_GRAPH_TOOLTIP"), when, LocalizeText(stat_names[graph_stat]), (int)last[found], since);
    } else if (carried) {
      igSetTooltip(LocalizeText("TEXT_DEBUG_GRAPH_TOOLTIP_BEFORE"), when, LocalizeText(stat_names[graph_stat]), (int)carry);
    }
  }
  // Below: what the span holds, and the drops in it.
  igText(LocalizeText("TEXT_DEBUG_RANGE"), (int)least, (int)most, samples);
  if (!grows) return;
  if (drops) {
    char when[40];
    stamp(last_drop, when, sizeof(when));
    igTextColored((ImVec4){1, .35f, .35f, 1}, LocalizeText("TEXT_DEBUG_DROPS"), drops, when);
  } else {
    igTextColored((ImVec4){.4f, 1, .5f, 1}, "%s", LocalizeText("TEXT_DEBUG_NO_DROPS"));
  }
}

// The same counter as pillars: the span cut into equal stretches of time, a pillar for each. Zoomed in all
// the way there are three, each a third of the span; every step out doubles them, for stretches half as long.
// A counter that only grows shows what it gained in the stretch, a value that goes up and down its highest there.
#define PILLARS_MAX 768
static int pillar_zoom;  // 0: three pillars; each step out doubles them
static bool pillar_view;
static int pillar_steps(float width) {
  int steps = 0;
  while (steps < 8 && (3 << (steps + 1)) <= PILLARS_MAX && (3 << (steps + 1)) * 4 <= (int)width - 12) steps++;
  return steps;
}
// A length of time in the largest unit that keeps it a whole number or one decimal.
static void stretch_text(double seconds, char* out, size_t size) {
  if (seconds >= 86400) snprintf(out, size, "%.4g d", seconds / 86400);
  else if (seconds >= 3600) snprintf(out, size, "%.4g h", seconds / 3600);
  else if (seconds >= 60) snprintf(out, size, "%.4g min", seconds / 60);
  else snprintf(out, size, "%.3g s", seconds);
}
static void stats_pillars(float width, float height) {
  static float amount[PILLARS_MAX];
  static bool used[PILLARS_MAX], dropped[PILLARS_MAX];
  int steps = pillar_steps(width);
  if (pillar_zoom > steps) pillar_zoom = steps;
  int pillars = 3 << pillar_zoom;
  memset(amount, 0, sizeof(amount));
  memset(used, 0, sizeof(used));
  memset(dropped, 0, sizeof(dropped));
  int64_t end = (int64_t)time(NULL), start = end - spans[graph_span].seconds;
  bool grows = graph_stat < ACCOUNT_STATS;
  float most = 0;
  int drops = 0, samples = 0;
  int64_t last_drop = 0;
  for (size_t i = 0; i < shown_count; i++) {
    const stat_record* record = &shown[i];
    if (record->time < start || record->time > end) continue;
    int pillar = (int)((double)(record->time - start) / (double)(end - start) * pillars);
    if (pillar >= pillars) pillar = pillars - 1;
    float value = (float)record->values[graph_stat];
    samples++;
    used[pillar] = true;
    if (!grows) {
      amount[pillar] = fmaxf(amount[pillar], value);
    } else if (i > 0) {
      // What the counter gained since the record before, in the stretch it was noted in. A drop adds nothing.
      float gained = value - (float)shown[i - 1].values[graph_stat];
      if (gained > 0) amount[pillar] += gained;
      else if (gained < 0) {
        dropped[pillar] = true;
        drops++;
        last_drop = record->time;
      }
    }
    most = fmaxf(most, amount[pillar]);
  }
  ImVec2 pos;
  igGetCursorScreenPos(&pos);
  igInvisibleButton("##stats_pillars", (ImVec2){width, height}, 0);
  bool hovered = igIsItemHovered(0);
  ImDrawList* draw = igGetWindowDrawList();
  ImVec2 max = {pos.x + width, pos.y + height};
  ImDrawList_AddRectFilled(draw, pos, max, 0xff15181c, 4, 0);
  ImDrawList_AddRect(draw, pos, max, 0x30ffffff, 4, 0, 1);
  if (!samples) {
    const char* none = LocalizeText("TEXT_DEBUG_NO_DATA");
    ImVec2 size;
    igCalcTextSize(&size, none, NULL, false, -1);
    ImDrawList_AddText_Vec2(draw, (ImVec2){pos.x + (width - size.x) * .5f, pos.y + (height - size.y) * .5f}, 0x90ffffff, none, NULL);
    return;
  }
  const float pad = 6;
  float top = most < 1 ? 1 : most * 1.1f, room = height - pad * 2, slot = (width - pad * 2) / pillars, gap = slot >= 8 ? 2 : slot >= 5 ? 1 : 0;
  for (int line = 0; line <= 4; line++) {
    float y = pos.y + pad + room * line / 4;
    ImDrawList_AddLine(draw, (ImVec2){pos.x + 1, y}, (ImVec2){max.x - 1, y}, 0x18ffffff, 1);
  }
  ImVec2 mouse;
  igGetMousePos(&mouse);
  int under = hovered ? (int)((mouse.x - pos.x - pad) / slot) : -1;
  if (under >= pillars) under = pillars - 1;
  for (int pillar = 0; pillar < pillars; pillar++) {
    float left = pos.x + pad + pillar * slot + gap, right = pos.x + pad + (pillar + 1) * slot - gap, base = max.y - pad;
    if (pillar == under) ImDrawList_AddRectFilled(draw, (ImVec2){left - gap, pos.y + 1}, (ImVec2){right + gap, max.y - 1}, 0x18ffffff, 0, 0);
    if (!used[pillar]) continue;
    // Red where the counter dropped in the stretch; a stretch with records and nothing gained keeps a low foot.
    float tall = fmaxf(2, amount[pillar] / top * room);
    ImDrawList_AddRectFilled(draw, (ImVec2){left, base - tall}, (ImVec2){right, base}, dropped[pillar] ? 0xff4040ff : pillar == under ? 0xffffe0a8 : 0xffffc878, slot >= 8 ? 2 : 0, 0);
  }
  char text[96];
  snprintf(text, sizeof(text), grows ? "+%.0f" : "%.0f", most);
  ImDrawList_AddText_Vec2(draw, (ImVec2){pos.x + 6, pos.y + 4}, 0xb0ffffff, text, NULL);
  if (under >= 0) {
    char from[40], to[40];
    stamp(start + (int64_t)((double)under / pillars * (double)(end - start)), from, sizeof(from));
    stamp(start + (int64_t)((double)(under + 1) / pillars * (double)(end - start)), to, sizeof(to));
    if (!used[under]) igSetTooltip(LocalizeText("TEXT_DEBUG_PILLAR_EMPTY"), from, to);
    else igSetTooltip(LocalizeText(grows ? "TEXT_DEBUG_PILLAR_GAINED" : "TEXT_DEBUG_PILLAR_HIGHEST"), from, to, LocalizeText(stat_names[graph_stat]), (int)amount[under]);
  }
  // Below: how the span is cut, and the drops in it.
  char stretch[32];
  stretch_text((double)(end - start) / pillars, stretch, sizeof(stretch));
  igText(LocalizeText("TEXT_DEBUG_PILLARS_INFO"), pillars, stretch, samples);
  if (!grows) return;
  if (drops) {
    char when[40];
    stamp(last_drop, when, sizeof(when));
    igTextColored((ImVec4){1, .35f, .35f, 1}, LocalizeText("TEXT_DEBUG_DROPS"), drops, when);
  } else {
    igTextColored((ImVec4){.4f, 1, .5f, 1}, "%s", LocalizeText("TEXT_DEBUG_NO_DROPS"));
  }
}

static int debug_section;
static void debug_card_begin(const char* id,float height){
 igPushStyleVar_Float(ImGuiStyleVar_ChildRounding,10);
 igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){16,14}));
 ui_social_begin_child(id,(ImVec2){0,height},ImGuiChildFlags_Borders|(height>0?0:ImGuiChildFlags_AutoResizeY),0);
}
static void debug_card_end(void){igEndChild();igPopStyleVar(2);}
static bool debug_choice(const char* key,bool selected){
 if(selected)igPushStyleColor_Vec4(ImGuiCol_Button,igGetStyle()->Colors[ImGuiCol_ButtonActive]);
 bool pressed=igButton(LocalizeLabel(key),(ImVec2){0,0});if(selected)igPopStyleColor(1);return pressed;
}
// The Pepe Dev Workbench (developers): Pepe Run's values, live in this game; Ship sends them to the social server as
// everyone's defaults. Each value's New bubble goes once it has been moved; an orange dot: not what is shipped.
static bool workbench_open;
static void workbench_key(int i,char* out,size_t size){const pepe_tuning_field* f=pepe_run_tuning_field(i);char upper[40];size_t k=0;for(;f&&f->key[k]&&k<sizeof(upper)-1;k++)upper[k]=(char)toupper((unsigned char)f->key[k]);upper[k]=0;snprintf(out,size,"PEPE_WB_%s",upper);}
static bool workbench_has_new(void){if(!ui_settings_seen("TEXT_PEPE_WORKBENCH"))return true;char key[64];for(int i=0;i<pepe_run_tuning_count();i++){workbench_key(i,key,sizeof(key));if(!ui_settings_seen(key))return true;}return false;}
static void workbench_clear_new(void){ui_settings_mark_seen("TEXT_PEPE_WORKBENCH");char key[64];for(int i=0;i<pepe_run_tuning_count();i++){workbench_key(i,key,sizeof(key));ui_settings_mark_seen(key);}}
static void workbench_window(void){
  if(!workbench_open)return;
  if(!ui_social_is_developer()){workbench_open=false;return;}
  igSetNextWindowSize((ImVec2){560,640},ImGuiCond_FirstUseEver);
  if(igBegin(LocalizeLabel("TEXT_PEPE_WORKBENCH"),&workbench_open,ImGuiWindowFlags_NoCollapse)){
    igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_PEPE_WORKBENCH_HINT"));igPopTextWrapPos();
    const char* section="";float column=igGetFontSize()*13;
    for(int i=0;i<pepe_run_tuning_count();i++){
      const pepe_tuning_field* f=pepe_run_tuning_field(i);char id[64],key[64];
      if(strcmp(section,f->section)){section=f->section;snprintf(id,sizeof(id),"TEXT_PEPE_WB_SECTION_%s",section);igSeparatorText(LocalizeText(id));}
      workbench_key(i,key,sizeof(key));snprintf(id,sizeof(id),"TEXT_%s",key);
      igAlignTextToFramePadding();igTextUnformatted(LocalizeText(id),NULL);
      if(!ui_settings_seen(key)){ImVec2 end;igGetItemRectMax(&end);ui_settings_new_bubble_for(end.x+6,end.y-igGetFrameHeight(),igGetFrameHeight(),key);}
      if(*f->value!=*f->shipped){ImVec2 lo;igGetItemRectMin(&lo);ImDrawList_AddCircleFilled(igGetWindowDrawList(),(ImVec2){lo.x-7,lo.y+igGetFrameHeight()*.5f},3.5f,0xff30a0ff,10);}
      igSameLine(column,-1);igSetNextItemWidth(-1);
      char slider[48];snprintf(slider,sizeof(slider),"##wb_%s",f->key);
      if(igSliderFloat(slider,f->value,f->low,f->high,f->format,ImGuiSliderFlags_AlwaysClamp))ui_settings_mark_seen(key);
      if(igIsItemHovered(0))igSetTooltip(LocalizeText("TEXT_PEPE_WORKBENCH_VALUES"),*f->shipped,*f->factory);
    }
    igSpacing();igSeparator();
    // The buttons, centred: ship for everyone, back to what is shipped, back to the game's own.
    const char* labels[3]={LocalizeLabel("TEXT_PEPE_WORKBENCH_SHIP"),LocalizeLabel("TEXT_PEPE_WORKBENCH_REVERT"),LocalizeLabel("TEXT_PEPE_WORKBENCH_FACTORY")};
    float total=0;for(int k=0;k<3;k++){ImVec2 t;igCalcTextSize(&t,labels[k],NULL,true,-1);total+=t.x+igGetStyle()->FramePadding.x*2+(k?igGetStyle()->ItemSpacing.x:0);}
    ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-total)*.5f));
    igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.12f,.42f,.24f,1});
    if(igButton(labels[0],(ImVec2){0,0})){char json[2048];pepe_run_tuning_json(json,sizeof(json));ui_social_pepe_tuning_ship(json);}
    igPopStyleColor(1);igSameLine(0,-1);
    if(igButton(labels[1],(ImVec2){0,0}))pepe_run_tuning_revert();
    igSameLine(0,-1);
    if(igButton(labels[2],(ImVec2){0,0}))pepe_run_tuning_factory();
  }
  igEnd();
}
static void social_endpoint_card(void){
#ifdef _WIN32
 if(!ui_social_can_change_endpoint())return;
 static char draft[SOCIAL_ENDPOINT_MAX],current[SOCIAL_ENDPOINT_MAX];char active[SOCIAL_ENDPOINT_MAX];social_identity_server(active,sizeof(active));
 if(strcmp(active,current)){snprintf(current,sizeof(current),"%s",active);snprintf(draft,sizeof(draft),"%s",active);}
 debug_card_begin("##debug_social_endpoint",0);
 igTextUnformatted(LocalizeText("TEXT_SOCIAL_ENDPOINT"),NULL);
 if(!ui_settings_seen("TEXT_SOCIAL_ENDPOINT")){ImVec2 end;igGetItemRectMax(&end);igSameLine(0,8);float badge=ui_settings_new_bubble_for(end.x+8,end.y-igGetTextLineHeight(),igGetTextLineHeight(),"TEXT_SOCIAL_ENDPOINT");igDummy((ImVec2){badge,igGetTextLineHeight()});}
 ImVec2 room,button;igGetContentRegionAvail(&room);igCalcTextSize(&button,LocalizeText("TEXT_SOCIAL_ENDPOINT_DEFAULT"),NULL,false,-1);float width=button.x+igGetStyle()->FramePadding.x*2;
 igSetNextItemWidth(fmaxf(40,room.x-width-igGetStyle()->ItemSpacing.x));
 bool apply=igInputText("##social_endpoint",draft,sizeof(draft),ImGuiInputTextFlags_EnterReturnsTrue,NULL,NULL);
 igSameLine(0,-1);
 if(igButton(LocalizeLabel("TEXT_SOCIAL_ENDPOINT_DEFAULT"),(ImVec2){width,0})){snprintf(draft,sizeof(draft),"%s",SOCIAL_DEFAULT_ENDPOINT);apply=true;}
 igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_SOCIAL_ENDPOINT_HINT"));igPopTextWrapPos();
 bool valid=social_endpoint_valid(draft);igBeginDisabled(!valid||!strcmp(draft,active));
 if(igButton(LocalizeLabel("TEXT_SOCIAL_ENDPOINT_APPLY"),(ImVec2){0,0}))apply=true;igEndDisabled();
 if(draft[0]&&!valid){igPushTextWrapPos(0);igTextColored((ImVec4){1,.4f,.4f,1},"%s",LocalizeText("TEXT_SOCIAL_ENDPOINT_INVALID"));igPopTextWrapPos();}
 if(apply&&ui_social_change_endpoint(draft))ui_settings_mark_seen("TEXT_SOCIAL_ENDPOINT");
 debug_card_end();
#endif
}
// The Debug Menu's bubble, clicked: all that it stands for.
static void debug_menu_clear_new(void){ui_settings_clear_bubble("TEXT_SOCIAL_ENDPOINT");ui_settings_mark_seen("TEXT_DEBUG_MOBILE_HEADER");ui_settings_mark_seen("TEXT_DEBUG_EXPERIMENTAL_CONNECT");ui_settings_mark_seen("TEXT_DEBUG_PEPE_ART");workbench_clear_new();ui_settings_mark_seen("TEXT_DEBUG_AI_TRAINING");ui_settings_mark_seen("TEXT_AI_TRAIN_NOW");ui_settings_mark_seen("TEXT_PLAY_AI");ui_settings_mark_seen("TEXT_AI_KEEP_ASK");ui_settings_mark_seen("TEXT_AI_KEEP_DEFAULT_STYLE");ai_dev_clear_new();}
static void debug_window(tenv* env) {
 workbench_window();
 if(!menu_open)return;
 tuser_data* usr=env->usr;uint32_t account=0;int own[ACCOUNT_STATS];
 bool signed_in=ui_social_own_stats(&account,own)&&account;
 if(signed_in&&(!shown_loaded||shown_account!=account))history_load(account);
 ImGuiViewport* viewport=igGetMainViewport();
 igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
 igSetNextWindowSize((ImVec2){fminf(920,viewport->Size.x-32),fminf(760,viewport->Size.y-32)},ImGuiCond_Appearing);
 ImGuiStyle theme=ui_social_theme_begin();
 igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){18,16}));
 igPushStyleVar_Float(ImGuiStyleVar_WindowRounding,12);igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){10,10});
 ImFont* font=usr->imgui_data.regular_font[usr->usrs.ui_font_size];if(!font)font=igGetFont();igPushFont(font,font->LegacySize);
 if(igBegin(LocalizeLabel("TEXT_DEBUG_MENU"),&menu_open,ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings)){
  igTextColored((ImVec4){.4f,.85f,.85f,1},"VLITHER / DEBUG");igTextUnformatted(LocalizeText("TEXT_DEBUG_WORKSPACE"),NULL);igSpacing();
  ImVec2 room,first,second;igGetContentRegionAvail(&room);igCalcTextSize(&first,LocalizeText("TEXT_DEBUG_STATS_HISTORY"),NULL,false,-1);igCalcTextSize(&second,LocalizeText("TEXT_DEBUG_EXPERIMENTS"),NULL,false,-1);
  if(debug_choice("TEXT_DEBUG_STATS_HISTORY",debug_section==0))debug_section=0;
  if(first.x+second.x+igGetStyle()->FramePadding.x*4+70<room.x)igSameLine(0,-1);
  if(debug_choice("TEXT_DEBUG_EXPERIMENTS",debug_section==1))debug_section=1;
  if((ui_social_can_change_endpoint()&&!ui_settings_seen("TEXT_SOCIAL_ENDPOINT"))||!ui_settings_seen("TEXT_DEBUG_MOBILE_HEADER")||!ui_settings_seen("TEXT_DEBUG_EXPERIMENTAL_CONNECT")||!ui_settings_seen("TEXT_DEBUG_PEPE_ART")||(ui_social_is_developer()&&workbench_has_new())||!ui_settings_seen("TEXT_DEBUG_AI_TRAINING")||ai_training_has_new(env)||ai_dev_has_new()){ImVec2 end;igGetItemRectMax(&end);float badge=ui_settings_new_bubble(end.x+8,end.y-igGetFrameHeight(),igGetFrameHeight());if(ui_settings_new_bubble_clicked())debug_menu_clear_new();igSameLine(0,8);igDummy((ImVec2){badge,igGetFrameHeight()});}
  igSeparator();
  if(debug_section==1){
   social_endpoint_card();
   debug_card_begin("##debug_connection",0);
   if(igCheckbox("##debug_mobile_header",&usr->usrs.simulate_mobile_header)){save_user_settings(&usr->usrs);ui_settings_mark_seen("TEXT_DEBUG_MOBILE_HEADER");}
   float mobile_gap=8;if(!ui_settings_seen("TEXT_DEBUG_MOBILE_HEADER")){ImVec2 end;igGetItemRectMax(&end);mobile_gap+=ui_settings_new_bubble_for(end.x+6,end.y-igGetFrameHeight(),igGetFrameHeight(), "TEXT_DEBUG_MOBILE_HEADER")+6;}
   igSameLine(0,mobile_gap);igPushTextWrapPos(0);igTextUnformatted(LocalizeText("TEXT_DEBUG_MOBILE_HEADER"),NULL);igPopTextWrapPos();
   igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_DEBUG_MOBILE_HEADER_HINT"));igPopTextWrapPos();
   if(igCheckbox("##debug_experimental_connect",&usr->usrs.experimental_connect_flow)){save_user_settings(&usr->usrs);ui_settings_mark_seen("TEXT_DEBUG_EXPERIMENTAL_CONNECT");}
   float flow_gap=8;if(!ui_settings_seen("TEXT_DEBUG_EXPERIMENTAL_CONNECT")){ImVec2 end;igGetItemRectMax(&end);flow_gap+=ui_settings_new_bubble_for(end.x+6,end.y-igGetFrameHeight(),igGetFrameHeight(), "TEXT_DEBUG_EXPERIMENTAL_CONNECT")+6;}
   igSameLine(0,flow_gap);igPushTextWrapPos(0);igTextUnformatted(LocalizeText("TEXT_DEBUG_EXPERIMENTAL_CONNECT"),NULL);igPopTextWrapPos();
   igPushTextWrapPos(0);igTextDisabled(LocalizeText("TEXT_DEBUG_EXPERIMENTAL_CONNECT_HINT"),usr->usrs.connect_last_v6?"IPv6":"IPv4");igPopTextWrapPos();debug_card_end();
   // Pepe Run (the connecting screen's minigame): which of the two art sets it uses, until one is shipped.
   debug_card_begin("##debug_pepe_art",0);
   {int art=pepe_run_art();
    igTextUnformatted(LocalizeText("TEXT_DEBUG_PEPE_ART"),NULL);
    if(!ui_settings_seen("TEXT_DEBUG_PEPE_ART")){ImVec2 end;igGetItemRectMax(&end);igSameLine(0,8);float badge=ui_settings_new_bubble_for(end.x+8,end.y-igGetFrameHeight(),igGetFrameHeight(),"TEXT_DEBUG_PEPE_ART");igDummy((ImVec2){badge,1});}
    if(igRadioButton_Bool(LocalizeLabel("TEXT_DEBUG_PEPE_ART_CLASSIC"),art==PEPE_RUN_ART_CLASSIC)){pepe_run_set_art(PEPE_RUN_ART_CLASSIC);ui_settings_mark_seen("TEXT_DEBUG_PEPE_ART");}
    igSameLine(0,16);
    if(igRadioButton_Bool(LocalizeLabel("TEXT_DEBUG_PEPE_ART_DUCK"),art==PEPE_RUN_ART_DUCK)){pepe_run_set_art(PEPE_RUN_ART_DUCK);ui_settings_mark_seen("TEXT_DEBUG_PEPE_ART");}
    igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_DEBUG_PEPE_ART_HINT"));igPopTextWrapPos();
    // The Pepe Dev Workbench: developers only.
    if(ui_social_is_developer()){
      if(igButton(LocalizeLabel("TEXT_PEPE_WORKBENCH"),(ImVec2){0,0})){workbench_open=true;ui_settings_mark_seen("TEXT_PEPE_WORKBENCH");}
      if(workbench_has_new()){ImVec2 end;igGetItemRectMax(&end);igSameLine(0,8);float badge=ui_settings_new_bubble(end.x+8,end.y-igGetFrameHeight(),igGetFrameHeight());if(ui_settings_new_bubble_clicked())workbench_clear_new();igDummy((ImVec2){badge,1});}
    }}
   debug_card_end();
   debug_card_begin("##debug_ai",0);
   if(igCheckbox("##debug_ai_training",&usr->usrs.ai_training_enabled)){save_user_settings(&usr->usrs);ui_settings_mark_seen("TEXT_DEBUG_AI_TRAINING");}
   float gap=8;if(!ui_settings_seen("TEXT_DEBUG_AI_TRAINING")){ImVec2 end;igGetItemRectMax(&end);gap+=ui_settings_new_bubble_for(end.x+6,end.y-igGetFrameHeight(),igGetFrameHeight(), "TEXT_DEBUG_AI_TRAINING")+6;}
   igSameLine(0,gap);igPushTextWrapPos(0);igTextUnformatted(LocalizeText("TEXT_DEBUG_AI_TRAINING"),NULL);igPopTextWrapPos();
   igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_DEBUG_AI_HINT"));igPopTextWrapPos();
   ai_training_panel(env);debug_card_end();ai_dev_panel(env);
  }else{
   igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_DEBUG_STATS_HINT"));igPopTextWrapPos();
   if(!signed_in){debug_card_begin("##debug_sign_in",0);igPushTextWrapPos(0);igTextColored((ImVec4){1,.65f,.25f,1},"%s",LocalizeText("TEXT_DEBUG_SIGN_IN"));igPopTextWrapPos();debug_card_end();}
   else{
    debug_card_begin("##debug_filters",0);
    igTextDisabled("%s",LocalizeText("TEXT_DEBUG_METRIC"));igGetContentRegionAvail(&room);igSetNextItemWidth(fminf(320,room.x));
    if(igBeginCombo("##debug_stat",LocalizeText(stat_names[graph_stat]),0)){for(int i=0;i<STATS;i++)if(igSelectable_Bool(LocalizeText(stat_names[i]),i==graph_stat,0,(ImVec2){0,0}))graph_stat=i;igEndCombo();}
    if(graph_stat<ACCOUNT_STATS)igTextDisabled(LocalizeText("TEXT_DEBUG_NOW"),own[graph_stat]);
    igSpacing();igTextDisabled("%s",LocalizeText("TEXT_DEBUG_TIME_RANGE"));
    float left=igGetCursorPosX();igGetContentRegionAvail(&room);float limit=left+room.x,last=left;
    for(int i=0;i<SPANS;i++){
     ImVec2 label;igCalcTextSize(&label,LocalizeText(spans[i].name),NULL,false,-1);float width=label.x+igGetStyle()->FramePadding.x*2;
     if(i&&last+igGetStyle()->ItemSpacing.x+width<limit)igSameLine(0,-1);
     if(debug_choice(spans[i].name,graph_span==i))graph_span=i;
     ImVec2 end;igGetItemRectMax(&end);ImVec2 pos;igGetWindowPos(&pos);last=end.x-pos.x;
    }
    igSpacing();igTextDisabled("%s",LocalizeText("TEXT_DEBUG_CHART"));
    if(debug_choice("TEXT_DEBUG_VIEW_LINE",!pillar_view))pillar_view=false;igSameLine(0,-1);if(debug_choice("TEXT_DEBUG_VIEW_PILLARS",pillar_view))pillar_view=true;
    if(pillar_view){
     igGetContentRegionAvail(&room);int steps=pillar_steps(room.x);float side=igGetFrameHeight();
     igBeginDisabled(pillar_zoom>=steps);if(igButton("-##pillar_out",(ImVec2){side,side}))pillar_zoom++;igEndDisabled();if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_DEBUG_ZOOM_OUT"));
     igSameLine(0,-1);igBeginDisabled(pillar_zoom<=0);if(igButton("+##pillar_in",(ImVec2){side,side}))pillar_zoom--;igEndDisabled();if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_DEBUG_ZOOM_IN"));
    }
    debug_card_end();
    igGetContentRegionAvail(&room);float height=fmaxf(210,room.y-igGetFrameHeightWithSpacing()*3-24);debug_card_begin("##debug_chart",height);
    igGetContentRegionAvail(&room);if(pillar_view)stats_pillars(room.x,fmaxf(120,room.y-igGetTextLineHeightWithSpacing()*3));else stats_graph(room.x,fmaxf(120,room.y-igGetTextLineHeightWithSpacing()*3));debug_card_end();
    if(igCollapsingHeader_TreeNodeFlags(LocalizeLabel("TEXT_DEBUG_STORAGE"),0)){igPushTextWrapPos(0);igTextDisabled(LocalizeText("TEXT_DEBUG_FILE"),HISTORY_FILE,account);igPopTextWrapPos();}
   }
  }
 }
 igEnd();igPopFont();igPopStyleVar(3);ui_social_theme_end(theme);
}

void ui_debug_menu(tenv* env) {
  tuser_data* usr = env->usr;
  ImGuiStyle* style = igGetStyle();
  ImVec2 before, size;
  igGetCursorPos(&before);
  // Print without a background, at the height of the Small font. It brightens under the mouse.
  static bool hovered;
  igPushFont(usr->imgui_data.regular_font[FONT_SIZE_SMALL], usr->imgui_data.regular_font[FONT_SIZE_SMALL]->LegacySize);
  igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding, (ImVec2){2, 1});
  const char* label = LocalizeLabel("TEXT_DEBUG_MENU_BUTTON");
  igCalcTextSize(&size, label, NULL, true, -1);
  size.x += 4;
  size.y += 2;
  igSetCursorPos((ImVec2){env->ctx->size[0] - size.x - style->WindowPadding.x, env->ctx->size[1] - size.y - style->WindowPadding.y});
  igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){0, 0, 0, 0});
  igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){0, 0, 0, 0});
  igPushStyleColor_Vec4(ImGuiCol_ButtonActive, (ImVec4){0, 0, 0, 0});
  igPushStyleColor_Vec4(ImGuiCol_Text, hovered ? (ImVec4){1, .82f, .55f, 1} : (ImVec4){1, .62f, .25f, .8f});
  if (igButton(label, (ImVec2){0, 0})) menu_open = !menu_open;
  igPopStyleColor(4);
  igPopStyleVar(1);
  igPopFont();
  if((ui_social_can_change_endpoint()&&!ui_settings_seen("TEXT_SOCIAL_ENDPOINT"))||!ui_settings_seen("TEXT_DEBUG_MOBILE_HEADER")||!ui_settings_seen("TEXT_DEBUG_EXPERIMENTAL_CONNECT")||!ui_settings_seen("TEXT_DEBUG_PEPE_ART")||(ui_social_is_developer()&&workbench_has_new())||!ui_settings_seen("TEXT_DEBUG_AI_TRAINING")||ai_training_has_new(env)||ai_dev_has_new()){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ImVec2 badge;igPushFont(igGetFont(),igGetFontSize()*.72f);igCalcTextSize(&badge,LocalizeText("TEXT_NEW_BADGE"),NULL,false,-1);igPopFont();ui_settings_new_bubble(lo.x-badge.x-26,lo.y,hi.y-lo.y);if(ui_settings_new_bubble_clicked())debug_menu_clear_new();}
  hovered = igIsItemHovered(0);
  if (hovered) {
    igSetMouseCursor(ImGuiMouseCursor_Hand);
    igSetTooltip("%s", LocalizeText("TEXT_DEBUG_MENU_TOOLTIP"));
  }
  igSetCursorPos(before);
  debug_window(env);
}
