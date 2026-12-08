/*
 * File:   app/src/ui/clan_leagues_ui.inc
 * Author: Vinc1047
 * Added:  2026-11-20
 * Last Edited by: Vinc1047 [2026-12-06]
 *
 * Notes:
 *  - included by reserved_ui.inc; website twin is clanLeaguesView in website/public/app.js
 *  - 2026-12-06 (K1): Leagues is the default, a Players column (this season), claimable clans open their page
 */
// Clan Leagues (backend clan_leagues.go, network/community_leaderboard.h): a second clan ranking beside Top Clans,
// chosen with the Classic / Leagues switch at the top of Top Clans. 14-day seasons; Bronze, Silver, Gold, Diamond.
// Standings: the season being played, one section a league, with each clan's points, where its points take it and
// the reward it would get. Seasonal Winners: the closed seasons, each league's first three per region. Leagues was
// added later to Top Clans: its own keyed New bubble, CLAN_LEAGUES, which also covers what it shows.
static const char* clan_league_keys[4] = {"CLAN_LEAGUE_BRONZE", "CLAN_LEAGUE_SILVER", "CLAN_LEAGUE_GOLD", "CLAN_LEAGUE_DIAMOND"};
static const ImVec4 clan_league_colors[4] = {{.79f, .54f, .33f, 1}, {.75f, .78f, .82f, 1}, {.95f, .76f, .31f, 1}, {.44f, .83f, 1, 1}};
static float clan_league_text_width(const char* text) { ImVec2 size; igCalcTextSize(&size, text, NULL, true, -1); return size.x; }
static const char* clan_league_name(int league) { return LocalizeText(clan_league_keys[league >= 0 && league < 4 ? league : 0]); }
static ImVec4 clan_league_tag_color(bool has_color, unsigned color) {
  if (!has_color) return (ImVec4){.79f, .64f, 1, 1};
  return (ImVec4){((color >> 16) & 255) / 255.f, ((color >> 8) & 255) / 255.f, (color & 255) / 255.f, 1};
}
static void clan_league_day(long long t, char* out, size_t size) {
  static const char* months[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  time_t at = (time_t)t; struct tm* d = gmtime(&at);
  if (d) snprintf(out, size, "%s %d", months[d->tm_mon], d->tm_mday); else snprintf(out, size, "?");
}
// A small triangle, up (green) or down (red), on the current line, then the league it points to.
static void clan_league_trend(int league, int next, bool preseason) {
  if (preseason) return; /* placement: each clan is shown in the league it starts in */
  if (next == league) { igTextDisabled("="); if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("CLAN_LEAGUES_TREND_SAFE")); return; }
  bool up = next > league; ImVec4 color = up ? (ImVec4){.45f, .85f, .5f, 1} : (ImVec4){1, .45f, .45f, 1};
  ImVec2 at; igGetCursorScreenPos(&at); float h = igGetTextLineHeight(), x = at.x + 5, y = at.y + h * .5f;
  ImU32 c = igColorConvertFloat4ToU32(color);
  if (up) ImDrawList_AddTriangleFilled(igGetWindowDrawList(), (ImVec2){x - 5, y + 3}, (ImVec2){x + 5, y + 3}, (ImVec2){x, y - 4}, c);
  else ImDrawList_AddTriangleFilled(igGetWindowDrawList(), (ImVec2){x - 5, y - 3}, (ImVec2){x + 5, y - 3}, (ImVec2){x, y + 4}, c);
  igDummy((ImVec2){12, h}); igSameLine(0, 4); igTextColored(color, "%s", clan_league_name(next));
  if (igIsItemHovered(0)) { char tip[160]; snprintf(tip, sizeof(tip), LocalizeText(up ? "CLAN_LEAGUES_TREND_UP" : "CLAN_LEAGUES_TREND_DOWN"), clan_league_name(next)); igSetTooltip("%s", tip); }
}
static void clan_league_clan(const social_snapshot* d, unsigned clan_id, const char* tag, const char* name, bool has_color, unsigned color, int level) {
  const social_team* team = clan_id && d->available ? social_get_team(d, clan_id) : NULL;
  if (team) {
    clan_tag_link(team); igSameLine(0, 6);
    char label[96]; snprintf(label, sizeof(label), "%s##league_clan", name); ImVec2 size; igCalcTextSize(&size, label, NULL, true, -1);
    if (igSelectable_Bool(label, false, 0, size)) { team_id = team->id; social_open = true; raise_window(&dashboard_open); }
    if (igIsItemHovered(0)) igSetMouseCursor(ImGuiMouseCursor_Hand);
    igSameLine(0, 4); draw_verified_check();
    if (level > 0) { igSameLine(0, 6); clan_level_pill(level); }
  } else igTextColored(clan_league_tag_color(has_color, color), "[%s] %s", tag, name);
}
static void clan_league_standings(const social_snapshot* d, const clan_leagues* b, ImVec4 muted) {
  char line[256], a[32], z[32], left[48];
  if (b->preseason) { clan_league_day(b->end, a, sizeof(a)); snprintf(line, sizeof(line), LocalizeText("CLAN_LEAGUES_PRESEASON"), a); igPushTextWrapPos(0); centered_heading(line, (ImVec4){.85f, .88f, .92f, 1}); igPopTextWrapPos(); }
  else {
    long long s = b->end - b->now; if (s < 0) s = 0;
    char count[16]; snprintf(count, sizeof(count), "%lld", s >= 86400 ? (s + 86399) / 86400 : (s + 3599) / 3600 > 0 ? (s + 3599) / 3600 : 1);
    snprintf(left, sizeof(left), LocalizeText(s >= 86400 ? "CLAN_LEAGUES_DAYS" : "CLAN_LEAGUES_HOURS"), count);
    char season[48], ends[80]; snprintf(count, sizeof(count), "%d", b->season); snprintf(season, sizeof(season), LocalizeText("CLAN_LEAGUES_SEASON"), count);
    snprintf(ends, sizeof(ends), LocalizeText("CLAN_LEAGUES_ENDS_IN"), left);
    clan_league_day(b->start, a, sizeof(a)); clan_league_day(b->end - 1, z, sizeof(z));
    snprintf(line, sizeof(line), "%s  \xc2\xb7  %s - %s  \xc2\xb7  %s", season, a, z, ends); centered_heading(line, (ImVec4){.85f, .88f, .92f, 1});
  }
  igSpacing();
  for (int league = 3; league >= 0; league--) {
    igPushID_Int(900 + league);
    char lines[160], up[16], stay[16];
    if (league) { snprintf(up, sizeof(up), "%d", b->up[league - 1]); snprintf(stay, sizeof(stay), "%d", b->stay[league - 1]); snprintf(lines, sizeof(lines), LocalizeText("CLAN_LEAGUES_LINES"), up, stay); }
    else { snprintf(up, sizeof(up), "%d", b->up[0]); snprintf(lines, sizeof(lines), LocalizeText("CLAN_LEAGUES_LINES_BRONZE"), up); }
    igPushStyleColor_Vec4(ImGuiCol_Text, clan_league_colors[league]); igSeparatorText(clan_league_name(league)); igPopStyleColor(1);
    center_row(clan_league_text_width(lines)); igTextColored(muted, "%s", lines);
    int shown = 0; for (int i = 0; i < b->count; i++) if (b->rows[i].league == league) shown++;
    if (!shown) { centered_heading(LocalizeText("CLAN_LEAGUES_EMPTY_LEAGUE"), muted); igSpacing(); igPopID(); continue; }
    if (igBeginTable("##league_table", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp, (ImVec2){0, 0}, 0)) {
      igTableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, igGetFontSize() * 2.2f + 16, 0);
      igTableSetupColumn(LocalizeText("TEXT_TOP_CLANS_CLAN"), 0, 3, 0);
      igTableSetupColumn(LocalizeText("TEXT_TOP_CLANS_POINTS"), 0, 1, 0);
      igTableSetupColumn(LocalizeText("CLAN_LEAGUES_PLAYERS"), 0, .8f, 0);
      igTableSetupColumn("##trend", 0, 1.2f, 0);
      igTableSetupColumn(LocalizeText("CLAN_LEAGUES_REWARD"), 0, 1.6f, 0);
      igTableNextRow(ImGuiTableRowFlags_Headers, 0);
      for (int c = 0; c < 6; c++) { if (!igTableSetColumnIndex(c)) continue; igPushStyleColor_Vec4(ImGuiCol_Text, muted); igTableHeader(igTableGetColumnName_Int(c)); igPopStyleColor(1); if (c == 2 && igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("CLAN_LEAGUES_POINTS_TIP")); if (c == 3 && igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("CLAN_LEAGUES_PLAYERS_TIP")); if (c == 5 && igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("CLAN_LEAGUES_REWARD_TIP")); }
      float row_height = igGetTextLineHeight() + 6;
      for (int i = 0; i < b->count; i++) {
        const clan_league_row* r = &b->rows[i]; if (r->league != league) continue;
        igPushID_Int(i); igTableNextRow(0, row_height);
        igTableSetColumnIndex(0); place_mark(r->place - 1, row_height, false);
        igTableSetColumnIndex(1); clan_league_clan(d, r->team, r->tag, r->name, r->has_color, r->color, r->level);
        // A claimable clan opens its page, as on Top Clans (K1).
        if (r->claimable && !r->team) {
          if (igIsItemHovered(0)) igSetMouseCursor(ImGuiMouseCursor_Hand);
          if (igIsItemClicked(0)) { memset(&clan_info_entry, 0, sizeof(clan_info_entry)); snprintf(clan_info_entry.key, sizeof(clan_info_entry.key), "%s", r->key); snprintf(clan_info_entry.tag, sizeof(clan_info_entry.tag), "%s", r->tag); snprintf(clan_info_entry.name, sizeof(clan_info_entry.name), "%s", r->name); clan_info_entry.claimable = r->claimable; clan_info_entry.color = r->color; clan_info_entry.has_color = r->has_color; clan_info_entry.points = r->points; clan_info_requested = true; }
        }
        if (r->claimable) { igSameLine(0, 8); igTextColored((ImVec4){.74f, .64f, .5f, 1}, "%s", LocalizeText("TEXT_TOP_CLANS_CLAIMABLE")); }
        igTableSetColumnIndex(2); igTextColored(r->points ? (ImVec4){.95f, .96f, .98f, 1} : (ImVec4){.42f, .46f, .5f, 1}, "%d", r->points);
        igTableSetColumnIndex(3); igTextColored(r->season_players ? (ImVec4){.85f, .88f, .92f, 1} : (ImVec4){.42f, .46f, .5f, 1}, "%d", r->season_players);
        igTableSetColumnIndex(4); clan_league_trend(r->league, r->next, b->preseason);
        igTableSetColumnIndex(5);
        if (r->stash || r->quest_points) {
          char s1[16], q1[16], stash[48], qp[48]; snprintf(s1, sizeof(s1), "%d", r->stash); snprintf(q1, sizeof(q1), "%d", r->quest_points);
          snprintf(stash, sizeof(stash), LocalizeText("CLAN_LEAGUES_STASH"), s1); snprintf(qp, sizeof(qp), LocalizeText("CLAN_LEAGUES_QP"), q1);
          igText("%s  \xc2\xb7  %s", stash, qp); if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("CLAN_LEAGUES_REWARD_TIP"));
        } else igTextDisabled("-");
        igPopID();
      }
      igEndTable();
    }
    igSpacing(); igPopID();
  }
}
static void clan_league_winners(int region, ImVec4 muted) {
  const clan_season_history* h = clan_season_history_want(ui_social_token());
  if (!h->answered) { centered_heading(LocalizeText("TEXT_UPDATING_0A4E0B71"), muted); return; }
  if (h->failed && !h->count) { centered_heading(LocalizeText("CLAN_LEAGUES_UNAVAILABLE"), muted); return; }
  int drawn = 0;
  for (int i = 0; i < h->count; i++) {
    const clan_season* s = &h->seasons[i]; bool any = false;
    for (int g = 0; g < s->group_count; g++) if (!region || s->groups[g].region == region) any = true;
    if (!any) continue;
    char count[16], season[48], a[32], z[32], title[128]; snprintf(count, sizeof(count), "%d", s->number); snprintf(season, sizeof(season), LocalizeText("CLAN_LEAGUES_SEASON"), count);
    clan_league_day(s->start, a, sizeof(a)); clan_league_day(s->end - 1, z, sizeof(z)); snprintf(title, sizeof(title), "%s  \xc2\xb7  %s - %s", season, a, z);
    igPushID_Int(s->number); igSeparatorText(title); drawn++;
    for (int g = 0; g < s->group_count; g++) {
      const clan_season_group* group = &s->groups[g]; if (region && group->region != region) continue;
      igTextColored(muted, "%s", group->region > 0 && group->region < SOCIAL_REGIONS ? ui_social_region_label(group->region) : LocalizeText("CLAN_LEAGUES_NO_REGION"));
      igIndent(12);
      for (int l = 3; l >= 0; l--) {
        if (!group->top_count[l]) continue;
        igTextColored(clan_league_colors[l], "%s", clan_league_name(l)); igIndent(12);
        for (int k = 0; k < group->top_count[l]; k++) {
          const clan_season_standing* t = &group->top[l][k];
          igText("%d.", k + 1); igSameLine(0, 6);
          if (!k) { igTextColored(clan_league_colors[l], "%s", LocalizeText("CLAN_LEAGUES_CHAMPION")); igSameLine(0, 6); }
          igTextColored(clan_league_tag_color(t->has_color, t->color), "[%s] %s", t->tag, t->name); igSameLine(0, 8);
          igTextColored(muted, "%d %s", t->points, LocalizeText("TEXT_TOP_CLANS_POINTS"));
          if (t->participants) { char n[16], who[64]; snprintf(n, sizeof(n), "%d", t->participants); snprintf(who, sizeof(who), LocalizeText("CLAN_LEAGUES_PARTICIPANTS"), n); igSameLine(0, 8); igTextColored(muted, "%s", who); }
        }
        igUnindent(12);
      }
      if (group->move_count) {
        igTextColored(muted, "%s:", LocalizeText("CLAN_LEAGUES_MOVES"));
        for (int m = 0; m < group->move_count; m++) {
          bool up = group->moves[m].to > group->moves[m].from; igSameLine(0, 10);
          igTextColored(up ? (ImVec4){.45f, .85f, .5f, 1} : (ImVec4){1, .45f, .45f, 1}, "%s [%s] %s", up ? "+" : "-", group->moves[m].tag, clan_league_name(group->moves[m].to));
        }
      }
      igUnindent(12); igSpacing();
    }
    igPopID();
  }
  if (!drawn) { igDummy((ImVec2){0, 20}); centered_heading(LocalizeText("CLAN_LEAGUES_NO_SEASONS"), (ImVec4){.85f, .88f, .92f, 1}); igPushTextWrapPos(0); centered_heading(LocalizeText("CLAN_LEAGUES_NO_SEASONS_HINT"), muted); igPopTextWrapPos(); }
  if (h->count < h->total && h->count < CLAN_SEASONS_MAX && !h->refreshing) { center_row(action_width(LocalizeText("CLAN_LEAGUES_LOAD_MORE"))); if (igButton(LocalizeLabel("CLAN_LEAGUES_LOAD_MORE"), (ImVec2){0, 0})) clan_season_history_more(); }
}
// The Classic / Leagues switch, centred. True when the leagues are to be drawn instead of the classic board.
static bool clan_leagues_switch(void) {
  // Leagues first (K1, 2026-12-06); Classic stays one click away.
  static int mode = 1;
  if (clan_leagues_visible(ui_social_token()) != 1) return false;
  const char* classic = LocalizeLabel("CLAN_LEAGUES_CLASSIC"); const char* leagues = LocalizeLabel("CLAN_LEAGUES");
  bool fresh = !ui_settings_seen("CLAN_LEAGUES"); ImGuiStyle* style = igGetStyle();
  float width = clan_league_text_width(LocalizeText("CLAN_LEAGUES_CLASSIC")) + clan_league_text_width(LocalizeText("CLAN_LEAGUES")) + 2 * (igGetFrameHeight() + style->ItemInnerSpacing.x) + style->ItemSpacing.x * 3 + (fresh ? ui_settings_new_bubble_width() + 8 : 0);
  center_row(width);
  if (igRadioButton_Bool(classic, mode == 0)) mode = 0;
  igSameLine(0, style->ItemSpacing.x * 3);
  if (igRadioButton_Bool(leagues, mode == 1)) { mode = 1; ui_settings_mark_seen("CLAN_LEAGUES"); }
  if (fresh && ui_settings_seen("CLAN_LEAGUES") == false) { ImVec2 lo, hi; igGetItemRectMin(&lo); igGetItemRectMax(&hi); ui_settings_new_bubble_for(hi.x + 8, lo.y, igGetTextLineHeight(), "CLAN_LEAGUES"); }
  return mode == 1;
}
static void clan_leagues_view(const social_snapshot* d, int* region) {
  ImGuiStyle* style = igGetStyle(); ImVec4 muted = {.65f, .7f, .75f, 1};
  static int tab;
  const char* tabs[2] = {LocalizeLabel("CLAN_LEAGUES_STANDINGS"), LocalizeLabel("CLAN_LEAGUES_WINNERS")};
  float width = action_width(LocalizeText("CLAN_LEAGUES_STANDINGS")) + action_width(LocalizeText("CLAN_LEAGUES_WINNERS")) + ui_social_region_globe_width(*region) + style->ItemSpacing.x * 6;
  igSpacing(); center_row(width);
  for (int i = 0; i < 2; i++) {
    if (i) igSameLine(0, -1);
    bool selected = tab == i; if (selected) igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.42f, .24f, .70f, 1});
    if (igButton(tabs[i], (ImVec2){0, 0})) tab = i;
    if (selected) igPopStyleColor(1);
  }
  igSameLine(0, style->ItemSpacing.x * 4); ui_social_region_globe("top_clans_region", region, NULL);
  igSeparator();
  if (igBeginChild_Str("###clan_leagues", (ImVec2){0, 0}, 0, 0)) {
    if (tab == 1) clan_league_winners(*region, muted);
    else {
      const clan_leagues* b = clan_leagues_want(*region, ui_social_token());
      if (!b->answered && !b->count) { igDummy((ImVec2){0, 20}); centered_heading(LocalizeText("TEXT_UPDATING_0A4E0B71"), muted); }
      else if (b->failed && !b->count) { igDummy((ImVec2){0, 20}); centered_heading(LocalizeText("CLAN_LEAGUES_UNAVAILABLE"), muted); }
      else clan_league_standings(d, b, muted);
    }
    igSpacing(); igPushTextWrapPos(0); igTextColored(muted, "%s", LocalizeText("CLAN_LEAGUES_HOW")); igTextColored(muted, "%s", LocalizeText("CLAN_LEAGUES_CLAIMABLE_NOTE")); igPopTextWrapPos();
  }
  igEndChild();
}
