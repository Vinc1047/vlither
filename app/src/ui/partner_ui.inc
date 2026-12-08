// The Partner Program (the backend's partner.go). A player asks the community admins to become an official
// partner; a partner gives new players their partner code, earns Partner Coins for every invite that is verified
// (a week after it was made, once it came back), and redeems them for money: that opens a ticket of its own,
// where the admins check the invites and pay, and which the partner closes once the money arrived.

// Where the whole process is explained, to send people to.
#define PARTNER_HELP_URL "https://slither-social.com/#partner-program"
// A partner's referral link: this and the name of the link.
#define PARTNER_LINK_BASE "https://slither-social.com/join/"

// The next item on the same line when it fits there (width), else at the start of the next one: a redemption's
// buttons go below its text in a narrow window instead of past its edge.
static void partner_same_line(float width, float spacing) {
  igSameLine(0, spacing);
  ImVec2 room; igGetContentRegionAvail(&room);
  if (room.x < width) igNewLine();
}
// A grey help line with the blue info icon in front (the icon's tooltip repeats it).
static void partner_help(const char* text) {
  info_icon(text); igSameLine(0, 6);
  igPushTextWrapPos(0); igTextDisabled("%s", text); igPopTextWrapPos();
}
static void partner_open_help(void) {
  ImGuiPlatformIO* platform = igGetPlatformIO_Nil();
  if (platform->Platform_OpenInShellFn) platform->Platform_OpenInShellFn(igGetCurrentContext(), PARTNER_HELP_URL);
}
static void partner_new_bubble(const social_snapshot* d, const char* key);
// The full Partner Program page (partner_page): its sections, in the order drawn, for its sidebar; and the one a
// sidebar click asked to scroll to.
static struct { const char* key; float y; } partner_sections[16]; static int partner_section_count; static bool partner_page_open, partner_page_drawing; static const char* partner_jump; static const char* partner_active_section;
static void partner_heading(const char* key) {
  if (partner_page_drawing) {
    bool known = false; for (int i = 0; i < partner_section_count; i++) known |= !strcmp(partner_sections[i].key, key);
    if (!known && partner_section_count < 16) { int i = partner_section_count++; partner_sections[i].key = key; partner_sections[i].y = igGetCursorPosY(); }
    if (partner_jump && !strcmp(partner_jump, key)) { igSetScrollY_Float(fmaxf(0,igGetCursorPosY()-igGetStyle()->WindowPadding.y)); partner_jump = NULL; }
  }
  bool discord = !strcmp(key, "TEXT_PARTNER_DISCORD_REWARDS");
  bool youtube = !strcmp(key, "TEXT_PARTNER_STREAMING");
  const char* label = LocalizeText(key);
  if (!discord && !youtube) { igSeparatorText(label); return; }
  float side = igGetFontSize();
  igSeparatorTextEx(0, label, NULL, side + 8);
  ImVec2 low, high, text; igGetItemRectMin(&low); igGetItemRectMax(&high); igCalcTextSize(&text, label, NULL, false, -1);
  ImGuiStyle* style = igGetStyle();
  float label_space = high.x - low.x - style->SeparatorTextPadding.x * 2;
  ImVec2 at = {low.x + style->SeparatorTextPadding.x + fmaxf(0, (label_space - text.x - side - 8) * style->SeparatorTextAlign.x) + text.x + 8, low.y + (high.y - low.y - side) * .5f};
  if (youtube) ImDrawList_AddText_Vec2(igGetWindowDrawList(), at, 0xff4444ff, "\uea9d", NULL);
  else {
    if (!discord_icon && social_env && social_env->ctx && social_env->usr->r) {
      int w,h,c; unsigned char* pixels=stbi_load_from_memory(discord_icon_png,sizeof(discord_icon_png),&w,&h,&c,4);
      if(pixels){discord_icon=create_texture_from_pixels(social_env->ctx,pixels,w,h);stbi_image_free(pixels);}
      if(discord_icon)discord_icon_set=igImplVulkan_AddTexture(social_env->usr->r->linear_sampler,discord_icon->view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    if(discord_icon_set)ImDrawList_AddImage(igGetWindowDrawList(),(ImTextureRef){._TexID=(ImTextureID)(uintptr_t)discord_icon_set},at,(ImVec2){at.x+side,at.y+side},(ImVec2){0,0},(ImVec2){1,1},0xffffffff);
  }
}
static bool partner_copy_link(const char* id, const char* text) {
  ImVec2 room, size; igGetContentRegionAvail(&room); igCalcTextSize(&size,text,NULL,false,-1);
  igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-size.x)*.5f));
  igPushID_Str(id); bool clicked=igTextLink(text);
  if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_COPY_MESSAGE"));
  igPopID();
  if(clicked)igSetClipboardText(text);
  return clicked;
}
// The viewer's offers: their contract's (backend partner_terms.go), or the fixed table from an older backend.
static int partner_offer_count(const social_snapshot* d) { return d->partner_terms.offer_count > 0 ? d->partner_terms.offer_count : SOCIAL_PARTNER_OFFERS; }
static void partner_offer(const social_snapshot* d, int k, int* coins, int* cents, int* limit) {
  if (d->partner_terms.offer_count > 0) { *coins = d->partner_terms.offers[k].coins; *cents = d->partner_terms.offers[k].cents; *limit = d->partner_terms.offers[k].limit; }
  else { *coins = social_partner_offers[k].coins; *cents = social_partner_offers[k].cents; *limit = social_partner_offers[k].limit; }
}
static const char* partner_level_name(const char* name) {
  return LocalizeText(!strcmp(name, "gold") ? "TEXT_PARTNER_LEVEL_GOLD" : !strcmp(name, "silver") ? "TEXT_PARTNER_LEVEL_SILVER" : "TEXT_PARTNER_LEVEL_BRONZE");
}
static ImVec4 partner_level_color(const char* name) {
  return !strcmp(name, "gold") ? (ImVec4){.95f, .79f, .3f, 1} : !strcmp(name, "silver") ? (ImVec4){.79f, .83f, .86f, 1} : (ImVec4){.83f, .6f, .39f, 1};
}
static void partner_usd(int cents, char* out, size_t size) { snprintf(out, size, "%.2f USD", cents / 100.0); }
// One line of a checklist: green with a tick when it holds, grey with a circle when not.
static void partner_check(bool ok, const char* text) {
  // The marker is drawn, not a glyph: a filled green dot when it holds, a grey ring when not.
  ImVec4 color = ok ? (ImVec4){.45f, .9f, .5f, 1} : (ImVec4){.55f, .6f, .65f, 1};
  ImVec2 at; igGetCursorScreenPos(&at); float h = igGetTextLineHeight(), r = h * .28f;
  ImVec2 centre = {at.x + h * .5f, at.y + h * .5f}; ImU32 col = igColorConvertFloat4ToU32(color);
  if (ok) ImDrawList_AddCircleFilled(igGetWindowDrawList(), centre, r, col, 16); else ImDrawList_AddCircle(igGetWindowDrawList(), centre, r, col, 16, 1.5f);
  igDummy((ImVec2){h, h}); igSameLine(0, 4); igTextColored(color, "%s", text);
}
static void partner_coins_text(double v, char* out, size_t size) { if (v == (int)v) snprintf(out, size, "%d", (int)v); else snprintf(out, size, "%.1f", v); }
// The partner's coin balance as shown: it counts to a new value like the clan stash (fast at first, slowing into
// it), up in green or down in red, both while the page is open and, on opening the dashboard, from the balance the
// dashboard showed last time (kept per account in app/res/user). partner_coins_dir: 1 counting up, -1 down, 0 still.
static social_id partner_coins_account; static double partner_coins_from, partner_coins_to, partner_coins_since = -10, partner_coins_saved; static bool partner_coins_has_saved;
static int partner_coins_dir; static double partner_coins_counting;
static void partner_coins_save(double v) {
  char file[80]; snprintf(file, sizeof(file), "social-partner-coins-%u.cfg", partner_coins_account);
  FILE* f = userdata_fopen(file, "w"); if (f) { fprintf(f, "%.1f\n", v); fclose(f); }
  partner_coins_saved = v; partner_coins_has_saved = true;
}
// Once a frame; dashboard: whether the dashboard is showing it (only then the balance counts as seen).
static double partner_coins_shown(const social_snapshot* d, bool dashboard) {
  static int stepped_frame = -1, dashboard_frame = -10; const double count_time = 1.6;
  double current = d->self_partner_coins, now = igGetTime();
  if (d->partner_spectator) { partner_coins_dir = 0; return current; }
  if (partner_coins_account != d->self_id) {
    partner_coins_account = d->self_id; partner_coins_has_saved = false; partner_coins_from = partner_coins_to = current; partner_coins_since = -10;
    char file[80]; snprintf(file, sizeof(file), "social-partner-coins-%u.cfg", d->self_id); double saved;
    FILE* f = userdata_fopen(file, "r"); if (f) { if (fscanf(f, "%lf", &saved) == 1) { partner_coins_saved = saved; partner_coins_has_saved = true; } fclose(f); }
  }
  if (stepped_frame != igGetFrameCount()) {
    stepped_frame = igGetFrameCount();
    // The dashboard just opened: start from what it showed last time, so a change since then counts.
    if (dashboard && dashboard_frame < stepped_frame - 1 && partner_coins_has_saved && partner_coins_since < 0) partner_coins_from = partner_coins_to = partner_coins_saved;
    if (dashboard) dashboard_frame = stepped_frame;
    double counting = now - partner_coins_since;
    if (current != partner_coins_to) {
      // From wherever the number stands now, should it change again mid-count.
      double done = counting >= 0 && counting < count_time ? counting / count_time : 1;
      partner_coins_from = partner_coins_from + (partner_coins_to - partner_coins_from) * (1 - pow(1 - done, 3));
      partner_coins_to = current; partner_coins_since = now; counting = 0;
    }
    partner_coins_counting = counting;
    partner_coins_dir = counting >= 0 && counting < count_time && partner_coins_to != partner_coins_from ? (partner_coins_to > partner_coins_from ? 1 : -1) : 0;
    if (dashboard && (!partner_coins_has_saved || partner_coins_saved != current)) partner_coins_save(current);
  }
  if (!partner_coins_dir) return current;
  // While it counts, in halves of a coin as the balance itself.
  return round((partner_coins_from + (partner_coins_to - partner_coins_from) * (1 - pow(1 - partner_coins_counting / count_time, 3))) * 2) / 2;
}
// Two arrows beside the number (the last item), half a beat apart: rising green while it counts up, sinking red down.
static void partner_coins_arrows(void) {
  if (!partner_coins_dir) return;
  ImVec2 min, max; igGetItemRectMin(&min); igGetItemRectMax(&max); float side = igGetFontSize() * .42f; ImDrawList* draw = igGetWindowDrawList(); float up = (float)partner_coins_dir;
  for (int k = 0; k < 2; k++) {
    float beat = fmodf((float)partner_coins_counting * 2.2f + k * .5f, 1), x = max.x + 12 + k * (side * 2 + 4), y = (min.y + max.y) * .5f + up * (side * .9f - beat * side * 1.8f);
    ImU32 color = igColorConvertFloat4ToU32(up > 0 ? (ImVec4){.35f, 1, .45f, 1 - beat} : (ImVec4){1, .4f, .4f, 1 - beat});
    ImDrawList_AddTriangleFilled(draw, (ImVec2){x, y - up * side}, (ImVec2){x - side, y + up * side * .3f}, (ImVec2){x + side, y + up * side * .3f}, color);
    ImDrawList_AddRectFilled(draw, (ImVec2){x - side * .35f, y + fminf(up * side * .3f, up * side)}, (ImVec2){x + side * .35f, y + fmaxf(up * side * .3f, up * side)}, color, 0, 0);
  }
}
// Level-specific streaming rate, falling back to the rate in older signed contracts.
static double partner_stream_rate(const social_snapshot* d, int level) {
  if (level >= 0 && level < d->partner_terms.level_count && d->partner_terms.levels[level].stream_coins_per_hour > 0)
    return d->partner_terms.levels[level].stream_coins_per_hour;
  return d->partner_terms.stream_coins_per_hour;
}
static void partner_item_title(const social_snapshot* d, int k, char* out, size_t size) {
  const char* kind = d->partner_terms.items[k].kind;
  if (!strcmp(kind, "vip7")) snprintf(out, size, "%s", LocalizeText("TEXT_PARTNER_ITEM_VIP7"));
  else if (!strcmp(kind, "vip30")) snprintf(out, size, "%s", LocalizeText("TEXT_PARTNER_ITEM_VIP30"));
  else if (!strcmp(kind, "vipperm")) snprintf(out, size, "%s", LocalizeText("TEXT_PARTNER_ITEM_VIPPERM"));
  else snprintf(out, size, LocalizeText("TEXT_PARTNER_ITEM_QP"), d->partner_terms.items[k].amount);
}

// Keep the exact server offer visible in the popup even if polling updates the page behind it.
static void partner_refresh_table(const social_partner_contract_preview* p, bool estimates) {
  if (!igBeginTable(estimates?"##refresh_estimates":"##refresh_terms",3,ImGuiTableFlags_BordersInnerH|ImGuiTableFlags_RowBg|ImGuiTableFlags_SizingStretchProp,(ImVec2){0,0},0)) return;
  igTableSetupColumn(LocalizeText("TEXT_PARTNER_REFRESH_VALUE"),0,3,0);
  igTableSetupColumn(LocalizeText("TEXT_PARTNER_REFRESH_OLD"),0,1,0);
  igTableSetupColumn(LocalizeText("TEXT_PARTNER_REFRESH_NEW"),0,1,0);
  igTableHeadersRow();
  int count=estimates?p->estimate_count:p->row_count;
  for(int i=0;i<count;i++) {
    const typeof(p->rows[0])* row=estimates?&p->estimates[i]:&p->rows[i];
    char label[240];if(row->name[0])snprintf(label,sizeof(label),LocalizeText(row->label),LocalizeText(row->name));else snprintf(label,sizeof(label),"%s",LocalizeText(row->label));
    igTableNextRow(0,0);igTableSetColumnIndex(0);igTextWrapped("%s",label);
    igTableSetColumnIndex(1);igTextUnformatted(row->before,NULL);igTableSetColumnIndex(2);
    igTextColored(strcmp(row->before,row->after)?(ImVec4){.4f,.85f,.75f,1}:(ImVec4){.85f,.9f,.95f,1},"%s",row->after);
  }
  igEndTable();
}
static void partner_refresh_contract(const social_snapshot* d) {
  static social_partner_contract_preview preview;static social_id preview_user;
  igBeginDisabled(d->partner_spectator || !d->partner_refresh.has);
  if(igButton(LocalizeLabel("TEXT_PARTNER_REFRESH"),(ImVec2){0,0})) {
    preview=d->partner_refresh;preview_user=d->self_id;igOpenPopup_Str("##partner_refresh",0);
  }
  igEndDisabled();partner_new_bubble(d, "TEXT_PARTNER_REFRESH");
  if (d->partner_spectator) return;
  if(!d->partner_refresh.has){igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_PARTNER_REFRESH_CURRENT"));igPopTextWrapPos();}
  if(!igIsPopupOpen_Str("##partner_refresh",0))return;
  ImGuiViewport* viewport=igGetMainViewport();
  igSetNextWindowSize((ImVec2){fminf(900,viewport->WorkSize.x-32),viewport->WorkSize.y*.82f},ImGuiCond_Appearing);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){12,12}));
  if(igBeginPopupModal("##partner_refresh",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoSavedSettings)) {
    if(!preview.has||preview_user!=d->self_id)igCloseCurrentPopup();
    else {
      ui_settings_mark_seen("TEXT_PARTNER_REFRESH");
      igSeparatorText(LocalizeText("TEXT_PARTNER_REFRESH_PREVIEW"));
      igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){10,10}));
      if(ui_social_begin_child("##refresh_compare",(ImVec2){0,-igGetFrameHeightWithSpacing()*2},ImGuiChildFlags_AlwaysUseWindowPadding,0)) {
        igPushTextWrapPos(0);igTextUnformatted(LocalizeText("TEXT_PARTNER_REFRESH_INFO"),NULL);igSpacing();igTextUnformatted(LocalizeText("TEXT_PARTNER_REFRESH_EFFECT"),NULL);igPopTextWrapPos();igSpacing();
        partner_refresh_table(&preview,false);
        igSpacing();igSeparatorText(LocalizeText("TEXT_PARTNER_REFRESH_ESTIMATES"));partner_refresh_table(&preview,true);
        igSpacing();igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_PARTNER_REFRESH_ASSUMPTIONS"));igPopTextWrapPos();
      }
      igEndChild();igPopStyleVar(1);
      if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))igCloseCurrentPopup();
      partner_same_line(action_width(LocalizeText("TEXT_PARTNER_REFRESH_PROCEED")),8);
      if(igButton(LocalizeLabel("TEXT_PARTNER_REFRESH_PROCEED"),(ImVec2){0,0})&&run((social_command){.action=SOCIAL_PARTNER_REFRESH,.value=preview.version,.text=preview.token}))igCloseCurrentPopup();
    }
    igEndPopup();
  }
  igPopStyleVar(1);
}

// The binding contract: the rates locked for a partner, or (before applying) those a request would lock.
static void partner_contract(const social_snapshot* d) {
  bool locked = d->partner_terms.locked && d->self_partner;
  igSpacing(); partner_heading(locked ? "TEXT_PARTNER_CONTRACT" : "TEXT_PARTNER_CONTRACT_TERMS"); if (locked) partner_new_bubble(d, "TEXT_PARTNER_CONTRACT");
  char line[400], stamp[32], amount[16];
  if (locked) { date_text(d->partner_terms.accepted_at, stamp, sizeof(stamp)); snprintf(line, sizeof(line), LocalizeText("TEXT_PARTNER_CONTRACT_LOCKED"), stamp); }
  else snprintf(line, sizeof(line), "%s", LocalizeText("TEXT_PARTNER_CONTRACT_PREVIEW"));
  igPushTextWrapPos(0); igTextColored(locked ? (ImVec4){.45f, .9f, .5f, 1} : (ImVec4){1, .72f, .3f, 1}, "%s", line); igPopTextWrapPos();
  partner_coins_text(d->partner_terms.coins_per_invite, amount, sizeof(amount)); snprintf(line, sizeof(line), LocalizeText("TEXT_PARTNER_CONTRACT_INVITE"), amount); igBulletText("%s", line);
  partner_coins_text(d->partner_terms.discord_bonus_halves / 2.0, amount, sizeof(amount)); snprintf(line, sizeof(line), LocalizeText("TEXT_PARTNER_CONTRACT_DISCORD_BONUS"), amount); igBulletText("%s", line);
  snprintf(line, sizeof(line), LocalizeText("TEXT_PARTNER_CONTRACT_DISCORD_GROUP"), d->partner_terms.discord_group_size, d->partner_terms.discord_group_coins); igBulletText("%s", line);
  for (int k = 0; k < d->partner_terms.level_count; k++) {
    char rate[24]; partner_usd(d->partner_terms.levels[k].cents100, rate, sizeof(rate));
    snprintf(line, sizeof(line), LocalizeText("TEXT_PARTNER_CONTRACT_LEVEL"), partner_level_name(d->partner_terms.levels[k].name), d->partner_terms.levels[k].invites, rate, d->partner_terms.levels[k].bonus);
    igBulletText("%s", line);
  }
  if (d->partner_terms.min_redeem) { snprintf(line, sizeof(line), LocalizeText("TEXT_PARTNER_CONTRACT_MIN"), d->partner_terms.min_redeem); igBulletText("%s", line); }
  for (int k = 0; k < d->partner_terms.item_count; k++) { char item[160]; partner_item_title(d, k, item, sizeof(item)); snprintf(line, sizeof(line), LocalizeText("TEXT_PARTNER_CONTRACT_ITEM"), item, d->partner_terms.items[k].coins); igBulletText("%s", line); }
  if (d->partner_terms.stream_coins_per_hour) {
    for (int k = 0; k < d->partner_terms.level_count; k++) {
      partner_coins_text(partner_stream_rate(d, k), amount, sizeof(amount));
      snprintf(line, sizeof(line), LocalizeText("TEXT_PARTNER_CONTRACT_STREAM"), amount, d->partner_terms.stream_hours_per_day, d->partner_terms.stream_min_viewers);
      igBulletText("%s: %s", partner_level_name(d->partner_terms.levels[k].name), line);
    }
  }
  igSpacing();igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_PARTNER_RATE_GROWTH"));igPopTextWrapPos();
  if(locked)partner_refresh_contract(d);
}
static const social_request* partner_request_own(const social_snapshot* d) {
  for (size_t i = 0; i < d->request_count; i++) if (d->requests[i].type == SOCIAL_PARTNER_REQUEST && d->requests[i].actor_id == d->self_id) return &d->requests[i];
  return NULL;
}
static int partner_requests_waiting(const social_snapshot* d) {
  const social_profile* self = social_get_profile(d, d->self_id); bool developer = self && self->community_role >= 3;
  int n = 0; for (size_t i = 0; i < d->request_count; i++) if (d->requests[i].type == SOCIAL_PARTNER_REQUEST && (d->requests[i].actor_id != d->self_id || developer)) n++;
  return n;
}
// A price: US dollars, and in the viewer's own currency at today's market rate when that is another.
static void partner_price(const social_snapshot* d, int cents, char* out, size_t size) {
  if (d->partner_currency.rate > 0 && d->partner_currency.code[0] && strcmp(d->partner_currency.code, "USD"))
    snprintf(out, size, "%.2f USD  (\xe2\x89\x88 %.2f %s)", cents / 100.0, cents / 100.0 * d->partner_currency.rate, d->partner_currency.code);
  else snprintf(out, size, "%.2f USD", cents / 100.0);
}

// My Profile, Settings: the Partner Program tab, ten pixels clear of the window's edges.
static void partner_new_bubble(const social_snapshot* d, const char* key){if(d->partner_spectator||ui_settings_seen(key))return;igSameLine(0,8);ImVec2 at;igGetCursorScreenPos(&at);float width=ui_settings_new_bubble_for(at.x,at.y,igGetFrameHeight(),key);igDummy((ImVec2){width,igGetFrameHeight()});}
static void partner_settings_body(const social_snapshot* d);
static void partner_open_page(void) { partner_page_open = true; partner_section_count = 0; partner_jump = NULL; }
// The launch control points to the first unseen addition; opening Settings never clears it.
static const char* partner_unseen_key(const social_snapshot* d) {
  if(!ui_settings_seen("TEXT_PARTNER_PROGRAM"))return "TEXT_PARTNER_PROGRAM";
  if(!ui_settings_seen("TEXT_PARTNER_OPEN_PAGE"))return "TEXT_PARTNER_OPEN_PAGE";
  if(partner_spectator_allowed(d)&&!ui_settings_seen("TEXT_PARTNER_SPECTATOR"))return "TEXT_PARTNER_SPECTATOR";
  if(!d->self_partner)return d->self_partner_entry_until>time(NULL)&&!ui_settings_seen("TEXT_PARTNER_ENTER_CODE")?"TEXT_PARTNER_ENTER_CODE":NULL;
  const char* keys[]={"TEXT_PARTNER_REFRESH","TEXT_PARTNER_CLAIM_ALL","TEXT_PARTNER_DISCORD_CLAIM_ALL","TEXT_PARTNER_PURCHASE_CONFIRM","TEXT_PARTNER_CLAIM","TEXT_PARTNER_DISCORD_REWARDS",partner_has_weekly_play(d)?"TEXT_PARTNER_WEEKLY_PLAY":NULL,d->self_partner_link[0]?"TEXT_PARTNER_LINK":NULL,d->partner_terms.locked?"TEXT_PARTNER_CONTRACT":NULL,d->partner_stats.has?"TEXT_PARTNER_STATS":NULL,d->partner_stats.has&&d->partner_terms.stream_coins_per_hour?"TEXT_PARTNER_STREAMING":NULL};
  for(size_t i=0;i<sizeof(keys)/sizeof(keys[0]);i++)if(keys[i]&&!ui_settings_seen(keys[i]))return keys[i];
  return NULL;
}
// A tall, accented button: the way into the full page.
static bool partner_big_button(const char* label, float width) {
  igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding, (ImVec2){16, 9}); igPushStyleVar_Float(ImGuiStyleVar_FrameRounding, 8);
  igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.12f, .36f, .62f, 1}); igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){.17f, .46f, .78f, 1}); igPushStyleColor_Vec4(ImGuiCol_ButtonActive, (ImVec4){.1f, .3f, .52f, 1}); igPushStyleColor_Vec4(ImGuiCol_Text, (ImVec4){1, 1, 1, 1});
  bool clicked = igButton(label, (ImVec2){width, 0});
  igPopStyleColor(4); igPopStyleVar(2);
  return clicked;
}
static void partner_settings(const social_snapshot* d) {
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){10, 10}));
  if (ui_social_begin_child("##partner_program", (ImVec2){0, 0}, ImGuiChildFlags_AlwaysUseWindowPadding, 0)) {
    const char* open = LocalizeLabel("TEXT_PARTNER_OPEN_PAGE");
    ImVec2 room; igGetContentRegionAvail(&room); float width = fminf(room.x,action_width(open) + 40);
    igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - width) * .5f));
    igSetCursorPosY(igGetCursorPosY()+fmaxf(0,(room.y-igGetFontSize()-18)*.5f));
    if (partner_big_button(open, width)) partner_open_page();
    const char* unseen=partner_unseen_key(d);
    if(unseen){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()*.6f,lo.y-igGetTextLineHeight()*.4f,igGetTextLineHeight(),unseen);}
  }
  igEndChild();
  igPopStyleVar(1);
}
static bool partner_center_button(const char* id,const char* label) {
  ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-action_width(label))*.5f));
  igPushID_Str(id);bool hit=igButton(label,(ImVec2){0,0});igPopID();return hit;
}
// The Buy button of the reward being confirmed: where its item starts flying (reward_fx.inc).
static ImVec2 partner_buy_from;
static void partner_item_icon(bool points) {
  ImVec2 at;igGetCursorScreenPos(&at);float side=igGetFontSize();
  igDummy((ImVec2){side,side+igGetStyle()->FramePadding.y*2});at.y+=igGetStyle()->FramePadding.y;
  if(!points){draw_vip_badge(at,side,false);return;}
  ImVec2 center={at.x+side*.5f,at.y+side*.5f},vertices[10];
  for(int i=0;i<10;i++){float angle=-1.5707963f+i*.62831853f,r=side*(i%2?.23f:.5f);vertices[i]=(ImVec2){center.x+cosf(angle)*r,center.y+sinf(angle)*r};}
  for(int i=0;i<10;i++)ImDrawList_AddTriangleFilled(igGetWindowDrawList(),center,vertices[i],vertices[(i+1)%10],0xff59d9ff);
}
static void partner_status_dot(ImVec2 center,ImU32 color,const char* status) {
  ImDrawList_AddCircleFilled(igGetWindowDrawList(),center,5,color,20);
  if(igIsMouseHoveringRect((ImVec2){center.x-9,center.y-9},(ImVec2){center.x+9,center.y+9},true))igSetTooltip("%s",LocalizeText(status));
}
static void partner_claim_all(const social_snapshot* d,const char* key,int action,bool available) {
  igPushID_Str(key);igBeginDisabled(d->partner_spectator || !available);
  bool hit=partner_center_button("claim",LocalizeText("TEXT_PARTNER_CLAIM_ALL_LABEL"));
  igEndDisabled();partner_new_bubble(d, key);
  if(hit){if(run((social_command){.action=action,.value=1}))ui_settings_mark_seen(key);}
  igPopID();
}
static void partner_settings_body(const social_snapshot* d) {
  bool spectator = d->partner_spectator;
  ImVec4 muted = {.65f, .7f, .75f, 1}, accent = {.47f, .78f, 1, 1};
  ImVec2 room; igGetContentRegionAvail(&room);
  centered_heading(LocalizeText("TEXT_PARTNER_PROGRAM"), accent);
  igPushTextWrapPos(0); igTextDisabled("%s", LocalizeText(d->self_partner ? "TEXT_PARTNER_ABOUT_PARTNER" : "TEXT_PARTNER_ABOUT")); igPopTextWrapPos();
  {const char* help = LocalizeText("TEXT_PARTNER_HELP");
   igGetContentRegionAvail(&room); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - action_width(help)) * .5f));
   if (igButton(LocalizeLabel("TEXT_PARTNER_HELP"), (ImVec2){0, 0})) partner_open_help();
   if (igIsItemHovered(0)) igSetTooltip("%s", PARTNER_HELP_URL);}

  if (!d->self_partner) {
    // A new account made without a partner code may enter one in its first week (backend partner_link.go), once.
    if (d->self_referred_by_partner) {
      const social_profile* p = social_get_profile(d, d->self_referred_by_partner); char line[200], who[80];
      if (p) snprintf(who, sizeof(who), "%s", p->name); else snprintf(who, sizeof(who), "#%u", (unsigned)d->self_referred_by_partner);
      partner_heading("TEXT_PARTNER_ENTER_CODE");
      snprintf(line, sizeof(line), LocalizeText("TEXT_PARTNER_SUPPORTING"), who); centered_heading(line, (ImVec4){.45f, .9f, .5f, 1});
      igSpacing();
    } else if (d->self_partner_entry_until > time(NULL)) {
      static char entry[32];
      partner_heading("TEXT_PARTNER_ENTER_CODE"); partner_new_bubble(d, "TEXT_PARTNER_ENTER_CODE");
      char stamp[32], hint[400]; date_text(d->self_partner_entry_until, stamp, sizeof(stamp)); snprintf(hint, sizeof(hint), LocalizeText("TEXT_PARTNER_ENTER_HINT"), stamp);
      igPushTextWrapPos(0); igTextDisabled("%s", hint); igPopTextWrapPos();
      const char* use = LocalizeLabel("TEXT_PARTNER_ENTER_SEND");
      igGetContentRegionAvail(&room); float field = fminf(260, room.x - action_width(use) - 8);
      igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - field - 8 - action_width(use)) * .5f));
      igSetNextItemWidth(field);
      bool enter = igInputTextWithHint("##partner_entry", LocalizeText("TEXT_PARTNER_ENTER_FIELD"), entry, sizeof(entry), ImGuiInputTextFlags_CharsNoBlank | ImGuiInputTextFlags_EnterReturnsTrue, NULL, NULL);
      igSameLine(0, 8);
      bool usable = strlen(entry) >= 3;
      igBeginDisabled(!usable);
      if ((colored_action(use, true) || enter) && usable) { ui_settings_mark_seen("TEXT_PARTNER_ENTER_CODE"); if (run((social_command){.action = SOCIAL_PARTNER_ENTER, .text = entry})) entry[0] = 0; }
      igEndDisabled();
      igSpacing();
    }
    // Not a partner yet: the request, or the one waiting.
    static char reason[400];static bool agreement;static social_id agreement_user;
    if(agreement_user!=d->self_id){agreement_user=d->self_id;agreement=false;}
    const social_request* waiting = partner_request_own(d);
    partner_heading("TEXT_PARTNER_BECOME");
    if (waiting) {
      centered_heading(LocalizeText("TEXT_PARTNER_WAITING"), (ImVec4){1, .72f, .3f, 1});
      igPushTextWrapPos(0); igTextDisabled("%s", waiting->reason); igPopTextWrapPos();
      centered_heading(LocalizeText("TEXT_PARTNER_REPLACES"), (ImVec4){.65f, .7f, .75f, 1});
    }
    igTextUnformatted(LocalizeText("TEXT_PARTNER_REASON"), NULL);
    igInputTextMultiline("##partner_reason", reason, sizeof(reason), (ImVec2){-1, igGetTextLineHeight() * 5}, 0, NULL, NULL);
    // Denied: a day before asking again.
    bool retry = d->self_partner_retry_at > time(NULL);
    if (retry) { char stamp[32], line[128]; date_text(d->self_partner_retry_at, stamp, sizeof(stamp)); snprintf(line, sizeof(line), LocalizeText("TEXT_PARTNER_RETRY_AT"), stamp); centered_heading(line, (ImVec4){1, .72f, .3f, 1}); }
    // A waiting request can be replaced once a day (backend partnerRequestCooldown).
    time_t again = waiting ? waiting->created_at + 86400 : 0;
    bool cooling = again > time(NULL);
    if (cooling) { char stamp[32], line[128]; date_text(again, stamp, sizeof(stamp)); snprintf(line, sizeof(line), LocalizeText("TEXT_PARTNER_AGAIN_AT"), stamp); centered_heading(line, (ImVec4){1, .72f, .3f, 1}); }
    partner_contract(d);
    igSpacing();partner_heading("TEXT_PARTNER_EULA_TITLE");
    ui_social_begin_child("##partner_agreement",(ImVec2){0,igGetTextLineHeight()*12},ImGuiChildFlags_Borders,0);
    const char* heads[]={"TEXT_PARTNER_EULA_REVOKE_KEY","TEXT_PARTNER_EULA_ACTIVE_KEY","TEXT_PARTNER_EULA_WITHHOLD_KEY","TEXT_PARTNER_EULA_FORFEIT_KEY","TEXT_PARTNER_EULA_STREAM_KEY"};
    const char* clauses[]={"TEXT_PARTNER_EULA_REVOKE","TEXT_PARTNER_EULA_ACTIVE","TEXT_PARTNER_EULA_WITHHOLD","TEXT_PARTNER_EULA_FORFEIT","TEXT_PARTNER_EULA_STREAM"};
    igPushTextWrapPos(0);for(int i=0;i<5;i++){igTextColored((ImVec4){1,.32f,.32f,1},"%s",LocalizeText(heads[i]));igTextUnformatted(LocalizeText(clauses[i]),NULL);igSpacing();}igPopTextWrapPos();igEndChild();
    if(igCheckbox("##partner_eula_accept",&agreement))ui_settings_mark_seen("TEXT_PARTNER_EULA_ACCEPT");
    bool fresh=!ui_settings_seen("TEXT_PARTNER_EULA_ACCEPT");float gap=8;if(fresh){ImVec2 end;igGetItemRectMax(&end);gap+=ui_settings_new_bubble_for(end.x+6,end.y-igGetFrameHeight(),igGetFrameHeight(), "TEXT_PARTNER_EULA_ACCEPT")+6;}
    igSameLine(0,gap);igPushTextWrapPos(0);igTextUnformatted(LocalizeText("TEXT_PARTNER_EULA_ACCEPT"),NULL);igPopTextWrapPos();
    // Send stays clickable with fields missing: the click says what is missing (only the waits grey it out).
    static bool tried;
    bool has_reason = reason[strspn(reason, " \n")] != 0;
    const char* missing = !has_reason && !agreement ? "TEXT_PARTNER_MISSING_BOTH" : !has_reason ? "TEXT_PARTNER_MISSING_REASON" : !agreement ? "TEXT_PARTNER_MISSING_AGREEMENT" : NULL;
    const char* send = LocalizeLabel(waiting ? "TEXT_PARTNER_REQUEST_AGAIN" : "TEXT_PARTNER_REQUEST");
    igGetContentRegionAvail(&room); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - action_width(send)) * .5f));
    igBeginDisabled(retry || cooling);
    if (colored_action(send, true) && !retry && !cooling) {
      if (missing) { tried = true; show_toast(LocalizeText(missing), true); }
      else if (run((social_command){.action = SOCIAL_PARTNER_REQUEST_SEND, .text = reason, .value = 2})) { reason[0] = 0; agreement = false; tried = false; }
    }
    igEndDisabled();
    if (tried && missing) { igPushTextWrapPos(0); centered_heading(LocalizeText(missing), (ImVec4){1, .35f, .35f, 1}); igPopTextWrapPos(); }
    return;
  }

  // The partner code is itself the copy target.
  partner_heading("TEXT_PARTNER_CODE");
  igGetContentRegionAvail(&room);
  if (d->self_partner_code[0]) {
    igPushFont(igGetFont(), igGetFontSize() * 1.5f);
    if(partner_copy_link("partner_code",d->self_partner_code))show_toast(LocalizeText("TEXT_PARTNER_CODE_COPIED"),false);
    igPopFont();
  } else {
    igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - action_width(LocalizeText("TEXT_PARTNER_MAKE_CODE"))) * .5f));
    igBeginDisabled(spectator);
    if (igButton(LocalizeLabel("TEXT_PARTNER_MAKE_CODE"), (ImVec2){0, 0})) run((social_command){.action = SOCIAL_PARTNER_MAKE_CODE});
    igEndDisabled();
  }
  igPushTextWrapPos(0); igTextDisabled("%s", LocalizeText("TEXT_PARTNER_CODE_HINT")); igPopTextWrapPos();

  // The partner link (backend partner_link.go): the code as a link to share, slither-social.com/join/<name>. Players
  // who sign up through it have the code filled in for them. The name is the code in small letters until the
  // partner chooses one of their own.
  if (d->self_partner_code[0] && d->self_partner_link[0]) {
    static char link_name[32]; static bool link_editing;
    char url[96]; snprintf(url, sizeof(url), PARTNER_LINK_BASE "%s", d->self_partner_link);
    igSpacing(); partner_heading("TEXT_PARTNER_LINK"); partner_new_bubble(d, "TEXT_PARTNER_LINK");
    if(partner_copy_link("partner_link",url)){if(!spectator)ui_settings_mark_seen("TEXT_PARTNER_LINK");show_toast(LocalizeText("TEXT_PARTNER_LINK_COPIED"),false);}
    if (spectator || !link_editing) {
      const char* customize = LocalizeLabel("TEXT_PARTNER_LINK_CUSTOMIZE");
      igGetContentRegionAvail(&room); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - action_width(customize)) * .5f));
      igBeginDisabled(spectator);
      if (igButton(customize, (ImVec2){0, 0})) { ui_settings_mark_seen("TEXT_PARTNER_LINK"); link_editing = true; snprintf(link_name, sizeof(link_name), "%s", d->self_partner_link); }
      igEndDisabled();
    } else {
      igSetNextItemWidth(-1);
      igInputTextWithHint("##partner_link_name", LocalizeText("TEXT_PARTNER_LINK_NAME"), link_name, sizeof(link_name), ImGuiInputTextFlags_CharsNoBlank, NULL, NULL);
      igPushTextWrapPos(0); igTextDisabled("%s", LocalizeText("TEXT_PARTNER_LINK_RULES")); igPopTextWrapPos();
      const char* save = LocalizeLabel("TEXT_PARTNER_LINK_SAVE"); const char* reset = LocalizeLabel("TEXT_PARTNER_LINK_RESET"); const char* cancel = LocalizeLabel("TEXT_CANCEL_19766ED6");
      float row = action_width(save) + action_width(reset) + action_width(cancel) + 16;
      igGetContentRegionAvail(&room); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - row) * .5f));
      size_t length = strlen(link_name); bool usable = length >= 3 && length <= 24;
      igBeginDisabled(!usable);
      if (colored_action(save, true) && usable && run((social_command){.action = SOCIAL_PARTNER_LINK, .text = link_name})) link_editing = false;
      igEndDisabled();
      igSameLine(0, 8);
      if (igButton(reset, (ImVec2){0, 0}) && run((social_command){.action = SOCIAL_PARTNER_LINK, .text = ""})) link_editing = false;
      igSameLine(0, 8);
      if (igButton(cancel, (ImVec2){0, 0})) link_editing = false;
    }
    igPushTextWrapPos(0); igTextDisabled("%s", LocalizeText("TEXT_PARTNER_LINK_HINT")); igPopTextWrapPos();
  }

  // Level, rate, progress to the next level, coins and the 14-day payout window (backend partner_levels.go).
  if (d->partner_stats.has) {
    const typeof(d->partner_stats)* st = &d->partner_stats;
    igSpacing(); partner_heading("TEXT_PARTNER_STATS"); partner_new_bubble(d, "TEXT_PARTNER_STATS");
    char rate[24], line[400], a[16], b[16], c[16], e[16], f[16], g[16]; partner_usd(st->cents100, rate, sizeof(rate));
    {char head[160]; snprintf(head, sizeof(head), "%s  \xc2\xb7  ", partner_level_name(st->level)); snprintf(line, sizeof(line), LocalizeText("TEXT_PARTNER_RATE"), rate);
     ImVec2 hs, ls; igCalcTextSize(&hs, head, NULL, false, -1); igCalcTextSize(&ls, line, NULL, false, -1); igGetContentRegionAvail(&room);
     igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - hs.x - ls.x) * .5f)); igTextColored(partner_level_color(st->level), "%s", head); igSameLine(0, 0); igTextUnformatted(line, NULL);}
    igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_PARTNER_RATE_GROWTH"));igPopTextWrapPos();
    float progress = st->next_level[0] ? fminf(1, (float)st->verified / (float)(st->next_invites > 0 ? st->next_invites : 1)) : 1;
    if (st->next_level[0]) snprintf(line, sizeof(line), LocalizeText("TEXT_PARTNER_NEXT_LEVEL"), st->verified, st->next_invites, partner_level_name(st->next_level));
    else snprintf(line, sizeof(line), "%s", LocalizeText("TEXT_PARTNER_MAX_LEVEL"));
    igPushStyleColor_Vec4(ImGuiCol_PlotHistogram, (ImVec4){.24f, .55f, .99f, 1}); igProgressBar(progress, (ImVec2){-1, igGetFrameHeight() * .7f}, line); igPopStyleColor(1);
    {double shown = partner_coins_shown(d, false); if (partner_coins_dir) snprintf(a, sizeof(a), "%.1f", shown); else partner_coins_text(shown, a, sizeof(a));} partner_coins_text(d->self_partner_coins_earned, b, sizeof(b));
    snprintf(line, sizeof(line), "%s: %d   |   %s: %d   |   %s: %s   |   %s: %s", LocalizeText("WEB_PARTNER_VERIFIED_INVITES"), st->verified, LocalizeText("WEB_PARTNER_PENDING_INVITES"), st->pending, LocalizeText("WEB_PARTNER_COINS"), a, LocalizeText("WEB_PARTNER_EARNED"), b);
    centered_heading(line, (ImVec4){.85f, .9f, .95f, 1});
    {char worth[24]; partner_usd(st->worth_cents, worth, sizeof(worth)); snprintf(line, sizeof(line), LocalizeText("TEXT_PARTNER_WORTH"), worth); centered_heading(line, (ImVec4){.45f, .9f, .5f, 1});}
    partner_coins_text(st->from_invites, a, sizeof(a)); partner_coins_text(st->from_discord, b, sizeof(b)); partner_coins_text(st->from_streaming, c, sizeof(c)); partner_coins_text(st->from_levels, e, sizeof(e)); partner_coins_text(st->from_gifted, f, sizeof(f)); partner_coins_text(st->spent, g, sizeof(g));
    snprintf(line, sizeof(line), LocalizeText("TEXT_PARTNER_COINS_FROM"), a, b, c, e, f, g); igPushTextWrapPos(0); igTextDisabled("%s", line); igPopTextWrapPos();
    {char paid[24], limit[24]; partner_usd(st->window_paid, paid, sizeof(paid)); partner_usd(st->window_limit, limit, sizeof(limit)); snprintf(line, sizeof(line), LocalizeText("TEXT_PARTNER_WINDOW"), paid, limit);
     if (st->window_reset) { char stamp[32], more[96]; date_text(st->window_reset, stamp, sizeof(stamp)); snprintf(more, sizeof(more), LocalizeText("TEXT_PARTNER_WINDOW_RESET"), stamp); size_t n = strlen(line); snprintf(line + n, sizeof(line) - n, "  \xc2\xb7  %s", more); }
     igTextUnformatted(line, NULL);}
  }

  // The contract, then streaming (YouTube for now) with each check (backend partner_stream.go).
  partner_contract(d);
  if (d->partner_terms.stream_coins_per_hour) {
    igSpacing(); partner_heading("TEXT_PARTNER_STREAMING"); partner_new_bubble(d, "TEXT_PARTNER_STREAMING");
    char line[320], perhour[16]; partner_coins_text(partner_stream_rate(d, d->partner_stats.has ? d->partner_stats.level_index : 0), perhour, sizeof(perhour));
    snprintf(line, sizeof(line), LocalizeText("TEXT_PARTNER_STREAM_ABOUT"), perhour, d->partner_terms.stream_hours_per_day); igPushTextWrapPos(0); igTextDisabled("%s", line); igPopTextWrapPos();
    const typeof(d->partner_stream)* sr = &d->partner_stream;
    centered_heading(LocalizeText(sr->capped ? "TEXT_PARTNER_STREAM_CAPPED" : sr->earning ? "TEXT_PARTNER_STREAM_EARNING" : "TEXT_PARTNER_STREAM_PAUSED"), sr->earning ? (ImVec4){.45f, .9f, .5f, 1} : (ImVec4){1, .72f, .3f, 1});
    partner_check(sr->linked, LocalizeText("TEXT_PARTNER_STREAM_LINKED")); partner_check(sr->live, LocalizeText("TEXT_PARTNER_STREAM_LIVE"));
    partner_check(sr->title, LocalizeText("TEXT_PARTNER_STREAM_TITLE")); partner_check(sr->link, LocalizeText("TEXT_PARTNER_STREAM_LINK"));
    {char viewers[16]; snprintf(viewers, sizeof(viewers), "%.1f", sr->viewers); snprintf(line, sizeof(line), LocalizeText("TEXT_PARTNER_STREAM_VIEWERS"), viewers, d->partner_terms.stream_min_viewers); partner_check(sr->viewers_ok, line);}
    partner_check(sr->in_game, LocalizeText("TEXT_PARTNER_STREAM_GAME")); partner_check(sr->bot_off, LocalizeText("TEXT_PARTNER_STREAM_BOT"));
    partner_check(sr->focused, LocalizeText("TEXT_PARTNER_STREAM_FOCUS")); partner_check(sr->active, LocalizeText("TEXT_PARTNER_STREAM_ACTIVE")); partner_check(sr->real_input, LocalizeText("TEXT_PARTNER_STREAM_INPUT"));
    snprintf(line, sizeof(line), LocalizeText("TEXT_PARTNER_STREAM_TODAY"), sr->today / 60, (sr->cap ? sr->cap : d->partner_terms.stream_hours_per_day * 3600) / 60); igTextDisabled("%s", line);
  }

  // Redeem: an amount of coins for money at the partner's level, or the non-cash items (backend partner_levels.go).
  igSpacing(); partner_heading("TEXT_PARTNER_REDEEM");
  const social_report* open_ticket = NULL;
  for (size_t i = 0; i < d->report_count; i++) if (d->reports[i].payout && d->reports[i].reporter == d->self_id && !d->reports[i].closed) open_ticket = &d->reports[i];
  {static int amount = 50; static bool confirming; static double minimum_error_until; int minimum = d->partner_terms.min_redeem > 50 ? d->partner_terms.min_redeem : 50, have = (int)floor(d->self_partner_coins);
   int rate = d->partner_stats.has ? d->partner_stats.cents100 : (d->partner_terms.level_count ? d->partner_terms.levels[0].cents100 : 0);
   char line[200], money[24];
   bool blocked = open_ticket || have < minimum;
   igGetContentRegionAvail(&room); float field = 180; igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - field) * .5f)); igSetNextItemWidth(field);
   igBeginDisabled(spectator || open_ticket != NULL);
   if (igInputInt("##partner_redeem_coins", &amount, 10, 50, 0)) { confirming = false; minimum_error_until = 0; }
   igEndDisabled();
   snprintf(money, sizeof(money), "%.2f USD", floor((double)amount * rate / 100) / 100); snprintf(line, sizeof(line), LocalizeText("TEXT_PARTNER_REDEEM_RESULT"), amount, money); centered_heading(line, (ImVec4){.45f, .9f, .5f, 1});
   if (!spectator && confirming && !blocked && amount >= minimum && amount <= have) {
     const char* yes = LocalizeLabel("TEXT_YES"); const char* no = LocalizeLabel("TEXT_NO");
     igGetContentRegionAvail(&room); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - action_width(yes) - action_width(no) - 8) * .5f));
     if (colored_action(yes, true)) { ui_settings_mark_seen("TEXT_PARTNER_STATS"); run((social_command){.action = SOCIAL_PARTNER_REDEEM, .value = amount}); confirming = false; }
     igSameLine(0, 8); if (igButton(no, (ImVec2){0, 0})) confirming = false;
   } else {
     const char* label = LocalizeLabel("TEXT_PARTNER_REDEEM_MONEY");
     igGetContentRegionAvail(&room); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - action_width(label)) * .5f));
     igBeginDisabled(spectator || open_ticket || (amount >= minimum && (have < minimum || amount > have)));
     if (colored_action(label, true)) { if(amount < minimum) minimum_error_until=igGetTime()+2; else confirming=true; }
     igEndDisabled();
     if(!spectator && minimum_error_until > igGetTime()) {
       igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.35f,.35f,1});igSetTooltip(LocalizeText("TEXT_PARTNER_REDEEM_MIN"),minimum);igPopStyleColor(1);
     } else if (blocked && igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) { if (open_ticket) igSetTooltip("%s", LocalizeText("TEXT_PARTNER_ONE_AT_A_TIME")); else igSetTooltip(LocalizeText("TEXT_PARTNER_REDEEM_MIN"), minimum); }
   }
  }
  // Item, price and purchase action have stable columns across every reward.
  if (d->partner_terms.item_count) {
    igSpacing(); partner_heading("TEXT_PARTNER_ITEMS"); partner_new_bubble(d, "TEXT_PARTNER_PURCHASE_CONFIRM");
    if(igBeginTable("##partner_shop",3,ImGuiTableFlags_SizingStretchProp|ImGuiTableFlags_NoSavedSettings,(ImVec2){0,0},0)) {
      igTableSetupColumn("Item",ImGuiTableColumnFlags_WidthStretch,1,0);
      igTableSetupColumn("Price",ImGuiTableColumnFlags_WidthStretch,.5f,0);
      igTableSetupColumn("Buy",ImGuiTableColumnFlags_WidthFixed,action_width(LocalizeText("TEXT_STORE_BUY")),0);
      for(int k=0;k<d->partner_terms.item_count;k++) {
        char title[160],price[96];partner_item_title(d,k,title,sizeof(title));
        snprintf(price,sizeof(price),LocalizeText("TEXT_PARTNER_ITEM_PRICE"),d->partner_terms.items[k].coins);
        igPushID_Int(k);igTableNextRow(0,igGetFrameHeightWithSpacing());igTableSetColumnIndex(0);
        igAlignTextToFramePadding();
        partner_item_icon(!strcmp(d->partner_terms.items[k].kind,"qp"));
        igSameLine(0,8);igPushTextWrapPos(0);igTextUnformatted(title,NULL);igPopTextWrapPos();
        igTableSetColumnIndex(1);igAlignTextToFramePadding();igTextUnformatted(price,NULL);
        igTableSetColumnIndex(2);igBeginDisabled(spectator || d->self_partner_coins<d->partner_terms.items[k].coins);
        if (spectator) {
          igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.28f, .28f, .28f, 1});
          igButton(LocalizeLabel("TEXT_STORE_BUY"), (ImVec2){0, 0});
          igPopStyleColor(1);
        } else if(colored_action(LocalizeLabel("TEXT_STORE_BUY"),true)){igOpenPopup_Str("##partner_purchase",0);ui_settings_mark_seen("TEXT_PARTNER_PURCHASE_CONFIRM");ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);partner_buy_from=(ImVec2){(lo.x+hi.x)*.5f,(lo.y+hi.y)*.5f};}
        igEndDisabled();
        if(!spectator && igBeginPopupModal("##partner_purchase",NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoTitleBar)) {
          igTextUnformatted(LocalizeText("TEXT_PARTNER_PURCHASE_CONFIRM"),NULL);igSeparator();
          igTextUnformatted(title,NULL);igTextUnformatted(price,NULL);igSpacing();
          igBeginDisabled(d->self_partner_coins<d->partner_terms.items[k].coins);
          if(colored_action(LocalizeLabel("TEXT_PARTNER_PURCHASE_CONFIRM"),true)) {
            if(run((social_command){.action=SOCIAL_PARTNER_REDEEM,.code=d->partner_terms.items[k].kind,.value=1})){ui_settings_mark_seen("TEXT_PARTNER_STATS");reward_fx_sent_at(SOCIAL_PARTNER_REDEEM,reward_fx_partner_kind(d->partner_terms.items[k].kind),false,partner_buy_from);igCloseCurrentPopup();}
          }
          igEndDisabled();igSameLine(0,8);
          if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))igCloseCurrentPopup();
          igEndPopup();
        }
        igPopID();
      }
      igEndTable();
    }
  }
  // The open redemption, a click away.
  if (open_ticket) {
    char label[96]; snprintf(label, sizeof(label), LocalizeText("TEXT_PARTNER_OPEN_TICKET"), open_ticket->id);
    igGetContentRegionAvail(&room); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - action_width(label)) * .5f));
    igBeginDisabled(spectator);
    if (application_button(label, unread_chat(d, SOCIAL_TICKET, open_ticket->id))) { ticket_id = open_ticket->id; raise_window(&ticket_open); ticket_input[0] = 0; }
    igEndDisabled();
    partner_help(LocalizeText("TEXT_PARTNER_ONE_AT_A_TIME"));
  }
  partner_help(LocalizeText("TEXT_PARTNER_REDEEM_ABOUT"));

  // The redemptions: each ticket, its schedule (over the 14-day limit: when it is due, why, and instant payment), its
  // chat, and the confirmation that closes it (backend partner_payout.go).
  bool any = false, redemption_table = false; time_t now = time(NULL); social_id receivable = 0;
  for (size_t i = 0; i < d->report_count; i++) {
    const social_report* r = &d->reports[i];
    if (!r->payout || r->reporter != d->self_id) continue;
    if (!any) {
      partner_heading("TEXT_PARTNER_REDEMPTIONS"); any = true;
      redemption_table = igBeginTable("##partner_redemptions", 3, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings, (ImVec2){0, 0}, 0);
      if (!redemption_table) break;
      igTableSetupColumn("Details", ImGuiTableColumnFlags_WidthStretch, 1, 0);
      igTableSetupColumn("Status", ImGuiTableColumnFlags_WidthStretch, .55f, 0);
      igTableSetupColumn("Chat", ImGuiTableColumnFlags_WidthFixed, action_width(LocalizeText("TEXT_TICKET_CHAT_661A6466")) + 12, 0);
    }
    igTableNextRow(0, igGetFrameHeightWithSpacing()); igTableSetColumnIndex(0);
    igPushID_Int((int)r->id);
    char line[200]; snprintf(line, sizeof(line), LocalizeText("TEXT_PARTNER_REDEMPTION_LINE"), r->id, r->payout_coins, r->payout_cents / 100.0);
    if (r->payout_level[0]) { size_t n = strlen(line); snprintf(line + n, sizeof(line) - n, "  \xc2\xb7  %s", partner_level_name(r->payout_level)); }
    igAlignTextToFramePadding(); igPushTextWrapPos(0); igTextUnformatted(line, NULL); igPopTextWrapPos();
    bool scheduled = !r->closed && r->payout_due > now;
    char state[160];
    if (r->payout_withheld && !r->closed) snprintf(state, sizeof(state), "%s", LocalizeText("TEXT_PARTNER_WITHHELD"));
    else if (scheduled) { char stamp[32]; date_text(r->payout_due, stamp, sizeof(stamp)); snprintf(state, sizeof(state), LocalizeText("TEXT_PARTNER_SCHEDULED"), stamp); }
    else snprintf(state, sizeof(state), "%s", LocalizeText(r->closed ? "TEXT_PARTNER_PAID" : "TEXT_PARTNER_AWAITING"));
    igTableSetColumnIndex(1);
    igAlignTextToFramePadding();
    igPushTextWrapPos(0);
    igTextColored(r->closed ? (ImVec4){.4f, 1, .5f, 1} : r->payout_withheld ? (ImVec4){1, .4f, .4f, 1} : (ImVec4){1, .72f, .3f, 1}, "%s", state);
    igPopTextWrapPos();
    if (scheduled) info_icon(LocalizeText("TEXT_PARTNER_SCHEDULED_WHY"));
    if (r->payout_instant == 1) { igTextWrapped("%s", LocalizeText("TEXT_PARTNER_INSTANT_ASKED")); }
    else if (r->payout_instant == 2) { igTextColored((ImVec4){.4f, 1, .5f, 1}, "%s", LocalizeText("TEXT_PARTNER_INSTANT_OK")); }
    else if (r->payout_instant == 3) { char no[200]; snprintf(no, sizeof(no), LocalizeText("TEXT_PARTNER_INSTANT_NO"), r->payout_instant_reason); igPushTextWrapPos(0); igTextColored((ImVec4){1, .45f, .45f, 1}, "%s", no); igPopTextWrapPos(); }
    else if (scheduled && !r->payout_withheld) {
      igBeginDisabled(spectator);
      if (igButton(LocalizeLabel("TEXT_PARTNER_INSTANT"), (ImVec2){0, 0})) run((social_command){.action = SOCIAL_PARTNER_INSTANT, .item_id = r->id});
      igEndDisabled();
    }
    igTableSetColumnIndex(2);
    ImVec2 chat_room; igGetContentRegionAvail(&chat_room);
    igSetCursorPosX(igGetCursorPosX() + fmaxf(0, chat_room.x - action_width(LocalizeText("TEXT_TICKET_CHAT_661A6466"))));
    igBeginDisabled(spectator);
    if (application_button(LocalizeText("TEXT_TICKET_CHAT_661A6466"), unread_chat(d, SOCIAL_TICKET, r->id))) { ticket_id = r->id; raise_window(&ticket_open); ticket_input[0] = 0; }
    igEndDisabled();
    if (!r->closed && !r->payout_withheld && !receivable) receivable = r->id;
    igPopID();
  }
  if (redemption_table) igEndTable();
  // Confirming the money arrived closes the open ticket (one at a time): centred below the list, green, a size up,
  // with a check mark; asked once more before it is sent.
  if (receivable) {
    igBeginDisabled(spectator);
    static social_id confirm_paid; char label[160];
    igSpacing(); igPushID_Int((int)receivable); igPushFont(igGetFont(), igGetFontSize() * 1.15f); igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding, (ImVec2){16, 8});
    if (!spectator && confirm_paid == receivable) {
      snprintf(label, sizeof(label), "\uea10  %s", LocalizeText("TEXT_PARTNER_RECEIVED_CONFIRM"));
      center_row(action_width(label) + igGetStyle()->ItemSpacing.x + action_width(LocalizeText("TEXT_CANCEL_19766ED6")));
      if (colored_action(label, true)) { run((social_command){.action = SOCIAL_PARTNER_CONFIRM_PAID, .item_id = receivable}); confirm_paid = 0; }
      igSameLine(0, -1); if (igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"), (ImVec2){0, 0})) confirm_paid = 0;
    } else {
      snprintf(label, sizeof(label), "\uea10  %s###received", LocalizeText("TEXT_PARTNER_RECEIVED"));
      center_row(action_width(label));
      if (colored_action(label, true)) confirm_paid = receivable;
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_PARTNER_RECEIVED_TOOLTIP"));
    }
    igPopStyleVar(1); igPopFont(); igPopID(); igEndDisabled(); igSpacing();
  }
  // The invites, below the rewards: how many are pending and verified, the coins, and every account made with the
  // code as a profile card (as in a clan's member list), with when it was made and whether it is verified yet.
  int pending = 0, verified = 0;
  for (size_t i = 0; i < d->partner_invite_count; i++) { if (d->partner_invites[i].verified) verified++; else if (!d->partner_invites[i].flagged) pending++; }
  partner_heading("TEXT_PARTNER_INVITES");partner_new_bubble(d, "TEXT_PARTNER_CLAIM");
 {char a[16],b[16],bonus[400];partner_coins_text(d->partner_terms.coins_per_invite,a,sizeof(a));partner_coins_text(d->partner_terms.discord_bonus_halves/2.0,b,sizeof(b));snprintf(bonus,sizeof(bonus),LocalizeText("WEB_PARTNER_HELP_COINS"),a,b);igPushTextWrapPos(0);igTextDisabled("%s",bonus);igPopTextWrapPos();}
  {char line[160]; snprintf(line, sizeof(line), LocalizeText("TEXT_PARTNER_COUNTS"), pending, verified, partner_coins_shown(d, false), d->self_partner_coins_earned);
   centered_heading(line, partner_coins_dir > 0 ? (ImVec4){.45f, 1, .55f, 1} : partner_coins_dir < 0 ? (ImVec4){1, .45f, .45f, 1} : (ImVec4){.9f, .94f, 1, 1});}
  static social_id invite_owner; static size_t invite_limit=10,discord_limit=10;
  if(invite_owner!=d->self_id){invite_owner=d->self_id;invite_limit=discord_limit=10;}
  double claimable=0;
  for(size_t i=0;i<d->partner_invite_count;i++)if(d->partner_invites[i].verified&&!d->partner_invites[i].flagged)claimable+=d->partner_invites[i].claimable;
  partner_claim_all(d,"TEXT_PARTNER_CLAIM_ALL",SOCIAL_PARTNER_CLAIM,claimable>0);
  if (partner_has_weekly_play(d)) {
    igTextUnformatted(LocalizeText("TEXT_PARTNER_WEEKLY_TITLE"),NULL);
    partner_new_bubble(d, "TEXT_PARTNER_WEEKLY_PLAY");
    igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_PARTNER_WEEKLY_PLAY"));igPopTextWrapPos();
  }
  if (!d->partner_invite_count) centered_heading(LocalizeText("TEXT_PARTNER_NO_INVITES"), muted);
  igPushID_Str("partner_invite_cards");
  for(size_t i=0;i<d->partner_invite_count&&i<invite_limit;i++) {
    const typeof(d->partner_invites[0])* invite=&d->partner_invites[i];
    const social_profile* p=social_get_profile(d,invite->user);
    social_profile fallback={.id=invite->user,.avatar_color={.25f,.4f,.55f}};
    if(!p){snprintf(fallback.name,sizeof(fallback.name),"#%u",invite->user);p=&fallback;}
    char stamp[32],subtitle[160];date_text(invite->created_at,stamp,sizeof(stamp));
    snprintf(subtitle,sizeof(subtitle),LocalizeText("TEXT_PARTNER_JOINED"),stamp);
    igPushID_Int((int)invite->user);
    ImVec2 pos,available;igGetCursorScreenPos(&pos);igGetContentRegionAvail(&available);
    member_controls_width=24;bool clicked=user_card(d,p,subtitle);member_controls_width=0;
    bool denied=invite->denied;
    partner_status_dot((ImVec2){pos.x+available.x-14,pos.y+13},denied?0xff5555ee:invite->verified?0xff66dd66:0xff3399ff,denied?"TEXT_PARTNER_INVITE_DENIED":invite->verified?"TEXT_PARTNER_VERIFIED":"TEXT_PARTNER_REVIEW_VERIFYING");
    if (invite->weekly_play_target>0) {
      char progress[96];
      snprintf(progress,sizeof(progress),LocalizeText("TEXT_PARTNER_WEEKLY_PROGRESS"),invite->weekly_play_seconds/60,invite->weekly_play_target/60);
      const char* label=LocalizeLabel(invite->weekly_play_claimed?"TEXT_ANNOUNCE_CLAIMED":"TEXT_ANNOUNCE_CLAIM");
      float width=fmaxf(1,available.x-action_width(label)-igGetStyle()->ItemSpacing.x);
      igProgressBar((float)invite->weekly_play_seconds/invite->weekly_play_target,(ImVec2){width,igGetFrameHeight()},progress);
      igSameLine(0,-1);
      igBeginDisabled(spectator || invite->weekly_play_claimed||invite->weekly_play_seconds<invite->weekly_play_target);
      if (igButton(label,(ImVec2){0,0})&&run((social_command){.action=SOCIAL_PARTNER_CLAIM,.user_id=invite->user,.item_id=invite->weekly_play_week,.code="weekly-play"}))
        ui_settings_mark_seen("TEXT_PARTNER_WEEKLY_PLAY");
      igEndDisabled();
      igSpacing();
    }
    igPopID();if(clicked)open_profile(invite->user);
  }
  igPopID();
  if(invite_limit<d->partner_invite_count&&partner_center_button("##partner_invites_more",LocalizeText("TEXT_LOAD_MORE")))invite_limit+=10;
 igSpacing();partner_heading("TEXT_PARTNER_DISCORD_REWARDS");partner_new_bubble(d, "TEXT_PARTNER_DISCORD_REWARDS");
 igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_PARTNER_DISCORD_RULES"));igPopTextWrapPos();
 igPushID_Str("partner_discord");
 if(d->partner_discord_url[0]) {
   centered_heading(d->partner_discord_url, igGetStyle()->Colors[ImGuiCol_Text]);
 }
 const char* discord_action=LocalizeLabel(d->partner_discord_url[0]?"TEXT_COPY_MESSAGE":"TEXT_PARTNER_DISCORD_LINK");
 igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-action_width(discord_action))*.5f));
 igBeginDisabled(spectator && !d->partner_discord_url[0]);
 if(igButton(discord_action,(ImVec2){0,0})) {
   if(d->partner_discord_url[0])igSetClipboardText(d->partner_discord_url);
   else {ui_settings_mark_seen("TEXT_PARTNER_DISCORD_REWARDS");run((social_command){.action=SOCIAL_PARTNER_DISCORD_LINK});}
 }
 igEndDisabled();
 igPopID();
 int ready_discord=0;
 for(size_t i=0;i<d->partner_discord_invite_count;i++)if(d->partner_discord_invites[i].qualified&&!d->partner_discord_invites[i].claimed)ready_discord++;
 int group=d->partner_terms.discord_group_size>0?d->partner_terms.discord_group_size:5;
 partner_claim_all(d,"TEXT_PARTNER_DISCORD_CLAIM_ALL",SOCIAL_PARTNER_DISCORD_CLAIM,ready_discord>=group);
 igPushID_Str("partner_discord_cards");
 for(size_t i=0;i<d->partner_discord_invite_count&&i<discord_limit;i++) {
   const typeof(d->partner_discord_invites[0])* member=&d->partner_discord_invites[i];
   igPushID_Str(member->user);
   ImVec2 pos,available;igGetCursorScreenPos(&pos);igGetContentRegionAvail(&available);
   // Outlined card: avatar top-left; display name level with the avatar's top, the @handle smaller under it,
   // and the progress line starting below the avatar's bottom edge (still right of it, never under it).
   const float pad=10,radius=20,font=igGetFontSize(),small=font*.85f;
   float avatar_bottom=pos.y+pad+radius*2,status_y=fmaxf(avatar_bottom+2,pos.y+pad+font+2+small+2);
   float height=status_y-pos.y+font+pad;ImDrawList* draw=igGetWindowDrawList();
   // The member's Discord dummy (the one the Global chat bridge posts from): the card opens its profile.
   bool open=member->ghost&&social_get_profile(d,member->ghost);
   bool clicked=false,hovered=false;
   if(open){clicked=igInvisibleButton("##discord_card",(ImVec2){available.x,height},0);hovered=igIsItemHovered(0);if(hovered)igSetMouseCursor(ImGuiMouseCursor_Hand);}
   else igDummy((ImVec2){available.x,height});
   ImVec2 card_max={pos.x+available.x,pos.y+height};
   ImDrawList_AddRectFilled(draw,pos,card_max,igGetColorU32_Col(hovered?ImGuiCol_FrameBgHovered:ImGuiCol_ChildBg,1),6,0);
   ImDrawList_AddRect(draw,pos,card_max,igGetColorU32_Col(hovered?ImGuiCol_ButtonHovered:ImGuiCol_Border,1),6,0,1);
   ImVec2 center={pos.x+pad+radius,pos.y+pad+radius};
   if(!member->avatar[0]||!gif_avatar_draw(member->avatar,center,radius)) {
     social_profile fallback={.avatar_color={.35f,.4f,.75f}};snprintf(fallback.name,sizeof(fallback.name),"%s",member->display_name[0]?member->display_name:member->name);bool saved_presence=avatar_hide_presence;avatar_hide_presence=true;draw_avatar(d,&fallback,center,radius);avatar_hide_presence=saved_presence;
   }
   float text_x=pos.x+pad+radius*2+12;
   ImDrawList_PushClipRect(draw,(ImVec2){text_x,pos.y},(ImVec2){card_max.x-30,card_max.y},true);
   ImDrawList_AddText_Vec2(draw,(ImVec2){text_x,pos.y+pad},igGetColorU32_Col(ImGuiCol_Text,1),member->display_name[0]?member->display_name:member->name,NULL);
   char handle[128];snprintf(handle,sizeof(handle),"@%s",member->name[0]?member->name:member->user);
   ImDrawList_AddText_FontPtr(draw,igGetFont(),small,(ImVec2){text_x,pos.y+pad+font+2},igGetColorU32_Col(ImGuiCol_TextDisabled,1),handle,NULL,0,NULL);
   char progress[200];int days=(int)fmax(0,fmin(3,difftime(time(NULL),member->joined)/86400));
   snprintf(progress,sizeof(progress),LocalizeText("TEXT_PARTNER_DISCORD_PROGRESS"),member->messages,days);
   ImDrawList_AddText_Vec2(draw,(ImVec2){text_x,status_y},igGetColorU32_Col(ImGuiCol_TextDisabled,1),progress,NULL);ImDrawList_PopClipRect(draw);
   igSpacing();
   if(member->rejoined)partner_status_dot((ImVec2){pos.x+available.x-14,pos.y+13},0xff5555ee,"TEXT_PARTNER_DISCORD_REJOINED");
   else partner_status_dot((ImVec2){pos.x+available.x-14,pos.y+13},member->qualified||member->claimed?0xff66dd66:0xff3399ff,member->qualified||member->claimed?"TEXT_PARTNER_VERIFIED":"TEXT_PARTNER_REVIEW_VERIFYING");
   if(clicked)open_profile(member->ghost);
   igPopID();
 }
 igPopID();
 if(!d->partner_discord_invite_count)centered_heading(LocalizeText("TEXT_PARTNER_DISCORD_EMPTY"),(ImVec4){.65f,.7f,.75f,1});
 if(discord_limit<d->partner_discord_invite_count&&partner_center_button("##partner_discord_more",LocalizeText("TEXT_LOAD_MORE")))discord_limit+=10;
}
// Admins: every partner's invites in tabs (suspicious, verifying, verified, voided) with the reasons, Clear / Void, and
// ending a partnership for abuse with a reason. Partners an admin may not consult are not listed (backend).
static void partner_review_admin(const social_snapshot* d) {
  static int tab; static social_id ending; static char why[128];
  static const char* const keys[] = {"suspicious", "verifying", "verified", "voided"};
  static const char* const labels[] = {"TEXT_PARTNER_REVIEW_SUSPICIOUS", "TEXT_PARTNER_REVIEW_VERIFYING", "TEXT_PARTNER_REVIEW_VERIFIED", "TEXT_PARTNER_REVIEW_VOIDED"};
  static const char* const reasons[] = {"TEXT_PARTNER_REASON_DEVICE", "TEXT_PARTNER_REASON_CLUSTER", "TEXT_PARTNER_REASON_NETWORK", "TEXT_PARTNER_REASON_BURST", "TEXT_PARTNER_REASON_LOWPLAY", "TEXT_PARTNER_REASON_GONE"};
  igSpacing(); partner_heading("TEXT_PARTNER_REVIEW"); partner_new_bubble(d, "TEXT_PARTNER_REVIEW");
  // The tabs, centred, each with its count.
  {char text[4][64]; float width = 0;
   for (int t = 0; t < 4; t++) { int n = 0; for (size_t i = 0; i < d->partner_review_count; i++) n += !strcmp(d->partner_reviews[i].status, keys[t]); snprintf(text[t], sizeof(text[t]), "%s (%d)###review_tab%d", LocalizeText(labels[t]), n, t); width += action_width(text[t]) + 6; }
   ImVec2 room; igGetContentRegionAvail(&room); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - width) * .5f));
   for (int t = 0; t < 4; t++) {
     if (t) igSameLine(0, 6);
     const bool selected = t == tab;
     if (selected) igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.11f, .31f, .54f, 1});
     const bool clicked = igButton(text[t], (ImVec2){0, 0});
     if (selected) igPopStyleColor(1);
     if (clicked) {
       tab = t;
       ui_settings_mark_seen("TEXT_PARTNER_REVIEW");
     }
   }}
  bool shown = false;
  for (size_t i = 0; i < d->partner_review_count; i++) {
    const typeof(d->partner_reviews[0])* r = &d->partner_reviews[i];
    if (strcmp(r->status, keys[tab])) continue;
    shown = true; igPushID_Int((int)r->user); admin_card_begin("partner_review");
    user_link(d, r->user, name_of(d, r->user)); char stamp[32]; date_text(r->created, stamp, sizeof(stamp)); igSameLine(0, 10); igTextDisabled("%s", stamp);
    {char line[160]; snprintf(line, sizeof(line), LocalizeText("TEXT_PARTNER_REVIEW_PARTNER"), name_of(d, r->partner)); igTextDisabled("%s", line);}
    if (r->reasons) {
      char line[400]; size_t n = (size_t)snprintf(line, sizeof(line), LocalizeText("TEXT_PARTNER_REVIEW_SCORE"), r->score);
      for (int k = 0; k < 6 && n < sizeof(line); k++) if (r->reasons & (1 << k)) n += (size_t)snprintf(line + n, sizeof(line) - n, "  \xc2\xb7  %s", LocalizeText(reasons[k]));
      igPushTextWrapPos(0); igTextColored((ImVec4){1, .72f, .3f, 1}, "%s", line); igPopTextWrapPos();
    }
    if (strcmp(r->status, "voided") && r->reasons && (!strcmp(r->status, "suspicious") || !r->cleared)) { if (colored_action(LocalizeLabel("TEXT_PARTNER_REVIEW_CLEAR"), true)) { ui_settings_mark_seen("TEXT_PARTNER_REVIEW"); run((social_command){.action = SOCIAL_PARTNER_REVIEW, .user_id = r->user, .value = 1}); } igSameLine(0, 8); }
    if (strcmp(r->status, "voided")) { if (colored_action(LocalizeLabel("TEXT_PARTNER_REVIEW_VOID"), false)) { ui_settings_mark_seen("TEXT_PARTNER_REVIEW"); run((social_command){.action = SOCIAL_PARTNER_REVIEW, .user_id = r->user, .value = 2}); } igSameLine(0, 8); }
    if (ending == r->partner) {
      igSetNextItemWidth(220); igInputTextWithHint("##terminate_reason", LocalizeText("TEXT_PARTNER_TERMINATE_REASON"), why, sizeof(why), 0, NULL, NULL); igSameLine(0, 8);
      igBeginDisabled(!why[strspn(why, " ")]);
      if (colored_action(LocalizeLabel("TEXT_PARTNER_REVIEW_TERMINATE"), false) && run((social_command){.action = SOCIAL_PARTNER_REVIEW, .user_id = r->partner, .value = 3, .text = why})) { ending = 0; why[0] = 0; }
      igEndDisabled(); igSameLine(0, 8); if (igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"), (ImVec2){0, 0})) ending = 0;
    } else if (igButton(LocalizeLabel("TEXT_PARTNER_REVIEW_TERMINATE"), (ImVec2){0, 0})) { ending = r->partner; why[0] = 0; }
    admin_card_end(); igPopID();
  }
  if (!shown) centered_heading(LocalizeText("TEXT_PARTNER_REVIEW_EMPTY"), (ImVec4){.65f, .7f, .75f, 1});
}

// The admins' tab: the partner requests (with why), and the partners there are.
static void partner_admin(const social_snapshot* d) {
  static char reason[128]; static social_id reason_for; bool any = false;
  partner_heading("TEXT_PARTNER_REQUESTS");
  for (size_t i = 0; i < d->request_count; i++) {
    const social_request* q = &d->requests[i]; const social_profile* asking = social_get_profile(d, q->actor_id);
    // An admin's own request is another admin's to decide; a developer may decide their own.
    const social_profile* self = social_get_profile(d, d->self_id);
    if (q->type != SOCIAL_PARTNER_REQUEST || (q->actor_id == d->self_id && (!self || self->community_role < 3)) || !asking) continue;
    any = true; igPushID_Int((int)q->id); admin_card_begin("partner_request");
    user_link(d, asking->id, name_of(d, asking->id)); igSameLine(0, 8); igTextDisabled("@%s", asking->handle);
    char stamp[32]; date_text(q->created_at, stamp, sizeof(stamp)); igSameLine(0, 12); igTextDisabled("%s", stamp);
    igPushTextWrapPos(0); igTextWrapped("%s", q->reason); igPopTextWrapPos();
    char* typed = reason_for == q->id ? reason : ""; char local[128]; snprintf(local, sizeof(local), "%s", typed);
    igSetNextItemWidth(-1);
    if (igInputTextWithHint("##partner_reason", LocalizeText("TEXT_HANDLE_DENY_REASON"), local, sizeof(local), 0, NULL, NULL)) { reason_for = q->id; snprintf(reason, sizeof(reason), "%s", local); }
    if (colored_action(LocalizeLabel("TEXT_ACCEPT_89713B9C"), true)) run((social_command){.action = SOCIAL_ACCEPT_REQUEST, .item_id = q->id});
    igSameLine(0, -1); bool has_reason = reason_for == q->id && reason[strspn(reason, " ")];
    igBeginDisabled(!has_reason);
    if (colored_action(LocalizeLabel("TEXT_DENY_05A2D733"), false) && run((social_command){.action = SOCIAL_REJECT_REQUEST, .item_id = q->id, .text = reason})) { reason[0] = 0; reason_for = 0; }
    igEndDisabled();
    if (!has_reason && igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", LocalizeText("TEXT_HANDLE_DENY_NEEDS_REASON"));
    admin_card_end(); igPopID();
  }
  if (!any) centered_heading(LocalizeText("TEXT_PARTNER_REQUESTS_NONE"), (ImVec4){.65f, .7f, .75f, 1});
  partner_review_admin(d);
  partner_heading("TEXT_PARTNERS");
  for (size_t i = 0; i < d->partner_count; i++) {
    const social_profile* p = social_get_profile(d, d->partners[i]);
    if (!p) continue;
    igPushID_Int((int)p->id);
    igAlignTextToFramePadding(); user_link(d, p->id, name_of(d, p->id)); igSameLine(0, 8); igTextDisabled("@%s", p->handle);
    igSameLine(0, -1);
    static social_id ending;
    if (ending == p->id) {
      if (colored_action(LocalizeLabel("TEXT_PARTNER_END_CONFIRM"), false)) { run((social_command){.action = SOCIAL_SET_PARTNER, .user_id = p->id, .value = 0}); ending = 0; }
      igSameLine(0, -1); if (igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"), (ImVec2){0, 0})) ending = 0;
    } else if (igButton(LocalizeLabel("TEXT_PARTNER_END"), (ImVec2){0, 0})) ending = p->id;
    igPopID();
  }
  if (!d->partner_count) centered_heading(LocalizeText("TEXT_PARTNERS_NONE"), (ImVec4){.65f, .7f, .75f, 1});
}

// The Partner Program on a page of its own, over the whole game window (from the Partner Program tab's Open Partner
// Program button): Back and the title on top, a row of figures, the sections down the left to jump to, and the
// same content as the tab in a comfortable column. Esc or Back closes it.
static void partner_stat_card(const char* value, const char* label, ImVec4 color, float width, bool coins) {
  igPushStyleColor_Vec4(ImGuiCol_ChildBg, igGetStyle()->Colors[ImGuiCol_ChildBg]); igPushStyleVar_Float(ImGuiStyleVar_ChildRounding, 8);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding, ui_social_window_padding((ImVec2){12, 10}));
  igPushID_Str(label);
  if (ui_social_begin_child("card", (ImVec2){width, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding, 0)) {
    ImVec2 room, size; igGetContentRegionAvail(&room);
    igPushFont(igGetFont(), igGetFontSize() * 1.6f); igCalcTextSize(&size, value, NULL, false, -1);
    igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - size.x) * .5f)); igTextColored(color, "%s", value); if (coins) partner_coins_arrows(); igPopFont();
    igCalcTextSize(&size, label, NULL, false, -1);
    igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - size.x) * .5f)); igTextDisabled("%s", label);
  }
  igEndChild(); igPopID(); igPopStyleVar(2); igPopStyleColor(1);
}
// Wrapped rows keep translated labels inside the sidebar at every UI font size.
static bool partner_nav_row(const social_snapshot* d, const char* key, bool selected) {
  ImVec2 room, text, at; igGetContentRegionAvail(&room); igGetCursorScreenPos(&at);
  const char* discovery=!strcmp(key,"TEXT_PARTNER_CONTRACT")?"TEXT_PARTNER_REFRESH":!strcmp(key,"TEXT_PARTNER_INVITES")?"TEXT_PARTNER_CLAIM_ALL":!strcmp(key,"TEXT_PARTNER_DISCORD_REWARDS")?"TEXT_PARTNER_DISCORD_CLAIM_ALL":!strcmp(key,"TEXT_PARTNER_ITEMS")?"TEXT_PARTNER_PURCHASE_CONFIRM":NULL;
  if (!strcmp(key,"TEXT_PARTNER_INVITES")&&partner_has_weekly_play(d)&&!ui_settings_seen("TEXT_PARTNER_WEEKLY_PLAY"))
    discovery="TEXT_PARTNER_WEEKLY_PLAY";
  bool fresh=!d->partner_spectator&&discovery&&!ui_settings_seen(discovery);
  float wrap = fmaxf(1, room.x - 24 - (fresh?ui_settings_new_bubble_width()+8:0));
  const char* label = LocalizeText(key); igCalcTextSize(&text, label, NULL, false, wrap);
  float height = fmaxf(igGetFrameHeight() + 8, text.y + 16);
  igPushID_Str(key);
  bool clicked = igInvisibleButton("##section", (ImVec2){room.x, height}, 0);
  bool hovered = igIsItemHovered(0);
  ImDrawList* draw = igGetWindowDrawList();
  if (selected || hovered) ImDrawList_AddRectFilled(draw, at, (ImVec2){at.x + room.x, at.y + height}, igGetColorU32_Col(selected ? ImGuiCol_Header : ImGuiCol_HeaderHovered, 1), 6, 0);
  if (selected) ImDrawList_AddRectFilled(draw, (ImVec2){at.x, at.y + 6}, (ImVec2){at.x + 3, at.y + height - 6}, igGetColorU32_Col(ImGuiCol_CheckMark, 1), 2, 0);
  ImDrawList_AddText_FontPtr(draw, igGetFont(), igGetFontSize(), (ImVec2){at.x + 12, at.y + (height - text.y) * .5f}, igGetColorU32_Col(ImGuiCol_Text, 1), label, NULL, wrap, NULL);
  if(fresh)ui_settings_new_bubble_for(at.x+room.x-ui_settings_new_bubble_width()-6,at.y+(height-igGetTextLineHeight())*.5f,igGetTextLineHeight(),discovery);
  if (hovered) igSetMouseCursor(ImGuiMouseCursor_Hand);
  igPopID();
  return clicked;
}
// The tour of the Partner Program page (ui/tour.c).
static const tour_step partner_tour[] = {
  {"welcome", "TEXT_TOUR_PARTNER_WELCOME", "TEXT_TOUR_PARTNER_WELCOME_BODY", {NULL}},
  {"stats", "TEXT_TOUR_PARTNER_STATS", "TEXT_TOUR_PARTNER_STATS_BODY", {"partner.stats"}},
  {"nav", "TEXT_TOUR_PARTNER_NAV", "TEXT_TOUR_PARTNER_NAV_BODY", {"partner.nav"}},
  {"body", "TEXT_TOUR_PARTNER_BODY", "TEXT_TOUR_PARTNER_BODY_BODY", {"partner.body"}},
  {"help", "TEXT_TOUR_PARTNER_HELP", "TEXT_TOUR_PARTNER_HELP_BODY", {"partner.help"}},
};
static bool partner_spectating;
static social_id partner_spectator_user, partner_spectator_owner;

static void partner_spectator_select(social_id user) {
  partner_spectator_user = user;
  partner_section_count = 0;
  partner_jump = NULL;
  social_remote_watch_partner(&service, user);
}

static void partner_spectator_stop(void) {
  if (partner_spectating) partner_spectator_select(0);
  partner_spectating = false;
  partner_spectator_owner = 0;
}

static void partner_spectator_label(const social_snapshot* viewer, social_id user, char* label, size_t size) {
  const social_profile* p = user ? social_get_profile(viewer, user) : NULL;
  if (p && p->handle[0]) snprintf(label, size, "%s (@%s)", p->name, p->handle);
  else if (p && p->name[0]) snprintf(label, size, "%s", p->name);
  else if (user) snprintf(label, size, "#%u", user);
  else snprintf(label, size, "%s", LocalizeText("TEXT_PARTNER_SPECTATOR_SELECT"));
}

static const social_snapshot* partner_spectator_dashboard(const social_snapshot* viewer) {
  char current[144];
  partner_spectator_label(viewer, partner_spectator_user, current, sizeof(current));
  ImVec2 room; igGetContentRegionAvail(&room);
  float refresh_width = action_width(LocalizeText("TEXT_REFRESH")) + igGetStyle()->ItemSpacing.x;
  igSetNextItemWidth(fminf(360, fmaxf(1, room.x - refresh_width)));
  if (igBeginCombo("##partner_spectator_partner", current, 0)) {
    if (!viewer->partner_count) igTextDisabled("%s", LocalizeText("TEXT_PARTNERS_NONE"));
    for (size_t i = 0; i < viewer->partner_count; i++) {
      social_id user = viewer->partners[i];
      bool selected = user == partner_spectator_user;
      char label[144];
      partner_spectator_label(viewer, user, label, sizeof(label));
      igPushID_Int((int)user);
      if (igSelectable_Bool(label, selected, 0, (ImVec2){0, 0}) && !selected) partner_spectator_select(user);
      if (selected) igSetItemDefaultFocus();
      igPopID();
    }
    igEndCombo();
  }
  bool failed = false;
  const social_snapshot* view = partner_spectator_user ?
    social_remote_partner_view(&service, partner_spectator_user, &failed) : NULL;
  igSameLine(0, -1);
  igBeginDisabled(!view && !failed);
  if (igButton(LocalizeLabel("TEXT_REFRESH"), (ImVec2){0, 0})) {
    partner_spectator_select(partner_spectator_user);
    view = NULL;
    failed = false;
  }
  igEndDisabled();
  igTextDisabled("%s", LocalizeText("TEXT_PARTNER_SPECTATOR_READ_ONLY"));
  if (!view && partner_spectator_user)
    igTextWrapped("%s", LocalizeText(failed ? "TEXT_PARTNER_SPECTATOR_UNAVAILABLE" : "TEXT_LOADING"));
  return view;
}

static void partner_page(const social_snapshot* viewer) {
  if (!partner_page_open || !viewer->available || !viewer->self_id) {
    partner_page_open = false;
    partner_spectator_stop();
    return;
  }
  bool can_spectate = partner_spectator_allowed(viewer);
  if (partner_spectating && (!can_spectate || partner_spectator_owner != viewer->self_id)) partner_spectator_stop();
  const social_snapshot* d = viewer;
  ImFont* font = social_env ? social_env->usr->imgui_data.regular_font[social_env->usr->usrs.ui_font_size] : NULL;
  if (font) igPushFont(font, font->LegacySize);
  ImGuiViewport* viewport = igGetMainViewport();
  igSetNextWindowPos(viewport->WorkPos, ImGuiCond_Always, (ImVec2){0, 0});
  igSetNextWindowSize(viewport->WorkSize, ImGuiCond_Always);
  static int raised_frame; if (raised_frame != igGetFrameCount() - 1) igSetNextWindowFocus(); raised_frame = igGetFrameCount();
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding, ui_social_window_padding((ImVec2){16, 12}));
  igPushStyleVar_Float(ImGuiStyleVar_WindowRounding, 0);
  bool close = false;
  if (igBegin("###partner_page", NULL, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar)) {
    ui_settings_mark_seen("TEXT_PARTNER_PROGRAM");ui_settings_mark_seen("TEXT_PARTNER_OPEN_PAGE");
    if (!partner_spectating) tour_offer("partner", partner_tour, (int)(sizeof(partner_tour) / sizeof(partner_tour[0])), true);
    ui_social_theme_background();
    ImVec2 header_room; igGetContentRegionAvail(&header_room);
    float header_right = igGetCursorPosX() + header_room.x;
    // Back, and the title in the middle.
    char back[96]; snprintf(back, sizeof(back), "\uea38  %s###partner_back", LocalizeText("TEXT_BACK_76900F1B"));
    ImVec2 back_size; igCalcTextSize(&back_size, back, NULL, true, -1);
    if (igButton(back, (ImVec2){back_size.x + igGetStyle()->FramePadding.x * 2 + 24, 0})) close = true;
    igSameLine(0, -1);
    {ImFont* bold = social_env ? social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size] : NULL;
     if (bold) igPushFont(bold, bold->LegacySize * 1.3f);
     const char* title = LocalizeText("TEXT_PARTNER_PROGRAM"); ImVec2 room, size; igGetContentRegionAvail(&room); igCalcTextSize(&size, title, NULL, false, -1);
     igAlignTextToFramePadding(); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - size.x) * .5f - back_size.x * .5f));
     igTextColored((ImVec4){.47f, .78f, 1, 1}, "%s", title);
     if (bold) igPopFont();}
    if (can_spectate) {
      ImVec2 title_end, window_pos;
      igGetItemRectMax(&title_end); igGetWindowPos(&window_pos);
      const char* key = "TEXT_PARTNER_SPECTATOR";
      const char* label = LocalizeLabel(partner_spectating ? "TEXT_PARTNER_SPECTATOR_EXIT" : key);
      bool fresh = !ui_settings_seen(key);
      ImVec2 label_size; igCalcTextSize(&label_size, label, NULL, true, -1);
      float width = label_size.x + 2 * igGetStyle()->FramePadding.x + (fresh ? ui_settings_new_bubble_width() + 8 : 0);
      float x = header_right - width;
      if (x >= title_end.x - window_pos.x + igGetStyle()->ItemSpacing.x) igSameLine(x, 0);
      else igSetCursorPosX(fmaxf(igGetStyle()->WindowPadding.x, x));
      if (igButton(label, (ImVec2){0, 0})) {
        if (partner_spectating) partner_spectator_stop();
        else { partner_spectating = true; partner_spectator_owner = viewer->self_id; }
      }
      partner_new_bubble(viewer, key);
    }
    igSeparator(); igSpacing();
    if (igIsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !igIsPopupOpen_Str("", ImGuiPopupFlags_AnyPopupId) && !igGetIO_Nil()->WantTextInput && igIsKeyPressed_Bool(ImGuiKey_Escape, false)) close = true;

    if (partner_spectating) {
      d = partner_spectator_dashboard(viewer);
      ui_settings_mark_seen("TEXT_PARTNER_SPECTATOR");
      igSpacing();
    }
    if (!d) goto end_page;

    // The figures: a partner's coins and invites; for anyone else, the rates a request would lock.
    {char v[5][32]; const char* labels[5]; ImVec4 colors[5]; int n = 0;
     ImVec4 blue = {.5f, .85f, 1, 1}, green = {.45f, .9f, .5f, 1}, gold = {1, .82f, .35f, 1}, orange = {1, .72f, .3f, 1};
     if (d->self_partner) {
       int pending = 0, verified = 0; double claimable = 0;
       for (size_t i = 0; i < d->partner_invite_count; i++) { if (d->partner_invites[i].verified) verified++; else if (!d->partner_invites[i].flagged) pending++; claimable += d->partner_invites[i].claimable; }
       if (d->partner_stats.has) { pending = d->partner_stats.pending; verified = d->partner_stats.verified; }
       double shown = partner_coins_shown(d, true);
       if (partner_coins_dir) snprintf(v[n], 32, "%.1f", shown); else partner_coins_text(shown, v[n], 32);
       labels[n] = LocalizeText("WEB_PARTNER_COINS"); colors[n++] = partner_coins_dir > 0 ? (ImVec4){.45f, 1, .55f, 1} : partner_coins_dir < 0 ? (ImVec4){1, .45f, .45f, 1} : gold;
       partner_coins_text(d->self_partner_coins_earned, v[n], 32); labels[n] = LocalizeText("WEB_PARTNER_EARNED"); colors[n++] = blue;
       snprintf(v[n], 32, "%d", pending); labels[n] = LocalizeText("WEB_PARTNER_PENDING_INVITES"); colors[n++] = orange;
       snprintf(v[n], 32, "%d", verified); labels[n] = LocalizeText("WEB_PARTNER_VERIFIED_INVITES"); colors[n++] = green;
       partner_coins_text(claimable, v[n], 32); labels[n] = LocalizeText("TEXT_PARTNER_PAGE_CLAIMABLE"); colors[n++] = claimable > 0 ? green : blue;
     } else {
       partner_coins_text(d->partner_terms.coins_per_invite, v[n], 32); labels[n] = LocalizeText("TEXT_PARTNER_PAGE_PER_INVITE"); colors[n++] = gold;
       partner_coins_text(d->partner_terms.discord_bonus_halves / 2.0, v[n], 32); labels[n] = LocalizeText("TEXT_PARTNER_PAGE_DISCORD_BONUS"); colors[n++] = blue;
       int best = 0; for (int k = 0; k < d->partner_terms.level_count; k++) if (d->partner_terms.levels[k].cents100 > best) best = d->partner_terms.levels[k].cents100;
       snprintf(v[n], 32, "$%.3f", best / 10000.0); labels[n] = LocalizeText("TEXT_PARTNER_PAGE_BEST_RATE"); colors[n++] = green;
     }
     ImVec2 room; igGetContentRegionAvail(&room); float gap = 12, width = fminf(200, (room.x - gap * (n - 1)) / n), row = width * n + gap * (n - 1);
     igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - row) * .5f));
     for (int i = 0; i < n; i++) { if (i) igSameLine(0, gap); partner_stat_card(v[i], labels[i], colors[i], width, d->self_partner && i == 0); tour_target("partner.stats"); }}
    igSpacing();

    // The sections down the left, the content beside them.
    ImVec2 room; igGetContentRegionAvail(&room);
    float nav_width = fmaxf(230, igGetFontSize() * 14);
    bool sidebar = room.x >= 2 * (nav_width + 14) + 360; float side = sidebar ? nav_width : 0;
    ImVec2 workspace_at; igGetCursorScreenPos(&workspace_at);
    float column = fminf(920, room.x - (sidebar ? 2 * (side + 14) : 0));
    if (sidebar) {
      igSetCursorScreenPos(workspace_at);
      igPushStyleColor_Vec4(ImGuiCol_ChildBg, igGetStyle()->Colors[ImGuiCol_ChildBg]); igPushStyleVar_Float(ImGuiStyleVar_ChildRounding, 8);
      igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding, ui_social_window_padding((ImVec2){10, 10}));
      if (ui_social_begin_child("##partner_sections", (ImVec2){side, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding, 0)) {
        ui_settings_social_logo();
        igTextDisabled("%s", LocalizeText("TEXT_PARTNER_PAGE_SECTIONS")); igSpacing();
        for (int i = 0; i < partner_section_count; i++) {
          bool selected = partner_active_section && !strcmp(partner_active_section, partner_sections[i].key);
          if (partner_nav_row(d, partner_sections[i].key, selected)) partner_jump = partner_sections[i].key;
        }
        igSpacing(); igSeparator(); igSpacing();
        if (partner_nav_row(d, "TEXT_PARTNER_HELP", false)) partner_open_help();
        tour_target("partner.help");
        if (igIsItemHovered(0)) igSetTooltip("%s", PARTNER_HELP_URL);
      }
      igEndChild(); tour_target("partner.nav"); igPopStyleVar(2); igPopStyleColor(1);
    }
    // Keep the reading panel centred under the top row; navigation sits at the left edge.
    igSetCursorScreenPos((ImVec2){workspace_at.x + (room.x - column) * .5f, workspace_at.y});
    igPushStyleColor_Vec4(ImGuiCol_ChildBg, igGetStyle()->Colors[ImGuiCol_ChildBg]); igPushStyleVar_Float(ImGuiStyleVar_ChildRounding, 8);
    igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding, ui_social_window_padding((ImVec2){18, 14}));
    if (d->partner_spectator) igPushID_Int((int)d->self_id);
    if (ui_social_begin_child("##partner_page_body", (ImVec2){column, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding, 0)) {
      partner_section_count = 0; partner_page_drawing = true;
      partner_settings_body(d);
      partner_page_drawing = false;
      partner_active_section = partner_section_count ? partner_sections[0].key : NULL;
      float scroll = igGetScrollY() + igGetStyle()->WindowPadding.y + 8;
      for (int i = 0; i < partner_section_count; i++)
        if (partner_sections[i].y <= scroll) partner_active_section = partner_sections[i].key;
      if (partner_section_count && igGetScrollMaxY() > 0 && igGetScrollY() >= igGetScrollMaxY() - 1)
        partner_active_section = partner_sections[partner_section_count - 1].key;
      igDummy((ImVec2){0, 12});
    }
    igEndChild();
    if (d->partner_spectator) igPopID();
    tour_target("partner.body"); igPopStyleVar(2); igPopStyleColor(1);
end_page:;
  }
  igEnd();
  igPopStyleVar(2);
  if (font) igPopFont();
  if (close) { partner_page_open = false; partner_spectator_stop(); }
}
// Active partners get a direct entry beside Discord in the social toolbar.
static void partner_entry_button(tenv* env,const social_snapshot* d) {
  social_env=env;
  float side=fmaxf(36,igGetFrameHeight());ImVec2 at;igGetCursorScreenPos(&at);
  bool clicked=igInvisibleButton("##partner_program_shortcut",(ImVec2){side,side},0),hovered=igIsItemHovered(0);
  if(!partner_shortcut_icon&&env->ctx&&env->usr->r) {
    int w,h,c;unsigned char* pixels=stbi_load("app/res/icons/partner_program.png",&w,&h,&c,4);
    if(pixels){partner_shortcut_icon=create_texture_from_pixels(env->ctx,pixels,w,h);stbi_image_free(pixels);}
    if(partner_shortcut_icon)partner_shortcut_icon_set=igImplVulkan_AddTexture(env->usr->r->linear_sampler,partner_shortcut_icon->view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  }
  if(partner_shortcut_icon_set)ImDrawList_AddImage(igGetWindowDrawList(),(ImTextureRef){._TexID=(ImTextureID)(uintptr_t)partner_shortcut_icon_set},at,(ImVec2){at.x+side,at.y+side},(ImVec2){0,0},(ImVec2){1,1},hovered?0xffdddddd:0xffffffff);
  else {float inset=side*.2f;draw_vip_badge((ImVec2){at.x+inset,at.y+inset},side-2*inset,false);}
  if(hovered){igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s",LocalizeText("TEXT_PARTNER_PROGRAM"));}
  if(clicked){partner_open_page();ui_settings_mark_seen("PARTNER_PROGRAM_SHORTCUT");}
  const char* unseen=!ui_settings_seen("PARTNER_PROGRAM_SHORTCUT")?"PARTNER_PROGRAM_SHORTCUT":partner_unseen_key(d);
  if(unseen)ui_settings_new_bubble_for(at.x+side-8,at.y-2,igGetTextLineHeight(),unseen);
}
