// A game server's page (backend server_stats.go), opened from its address on the Community Leaderboards' server
// list: Players (the last 24 hours), Active Time (the busiest hours and the points made by hour), Clan Presence,
// Rivalless Window (and who keeps playing in it) and MVPs (who plays there the most, their games, the hours they play
// at). It covers the work area but for 10 pixels on each side. Hours are shown in the player's own time; the
// backend's are UTC. Included by clip_repository.c, inside its _WIN32 part, for its requests and JSON readers.

void ui_glow_text(const char* text, const float color[3], bool effects);
#include "../social/score_flags.h"

#define SERVER_DAY_POINTS 160
#define SERVER_CLANS 10
#define SERVER_MVPS 10
#define SERVER_MVP_GAMES 50
typedef struct server_stats_mvp {
  char key[64], name[40], handle[40], reserved_name[40];
  unsigned account,reserved;char best_tags[40];
  int best, game_count, games;
  long long total, seconds, hours[24];
  // The best game's flags and each game's (bestFlags, flags): the warning and the chips that open them.
  bool best_flagged;score_flags best_flags;
  struct { int score; long long at, seconds;char tags[40];bool flagged;score_flags flags; } list[SERVER_MVP_GAMES];
} server_stats_mvp;
typedef struct server_stats_regular { char name[40], handle[40], reserved_name[40]; unsigned account,reserved; long long seconds; int days, games; } server_stats_regular;
static struct {
  bool open, answered, failed, raise;
  char server[64], country[4];
  int region, period, tab;  // period: 0 today, 1 this week, 2 a day of the calendar (day)
  long long day;
  social_https_job* job;
  struct { long long at; float players; int max; } points[SERVER_DAY_POINTS];
  int point_count;
  float hours[24], rivalless[24];
  long long scored[24];
  int busy_from, busy_to, rival_from, rival_to;
  float rival_share;
  struct { char key[12], tag[15], name[64]; unsigned team; int games; long long points, hours[24]; } clans[SERVER_CLANS];
  int clan_count;
  server_stats_mvp mvps[SERVER_MVPS];
  int mvp_count;
  server_stats_regular regulars[SERVER_MVPS];
  int regular_count;
  int open_mvp, hours_mvp;  // the MVP whose games, or whose hours, are shown (-1 none)
} srv = {.open_mvp = -1, .hours_mvp = -1};

static void server_stats_request(void) {
  forget(&srv.job);
  char path[256], encoded[160] = "";
  mg_url_encode(srv.server, strlen(srv.server), encoded, sizeof(encoded));
  if (srv.period == 2) {
    time_t at = (time_t)srv.day;
    struct tm* t = gmtime(&at);
    snprintf(path, sizeof(path), "/v1/server-stats?server=%s&period=day&date=%04d-%02d-%02d", encoded, t ? t->tm_year + 1900 : 1970, t ? t->tm_mon + 1 : 1, t ? t->tm_mday : 1);
  } else snprintf(path, sizeof(path), "/v1/server-stats?server=%s&period=%s", encoded, srv.period == 1 ? "week" : "day");
  srv.job = request(path, NULL);
  srv.answered = srv.failed = false;
}
void ui_server_stats_open(const char* server) {
  if (strcmp(srv.server, server)) { srv.tab = 0; srv.period = 0; srv.open_mvp = srv.hours_mvp = -1; }
  snprintf(srv.server, sizeof(srv.server), "%s", server);
  srv.open = srv.raise = true;
  server_stats_request();
}
static void server_stats_parse(struct mg_str j) {
  char path[96];
  json_text(j, "$.country", srv.country, sizeof(srv.country));
  srv.region = (int)json_number(j, "$.region");
  srv.point_count = 0;
  for (int i = 0; i < SERVER_DAY_POINTS; i++) {
    snprintf(path, sizeof(path), "$.day[%d].at", i);
    double at = 0;
    if (!mg_json_get_num(j, path, &at)) break;
    srv.points[i].at = (long long)at;
    snprintf(path, sizeof(path), "$.day[%d].players", i); srv.points[i].players = (float)json_number(j, path);
    snprintf(path, sizeof(path), "$.day[%d].max", i); srv.points[i].max = (int)json_number(j, path);
    srv.point_count++;
  }
  for (int h = 0; h < 24; h++) {
    snprintf(path, sizeof(path), "$.hours[%d]", h); srv.hours[h] = (float)json_number(j, path);
    snprintf(path, sizeof(path), "$.rivalless[%d]", h); srv.rivalless[h] = (float)json_number(j, path);
    snprintf(path, sizeof(path), "$.points[%d]", h); srv.scored[h] = (long long)json_number(j, path);
  }
  srv.busy_from = (int)json_number(j, "$.busyFrom"), srv.busy_to = (int)json_number(j, "$.busyTo");
  srv.rival_from = (int)json_number(j, "$.rivallessFrom"), srv.rival_to = (int)json_number(j, "$.rivallessTo");
  srv.rival_share = (float)json_number(j, "$.rivallessShare");
  srv.clan_count = 0;
  for (int i = 0; i < SERVER_CLANS; i++) {
    snprintf(path, sizeof(path), "$.clans[%d].tag", i);
    json_text(j, path, srv.clans[i].tag, sizeof(srv.clans[i].tag));
    if (!srv.clans[i].tag[0]) break;
    snprintf(path, sizeof(path), "$.clans[%d].key", i); json_text(j, path, srv.clans[i].key, sizeof(srv.clans[i].key));
    snprintf(path, sizeof(path), "$.clans[%d].name", i); json_text(j, path, srv.clans[i].name, sizeof(srv.clans[i].name));
    snprintf(path, sizeof(path), "$.clans[%d].team", i); srv.clans[i].team = (unsigned)json_number(j, path);
    snprintf(path, sizeof(path), "$.clans[%d].games", i); srv.clans[i].games = (int)json_number(j, path);
    snprintf(path, sizeof(path), "$.clans[%d].points", i); srv.clans[i].points = (long long)json_number(j, path);
    for (int h = 0; h < 24; h++) { snprintf(path, sizeof(path), "$.clans[%d].hours[%d]", i, h); srv.clans[i].hours[h] = (long long)json_number(j, path); }
    srv.clan_count++;
  }
  srv.mvp_count = 0;
  for (int i = 0; i < SERVER_MVPS; i++) {
    server_stats_mvp* p = &srv.mvps[i];
    memset(p, 0, sizeof(*p));
    snprintf(path, sizeof(path), "$.mvps[%d].key", i);
    json_text(j, path, p->key, sizeof(p->key));
    if (!p->key[0]) break;
    snprintf(path, sizeof(path), "$.mvps[%d].name", i); json_text(j, path, p->name, sizeof(p->name));
    snprintf(path, sizeof(path), "$.mvps[%d].handle", i); json_text(j, path, p->handle, sizeof(p->handle));
    snprintf(path, sizeof(path), "$.mvps[%d].reservedName", i); json_text(j, path, p->reserved_name, sizeof(p->reserved_name));
    snprintf(path, sizeof(path), "$.mvps[%d].account", i); p->account = (unsigned)json_number(j, path);
    snprintf(path,sizeof(path),"$.mvps[%d].reserved",i);p->reserved=(unsigned)json_number(j,path);
    snprintf(path,sizeof(path),"$.mvps[%d].bestTags",i);json_text(j,path,p->best_tags,sizeof(p->best_tags));
    snprintf(path,sizeof(path),"$.mvps[%d].bestFlags",i);p->best_flagged=score_flags_parse(j,path,&p->best_flags);
    snprintf(path, sizeof(path), "$.mvps[%d].best", i); p->best = (int)json_number(j, path);
    snprintf(path, sizeof(path), "$.mvps[%d].total", i); p->total = (long long)json_number(j, path);
    snprintf(path, sizeof(path), "$.mvps[%d].seconds", i); p->seconds = (long long)json_number(j, path);
    snprintf(path, sizeof(path), "$.mvps[%d].gameCount", i); p->game_count = (int)json_number(j, path);
    for (int h = 0; h < 24; h++) { snprintf(path, sizeof(path), "$.mvps[%d].hours[%d]", i, h); p->hours[h] = (long long)json_number(j, path); }
    for (int k = 0; k < SERVER_MVP_GAMES; k++) {
      snprintf(path, sizeof(path), "$.mvps[%d].games[%d].score", i, k);
      double score = 0;
      if (!mg_json_get_num(j, path, &score)) break;
      p->list[k].score = (int)score;
      snprintf(path,sizeof(path),"$.mvps[%d].games[%d].tags",i,k);json_text(j,path,p->list[k].tags,sizeof(p->list[k].tags));
      snprintf(path,sizeof(path),"$.mvps[%d].games[%d].flags",i,k);p->list[k].flagged=score_flags_parse(j,path,&p->list[k].flags);
      snprintf(path, sizeof(path), "$.mvps[%d].games[%d].at", i, k); p->list[k].at = (long long)json_number(j, path);
      snprintf(path, sizeof(path), "$.mvps[%d].games[%d].seconds", i, k); p->list[k].seconds = (long long)json_number(j, path);
      p->games++;
    }
    srv.mvp_count++;
  }
  srv.regular_count = 0;
  for (int i = 0; i < SERVER_MVPS; i++) {
    server_stats_regular* p = &srv.regulars[i];
    memset(p, 0, sizeof(*p));
    snprintf(path, sizeof(path), "$.rivallessPlayers[%d].name", i);
    json_text(j, path, p->name, sizeof(p->name));
    if (!p->name[0]) break;
    snprintf(path, sizeof(path), "$.rivallessPlayers[%d].handle", i); json_text(j, path, p->handle, sizeof(p->handle));
    snprintf(path, sizeof(path), "$.rivallessPlayers[%d].reservedName", i); json_text(j, path, p->reserved_name, sizeof(p->reserved_name));
    snprintf(path, sizeof(path), "$.rivallessPlayers[%d].account", i); p->account = (unsigned)json_number(j, path);
    snprintf(path,sizeof(path),"$.rivallessPlayers[%d].reserved",i);p->reserved=(unsigned)json_number(j,path);
    snprintf(path, sizeof(path), "$.rivallessPlayers[%d].seconds", i); p->seconds = (long long)json_number(j, path);
    snprintf(path, sizeof(path), "$.rivallessPlayers[%d].days", i); p->days = (int)json_number(j, path);
    snprintf(path, sizeof(path), "$.rivallessPlayers[%d].games", i); p->games = (int)json_number(j, path);
    srv.regular_count++;
  }
}

// ---- Drawing ----
static ImFont* server_bold;
static tenv* server_env;
static float server_scale = 1;
// The player's own hour of a UTC hour.
static int local_hour(int utc) {
  time_t now = time(NULL);
  struct tm g = *gmtime(&now), l = *localtime(&now);
  int offset = (l.tm_hour - g.tm_hour + 24) % 24;
  if (offset > 14) offset -= 24;
  return ((utc + offset) % 24 + 24) % 24;
}
static void hours_text(long long seconds, char* out, size_t size) { snprintf(out, size, "%lldh %02lldm", seconds / 3600, seconds % 3600 / 60); }
// What a bar's tooltip says of its value: a dotted number, minutes, or a percentage.
enum { BAR_NUMBER, BAR_MINUTES, BAR_PERCENT };
static void bar_value(double v, int kind, char* out, size_t size) {
  if (kind == BAR_MINUTES) { long long m = (long long)(v / 60 + .5); if (m >= 60) snprintf(out, size, "%lldh %02lldm", m / 60, m % 60); else snprintf(out, size, "%lld min", m); }
  else if (kind == BAR_PERCENT) snprintf(out, size, "%.0f%%", v);
  else dotted((long long)(v + .5), out, size);
}
// The page's look, as the other modern windows': its sections in cards with a heading in Social's teal, its graphs
// over the theme's input colour with faint guide lines.
static const ImVec4 server_teal = {.42f, .84f, .8f, 1};
static void server_card_begin(const char* id) {
  igPushStyleColor_Vec4(ImGuiCol_ChildBg, igGetStyle()->Colors[ImGuiCol_ChildBg]);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding, ui_social_window_padding((ImVec2){16, 14}));
  ui_social_begin_child(id, (ImVec2){0, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize | ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);
}
static void server_card_end(void) { igEndChild(); igPopStyleVar(1); igPopStyleColor(1); igSpacing(); }
// A graph's frame: the theme's input colour, rounded, with three guide lines across.
static void graph_frame(ImDrawList* draw, ImVec2 low, ImVec2 high) {
  ImDrawList_AddRectFilled(draw, low, high, igGetColorU32_Col(ImGuiCol_FrameBg, 1), 8, 0);
  for (int g = 1; g < 4; g++) { float y = low.y + (high.y - low.y) * g / 4; ImDrawList_AddLine(draw, (ImVec2){low.x + 6, y}, (ImVec2){high.x - 6, y}, igGetColorU32_Col(ImGuiCol_Border, .5f), 1); }
}
// 24 bars, one an hour of the player's day (midnight first), height tall at the cursor; the hovered one lit and told
// in a tooltip.
static void hour_bars_w(const double* utc, float height, ImU32 color, int kind, float width) {
  double values[24] = {0}, top = 1e-9;
  for (int h = 0; h < 24; h++) values[local_hour(h)] = utc[h];
  for (int h = 0; h < 24; h++) top = fmax(top, values[h]);
  ImVec2 at, room;
  igGetCursorScreenPos(&at);
  igGetContentRegionAvail(&room);
  if (width > 0) room.x = width;
  float label = igGetTextLineHeight(), step = (room.x - 8) / 24;
  igDummy((ImVec2){room.x, height + label + 4});
  ImDrawList* draw = igGetWindowDrawList();
  graph_frame(draw, at, (ImVec2){at.x + room.x, at.y + height});
  ImVec2 mouse = igGetIO_Nil()->MousePos;
  bool inside = igIsWindowHovered(ImGuiHoveredFlags_ChildWindows);
  for (int h = 0; h < 24; h++) {
    float bar = (float)(values[h] / top) * (height - 10), x = at.x + 4 + h * step;
    bool hot = inside && mouse.x >= x && mouse.x < x + step && mouse.y >= at.y && mouse.y < at.y + height + label;
    if (hot) ImDrawList_AddRectFilled(draw, (ImVec2){x, at.y + 3}, (ImVec2){x + step, at.y + height - 3}, igGetColorU32_Col(ImGuiCol_ButtonHovered, .22f), 4, 0);
    ImVec2 low = {x + 2, at.y + height - 4 - fmaxf(1, bar)}, high = {x + step - 2, at.y + height - 4};
    ImDrawList_AddRectFilled(draw, low, high, hot ? 0xffffffff : color, fminf(3, step * .3f), ImDrawFlags_RoundCornersTop);
    if (h % 3 == 0) { char t[8]; snprintf(t, sizeof(t), "%02d", h); ImDrawList_AddText_Vec2(draw, (ImVec2){x + 2, at.y + height + 2}, igGetColorU32_Col(ImGuiCol_TextDisabled, 1), t, NULL); }
    if (hot) { char value[48]; bar_value(values[h], kind, value, sizeof(value)); igSetTooltip("%02d:00 - %02d:00\n%s", h, (h + 1) % 24, value); }
  }
}
static void hour_bars(const double* utc, float height, ImU32 color, int kind) { hour_bars_w(utc, height, color, kind, 0); }
// A card's heading, in teal (color is the section's own, kept for the callers).
static void server_heading(const char* text, ImVec4 color) {
  (void)color; igTextColored(server_teal, "%s", text);
}
static void busy_line(int from, int to, const char* text) {
  if (from < 0) return;
  char line[160];
  snprintf(line, sizeof(line), LocalizeText(text), local_hour(from), local_hour(to));
  igTextColored(igGetStyle()->Colors[ImGuiCol_Text], "%s", line);
}
// A button, icon first; the chosen one (lit) in the theme's highlight.
static bool pill(const char* icon, const char* label, const char* id, ImVec4 tint, bool lit, float width) {
  (void)tint;char text[160];
  snprintf(text,sizeof(text),"%s%s%s###%s",icon&&icon[0]?icon:"",icon&&icon[0]?"  ":"",label,id);
  if(lit)igPushStyleColor_Vec4(ImGuiCol_Button,igGetStyle()->Colors[ImGuiCol_ButtonHovered]);
  bool pressed=igButton(text,(ImVec2){width,0});
  if(lit)igPopStyleColor(1);
  return pressed;
}
static float pill_width(const char* icon, const char* label) {
  char text[160]; snprintf(text, sizeof(text), "%s%s%s", icon&&icon[0] ? icon : "", icon&&icon[0] ? "  " : "", label);
  ImVec2 s; igCalcTextSize(&s, text, NULL, false, -1); return s.x + igGetStyle()->FramePadding.x*2;
}
// Today, This Week, and a day of the last two months (back and forth a day at a time), centred.
static void period_row(void) {
  const char* labels[2] = {LocalizeText("TEXT_TOP_SCORES_DAY"), LocalizeText("TEXT_TOP_SCORES_WEEK")};
  long long today = (long long)time(NULL) / 86400 * 86400, day = srv.period == 2 ? srv.day : today;
  char date[24] = ""; {time_t at = (time_t)day; struct tm* t = gmtime(&at); if (t) strftime(date, sizeof(date), "%Y-%m-%d", t);}
  float arrow = igGetFrameHeight(), gap = igGetStyle()->ItemSpacing.x;
  ImVec2 ds; igCalcTextSize(&ds, date, NULL, false, -1);
  float total = pill_width("", labels[0]) + pill_width("", labels[1]) + arrow * 2 + ds.x + 16 + gap * 5;
  ImVec2 room; igGetContentRegionAvail(&room); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - total) * .5f));
  ImVec4 blue = {.35f, .65f, 1, 1};
  if (pill("", labels[0], "server_today", blue, srv.period == 0, 0) && srv.period) { srv.period = 0; server_stats_request(); }
  igSameLine(0, -1);
  if (pill("", labels[1], "server_week", blue, srv.period == 1, 0) && srv.period != 1) { srv.period = 1; server_stats_request(); }
  igSameLine(0, gap * 2);
  igBeginDisabled(day <= today - 62 * 86400);
  if (igArrowButton("##server_day_back", ImGuiDir_Left)) { srv.day = day - 86400; srv.period = 2; server_stats_request(); }
  igEndDisabled();
  igSameLine(0, 8); igAlignTextToFramePadding();
  igTextColored(srv.period == 2 ? igGetStyle()->Colors[ImGuiCol_Text] : igGetStyle()->Colors[ImGuiCol_TextDisabled], "%s", date);
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_SERVER_DAY_HINT"));
  igSameLine(0, 8);
  igBeginDisabled(srv.period != 2);
  if (igArrowButton("##server_day_on", ImGuiDir_Right)) { srv.day = day + 86400; if (srv.day >= today) srv.period = 0; server_stats_request(); }
  igEndDisabled();
  igSpacing();
}
// A clan's card: from here to height below, the full width, as the other cards (the window's panel colour, rounded,
// bordered), with a strip of the clan colour on its left. Returns where it starts.
static ImVec2 card_frame(float height, ImU32 strip, bool hot) {
  ImVec2 at, room; igGetCursorScreenPos(&at); igGetContentRegionAvail(&room);
  ImDrawList* draw = igGetWindowDrawList();
  ImVec2 end = {at.x + room.x, at.y + height};
  ImDrawList_AddRectFilled(draw, at, end, igGetColorU32_Col(hot ? ImGuiCol_FrameBg : ImGuiCol_ChildBg, 1), 9, 0);
  // The strip: a rounded bar inside the card's left edge (rounded with the card's corners, so thin, it curled).
  if (strip) ImDrawList_AddRectFilled(draw, (ImVec2){at.x + 6, at.y + 10}, (ImVec2){at.x + 10, end.y - 10}, strip, 2, 0);
  ImDrawList_AddRect(draw, at, end, igGetColorU32_Col(ImGuiCol_Border, 1), 9, 0, 1);
  return at;
}
static const ImVec4 medal_colors[3] = {{.95f, .75f, .23f, 1}, {.82f, .85f, .9f, 1}, {.75f, .45f, .27f, 1}};
// The boards of this page, as the other leaderboards' (Top Scores): a place column with the medals, a strip and shine
// for the first three, the player's name over who it is, the numbers centred top to bottom, the first three's in their
// medal's colour.
static float board_row_height(void) { return igGetTextLineHeight() * 2 + 4; }
static bool board_table(const char* id, int columns, const char* const* heads, const float* weights) {
  if (!igBeginTable(id, columns, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp, (ImVec2){0, 0}, 0)) return false;
  igTableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, igGetFontSize() * 2.2f + 16, 0);
  for (int k = 1; k < columns; k++) igTableSetupColumn(heads[k], weights[k] < 0 ? ImGuiTableColumnFlags_WidthFixed : 0, weights[k] < 0 ? -weights[k] : weights[k], 0);
  igTableHeadersRow();
  return true;
}
static void board_value(int column, int place, float row_height, const char* text) {
  igTableSetColumnIndex(column); igSetCursorPosY(igGetCursorPosY() + (row_height - igGetTextLineHeight()) * .5f);
  if (place < 3) igTextColored(medal_colors[place], "%s", text); else igTextUnformatted(text, NULL);
}
static void draw_mvps(tenv* env) {
 period_row();if(!srv.mvp_count){igDummy((ImVec2){0,20});centred_text(LocalizeText("TEXT_SERVER_NO_MVPS"),igGetStyle()->Colors[ImGuiCol_TextDisabled]);return;}
 const char* heads[]={"#",LocalizeText("TEXT_PLAYER_RANKING_PLAYER"),LocalizeText("TEXT_SERVER_TOP_SCORE"),LocalizeText("TEXT_SERVER_TOTAL_SCORE"),LocalizeText("TEXT_SERVER_TOTAL_TIME"),""};
 const float weights[]={0,3,1.3f,1.3f,1.3f,-(igGetFrameHeight()+8)};
 if(board_table("##server_mvps",6,heads,weights)){
 float height=board_row_height();
 for(int i=0;i<srv.mvp_count;i++){
  server_stats_mvp* p=&srv.mvps[i];igPushID_Int(i);igTableNextRow(0,height);ui_social_ranking_place(env,i+1,6,height);igTableSetColumnIndex(1);
  // The warning after the name opens the best game's flags, as on Top Scores.
  ui_social_board_player_cell(env,p->account,p->reserved,p->reserved_name[0]?p->reserved_name:p->name,p->handle,height,p->best_flagged?&p->best_flags:NULL);
  char value[64];dotted(p->best,value,sizeof(value));board_value(2,i,height,value);
  dotted(p->total,value,sizeof(value));board_value(3,i,height,value);
  // Total Time opens when they play here; the arrow their games.
  igTableSetColumnIndex(4);igSetCursorPosY(igGetCursorPosY()+(height-igGetTextLineHeight())*.5f);hours_text(p->seconds,value,sizeof(value));
  igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.55f,.82f,1,1});if(igSelectable_Bool(value,srv.hours_mvp==i,0,(ImVec2){0,0}))srv.hours_mvp=srv.hours_mvp==i?-1:i;igPopStyleColor(1);
  if(igIsItemHovered(0)){igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s",LocalizeText("TEXT_SERVER_HOURS_HINT"));}
  igTableSetColumnIndex(5);igSetCursorPosY(igGetCursorPosY()+(height-igGetFrameHeight())*.5f);if(igArrowButton("##mvp_games",srv.open_mvp==i?ImGuiDir_Down:ImGuiDir_Right))srv.open_mvp=srv.open_mvp==i?-1:i;
  if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_SERVER_SHOW_GAMES"));
  if(srv.hours_mvp==i){igTableNextRow(0,0);igTableSetColumnIndex(1);double values[24];for(int h=0;h<24;h++)values[h]=p->hours[h];hour_bars(values,56,0xffbbcb51,BAR_MINUTES);}
  // Their games: the score with its tags as chips that open the flags (as Top Scores' game lists), the length, when.
  if(srv.open_mvp==i)for(int k=0;k<p->games;k++){
   igPushID_Int(k);igTableNextRow(0,igGetFrameHeight());igTableSetColumnIndex(1);igAlignTextToFramePadding();dotted(p->list[k].score,value,sizeof(value));igTextUnformatted(value,NULL);
   if(p->list[k].flagged){igSameLine(0,8);igSetCursorPosY(igGetCursorPosY()+(igGetFrameHeight()-igGetTextLineHeight()-2)*.5f);ui_social_flag_chips(&p->list[k].flags);}
   else if(p->list[k].tags[0]){igSameLine(0,8);igTextColored((ImVec4){1,.65f,.3f,1},"[%s]",p->list[k].tags);}
   igTableSetColumnIndex(2);igAlignTextToFramePadding();clip_time(p->list[k].seconds,value,sizeof(value));igTextUnformatted(value,NULL);
   igTableSetColumnIndex(3);igAlignTextToFramePadding();ago(p->list[k].at,value,sizeof(value));igTextDisabled("%s",value);igPopID();
  }
  igPopID();
 }igEndTable();}
}
static void draw_clans(void) {
  period_row();
  if (!srv.clan_count) { igDummy((ImVec2){0, 20}); centred_text(LocalizeText("TEXT_SERVER_NO_CLANS"), igGetStyle()->Colors[ImGuiCol_TextDisabled]); return; }
  float line = igGetTextLineHeight(), height = line * 2 + 70;
  for (int i = 0; i < srv.clan_count; i++) {
    igPushID_Int(i);
    ImVec2 start, room; igGetCursorScreenPos(&start); igGetContentRegionAvail(&room);
    // The whole card opens the clan's dashboard (a claimable clan has none: its name only).
    bool open = igInvisibleButton("##clan_card", (ImVec2){room.x, height}, 0), hot = igIsItemHovered(0);
    igSetCursorScreenPos(start);
    ImVec2 at = card_frame(height, 0xffffa3c9, hot && srv.clans[i].team);
    if (hot && srv.clans[i].team) { igSetMouseCursor(ImGuiMouseCursor_Hand); igSetTooltip("%s", LocalizeText("TEXT_SERVER_OPEN_CLAN")); }
    else if (hot) igSetTooltip("%s", LocalizeText("TEXT_SERVER_CLAIMABLE_CLAN"));
    if (open && srv.clans[i].team) ui_social_open_clan(srv.clans[i].team);
    ImDrawList* draw = igGetWindowDrawList();
    char title[96], line_text[160], points[32];
    snprintf(title, sizeof(title), "[%s] %s", srv.clans[i].tag, srv.clans[i].name);
    if (server_bold) ImDrawList_AddText_FontPtr(draw, server_bold, server_bold->LegacySize * server_scale * 1.1f, (ImVec2){at.x + 18, at.y + 12}, hot ? 0xffffffff : 0xffffa3c9, title, NULL, 0, NULL);
    else ImDrawList_AddText_Vec2(draw, (ImVec2){at.x + 18, at.y + 12}, 0xffffa3c9, title, NULL);
    dotted(srv.clans[i].points, points, sizeof(points));
    snprintf(line_text, sizeof(line_text), LocalizeText("TEXT_SERVER_CLAN_LINE"), srv.clans[i].games, points);
    ImDrawList_AddText_Vec2(draw, (ImVec2){at.x + 18, at.y + 14 + line * 1.3f}, igGetColorU32_Col(ImGuiCol_TextDisabled, 1), line_text, NULL);
    // When it plays here, across the card's right part (drawn over the card's button: no window of its own).
    igSetCursorScreenPos((ImVec2){at.x + room.x * .42f, at.y + 10});
    {double v[24]; for (int h = 0; h < 24; h++) v[h] = (double)srv.clans[i].hours[h];
     hour_bars_w(v, height - 20 - line - 8, 0xffffa3c9, BAR_MINUTES, room.x * .56f - 10);}
    igSetCursorScreenPos((ImVec2){at.x, at.y + height + 8});
    igDummy((ImVec2){0, 0});
    igPopID();
  }
}
static void draw_rivalless(tenv* env) {
  char line[128];
  server_card_begin("##server_rivalless_card");
  snprintf(line, sizeof(line), LocalizeText("TEXT_SERVER_RIVALLESS_SHARE_PC"), srv.rival_share * 100);
  server_heading(line, (ImVec4){1, .65f, .3f, 1});
  busy_line(srv.rival_from, srv.rival_to, "TEXT_SERVER_RIVALLESS_WINDOW_PC");
  igSpacing();
  double v[24]; for (int h = 0; h < 24; h++) v[h] = srv.rivalless[h] * 100;
  hour_bars(v, 130, 0xff439fff, BAR_PERCENT);
  igPushTextWrapPos(0); igTextDisabled("%s", LocalizeText("TEXT_SERVER_RIVALLESS_HINT")); igPopTextWrapPos();
  server_card_end();
  if (srv.rival_from < 0) return;
  igSpacing();
  server_heading(LocalizeText("TEXT_SERVER_REGULARS"), (ImVec4){1, .72f, .4f, 1});
  if (!srv.regular_count) { centred_text(LocalizeText("TEXT_SERVER_NO_REGULARS"), igGetStyle()->Colors[ImGuiCol_TextDisabled]); return; }
  const char* heads[]={"#",LocalizeText("TEXT_PLAYER_RANKING_PLAYER"),"Days",LocalizeText("TEXT_SERVER_TOTAL_TIME"),"Games"};
  const float weights[]={0,3,1,1.3f,1};
  if(board_table("##server_regulars",5,heads,weights)){
   float height=board_row_height();
   for(int i=0;i<srv.regular_count;i++){server_stats_regular* p=&srv.regulars[i];igPushID_Int(i);igTableNextRow(0,height);ui_social_ranking_place(env,i+1,5,height);igTableSetColumnIndex(1);
    ui_social_board_player_cell(env,p->account,p->reserved,p->reserved_name[0]?p->reserved_name:p->name,p->handle,height,NULL);
    char value[64];snprintf(value,sizeof(value),"%d",p->days);board_value(2,i,height,value);hours_text(p->seconds,value,sizeof(value));board_value(3,i,height,value);snprintf(value,sizeof(value),"%d",p->games);board_value(4,i,height,value);igPopID();}
   igEndTable();
  }
}
static void draw_players(void) {
  ImVec2 room; igGetContentRegionAvail(&room);
  float h = fmaxf(160, fminf(320, room.y - 150));
  server_card_begin("##server_players_card");
  if (!srv.point_count) { busy_line(srv.busy_from, srv.busy_to, "TEXT_SERVER_BUSIEST_PC"); igSpacing(); centred_text(LocalizeText("TEXT_SERVER_NO_READINGS"), igGetStyle()->Colors[ImGuiCol_TextDisabled]); igSpacing(); server_card_end(); return; }
  // Now and the day's peak, and the busiest hours, above the graph.
  {int peak = 0; for (int i = 1; i < srv.point_count; i++) if (srv.points[i].max > srv.points[peak].max) peak = i;
   char now_text[24], peak_text[24], at_text[8] = "", line[160]; dotted((long long)(srv.points[srv.point_count - 1].players + .5f), now_text, sizeof(now_text)); dotted(srv.points[peak].max, peak_text, sizeof(peak_text));
   time_t when = (time_t)srv.points[peak].at; struct tm* l = localtime(&when); if (l) strftime(at_text, sizeof(at_text), "%H:%M", l);
   snprintf(line, sizeof(line), LocalizeText("TEXT_SERVER_NOW_PEAK"), now_text, peak_text, at_text);
   server_heading(line, (ImVec4){.45f, .85f, .75f, 1});}
  busy_line(srv.busy_from, srv.busy_to, "TEXT_SERVER_BUSIEST_PC");
  igSpacing();
  // The players of the last 24 hours: on average (bright, filled under) and the most at once (faint); the scale
  // on the left; the hovered reading's numbers in a tooltip.
  ImVec2 at; igGetCursorScreenPos(&at); igGetContentRegionAvail(&room);
  float left = igGetFontSize() * 2.6f; at.x += left; room.x -= left;
  float top = 1;
  for (int i = 0; i < srv.point_count; i++) top = fmaxf(top, (float)srv.points[i].max);
  igDummy((ImVec2){room.x + left, h + igGetTextLineHeight() + 6});
  ImDrawList* draw = igGetWindowDrawList();
  graph_frame(draw, at, (ImVec2){at.x + room.x, at.y + h});
  ImU32 muted = igGetColorU32_Col(ImGuiCol_TextDisabled, 1);
  long long first = srv.points[0].at, span = srv.points[srv.point_count - 1].at - first; if (span < 600) span = 600;
  ImVec2 mouse = igGetIO_Nil()->MousePos;
  bool inside = igIsWindowHovered(0);
  int hot = -1;
  for (int i = 0; i < srv.point_count; i++) {
    float x1 = at.x + (float)(srv.points[i].at - first) / span * room.x;
    float y1 = at.y + h - srv.points[i].players / top * (h - 8);
    if (i) {
      float x0 = at.x + (float)(srv.points[i - 1].at - first) / span * room.x, y0 = at.y + h - srv.points[i - 1].players / top * (h - 8);
      ImDrawList_AddQuadFilled(draw, (ImVec2){x0, y0}, (ImVec2){x1, y1}, (ImVec2){x1, at.y + h}, (ImVec2){x0, at.y + h}, 0x30bbcb51);
      ImDrawList_AddLine(draw, (ImVec2){x0, at.y + h - srv.points[i - 1].max / top * (h - 8)}, (ImVec2){x1, at.y + h - srv.points[i].max / top * (h - 8)}, 0x70bbcb51, 1.5f);
      ImDrawList_AddLine(draw, (ImVec2){x0, y0}, (ImVec2){x1, y1}, 0xffbbcb51, 2.5f);
    }
    if (inside && mouse.y >= at.y && mouse.y <= at.y + h && fabsf(mouse.x - x1) <= room.x / srv.point_count * .6f + 1) hot = i;
  }
  for (int i = 0; i < srv.point_count; i += 18) {
    time_t when = (time_t)srv.points[i].at; struct tm* l = localtime(&when); char t2[8] = ""; if (l) strftime(t2, sizeof(t2), "%H:%M", l);
    ImDrawList_AddText_Vec2(draw, (ImVec2){at.x + (float)(srv.points[i].at - first) / span * room.x, at.y + h + 3}, muted, t2, NULL);
  }
  for (int k = 0; k <= 2; k++) {
    char value[16]; dotted((long long)(top * k / 2 + .5f), value, sizeof(value)); ImVec2 vs; igCalcTextSize(&vs, value, NULL, false, -1);
    float y = at.y + h - (top * k / 2) / top * (h - 8);
    ImDrawList_AddText_Vec2(draw, (ImVec2){at.x - vs.x - 6, y - vs.y * .5f}, muted, value, NULL);
  }
  if (hot >= 0) {
    float x = at.x + (float)(srv.points[hot].at - first) / span * room.x;
    ImDrawList_AddLine(draw, (ImVec2){x, at.y}, (ImVec2){x, at.y + h}, 0x60ffffff, 1);
    ImDrawList_AddCircleFilled(draw, (ImVec2){x, at.y + h - srv.points[hot].players / top * (h - 8)}, 4, 0xffffffff, 12);
    time_t when = (time_t)srv.points[hot].at; struct tm* l = localtime(&when); char t2[8] = ""; if (l) strftime(t2, sizeof(t2), "%H:%M", l);
    char avg[24], most[24]; dotted((long long)(srv.points[hot].players + .5f), avg, sizeof(avg)); dotted(srv.points[hot].max, most, sizeof(most));
    igSetTooltip(LocalizeText("TEXT_SERVER_POINT_TOOLTIP"), t2, avg, most);
  }
  // The legend: what each line is.
  {const char* avg = LocalizeText("TEXT_SERVER_LEGEND_AVERAGE"), *most = LocalizeText("TEXT_SERVER_LEGEND_MOST");
   ImVec2 a, b; igCalcTextSize(&a, avg, NULL, false, -1); igCalcTextSize(&b, most, NULL, false, -1);
   float total = 24 + a.x + 30 + 24 + b.x; ImVec2 room2, pos; igGetContentRegionAvail(&room2);
   igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room2.x - total) * .5f)); igGetCursorScreenPos(&pos);
   float mid = pos.y + igGetTextLineHeight() * .5f;
   ImDrawList_AddLine(draw, (ImVec2){pos.x, mid}, (ImVec2){pos.x + 18, mid}, 0xffbbcb51, 2.5f);
   ImDrawList_AddText_Vec2(draw, (ImVec2){pos.x + 24, pos.y}, muted, avg, NULL);
   float x2 = pos.x + 24 + a.x + 30;
   ImDrawList_AddLine(draw, (ImVec2){x2, mid}, (ImVec2){x2 + 18, mid}, 0x90bbcb51, 1.5f);
   ImDrawList_AddText_Vec2(draw, (ImVec2){x2 + 24, pos.y}, muted, most, NULL);
   igDummy((ImVec2){total, igGetTextLineHeight()});}
  centred_text(LocalizeText("TEXT_SERVER_PLAYERS_HINT"), igGetStyle()->Colors[ImGuiCol_TextDisabled]);
  server_card_end();
}
static void draw_active(void) {
  server_card_begin("##server_hours_card");
  server_heading(LocalizeText("TEXT_SERVER_PLAYERS_BY_HOUR"), (ImVec4){.45f, .85f, .75f, 1});
  busy_line(srv.busy_from, srv.busy_to, "TEXT_SERVER_BUSIEST_PC");
  igSpacing();
  {double v[24]; for (int h = 0; h < 24; h++) v[h] = srv.hours[h]; hour_bars(v, 120, 0xffbbcb51, BAR_NUMBER);}
  server_card_end();
  server_card_begin("##server_points_card");
  server_heading(LocalizeText("TEXT_SERVER_POINTS_BY_HOUR"), (ImVec4){.93f, .77f, .36f, 1});
  period_row();
  {double v[24]; for (int h = 0; h < 24; h++) v[h] = (double)srv.scored[h]; hour_bars(v, 120, 0xff5cc4ed, BAR_NUMBER);}
  server_card_end();
}
static void draw_server_stats(tenv* env) {
  if (!srv.open) return;
  int status = 0;
  char* body = NULL;
  size_t length = 0;
  if (finished(&srv.job, &status, &body, &length)) {
    srv.answered = true;
    srv.failed = status != 200 || !body;
    if (!srv.failed) server_stats_parse(mg_str_n(body, length));
    free(body);
  }
  server_env = env;
  server_bold = env->usr->imgui_data.regular_font_bold[env->usr->usrs.ui_font_size];
  server_scale = server_bold && server_bold->LegacySize > 0 ? igGetFontSize() / server_bold->LegacySize : 1;
  // A window of its own, a little larger than the first one was; 10 pixels inside its edges.
  ImGuiViewport* viewport = igGetMainViewport();
  igSetNextWindowPos((ImVec2){viewport->WorkPos.x + viewport->WorkSize.x * .5f, viewport->WorkPos.y + viewport->WorkSize.y * .5f}, ImGuiCond_Appearing, (ImVec2){.5f, .5f});
  igSetNextWindowSize((ImVec2){fminf(920, viewport->WorkSize.x - 20), fminf(720, viewport->WorkSize.y - 20)}, ImGuiCond_Appearing);
  if (srv.raise) { igSetNextWindowFocus(); srv.raise = false; }
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){10, 10}));
  char title[128];
  snprintf(title, sizeof(title), "%s###server_stats", srv.server);
  bool shown = igBegin(title, &srv.open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
  igPopStyleVar(1);
  if (shown) {
    // The Social Theme's background, as the other modern windows.
    ui_social_theme_background();
    if (igIsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !igIsPopupOpen_Str("", ImGuiPopupFlags_AnyPopupId) && igIsKeyPressed_Bool(ImGuiKey_Escape, false)) srv.open = false;
    // Match the compact header and controls used by the other community windows.
    {
      ImVec2 at;igGetCursorScreenPos(&at);float flag=ui_social_draw_flag(igGetWindowDrawList(),(ImVec2){at.x,at.y+3},srv.country,igGetTextLineHeight());
      if(flag>0)igSetCursorPosX(igGetCursorPosX()+flag+8);
      igAlignTextToFramePadding();if(server_bold)igPushFont(server_bold,igGetFontSize());igTextUnformatted(srv.server,NULL);if(server_bold)igPopFont();
      if(srv.region>0){igSameLine(0,12);igTextDisabled("%s",ui_social_region_label(srv.region));}
      igSameLine(0,12);
      if(igButton(LocalizeLabel("TEXT_SERVER_COPY"),(ImVec2){0,0})){igSetClipboardText(srv.server);ui_social_notify(LocalizeText("TEXT_SERVER_COPIED"),false);}
      igSeparator();igSpacing();
    }
    // The tabs, centred, the open one in the theme's highlight.
    static const char* const tab_keys[5] = {"TEXT_SERVER_TAB_PLAYERS", "TEXT_SERVER_TAB_ACTIVE", "TEXT_SERVER_TAB_CLANS", "TEXT_SERVER_TAB_RIVALLESS", "TEXT_SERVER_TAB_MVPS"};
    static const char* const tab_icons[5] = {"", "", "", "\xE2\x9A\xA0", "\xF0\x9F\x91\x91"};
    static const ImVec4 tab_tints[5] = {{.32f, .8f, .73f, 1}, {.35f, .75f, .95f, 1}, {.79f, .64f, 1, 1}, {1, .62f, .26f, 1}, {.95f, .78f, .3f, 1}};
    {float total = igGetStyle()->ItemSpacing.x * 4;
     for (int t = 0; t < 5; t++) total += pill_width(tab_icons[t], LocalizeText(tab_keys[t]));
     ImVec2 room; igGetContentRegionAvail(&room); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - total) * .5f));
     for (int t = 0; t < 5; t++) {
       if (t) igSameLine(0, -1);
       char id[16]; snprintf(id, sizeof(id), "server_tab_%d", t);
       if (pill(tab_icons[t], LocalizeText(tab_keys[t]), id, tab_tints[t], srv.tab == t, 0)) srv.tab = t;
     }}
    igSpacing();
    ui_social_begin_child("##server_body", (ImVec2){0, 0}, 0, 0);
    if (!srv.answered) { igDummy((ImVec2){0, 30}); centred_text(LocalizeText("TEXT_UPDATING_0A4E0B71"), igGetStyle()->Colors[ImGuiCol_TextDisabled]); }
    else if (srv.failed) { igDummy((ImVec2){0, 30}); centred_text(LocalizeText("TEXT_LEADERBOARD_DATA_UNAVAILABLE_E92C8FF4"), (ImVec4){1, .45f, .45f, 1}); }
    else if (srv.tab == 0) draw_players();
    else if (srv.tab == 1) draw_active();
    else if (srv.tab == 2) draw_clans();
    else if (srv.tab == 3) draw_rivalless(env);
    else draw_mvps(env);
    ui_social_board_player_popups(env);
    igEndChild();
  }
  igEnd();
  if (!srv.open) forget(&srv.job);
}
