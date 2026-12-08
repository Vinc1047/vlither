/*
 * File:   app/src/ui/reserved_ui.inc
 * Author: Vinc1047
 * Added:  before 2026-12-05
 * Last Edited by: Vinc1047 [2026-12-07]
 *
 * Notes:
 *  - Included by social_ui.c: Top Scores, unclaimed accounts and the score details popup (score_info_popup).
 */
// A popup opened low (or far right) in the window, or grown taller once its data came: moved up (or left), near
// where it was opened, until all of it is on the screen.
static void popup_keep_visible(void) {
  ImGuiViewport* view = igGetMainViewport(); ImVec2 pos, size; igGetWindowPos(&pos); igGetWindowSize(&size);
  ImVec2 low = view->WorkPos, high = {view->WorkPos.x + view->WorkSize.x, view->WorkPos.y + view->WorkSize.y};
  ImVec2 to = {fmaxf(low.x, fminf(pos.x, high.x - size.x)), fmaxf(low.y, fminf(pos.y, high.y - size.y))};
  if (to.x != pos.x || to.y != pos.y) igSetWindowPos_Vec2(to, 0);
}
// Reserved accounts, claims and the Top Scores board (the backend's reserved_accounts.go).
//
// A reserved account is made by the community admins for a player without the client: a name and up to three
// snake names the observers credit to it. A player who signs up asks "Is this you?" and claims one; an admin
// accepts the claim (its statistics become the player's) or denies it with a reason.

static void unclaimed_avatar(ImVec2 center, float radius);
static void show_score_info(const score_board_entry* e, int place);
static bool score_info_hover(ImVec4 color);

// The reserved account picked while signing up: claimed as soon as the new account is ready.
static social_id signup_claim;
static char signup_claim_name[32];

// The admins' editor of a reserved account, opened from the admin tab or from a name on the Top Scores
// board. id 0: a new one.
static social_id reserved_edit_id;
static int reserved_edit_region;
static char reserved_edit_name[32], reserved_edit_triggers[SOCIAL_RESERVED_TRIGGERS][32];
static bool reserved_edit_requested, reserved_edit_static;
static void reserved_edit_open(social_id id, const char* name, const char* const* triggers, int count) {
  reserved_edit_id = id;reserved_edit_region=ui_social_self_region();
  reserved_edit_static=false;
  const social_snapshot* current=social_service_get(&service);if(current)for(size_t i=0;i<current->reserved_count;i++)if(current->reserved[i].id==id){reserved_edit_region=current->reserved[i].region;reserved_edit_static=current->reserved[i].static_name;}
  snprintf(reserved_edit_name, sizeof(reserved_edit_name), "%s", name ? name : "");
  // The name as typed, without the clan tag shown in front of it (backend reserved_autotag.go).
  if(current&&id)for(size_t i=0;i<current->reserved_count;i++)if(current->reserved[i].id==id&&current->reserved[i].base_name[0])snprintf(reserved_edit_name,sizeof(reserved_edit_name),"%s",current->reserved[i].base_name);
  for (int k = 0; k < SOCIAL_RESERVED_TRIGGERS; k++) snprintf(reserved_edit_triggers[k], sizeof(reserved_edit_triggers[k]), "%s", k < count && triggers[k] ? triggers[k] : "");
  reserved_edit_requested = true;
}
static void reserved_edit_popup(void) {
  if (reserved_edit_requested) { reserved_edit_requested = false; igOpenPopup_Str("##reserved_edit", 0); }
  igSetNextWindowSize((ImVec2){420, 0}, ImGuiCond_Always);
  if (!igBeginPopup("##reserved_edit", 0)) return; popup_keep_visible();
  igTextColored((ImVec4){.6f, .8f, 1, 1}, "%s", LocalizeText(reserved_edit_id ? "TEXT_RESERVED_EDIT" : "TEXT_RESERVED_NEW"));
  igPushTextWrapPos(0); igTextDisabled("%s", LocalizeText("TEXT_RESERVED_ABOUT")); igPopTextWrapPos();
  igSetNextItemWidth(-1); if (igIsWindowAppearing()) igSetKeyboardFocusHere(0);
  igInputTextWithHint("##reserved_name", LocalizeText("TEXT_RESERVED_NAME"), reserved_edit_name, sizeof(reserved_edit_name), 0, NULL, NULL);
  // Static Name (2026-11-28, added later): the name stays as typed instead of "TAG - Name" with its latest clan's tag.
  if (igCheckbox(LocalizeLabel("TEXT_RESERVED_STATIC"), &reserved_edit_static)) ui_settings_mark_seen("RESERVED_STATIC_NAME");
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_RESERVED_STATIC_HINT"));
  if (!ui_settings_seen("RESERVED_STATIC_NAME")) { ImVec2 lo, hi; igGetItemRectMin(&lo); igGetItemRectMax(&hi); ui_settings_new_bubble_for(hi.x + 6, lo.y, hi.y - lo.y, "RESERVED_STATIC_NAME"); }
  const social_profile* editor=social_get_profile(social_service_get(&service),social_service_get(&service)->self_id);
  if(editor&&editor->community_role>=3){const char* labels[SOCIAL_REGIONS];labels[0]=LocalizeText("TEXT_CLAN_REGION_NOT_SET");for(int i=1;i<SOCIAL_REGIONS;i++)labels[i]=ui_social_region_label(i);igSetNextItemWidth(-1);igCombo_Str_arr("##reserved_region",&reserved_edit_region,labels,SOCIAL_REGIONS,-1);}
  igTextDisabled("%s", LocalizeText("TEXT_RESERVED_TRIGGERS"));
  // The names given so far and one empty box more (at least three boxes, at most SOCIAL_RESERVED_TRIGGERS).
  int filled = 0, shown = 3;
  for (int k = 0; k < SOCIAL_RESERVED_TRIGGERS; k++) if (reserved_edit_triggers[k][0] && k + 2 > shown) shown = k + 2;
  // Developers get all of them at once (A4).
  { const social_snapshot* sd = social_service_get(&service); const social_profile* me = social_get_profile(sd, sd->self_id); if (me && me->community_role >= 3) shown = SOCIAL_RESERVED_TRIGGERS; }
  if (shown > SOCIAL_RESERVED_TRIGGERS) shown = SOCIAL_RESERVED_TRIGGERS;
  for (int k = 0; k < shown; k++) {
    igPushID_Int(k); igSetNextItemWidth(-1);
    igInputTextWithHint("##trigger", LocalizeText("TEXT_RESERVED_TRIGGER_HINT"), reserved_edit_triggers[k], MAX_NICKNAME_LEN + 1, 0, NULL, NULL);
    igPopID();
    if (reserved_edit_triggers[k][strspn(reserved_edit_triggers[k], " ")]) filled++;
  }
  bool usable = reserved_edit_name[strspn(reserved_edit_name, " ")] && filled > 0;
  igBeginDisabled(!usable);
  if (colored_action(LocalizeLabel("TEXT_SAVE_1509F561"), true)) {
    char code[SOCIAL_RESERVED_TRIGGERS * 32 + 4] = "";
    for (int k = 0; k < SOCIAL_RESERVED_TRIGGERS; k++) if (reserved_edit_triggers[k][0]) { strncat(code, reserved_edit_triggers[k], sizeof(code) - strlen(code) - 2); strcat(code, "\n"); }
    if (run((social_command){.action = SOCIAL_SAVE_RESERVED, .item_id = reserved_edit_id, .text = reserved_edit_name, .code = code, .value = reserved_edit_static ? 2 : 1, .duration_seconds=editor&&editor->community_role>=3?reserved_edit_region+1:0})) { score_board_invalidate(); igCloseCurrentPopup(); }
  }
  igEndDisabled();
  igSameLine(0, -1); if (igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"), (ImVec2){0, 0})) igCloseCurrentPopup();
  igEndPopup();
}

// Whether text holds part, whatever the case; an empty part is in everything.
static bool contains_nocase(const char* text, const char* part) {
  size_t length = strlen(part);
  if (!length) return true;
  for (const char* at = text; *at; at++) {
    size_t k = 0;
    while (k < length && at[k] && tolower((unsigned char)at[k]) == tolower((unsigned char)part[k])) k++;
    if (k == length) return true;
  }
  return false;
}

// One reserved account as a line of the lists: its name, its snake names, and what it was credited with.
static void reserved_summary(const social_reserved* r) {
  igTextColored((ImVec4){1, .78f, .35f, 1}, "%s", r->name);
  char names[128] = "";
  for (int k = 0; k < r->trigger_count; k++) { if (k) strncat(names, ", ", sizeof(names) - strlen(names) - 1); strncat(names, r->triggers[k], sizeof(names) - strlen(names) - 1); }
  igSameLine(0, 10); igTextDisabled("%s", names);
  char played[48]; duration(r->play_time, played, sizeof(played));
  igTextDisabled(LocalizeText("TEXT_RESERVED_STATS"), r->best_score, r->kills, r->deaths, played);
}

// A snake name as a small rounded chip, on the current line.
static void reserved_chip(const char* text) {
  ImVec2 at, size; igGetCursorScreenPos(&at); igCalcTextSize(&size, text, NULL, false, -1);
  float pad = 6, height = igGetTextLineHeight() + 4;
  ImDrawList* draw = igGetWindowDrawList();
  ImDrawList_AddRectFilled(draw, at, (ImVec2){at.x + size.x + pad * 2, at.y + height}, 0x40ffc859, height * .5f, 0);
  ImDrawList_AddRect(draw, at, (ImVec2){at.x + size.x + pad * 2, at.y + height}, 0x80ffc859, height * .5f, 0, 1);
  ImDrawList_AddText_Vec2(draw, (ImVec2){at.x + pad, at.y + 2}, 0xffd6ecff, text, NULL);
  igDummy((ImVec2){size.x + pad * 2, height});
}
// A statistic with the game's own icon for it, on the current line.
static void reserved_stat(ImWchar icon, ImU32 color, const char* value, bool first) {
  char glyph[5]; emoji_utf8(icon, glyph);
  if (!first) igSameLine(0, 14);
  igPushStyleColor_U32(ImGuiCol_Text, color); igTextUnformatted(glyph, NULL); igPopStyleColor(1);
  igSameLine(0, 4); igTextUnformatted(value, NULL);
}

// One reserved account as the "Is this you?" card: the "?" picture, its name, its snake names, what the observers
// credited it with, and the claim button on the right (Waiting once claimed). Returns whether it was picked.
static bool reserved_card(const social_reserved* r, float button) {
  bool picked = false;
  // The card is drawn rather than made a child window: its height is known (a line for the name, one for the
  // chips, one for the statistics), and children that size themselves to their contents did not keep it.
  ImGuiStyle* style = igGetStyle();
  float line = igGetTextLineHeight(), pad = 12, radius = 22;
  float content = line + style->ItemSpacing.y + (line + 4) + style->ItemSpacing.y + line;
  float height = fmaxf(radius * 2, content) + pad * 2;
  ImVec2 at, room; igGetCursorScreenPos(&at); igGetContentRegionAvail(&room);
  ImDrawList* draw = igGetWindowDrawList();
  ImDrawList_AddRectFilled(draw, at, (ImVec2){at.x + room.x, at.y + height}, 0xff302620, 8, 0);
  ImDrawList_AddRect(draw, at, (ImVec2){at.x + room.x, at.y + height}, r->claimed ? 0x994db8ff : 0xff5c4d40, 8, 0, 1);
  unclaimed_avatar((ImVec2){at.x + pad + radius, at.y + height * .5f}, radius);
  // The text keeps clear of the button: anything longer is cut at its edge.
  float text_x = at.x + pad + radius * 2 + 12, text_right = at.x + room.x - pad - button - 12;
  igPushClipRect((ImVec2){text_x, at.y}, (ImVec2){text_right, at.y + height}, true);
  igSetCursorScreenPos((ImVec2){text_x, at.y + (height - content) * .5f});
  igBeginGroup();
  igTextColored((ImVec4){1, .78f, .35f, 1}, "%s", r->name);
  if (!r->trigger_count) igDummy((ImVec2){0, line + 4});
  for (int k = 0; k < r->trigger_count; k++) { if (k) igSameLine(0, 6); reserved_chip(r->triggers[k]); }
  char value[48];
  snprintf(value, sizeof(value), "%d", r->best_score); reserved_stat(0xe99e, 0xff59d6ff, value, true);
  snprintf(value, sizeof(value), "%d", r->kills); reserved_stat(0xeaeb, 0xff6161f2, value, false);
  snprintf(value, sizeof(value), "%d", r->deaths); reserved_stat(0xe9d9, 0xffb0b0b0, value, false);
  duration(r->play_time, value, sizeof(value)); reserved_stat(0xe952, 0xffffb059, value, false);
  igEndGroup();
  igPopClipRect();
  // The button, on the right, in the middle of the card.
  igSetCursorScreenPos((ImVec2){at.x + room.x - pad - button, at.y + (height - igGetFrameHeight()) * .5f});
  igBeginDisabled(r->claimed);
  if (r->claimed) igButton(LocalizeLabel("TEXT_IS_THIS_YOU_WAITING"), (ImVec2){button, 0});
  else if (colored_action(LocalizeLabel("TEXT_IS_THIS_YOU_PICK"), true)) picked = true;
  igEndDisabled();
  igSetCursorScreenPos((ImVec2){at.x, at.y + height});
  igDummy((ImVec2){room.x, 6});
  return picked;
}

// "Is this you?": the reserved accounts to pick one's own from, each as a card: the "?" of an account nobody has
// yet, its name, the snake names it is known by, what the observers credited it with, and on the right the button
// to claim it. list/count: where they come from (the snapshot once signed in, the Top Scores answer while signing
// up). Returns the one picked, or NULL.
static const social_reserved* reserved_picker(const social_reserved* list, int count) {
  static char filter[32];
  const social_reserved* picked = NULL;
  ImGuiViewport* viewport = igGetMainViewport();
  igSetNextWindowSize((ImVec2){fminf(620, viewport->Size.x - 40), fminf(600, viewport->Size.y - 40)}, ImGuiCond_Appearing);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){18, 16}));
  igPushStyleVar_Float(ImGuiStyleVar_WindowRounding, 10);
  bool open = igBeginPopup("##is_this_you", 0);
  igPopStyleVar(2);
  if (!open) return NULL;
  ImVec4 accent = {.47f, .78f, 1, 1}, muted = {.65f, .7f, .75f, 1};
  {ImFont* bold = social_env ? social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size] : NULL;
   if (bold) igPushFont(bold, bold->LegacySize * 1.35f);
   centered_heading(LocalizeText("TEXT_IS_THIS_YOU"), accent);
   if (bold) igPopFont();}
  igPushTextWrapPos(0); igPushStyleColor_Vec4(ImGuiCol_Text, muted); igTextWrapped("%s", LocalizeText("TEXT_IS_THIS_YOU_ABOUT")); igPopStyleColor(1); igPopTextWrapPos();
  igSpacing();
  static int page = 10;
  igSetNextItemWidth(-1); if (igIsWindowAppearing()) { filter[0] = 0; page = 10; igSetKeyboardFocusHere(0); }
  if (igInputTextWithHint("##claim_filter", LocalizeText("TEXT_IS_THIS_YOU_SEARCH"), filter, sizeof(filter), 0, NULL, NULL)) page = 10;
  igSpacing();
  int shown = 0;
  igPushStyleColor_Vec4(ImGuiCol_ChildBg, (ImVec4){.07f, .09f, .11f, 1});
  igPushStyleVar_Float(ImGuiStyleVar_ChildRounding, 8);
  // A height of its own: a popup sizes itself to what it holds, so a list sized from the popup's room (as it was)
  // shrank a little more every frame until nothing of it was left.
  float list_height = fmaxf(160, fminf(440, viewport->Size.y - 300));
  if (ui_social_begin_child("##claim_list", (ImVec2){0, list_height}, ImGuiChildFlags_AlwaysUseWindowPadding, 0)) {
    const char* pick = LocalizeText("TEXT_IS_THIS_YOU_PICK"), *waiting = LocalizeText("TEXT_IS_THIS_YOU_WAITING");
    float button = fmaxf(action_width(pick), action_width(waiting));
    // Ten at a time, and ten more with Load More; a new search starts again at ten.
    bool more = false;
    for (int i = 0; i < count; i++) {
      const social_reserved* r = &list[i];
      bool match = contains_nocase(r->name, filter);
      for (int k = 0; k < r->trigger_count && !match; k++) match = contains_nocase(r->triggers[k], filter);
      if (!match) continue;
      if (shown >= page) { more = true; break; }
      shown++;
      igPushID_Int((int)r->id);
      if (reserved_card(r, button)) { picked = r; igCloseCurrentPopup(); }
      igPopID();
    }
    if (!shown) { igDummy((ImVec2){0, 30}); centered_heading(LocalizeText(count ? "TEXT_IS_THIS_YOU_NONE_FOUND" : "TEXT_IS_THIS_YOU_EMPTY"), muted); }
    if (more && igButton(LocalizeLabel("TEXT_LOAD_MORE"), (ImVec2){-1, 0})) page += 10;
  }
  igEndChild();
  igPopStyleVar(1); igPopStyleColor(1);
  // How many are listed, and Close on the right.
  {char listed[64]; snprintf(listed, sizeof(listed), LocalizeText("TEXT_IS_THIS_YOU_COUNT"), shown);
   igAlignTextToFramePadding(); igTextColored(muted, "%s", listed);
   ImVec2 room; igSameLine(0, -1); igGetContentRegionAvail(&room);
   const char* close = LocalizeLabel("TEXT_CLOSE_7D9EB7AC");
   igSetCursorPosX(igGetCursorPosX() + fmaxf(0, room.x - action_width(close)));
   if (igButton(close, (ImVec2){0, 0})) igCloseCurrentPopup();}
  igEndPopup();
  return picked;
}

// While signing up: the button, and the account picked so far (claimed once the account exists).
static void signup_claim_row(tenv* env) {
  int count = 0; const social_reserved* list = score_board_reserved(&count);
  // The list comes with the Top Scores board.
  score_board_poll(env, score_board_get()->period, score_board_get()->region);
  if (!count && !signup_claim) return;
  ImVec2 room; igGetContentRegionAvail(&room);
  char chosen[96] = "";
  if (signup_claim) snprintf(chosen, sizeof(chosen), LocalizeText("TEXT_IS_THIS_YOU_CHOSEN"), signup_claim_name);
  const char* ask = LocalizeLabel("TEXT_IS_THIS_YOU_BUTTON");
  if (igButton(ask, (ImVec2){signup_claim ? 0 : -1, 0})) igOpenPopup_Str("##is_this_you", 0);
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_IS_THIS_YOU_TOOLTIP"));
  if (signup_claim) {
    igSameLine(0, 10); igAlignTextToFramePadding(); igTextColored((ImVec4){1, .78f, .35f, 1}, "%s", chosen);
    igSameLine(0, 6); if (igSmallButton("x##signup_claim")) signup_claim = 0;
  }
  const social_reserved* picked = reserved_picker(list, count);
  if (picked) { signup_claim = picked->id; snprintf(signup_claim_name, sizeof(signup_claim_name), "%s", picked->name); }
}
// Once a frame: the account picked while signing up is claimed when the new account is ready to send it.
static void signup_claim_send(const social_snapshot* d) {
  const social_profile* me = d->available ? social_get_profile(d, d->self_id) : NULL;
  if (!signup_claim || !me || !me->ready || strcmp(me->accepted_policy, d->policy_version)) return;
  social_id id = signup_claim;
  signup_claim = 0;
  run((social_command){.action = SOCIAL_CLAIM_RESERVED, .item_id = id});
}

// My Profile, Settings: "Is this you?" for a player who did not claim while signing up.
static void claim_settings(const social_snapshot* d) {
  if (!d->reserved_count) return;
  const social_reserved* waiting = NULL;
  for (size_t i = 0; i < d->reserved_count; i++) if (d->reserved[i].claimed) waiting = &d->reserved[i];
  igSeparatorText(LocalizeText("TEXT_IS_THIS_YOU"));
  if (waiting) {
    char line[96]; snprintf(line, sizeof(line), LocalizeText("TEXT_IS_THIS_YOU_PENDING"), waiting->name);
    centered_heading(line, (ImVec4){1, .72f, .3f, 1});
    return;
  }
  if (igButton(LocalizeLabel("TEXT_IS_THIS_YOU_BUTTON"), (ImVec2){-1, 0})) igOpenPopup_Str("##is_this_you", 0);
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_IS_THIS_YOU_TOOLTIP"));
  const social_reserved* picked = reserved_picker(d->reserved, (int)d->reserved_count);
  if (picked) run((social_command){.action = SOCIAL_CLAIM_RESERVED, .item_id = picked->id});
}

// My Profile, Settings: extra snake names (the backend's identifiers.go). Up to three names the player also
// plays under (another mod's tag), credited to the account once an admin accepts each. A name that is an
// unclaimed account's leads to claiming that account instead ("N unclaimed accounts found").
static void identifier_key(const char* name, char* out, size_t size) {
  size_t n = 0; while (*name == ' ') name++;
  for (; *name && n + 1 < size; name++) { unsigned char c = (unsigned char)*name; out[n++] = c < 32 || c > 126 ? '?' : (char)tolower(c); }
  while (n && out[n - 1] == ' ') n--; out[n] = 0;
}
// As the backend's triggerInName: the trigger is a word of the name (a short one only the whole name).
static bool identifier_in_name(const char* trigger, const char* name) {
  size_t t = strlen(trigger), length = strlen(name); if (!t) return false;
  if (t <= 3) return !strcmp(trigger, name);
  for (size_t from = 0; from + t <= length; from++) {
    const char* at = strstr(name + from, trigger); if (!at) return false;
    size_t start = (size_t)(at - name), end = start + t; from = start;
    bool before = start == 0 || !isalnum((unsigned char)name[start - 1]) || !isalnum((unsigned char)trigger[0]);
    bool after = end == length || !isalnum((unsigned char)name[end]) || !isalnum((unsigned char)trigger[t - 1]);
    if (before && after) return true;
  }
  return false;
}
static int identifier_matches(const social_snapshot* d, const char* key, const social_reserved** out, int limit) {
  int count = 0;
  for (size_t i = 0; i < d->reserved_count && count < limit; i++) {
    const social_reserved* r = &d->reserved[i]; bool match = false;
    for (int k = 0; k < r->trigger_count && !match; k++) match = !strcmp(r->triggers[k], key) || identifier_in_name(r->triggers[k], key) || identifier_in_name(key, r->triggers[k]);
    if (match) out[count++] = r;
  }
  return count;
}
// One extra name as a centred line, its name and state, with a red X on the right (no background) to give it
// up or take its request back. Returns whether the X was pressed.
static bool identifier_row(const char* name, const char* state, ImVec4 name_color, ImVec4 state_color, const char* tooltip) {
  ImVec2 room; igGetContentRegionAvail(&room); float start = igGetCursorPosX(), side = igGetFrameHeight();
  ImVec2 a, b; igCalcTextSize(&a, name, NULL, false, -1); igCalcTextSize(&b, state, NULL, false, -1);
  float both = a.x + 10 + b.x;
  igSetCursorPosX(start + fmaxf(0, (room.x - both) * .5f)); igAlignTextToFramePadding();
  igTextColored(name_color, "%s", name); igSameLine(0, 10); igTextColored(state_color, "%s", state);
  igSameLine(0, 0); igSetCursorPosX(start + room.x - side - 4);
  bool pressed = igInvisibleButton("##identifier_x", (ImVec2){side, side}, 0);
  ImVec2 low, high; igGetItemRectMin(&low); igGetItemRectMax(&high); bool hovered = igIsItemHovered(0);
  float inset = side * .3f; ImU32 red = hovered ? 0xff6060ff : 0xff4848e0;
  ImDrawList* draw = igGetWindowDrawList();
  ImDrawList_AddLine(draw, (ImVec2){low.x + inset, low.y + inset}, (ImVec2){high.x - inset, high.y - inset}, red, hovered ? 3 : 2.4f);
  ImDrawList_AddLine(draw, (ImVec2){high.x - inset, low.y + inset}, (ImVec2){low.x + inset, high.y - inset}, red, hovered ? 3 : 2.4f);
  if (hovered) { igSetMouseCursor(ImGuiMouseCursor_Hand); igSetTooltip("%s", tooltip); }
  return pressed;
}
static void identifiers_settings(const social_snapshot* d) {
  static char wanted[25]; static char asked[25]; static bool show_matches;
  igSeparatorText(LocalizeText("TEXT_IDENTIFIERS_SECTION"));
  igPushTextWrapPos(0); igTextDisabled("%s", LocalizeText("TEXT_IDENTIFIERS_ABOUT")); igPopTextWrapPos();
  int used = d->self_identifier_count;
  // The accepted ones, then the ones waiting, each with its own button.
  for (int k = 0; k < d->self_identifier_count; k++) {
    igPushID_Int(k); char shown[80]; snprintf(shown, sizeof(shown), "\xee\xa8\x90 %s%s%s", d->self_identifiers[k], d->self_identifier_exact & (1u << k) ? " \xc2\xb7 " : "", d->self_identifier_exact & (1u << k) ? LocalizeText("WEB_MATCH_ENTIRETY") : ""); /* the icon font's check: the text font has no ✓ */
    if (identifier_row(shown, LocalizeText("TEXT_IDENTIFIERS_CREDITED"), (ImVec4){.4f, 1, .5f, 1}, (ImVec4){.6f, .65f, .7f, 1}, LocalizeText("TEXT_IDENTIFIERS_REMOVE"))) run((social_command){.action = SOCIAL_REMOVE_IDENTIFIER, .code = d->self_identifiers[k]});
    igPopID();
  }
  for (size_t i = 0; i < d->request_count; i++) {
    const social_request* q = &d->requests[i]; if (q->type != SOCIAL_IDENTIFIER_REQUEST || q->actor_id != d->self_id) continue;
    used++; igPushID_Int((int)q->id);
    if (identifier_row(q->handle, LocalizeText("TEXT_IDENTIFIERS_WAITING"), (ImVec4){1, .72f, .3f, 1}, (ImVec4){.6f, .65f, .7f, 1}, LocalizeText("TEXT_CANCEL_19766ED6"))) run((social_command){.action = SOCIAL_REMOVE_IDENTIFIER, .code = q->handle});
    igPopID();
  }
  // Names a claim brought that did not fit a free slot (A3): kept for good, no button.
  for (int k = 0; k < d->self_locked_count; k++) {
    igTextColored((ImVec4){.75f, .8f, .85f, 1}, "%s", d->self_locked[k]); igSameLine(0, 10); igTextDisabled("%s", LocalizeText("TEXT_IDENTIFIERS_LOCKED"));
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_IDENTIFIERS_LOCKED_TIP"));
  }
  if (used >= 3) { igTextDisabled("%s", LocalizeText("TEXT_IDENTIFIERS_FULL")); return; }
  const char* request = LocalizeText("TEXT_IDENTIFIERS_REQUEST"); ImVec2 room; igGetContentRegionAvail(&room);
  igSetNextItemWidth(fmaxf(80, room.x - action_width(request) - igGetStyle()->ItemSpacing.x - 8));
  bool entered = igInputTextWithHint("##identifier_name", LocalizeText("TEXT_IDENTIFIERS_HINT"), wanted, sizeof(wanted), ImGuiInputTextFlags_EnterReturnsTrue, NULL, NULL);
  char key[25]; identifier_key(wanted, key, sizeof(key)); bool fits = strlen(key) >= 2;
  igSameLine(0, -1); igBeginDisabled(!fits);
  if ((colored_action(LocalizeLabel("TEXT_IDENTIFIERS_REQUEST"), true) || entered) && fits) {
    const social_reserved* found[8]; snprintf(asked, sizeof(asked), "%s", key);
    if (identifier_matches(d, key, found, 8)) { show_matches = true; igOpenPopup_Str("##identifier_matches", 0); }
    else if (run((social_command){.action = SOCIAL_REQUEST_IDENTIFIER, .code = key})) wanted[0] = 0;
  }
  igEndDisabled();
  { char left[64]; snprintf(left, sizeof(left), LocalizeText("TEXT_IDENTIFIERS_LEFT"), 3 - used); igTextDisabled("%s", left); }
  // The unclaimed accounts the name belongs to: claim one now, or (when the name is no one's exactly) ask anyway.
  ImGuiViewport* view = igGetMainViewport(); igSetNextWindowPos((ImVec2){view->WorkPos.x + view->WorkSize.x * .5f, view->WorkPos.y + view->WorkSize.y * .5f}, ImGuiCond_Appearing, (ImVec2){.5f, .5f});
  igSetNextWindowSize((ImVec2){fminf(620, view->Size.x - 40), 0}, ImGuiCond_Always);
  if (show_matches && igBeginPopup("##identifier_matches", 0)) {
    const social_reserved* found[8]; int count = identifier_matches(d, asked, found, 8);
    char line[160]; snprintf(line, sizeof(line), LocalizeText("TEXT_IDENTIFIERS_MATCHES"), count); centered_heading(line, (ImVec4){1, .78f, .35f, 1});
    bool waiting = false, exact = false; for (size_t i = 0; i < d->reserved_count; i++) if (d->reserved[i].claimed) waiting = true;
    for (int i = 0; i < count; i++) for (int k = 0; k < found[i]->trigger_count; k++) if (!strcmp(found[i]->triggers[k], asked)) exact = true;
    // The same cards as "Is this you?".
    igSpacing();
    {float button = fmaxf(action_width(LocalizeText("TEXT_IS_THIS_YOU_PICK")), action_width(LocalizeText("TEXT_IS_THIS_YOU_WAITING")));
     igPushStyleColor_Vec4(ImGuiCol_ChildBg, (ImVec4){.07f, .09f, .11f, 1}); igPushStyleVar_Float(ImGuiStyleVar_ChildRounding, 8);
     float card = igGetTextLineHeight() * 3 + 40, height = fminf(count, 3) * (card + 6) + 16;
     if (ui_social_begin_child("##identifier_match_list", (ImVec2){0, height}, ImGuiChildFlags_AlwaysUseWindowPadding, 0))
       for (int i = 0; i < count; i++) {
         igPushID_Int((int)found[i]->id); igBeginDisabled(waiting && !found[i]->claimed);
         if (reserved_card(found[i], button)) { run((social_command){.action = SOCIAL_CLAIM_RESERVED, .item_id = found[i]->id}); igCloseCurrentPopup(); show_matches = false; }
         igEndDisabled(); igPopID();
       }
     igEndChild(); igPopStyleVar(1); igPopStyleColor(1);}
    if (waiting) centered_heading(LocalizeText("SERVER_CLAIM_WAITING"), (ImVec4){1, .72f, .3f, 1});
    igSeparator();
    if (!exact && igButton(LocalizeLabel("TEXT_IDENTIFIERS_ANYWAY"), (ImVec2){0, 0})) { if (run((social_command){.action = SOCIAL_REQUEST_IDENTIFIER, .code = asked})) wanted[0] = 0; igCloseCurrentPopup(); show_matches = false; }
    if (!exact) igSameLine(0, -1);
    if (igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"), (ImVec2){0, 0})) { igCloseCurrentPopup(); show_matches = false; }
    igEndPopup();
  }
}
static int requests_waiting_of(const social_snapshot* d, social_request_type type) {
  int n = 0; for (size_t i = 0; i < d->request_count; i++) if (d->requests[i].type == type && own_decidable(d, &d->requests[i])) n++;
  return n;
}
static int identifier_requests_waiting(const social_snapshot* d) { return requests_waiting_of(d, SOCIAL_IDENTIFIER_REQUEST); }
static int clan_claims_waiting(const social_snapshot* d) { return requests_waiting_of(d, SOCIAL_CLAN_CLAIM_REQUEST); }
// The admins' tabs of extra snake names and clan claims: who asks for what; accept, or deny with a reason.
static void identifier_requests_admin_of(const social_snapshot* d, social_request_type type);
static void identifier_requests_admin(const social_snapshot* d) { identifier_requests_admin_of(d, SOCIAL_IDENTIFIER_REQUEST); }
static void clan_claims_admin(const social_snapshot* d) { identifier_requests_admin_of(d, SOCIAL_CLAN_CLAIM_REQUEST); }
static void identifier_requests_admin_of(const social_snapshot* d, social_request_type type) {
  static char reason[128]; static social_id reason_for; bool any = false;
  for (size_t i = 0; i < d->request_count; i++) {
    const social_request* r = &d->requests[i]; const social_profile* asking = social_get_profile(d, r->actor_id);
    if (r->type != type || !own_decidable(d, r) || !asking) continue;
    any = true; igPushID_Int((int)r->id); admin_card_begin("identifier_request");
    user_link(d, asking->id, name_of(d, asking->id));
    char change[160]; snprintf(change, sizeof(change), "@%s  +  %s", asking->handle, r->handle);
    if (type == SOCIAL_CLAN_CLAIM_REQUEST) {
      const social_team* t = social_get_team(d, r->team_id); const clan_board* b = clan_board_want(0, 2, 0, 0); const char* claimed = "?";
      for (int k = 0; k < b->claimable_count; k++) if (b->claimable[k].id == r->clan) claimed = b->claimable[k].tag;
      snprintf(change, sizeof(change), "[%s] %s  \xe2\x86\x90  [%s]", t ? t->tag : "?", t ? t->name : "", claimed);
    }
    igSameLine(0, 12); igTextColored((ImVec4){.55f, .82f, 1, 1}, "%s", change);
    char stamp[32]; date_text(r->created_at, stamp, sizeof(stamp)); igSameLine(0, 12); igTextDisabled("%s", stamp);
    char* typed = reason_for == r->id ? reason : ""; char local[128]; snprintf(local, sizeof(local), "%s", typed);
    igSetNextItemWidth(-1); if (igInputTextWithHint("##identifier_reason", LocalizeText("TEXT_HANDLE_DENY_REASON"), local, sizeof(local), 0, NULL, NULL)) { reason_for = r->id; snprintf(reason, sizeof(reason), "%s", local); }
    if (colored_action(LocalizeLabel("TEXT_ACCEPT_89713B9C"), true)) run((social_command){.action = SOCIAL_ACCEPT_REQUEST, .item_id = r->id});
    if (type == SOCIAL_IDENTIFIER_REQUEST) {
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_IDENTIFIER_ACCEPT_PARTIAL_TIP"));
      // Accept as exact (A2): only a snake of exactly that name counts (Match Entirety).
      igSameLine(0, -1);
      if (colored_action(LocalizeLabel("TEXT_IDENTIFIER_ACCEPT_EXACT"), true)) { ui_settings_mark_seen("IDENTIFIER_ACCEPT_EXACT"); run((social_command){.action = SOCIAL_ACCEPT_REQUEST, .item_id = r->id, .value = 1}); }
      ImVec2 lo, hi; igGetItemRectMin(&lo); igGetItemRectMax(&hi);
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_IDENTIFIER_ACCEPT_EXACT_TIP"));
      if (!ui_settings_seen("IDENTIFIER_ACCEPT_EXACT")) ui_settings_new_bubble_for(lo.x, lo.y - igGetTextLineHeight() * .9f, igGetTextLineHeight(), "IDENTIFIER_ACCEPT_EXACT");
      // Edit: the admin fixes the name (".. b7" -> "b7") and/or sets Match Entirety, then accepts it (backend takes Code).
      static char edit_name[MAX_NICKNAME_LEN + 1]; static bool edit_exact;
      igSameLine(0, -1);
      if (igButton(LocalizeLabel("TEXT_IDENTIFIER_EDIT"), (ImVec2){0, 0})) {
        snprintf(edit_name, sizeof(edit_name), "%s", r->handle); edit_exact = false; igOpenPopup_Str("##identifier_edit", 0);
      }
      igGetItemRectMin(&lo); igGetItemRectMax(&hi);
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_IDENTIFIER_EDIT_TIP"));
      if (!ui_settings_seen("IDENTIFIER_EDIT")) ui_settings_new_bubble_for(lo.x, lo.y - igGetTextLineHeight() * .9f, igGetTextLineHeight(), "IDENTIFIER_EDIT");
      igSetNextWindowSize((ImVec2){360, 0}, ImGuiCond_Always);
      if (igBeginPopup("##identifier_edit", 0)) {
        popup_keep_visible();
        igTextColored((ImVec4){.6f, .8f, 1, 1}, "%s", LocalizeText("TEXT_IDENTIFIER_EDIT_TITLE"));
        igTextDisabled("@%s  +  %s", asking->handle, r->handle);
        igSetNextItemWidth(-1); if (igIsWindowAppearing()) igSetKeyboardFocusHere(0);
        igInputTextWithHint("##identifier_edit_name", LocalizeText("TEXT_IDENTIFIERS_HINT"), edit_name, sizeof(edit_name), 0, NULL, NULL);
        if (igCheckbox(LocalizeLabel("TEXT_IDENTIFIER_EDIT_EXACT"), &edit_exact)) ui_settings_mark_seen("IDENTIFIER_EDIT");
        if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_IDENTIFIER_EDIT_EXACT_TIP"));
        char key[MAX_NICKNAME_LEN + 1]; identifier_key(edit_name, key, sizeof(key));
        igSpacing(); igBeginDisabled(strlen(key) < 2);
        if (colored_action(LocalizeLabel("TEXT_IDENTIFIER_EDIT_ACCEPT"), true)) {
          ui_settings_mark_seen("IDENTIFIER_EDIT");
          if (run((social_command){.action = SOCIAL_ACCEPT_REQUEST, .item_id = r->id, .value = edit_exact ? 1 : 0, .code = key})) igCloseCurrentPopup();
        }
        igEndDisabled(); igSameLine(0, -1);
        if (igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"), (ImVec2){0, 0})) igCloseCurrentPopup();
        igEndPopup();
      }
    }
    igSameLine(0, -1); bool has_reason = reason_for == r->id && reason[strspn(reason, " ")];
    igBeginDisabled(!has_reason);
    if (colored_action(LocalizeLabel("TEXT_DENY_05A2D733"), false) && run((social_command){.action = SOCIAL_REJECT_REQUEST, .item_id = r->id, .text = reason})) { reason[0] = 0; reason_for = 0; }
    igEndDisabled();
    if (!has_reason && igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", LocalizeText("TEXT_HANDLE_DENY_NEEDS_REASON"));
    admin_card_end(); igPopID();
  }
  if (!any) centered_heading(LocalizeText(type == SOCIAL_CLAN_CLAIM_REQUEST ? "TEXT_TOP_CLANS_NO_CLAIMS" : "TEXT_IDENTIFIERS_NO_REQUESTS"), (ImVec4){.65f, .7f, .75f, 1});
}

// The admins' tabs: the reserved accounts, and the claims of them.
static int claims_waiting(const social_snapshot* d) {
  int n = 0; for (size_t i = 0; i < d->request_count; i++) if (d->requests[i].type == SOCIAL_CLAIM_REQUEST && own_decidable(d, &d->requests[i])) n++;
  return n;
}
static const social_reserved* reserved_of(const social_snapshot* d, social_id id) {
  for (size_t i = 0; i < d->reserved_count; i++) if (d->reserved[i].id == id) return &d->reserved[i];
  return NULL;
}
static void reserved_admin(const social_snapshot* d) {
  igPushTextWrapPos(0); igTextDisabled("%s", LocalizeText("TEXT_RESERVED_ABOUT")); igPopTextWrapPos();
  if (colored_action(LocalizeLabel("TEXT_RESERVED_NEW"), true)) reserved_edit_open(0, "", NULL, 0);
  igSpacing();
  for (size_t i = 0; i < d->reserved_count; i++) {
    const social_reserved* r = &d->reserved[i];
    igPushID_Int((int)r->id); admin_card_begin("reserved_account");
    igBeginGroup(); reserved_summary(r); igEndGroup();
    if (igButton(LocalizeLabel("TEXT_RESERVED_EDIT"), (ImVec2){0, 0})) {
      const char* triggers[SOCIAL_RESERVED_TRIGGERS]; for (int k = 0; k < SOCIAL_RESERVED_TRIGGERS; k++) triggers[k] = r->triggers[k];
      reserved_edit_open(r->id, r->name, triggers, r->trigger_count);
    }
    igSameLine(0, -1);
    static social_id confirm;
    if (confirm == r->id) {
      if (colored_action(LocalizeLabel("TEXT_RESERVED_DELETE_CONFIRM"), false)) { run((social_command){.action = SOCIAL_DELETE_RESERVED, .item_id = r->id}); confirm = 0; }
      igSameLine(0, -1); if (igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"), (ImVec2){0, 0})) confirm = 0;
    } else if (igButton(LocalizeLabel("TEXT_DELETE_E2D0A549"), (ImVec2){0, 0})) confirm = r->id;
    // Banned from activities: off Top Scores, Top Clans and the ranking cards, and nothing it plays counts for a clan.
    igSameLine(0, 16); bool banned = r->banned;
    if (igCheckbox(LocalizeLabel("TEXT_RESERVED_BAN"), &banned)) run((social_command){.action = SOCIAL_BAN_RESERVED, .item_id = r->id, .value = banned ? 1 : 0});
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_RESERVED_BAN_HINT"));
    admin_card_end(); igPopID();
  }
  if (!d->reserved_count) centered_heading(LocalizeText("TEXT_RESERVED_NONE"), (ImVec4){.65f, .7f, .75f, 1});
  reserved_edit_popup();
}
static void claims_admin(const social_snapshot* d) {
  static char reason[128]; static social_id reason_for; bool any = false;
  for (size_t i = 0; i < d->request_count; i++) {
    const social_request* q = &d->requests[i]; const social_profile* asking = social_get_profile(d, q->actor_id);
    const social_reserved* r = reserved_of(d, q->team_id);
    if (q->type != SOCIAL_CLAIM_REQUEST || !own_decidable(d, q) || !asking || !r) continue;
    any = true; igPushID_Int((int)q->id); admin_card_begin("account_claim");
    user_link(d, asking->id, name_of(d, asking->id));
    igSameLine(0, 12); igTextColored((ImVec4){.55f, .82f, 1, 1}, "@%s  \xe2\x86\x92", asking->handle);
    igSameLine(0, 8); igBeginGroup(); reserved_summary(r); igEndGroup();
    char stamp[32]; date_text(q->created_at, stamp, sizeof(stamp)); igTextDisabled("%s", stamp);
    char* typed = reason_for == q->id ? reason : ""; char local[128]; snprintf(local, sizeof(local), "%s", typed);
    igSetNextItemWidth(-1);
    if (igInputTextWithHint("##claim_reason", LocalizeText("TEXT_HANDLE_DENY_REASON"), local, sizeof(local), 0, NULL, NULL)) { reason_for = q->id; snprintf(reason, sizeof(reason), "%s", local); }
    if (colored_action(LocalizeLabel("TEXT_ACCEPT_89713B9C"), true)) run((social_command){.action = SOCIAL_ACCEPT_REQUEST, .item_id = q->id});
    igSameLine(0, -1); bool has_reason = reason_for == q->id && reason[strspn(reason, " ")];
    igBeginDisabled(!has_reason);
    if (colored_action(LocalizeLabel("TEXT_DENY_05A2D733"), false) && run((social_command){.action = SOCIAL_REJECT_REQUEST, .item_id = q->id, .text = reason})) { reason[0] = 0; reason_for = 0; }
    igEndDisabled();
    if (!has_reason && igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", LocalizeText("TEXT_HANDLE_DENY_NEEDS_REASON"));
    admin_card_end(); igPopID();
  }
  if (!any) centered_heading(LocalizeText("TEXT_CLAIMS_NONE"), (ImVec4){.65f, .7f, .75f, 1});
}

// The first places of a ranking list (the Player Ranking, Top Scores): a strip in the place's medal colour that
// fades to the right, as each cell's own background so it scrolls with its row, and with enhanced visuals, as on
// the servers' leaderboards, a shine that crosses it, one row after the other, held inside the list under its
// header. Called right after igTableNextRow; leaves the cursor in the first column. place: 0 for the first.
// Every board's places: the first three are gold, silver and bronze (the achievement tiers' colours 2, 1, 0) and
// carry 🥇 🥈 🥉; after them a plain number, in white. -1: no colour.
static int place_tier(int place) { return place == 0 ? 2 : place == 1 ? 1 : place == 2 ? 0 : -1; }
static void place_mark(int place, float row_height, bool hidden) {
  if (place < 3 && !hidden) {
    static const char* const medals[3] = {"\xF0\x9F\xA5\x87", "\xF0\x9F\xA5\x88", "\xF0\x9F\xA5\x89"};
    ImVec2 at; igGetCursorScreenPos(&at); float size = fminf(row_height - 2, igGetFontSize() * 1.7f);
    ImDrawList_AddText_FontPtr(igGetWindowDrawList(), igGetFont(), size, (ImVec2){at.x + 8, at.y + (row_height - size) * .5f}, 0xffffffff, medals[place], NULL, 0, NULL);
    igDummy((ImVec2){8 + size, row_height});
    return;
  }
  igSetCursorPosX(igGetCursorPosX() + 12); igSetCursorPosY(igGetCursorPosY() + (row_height - igGetTextLineHeight()) * .5f);
  if (hidden) igTextDisabled("-"); else igText("%d", place + 1);
}
// A white gradient from x0 (alpha a0) to x1 (a1), top to bottom, cut to left..right with the alphas where it is cut.
static void shine_half(ImDrawList* draw, float x0, float x1, float a0, float a1, float left, float right, float top, float bottom) {
  float from = fmaxf(x0, left), to = fminf(x1, right);
  if (to <= from || x1 <= x0) return;
  float alpha_from = a0 + (a1 - a0) * (from - x0) / (x1 - x0), alpha_to = a0 + (a1 - a0) * (to - x0) / (x1 - x0);
  ImU32 start = 0x00ffffff | (ImU32)(alpha_from + .5f) << 24, end = 0x00ffffff | (ImU32)(alpha_to + .5f) << 24;
  ImDrawList_AddRectFilledMultiColor(draw, (ImVec2){from, top}, (ImVec2){to, bottom}, start, end, end, start);
}
static void ranking_row_strip(int place, int medal_tier, float row_height) {
  // Total Score has four columns; the other boards have five. Always use the active table's layout.
  int columns=igTableGetColumnCount();if(columns<=0)return;
  ImU32 medal = igColorConvertFloat4ToU32(achievement_tier_color(medal_tier));
  for (int c = 0; c < columns; c++) igTableSetBgColor(ImGuiTableBgTarget_CellBg, (medal & 0x00ffffff) | ((ImU32)(0x57 * (columns - c) / columns) << 24), c);
  if (!social_env || !social_env->usr->usrs.enhanced_visuals) { igTableSetColumnIndex(0); return; }
  ImGuiTable* table=igGetCurrentTable();
  igTableSetColumnIndex(0);
  if(!table)return;
  // Use the table's real cell-background bounds. Cursor/available-width values can extend into
  // a nested child's padding or scrollbar, and table channel merging can replace a draw clip.
  ImRect first,last;igTableGetCellBgRect(&first,table,0);igTableGetCellBgRect(&last,table,columns-1);
  float left=fmaxf(first.Min.x,table->InnerClipRect.Min.x);
  float right=fminf(last.Max.x,table->InnerClipRect.Max.x);
  float clip_top=fmaxf(table->RowPosY1,table->Bg2ClipRectForDrawCmd.Min.y);
  float row_bottom=fmaxf(table->RowPosY2,table->RowPosY1+row_height+2*table->RowCellPaddingY);
  float clip_bottom=fminf(row_bottom,table->Bg2ClipRectForDrawCmd.Max.y);
  if(right<=left||clip_bottom<=clip_top)return;
  float now=(float)igGetTime();
  float width = right - left, band = fmaxf(40, width * .2f), period = 3.2f, travel = fmodf(now + place * .35f, period) / period, x = left - band + (width + band * 2) * travel;
  // Draw behind cell contents and CPU-clip every gradient vertex to this row's visible rectangle.
  igTablePushBackgroundChannel();
  ImDrawList* draw=igGetWindowDrawList();
  shine_half(draw, x - band * .5f, x, 0, 0x48, left, right, clip_top, clip_bottom);
  shine_half(draw, x, x + band * .5f, 0x48, 0, left, right, clip_top, clip_bottom);
  igTablePopBackgroundChannel();
}

// The region a board shows, chosen with the globe (the Global chat's icon): a button with the globe and the
// region's name, which opens the list of regions. present: the regions there is something to show for (NULL:
// all of them); the others are greyed out. Returns whether another was chosen.
static void region_globe_label(int region, char* out, size_t size) {
  char glyph[5]; emoji_utf8(0xe9ca, glyph);
  snprintf(out, size, "%s  %s", glyph, region > 0 && region < SOCIAL_REGIONS ? ui_social_region_label(region) : LocalizeText("TEXT_LEADERBOARD_ALL_REGIONS"));
}
float ui_social_region_globe_width(int region) {
  char label[96]; region_globe_label(region, label, sizeof(label));
  ImVec2 size; igCalcTextSize(&size, label, NULL, false, -1);
  return size.x + igGetStyle()->FramePadding.x * 2;
}
static bool board_region_loaded;static int board_region_choice;static long long board_region_until;
void ui_social_board_choose_region(int region){board_region_loaded=true;board_region_choice=region;board_region_until=(long long)time(NULL)+1800;FILE* file=fopen("app/res/user/board-region.cfg","w");if(file){fprintf(file,"%d %lld\n",region,board_region_until);fclose(file);}}
int ui_social_board_region(void){
 if(!board_region_loaded){board_region_loaded=true;FILE* file=fopen("app/res/user/board-region.cfg","r");if(file){if(fscanf(file,"%d %lld",&board_region_choice,&board_region_until)!=2)board_region_until=0;fclose(file);}}
 long long now=(long long)time(NULL);if(board_region_until>now&&board_region_until<=now+1800&&board_region_choice>=0&&board_region_choice<SOCIAL_REGIONS)return board_region_choice;
 return ui_social_self_region();
}
bool ui_social_region_globe(const char* id, int* region, const bool* present) {
  *region=ui_social_board_region();
  char label[128]; region_globe_label(*region, label, sizeof(label));
  size_t length = strlen(label); snprintf(label + length, sizeof(label) - length, "###%s", id);
  bool changed = false;
  igPushID_Str(id);
  if (igButton(label, (ImVec2){0, 0})) igOpenPopup_Str("##region_list", 0);
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_REGION_GLOBE_TOOLTIP"));
  if (igBeginPopup("##region_list", 0)) {
    for (int r = 0; r < SOCIAL_REGIONS; r++) {
      bool usable = !r || !present || present[r];
      igBeginDisabled(!usable);
      if (igSelectable_Bool(r ? ui_social_region_label(r) : LocalizeText("TEXT_LEADERBOARD_ALL_REGIONS"), *region == r, 0, (ImVec2){0, 0}) && *region != r) { *region = r;ui_social_board_choose_region(r); changed = true; }
      igEndDisabled();
    }
    igEndPopup();
  }
  igPopID();
  return changed;
}

// A row of buttons, centred, the chosen one lit. Returns whether another was chosen.
static bool centered_choice(const char* const* labels, int count, int* chosen, int id) {
  ImGuiStyle* style = igGetStyle(); float total = 0; ImVec2 room; bool changed = false;
  for (int i = 0; i < count; i++) { ImVec2 size; igCalcTextSize(&size, labels[i], NULL, true, -1); total += size.x + style->FramePadding.x * 2 + (i ? style->ItemSpacing.x : 0); }
  igGetContentRegionAvail(&room);
  igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - total) * .5f));
  for (int i = 0; i < count; i++) {
    if (i) igSameLine(0, -1);
    bool selected = *chosen == i;
    igPushID_Int(id + i);
    if (selected) igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.12f, .36f, .70f, 1});
    if (igButton(labels[i], (ImVec2){0, 0}) && !selected) { *chosen = i; changed = true; }
    if (selected) igPopStyleColor(1);
    igPopID();
  }
  return changed;
}

// What is known of a reserved account: from the snapshot once signed in, else from the Top Scores answer.
static const social_reserved* reserved_known(const social_snapshot* d, social_id id) {
  const social_reserved* r = d->available ? reserved_of(d, id) : NULL;
  if (r) return r;
  int count = 0; const social_reserved* list = score_board_reserved(&count);
  for (int i = 0; i < count; i++) if (list[i].id == id) return &list[i];
  return NULL;
}
// The picture of an account nobody has: a grey disc with a question mark.
static void unclaimed_avatar(ImVec2 center, float radius) {
  ImDrawList* draw = igGetWindowDrawList();
  ImDrawList_AddCircleFilled(draw, center, radius, 0xff4a4440, 0);
  ImFont* font = igGetFont(); float size = radius * 1.3f; ImVec2 extent;
  ImFont_CalcTextSizeA(&extent, font, size, FLT_MAX, 0, "?", NULL, NULL);
  ImDrawList_AddText_FontPtr(draw, font, size, (ImVec2){roundf(center.x - extent.x * .5f), roundf(center.y - extent.y * .5f)}, 0xffe8e8e8, "?", NULL, 0, NULL);
}

// The window a name of the Top Scores board opens when it is nobody's account. A reserved account shows like a
// profile (its name, "@unclaimed_user", a "?" for a picture, and what the observers credited it with); a name
// that is not even that only says how to claim it. Both tell to sign up and claim it, and let the community
// admins make it a reserved account or change the one it is.
// An unclaimed account playing for more than one clan (backend reserved_clans.go): its name is drawn
// "TAG [+] - Name", the [+] in blue; hovering it says so, clicking it lists its clans with their last games.
static unsigned multi_clans_reserved; static char multi_clans_clan[12]; static bool multi_clans_requested;
static void ago_span(long long seconds, char* out, size_t size);
static void clan_dotted_number(long long value,char* out,size_t size);
// "TAG [+] - rest" of a name "TAG - rest" (tag: the backend's multiTag); false, and the name as it is, otherwise.
static bool multi_clan_compose(char* out, size_t size, const char* name, const char* tag) {
  size_t n = tag ? strlen(tag) : 0;
  if (!n || strncmp(name, tag, n) || strncmp(name + n, " - ", 3)) { snprintf(out, size, "%s", name); return false; }
  snprintf(out, size, "%s [+] - %s", tag, name + n + 3); return true;
}
// Paints the [+] of a composed name drawn at text (font size: the current one), and tells whether the mouse is on
// it (then with its tooltip and a hand). clip_right: where the name is cut off.
static bool multi_clan_plus(ImDrawList* draw, ImVec2 text, const char* tag, float clip_right) {
  char before[24]; snprintf(before, sizeof(before), "%s ", tag);
  ImVec2 lead, plus; igCalcTextSize(&lead, before, NULL, false, -1); igCalcTextSize(&plus, "[+]", NULL, false, -1);
  ImVec2 min = {text.x + lead.x, text.y}, max = {min.x + plus.x, min.y + igGetTextLineHeight()};
  if (max.x > clip_right) return false;
  ImVec2 mouse; igGetMousePos(&mouse);
  // the row's own button is active while clicked, which would block a plain window hover check
  bool hover = igIsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && mouse.x >= min.x - 2 && mouse.x <= max.x + 2 && mouse.y >= min.y && mouse.y <= max.y;
  if (hover) ImDrawList_AddRectFilled(draw, (ImVec2){min.x - 2, min.y}, (ImVec2){max.x + 2, max.y}, 0x40ffb05a, 3, 0);
  ImDrawList_AddText_Vec2(draw, min, hover ? 0xffffd08a : 0xffffb05a, "[+]", NULL);
  if (hover) { igSetMouseCursor(ImGuiMouseCursor_Hand); igSetTooltip("%s", LocalizeText("TEXT_MULTI_CLAN_HINT")); }
  return hover;
}
static void multi_clan_open(unsigned reserved, const char* clan) {
  multi_clans_reserved = reserved; snprintf(multi_clans_clan, sizeof(multi_clans_clan), "%s", clan ? clan : ""); multi_clans_requested = true;
}
// The list the [+] opens: each clan (the page's first) with its last games.
static void multi_clans_popup(void) {
  if (multi_clans_requested) { multi_clans_requested = false; igOpenPopup_Str("##multi_clans", 0); }
  // many clans would run off the screen, so the popup scrolls past 85% of it
  float em = igGetFontSize(); ImGuiViewport* view = igGetMainViewport(); igSetNextWindowSize((ImVec2){em * 24, 0}, ImGuiCond_Always);
  igSetNextWindowSizeConstraints((ImVec2){em * 24, 0}, (ImVec2){em * 24, view->WorkSize.y * .85f}, NULL, NULL);
  if (!igBeginPopup("##multi_clans", 0)) return; popup_keep_visible();
  ImVec4 muted = {.65f, .7f, .75f, 1};
  centered_heading(LocalizeText("TEXT_MULTI_CLAN_TITLE"), muted);
  igTextWrapped("%s", LocalizeText("TEXT_MULTI_CLAN_HINT")); igSpacing();
  const reserved_clans* r = reserved_clans_want(multi_clans_reserved, multi_clans_clan, ui_social_token());
  if (!r->answered) igTextDisabled("%s", LocalizeText("TEXT_LOADING"));
  else if (r->failed || !r->count) igTextDisabled("%s", LocalizeText("TEXT_MULTI_CLAN_EMPTY"));
  long long now = (long long) time(NULL);
  for (int i = 0; r->answered && i < r->count; i++) {
    const reserved_clan_games* c = &r->clans[i];
    igSeparator(); igTextColored((ImVec4){.35f, .69f, 1, 1}, "%s", c->tag); if (c->name[0]) { igSameLine(0, 6); igTextColored(muted, "%s", c->name); }
    igTextColored(muted, "%s", LocalizeText("TEXT_MULTI_CLAN_LAST"));
    if (!c->game_count) igTextDisabled("%s", LocalizeText("TEXT_MULTI_CLAN_EMPTY"));
    for (int k = 0; k < c->game_count; k++) {
      const reserved_clan_game* g = &c->games[k]; char score[32], span[40], ago[64]; clan_dotted_number(g->score, score, sizeof(score));
      ago_span(now > g->at ? now - g->at : 0, span, sizeof(span)); snprintf(ago, sizeof(ago), LocalizeText("TEXT_TOP_SCORES_AGO"), span);
      // server and time on their own line, one line was wider than the popup
      igBulletText("%s  %s", g->name, score);
      float indent = igGetTreeNodeToLabelSpacing(); igIndent(indent);
      igPushStyleColor_Vec4(ImGuiCol_Text, muted); igTextWrapped("%s  \xc2\xb7  %s", g->server, ago); igPopStyleColor(1);
      igUnindent(indent);
    }
  }
  igSpacing(); if (igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"), (ImVec2){-1, 0})) igCloseCurrentPopup();
  igEndPopup();
}
static score_board_entry unclaimed_entry;
static bool unclaimed_requested;
static void unclaimed_popup(const social_snapshot* d) {
  multi_clans_popup();
  if (unclaimed_requested) { unclaimed_requested = false; igOpenPopup_Str("##unclaimed", 0); }
  igSetNextWindowSize((ImVec2){440, 0}, ImGuiCond_Always);
  if (!igBeginPopup("##unclaimed", 0)) { reserved_edit_popup(); return; } popup_keep_visible();
  const score_board_entry* e = &unclaimed_entry;
  if(e->anonymous){ImVec2 pos;igGetCursorScreenPos(&pos);igDummy((ImVec2){48,48});unclaimed_avatar((ImVec2){pos.x+24,pos.y+24},24);igSameLine(0,-1);igTextUnformatted(LocalizeText("TEXT_ANONYMOUS_SCORE_PROFILE"),NULL);igEndPopup();return;}
  const social_reserved* r = e->reserved ? reserved_known(d, e->reserved) : NULL;
  if (r) {
    // As the top of a profile: the picture, and beside it the name, the handle and the state.
    ImVec2 pos; igGetCursorScreenPos(&pos); igDummy((ImVec2){48, 48}); unclaimed_avatar((ImVec2){pos.x + 24, pos.y + 24}, 24);
    igSameLine(0, -1); igBeginGroup();
    ImVec2 name_room;igGetContentRegionAvail(&name_room);igPushTextWrapPos(igGetCursorPosX()+fmaxf(80,name_room.x-8));igTextWrapped("%s",r->name);igPopTextWrapPos();
    igTextColored((ImVec4){1, .72f, .3f, 1}, "%s", LocalizeText("TEXT_UNCLAIMED_ACCOUNT"));igSameLine(0,4);draw_claimable_check();
    igTextDisabled("@%s", "unclaimed_user");
    igEndGroup(); igSeparator();
    if (igBeginTable("unclaimed_statistics", 2, ImGuiTableFlags_SizingStretchProp, (ImVec2){0, 0}, 0)) {
      igTableSetupColumn("##stat_label", ImGuiTableColumnFlags_WidthStretch, 1, 0); igTableSetupColumn("##stat_value", ImGuiTableColumnFlags_WidthStretch, 1, 0);
      profile_flagged_number("TEXT_BEST_SCORE_603E8742", r->best_score, r->has_best_flags ? &r->best_flags : NULL);
      profile_number("TEXT_TOTAL_KILLS_7FA43581", r->kills);
      profile_number("TEXT_TOTAL_DEATHS_70218107", r->deaths);
      char played[48]; duration(r->play_time, played, sizeof(played)); profile_stat("TEXT_TOTAL_TIME_PLAYED", played);
      {const int counts[3] = {r->score_50k, r->score_100k, r->score_300k}; profile_marks_rows(d, "unclaimed_statistics", 0, r->id, counts);}
      char names[128] = "";
      for (int k = 0; k < r->trigger_count; k++) { if (k) strncat(names, ", ", sizeof(names) - strlen(names) - 1); strncat(names, r->triggers[k], sizeof(names) - strlen(names) - 1); }
      profile_stat("TEXT_PROFILE_SNAKE_NAMES", names);
      igEndTable();
    }
    score_flags_popup(d);
    igSeparator();
  } else {
    {ImFont* bold = social_env ? social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size] : NULL;
     if (bold) igPushFont(bold, bold->LegacySize * 1.2f);
     centered_heading(e->name, (ImVec4){1, .78f, .35f, 1});
     if (bold) igPopFont();}
    centered_heading(LocalizeText("TEXT_UNCLAIMED_ACCOUNT"), (ImVec4){.6f, .8f, 1, 1});
  }
  igPushTextWrapPos(0); igTextWrapped("%s", LocalizeText("TEXT_UNCLAIMED_ABOUT")); igPopTextWrapPos();
  const social_profile* me = d->available ? social_get_profile(d, d->self_id) : NULL;
  if (me && me->community_role >= 2) {
    igSeparator();
    if (r) {
      igTextDisabled("%s", LocalizeText("TEXT_UNCLAIMED_ADMIN_RESERVED"));
      if (igButton(LocalizeLabel("TEXT_RESERVED_EDIT"), (ImVec2){-1, 0})) {
        const char* triggers[SOCIAL_RESERVED_TRIGGERS]; for (int k = 0; k < SOCIAL_RESERVED_TRIGGERS; k++) triggers[k] = r->triggers[k];
        reserved_edit_open(r->id, r->name, triggers, r->trigger_count);
        igCloseCurrentPopup();
      }
    } else if (igButton(LocalizeLabel("TEXT_UNCLAIMED_ADMIN_ADD"), (ImVec2){-1, 0})) {
      const char* triggers[1] = {e->name};
      reserved_edit_open(0, e->name, triggers, 1);
      igCloseCurrentPopup();
    }
  }
  if (igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"), (ImVec2){-1, 0})) igCloseCurrentPopup();
  igEndPopup();
  reserved_edit_popup();
}

// The calendar of Top Scores, as the popup "##top_scores_days": a month at a time, Monday first, in UTC as the
// board's days are. Days ahead and days the backend no longer keeps are greyed out. chosen: the day shown now
// (0: none). Returns the start of the day picked, or 0.
static long long top_scores_calendar(long long chosen,bool permanent) {
  static int year, month; long long today = (long long) time(NULL); today -= today % 86400;
  long long first = permanent?0:today - (long long) SCORE_BOARD_DAYS_KEPT * 86400;
  if (igIsPopupOpen_Str("##top_scores_days", 0) == false) { time_t at = (time_t) (chosen ? chosen : today); struct tm* t = gmtime(&at); if (t) { year = t->tm_year + 1900; month = t->tm_mon; } }
  long long picked = 0;
  igSetNextWindowSize((ImVec2){320, 0}, ImGuiCond_Always);
  if (!igBeginPopup("##top_scores_days", 0)) return 0;
  // Days from 1970-01-01 to the first of the month (UTC), without timegm.
  int y = year - (month < 2), m = (month + 10) % 12; long long era_day = (long long) 365 * y + y / 4 - y / 100 + y / 400 + (153 * m + 2) / 5 - 719468;
  long long start = era_day * 86400;
  static const int lengths[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int days = lengths[month] + (month == 1 && (year % 4 == 0 && (year % 100 != 0 || year % 400 == 0)));
  int lead = (int) ((era_day % 7 + 7 + 3) % 7);  // 1970-01-01 was a Thursday; Monday is 0
  // The month's name and the arrows to the months before and after.
  {static const char* const months[12] = {"TEXT_MONTH_1", "TEXT_MONTH_2", "TEXT_MONTH_3", "TEXT_MONTH_4", "TEXT_MONTH_5", "TEXT_MONTH_6", "TEXT_MONTH_7", "TEXT_MONTH_8", "TEXT_MONTH_9", "TEXT_MONTH_10", "TEXT_MONTH_11", "TEXT_MONTH_12"};
   char title[64]; snprintf(title, sizeof(title), "%s %d", LocalizeText(months[month]), year);
   igBeginDisabled(start <= first); if (igArrowButton("##calendar_back", ImGuiDir_Left)) { if (--month < 0) { month = 11; year--; } } igEndDisabled();
   igSameLine(0, -1); ImVec2 room, size; igGetContentRegionAvail(&room); igCalcTextSize(&size, title, NULL, false, -1);
   float arrow = igGetFrameHeight(); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - arrow - size.x) * .5f)); igAlignTextToFramePadding(); igTextUnformatted(title, NULL);
   igSameLine(0, 0); igSetCursorPosX(igGetWindowWidth() - igGetStyle()->WindowPadding.x - arrow);
   igBeginDisabled(start + (long long) days * 86400 > today); if (igArrowButton("##calendar_next", ImGuiDir_Right)) { if (++month > 11) { month = 0; year++; } } igEndDisabled();}
  igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){0,igGetStyle()->FramePadding.y});
 if (igBeginTable("##calendar_days", 7, ImGuiTableFlags_SizingStretchSame, (ImVec2){0, 0}, 0)) {
    const char* names[7] = {"TEXT_DAY_MON", "TEXT_DAY_TUE", "TEXT_DAY_WED", "TEXT_DAY_THU", "TEXT_DAY_FRI", "TEXT_DAY_SAT", "TEXT_DAY_SUN"};
    igTableNextRow(0, 0);
    for (int k = 0; k < 7; k++) { igTableSetColumnIndex(k); igTextDisabled("%s", LocalizeText(names[k])); }
    for (int cell = 0; cell < lead + days; cell++) {
      if (cell % 7 == 0) igTableNextRow(0, 0);
      igTableSetColumnIndex(cell % 7);
      if (cell < lead) continue;
      int number = cell - lead + 1; long long at = start + (long long) (number - 1) * 86400; char label[16]; snprintf(label, sizeof(label), "%d", number);
      bool off = at > today || at < first, is_chosen = chosen && at == chosen, is_today = at == today;
      igPushID_Int(number);
      if (is_chosen) igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.12f, .36f, .70f, 1});
      else if (is_today) igPushStyleColor_Vec4(ImGuiCol_Text, (ImVec4){.45f, .85f, 1, 1});
      igBeginDisabled(off);
      if (igButton(label, (ImVec2){-1, 0})) { picked = at; igCloseCurrentPopup(); }
      igEndDisabled();
      if (is_chosen || is_today) igPopStyleColor(1);
      igPopID();
    }
    igEndTable();
  }igPopStyleVar(1);
  igPushTextWrapPos(0); igTextDisabled("%s", LocalizeText(permanent?"TEXT_SCORE_HISTORY_PERMANENT":"TEXT_TOP_SCORES_CALENDAR_UTC")); igPopTextWrapPos();
  igEndPopup();
  return picked;
}

// Developers' hard reset of a board (SOCIAL_DELETE_BOARD, board: 1 Top Scores, 2 Top Clans, 3 ranking cards): a red
// Delete All, asked once more before it is done. Whether the board was emptied.
static bool developer_delete_all(const social_snapshot* d, int board, const char* tooltip) {
  const social_profile* me = d->available ? social_get_profile(d, d->self_id) : NULL;
  if (!me || me->community_role < 3) return false;
  char id[32]; snprintf(id, sizeof(id), "##delete_board_%d", board);
  igPushID_Int(9100 + board);
  if (colored_action(LocalizeLabel("TEXT_DELETE_ALL_EF85AFA1"), false)) igOpenPopup_Str(id, 0);
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText(tooltip));
  bool done = false;
  if (igBeginPopup(id, 0)) {
    igPushTextWrapPos(igGetFontSize() * 22); igTextColored((ImVec4){1, .45f, .45f, 1}, "%s", LocalizeText(tooltip)); igTextUnformatted(LocalizeText("TEXT_DEV_DELETE_ALL_CONFIRM"), NULL); igPopTextWrapPos();
    center_row(action_width(LocalizeText("TEXT_DELETE_ALL_EF85AFA1")) + action_width(LocalizeText("TEXT_CANCEL_19766ED6")) + igGetStyle()->ItemSpacing.x);
    if (colored_action(LocalizeLabel("TEXT_DELETE_ALL_EF85AFA1"), false) && run((social_command){.action = SOCIAL_DELETE_BOARD, .value = board})) { done = true; igCloseCurrentPopup(); }
    igSameLine(0, -1); if (igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"), (ImVec2){0, 0})) igCloseCurrentPopup();
    igEndPopup();
  }
  igPopID();
  return done;
}
// A [BOTTED] Top Scores entry's flood: when it began, how long it lasted, how many bots and their names. A developer
// can take the tag off.
static score_board_entry botted_entry;
static bool botted_requested;
static void botted_popup(const social_snapshot* d, long long now) {
  if (botted_requested) { botted_requested = false; igOpenPopup_Str("##botted_info", 0); }
  igSetNextWindowSize((ImVec2){igGetFontSize() * 24, 0}, ImGuiCond_Always);
  if (!igBeginPopup("##botted_info", 0)) return; popup_keep_visible();
  const score_board_entry* e = &botted_entry; ImVec4 muted = {.65f, .7f, .75f, 1};
  centered_heading(LocalizeText("TEXT_BOTTED_TITLE"), (ImVec4){1, .35f, .35f, 1});
  {char line[96]; snprintf(line, sizeof(line), "%s  %d", e->reserved ? e->reserved_name : e->name, e->score); centered_heading(line, muted);}
  igPushTextWrapPos(0); igTextDisabled("%s", LocalizeText("WEB_BOTTED_HINT")); igPopTextWrapPos();
  igSeparator();
  if (!e->flood_start) igTextDisabled("%s", LocalizeText("TEXT_BOTTED_NO_DETAILS"));
  else if (igBeginTable("##botted_details", 2, ImGuiTableFlags_SizingStretchProp, (ImVec2){0, 0}, 0)) {
    char value[96], span[40];
    igTableNextRow(0, 0); igTableSetColumnIndex(0); igTextDisabled("%s", LocalizeText("TEXT_TOP_SCORES_SERVER")); igTableSetColumnIndex(1); igTextUnformatted(e->server, NULL);
    {time_t at = (time_t) e->flood_start; struct tm* t = gmtime(&at); value[0] = 0; if (t) strftime(value, sizeof(value), "%Y-%m-%d %H:%M UTC", t);
     igTableNextRow(0, 0); igTableSetColumnIndex(0); igTextDisabled("%s", LocalizeText("TEXT_BOTTED_STARTED")); igTableSetColumnIndex(1); igTextUnformatted(value, NULL);}
    long long lasted = e->flood_end > e->flood_start ? e->flood_end - e->flood_start : 0; duration(lasted < 60 ? 60 : lasted, span, sizeof(span));
    igTableNextRow(0, 0); igTableSetColumnIndex(0); igTextDisabled("%s", LocalizeText("TEXT_BOTTED_LASTED")); igTableSetColumnIndex(1); igTextUnformatted(span, NULL);
    // Seen within the last quarter of an hour: the flood may still be going on.
    if (now - e->flood_end < 15 * 60) { igSameLine(0, 8); igTextColored((ImVec4){1, .62f, .2f, 1}, "%s", LocalizeText("TEXT_BOTTED_ONGOING")); }
    if (e->flood_peak) { snprintf(value, sizeof(value), "%d", e->flood_peak); igTableNextRow(0, 0); igTableSetColumnIndex(0); igTextDisabled("%s", LocalizeText("TEXT_BOTTED_PEAK")); igTableSetColumnIndex(1); igTextUnformatted(value, NULL); }
    igEndTable();
    if (e->flood_name_count) {
      igSeparatorText(LocalizeText("TEXT_BOTTED_NAMES"));
      for (int k = 0; k < e->flood_name_count; k++) igBulletText("%s", e->flood_names[k]);
    }
  }
  const social_profile* me = d->available ? social_get_profile(d, d->self_id) : NULL;
  bool can_remove = me && me->community_role >= 3 && e->key[0];
  igSeparator();
  center_row(action_width(LocalizeText("TEXT_CLOSE_7D9EB7AC")) + (can_remove ? action_width(LocalizeText("TEXT_BOTTED_REMOVE")) + igGetStyle()->ItemSpacing.x : 0));
  if (can_remove) {
    if (colored_action(LocalizeLabel("TEXT_BOTTED_REMOVE"), false) && run((social_command){.action = SOCIAL_UNBOT_SCORE_ENTRY, .text = botted_entry.record[0] ? botted_entry.record : botted_entry.key})) { score_board_invalidate(); igCloseCurrentPopup(); }
    igSameLine(0, -1);
  }
  if (igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"), (ImVec2){0, 0})) igCloseCurrentPopup();
  igEndPopup();
}

// A flagged score (backend rivalless.go), from Top Scores, a profile, a clan's contributions or its Discarded
// Scores: why it was flagged. [RIVALLESS]: each stretch without rivals (score from and to), the points made with
// and without them, the players and the 5th place then, the bots against real players seen and the rules met,
// each value red where it gave the score away. [BOTTED]: the flood. Both: a tab for each. A developer can
// approve it: both tags go and it counts for its clan again.
static void clan_dotted_number(long long value,char* out,size_t size);
static score_flags flags_shown;
static bool flags_requested;
static const ImVec4 flag_red = {1, .35f, .35f, 1}, flag_orange = {1, .63f, .26f, 1}, flag_green = {.4f, .9f, .5f, 1}, flag_plain = {.92f, .94f, .96f, 1};
static void show_score_flags(const score_flags* f) { flags_shown = *f; flags_requested = true; }
// A developer's approval of a flagged score, asked once more first: approve_ask with its record, then approve_popup
// where it is drawn (true once approved and sent).
static char approve_record[160];
static bool approve_asked;
static void approve_ask(const char* record) { snprintf(approve_record, sizeof(approve_record), "%s", record); approve_asked = true; }
static bool approve_popup(void) {
  if (approve_asked) { approve_asked = false; igOpenPopup_Str("##approve_confirm", 0); }
  bool done = false;
  igSetNextWindowSize((ImVec2){igGetFontSize() * 22, 0}, ImGuiCond_Always);
  if (igBeginPopup("##approve_confirm", 0)) {
    centered_heading(LocalizeText("TEXT_FLAGS_APPROVE"), (ImVec4){.4f, .9f, .5f, 1});
    igPushTextWrapPos(0); igTextUnformatted(LocalizeText("TEXT_FLAGS_APPROVE_CONFIRM"), NULL); igPopTextWrapPos();
    center_row(action_width(LocalizeText("TEXT_FLAGS_APPROVE")) + action_width(LocalizeText("TEXT_CANCEL_19766ED6")) + igGetStyle()->ItemSpacing.x);
    if (colored_action(LocalizeLabel("TEXT_FLAGS_APPROVE"), true) && run((social_command){.action = SOCIAL_APPROVE_SCORE, .text = approve_record})) {
      score_board_invalidate(); clan_board_invalidate(); clan_invalid_invalidate(); player_games_invalidate(); done = true; igCloseCurrentPopup();
    }
    igSameLine(0, -1); if (igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"), (ImVec2){0, 0})) igCloseCurrentPopup();
    igEndPopup();
  }
  return done;
}
// A flagged score's dispute (backend disputes.go): the one ticket a score can ever have, for everyone. Opened from the
// flags popup's Dispute button: if someone opened it already, Show Ticket shows it read only (anyone may read it);
// else a signed-in player opens it here and writes in it under Tickets.
static bool dispute_asked, dispute_show_ticket, dispute_opened;
static char dispute_record[160];
static void dispute_ask(const char* record) {
  snprintf(dispute_record, sizeof(dispute_record), "%s", record);
  dispute_asked = true; dispute_show_ticket = dispute_opened = false;
  score_dispute_want(record, true);
}
static void dispute_wrapped(const char* text, ImVec4 color) { igPushStyleColor_Vec4(ImGuiCol_Text, color); igPushTextWrapPos(0); igTextUnformatted(text, NULL); igPopTextWrapPos(); igPopStyleColor(1); }
static void dispute_popup(const social_snapshot* d) {
  if (dispute_asked) { dispute_asked = false; igOpenPopup_Str("##score_dispute", 0); }
  igSetNextWindowSize((ImVec2){fminf(igGetFontSize() * 34, igGetMainViewport()->WorkSize.x - 24), 0}, ImGuiCond_Always);
  if (!igBeginPopup("##score_dispute", 0)) return; popup_keep_visible();
  const score_dispute* v = score_dispute_want(dispute_record, false); ImVec4 muted = {.65f, .7f, .75f, 1}, warn = {1, .7f, .3f, 1};
  centered_heading(LocalizeText("TEXT_DISPUTE_TITLE"), flag_orange);
  const social_profile* me = d && d->available ? social_get_profile(d, d->self_id) : NULL;
  bool open_it = false;
  if (!v->answered) centered_heading("...", muted);
  else if (v->failed) dispute_wrapped(LocalizeText("TEXT_DISPUTE_UNAVAILABLE"), muted);
  else if (v->exists && dispute_opened) dispute_wrapped(LocalizeText("TEXT_DISPUTE_OPENED"), (ImVec4){.4f, .9f, .5f, 1});
  else if (v->exists) {
    centered_heading(LocalizeText("TEXT_DISPUTE_EXISTS"), (ImVec4){1, 1, 1, 1});
    if (v->gone) centered_heading(LocalizeText("TEXT_DISPUTE_GONE"), muted);
    else if (dispute_show_ticket) {
      if (v->reason[0]) centered_heading(v->reason, (ImVec4){1, 1, 1, 1});
      centered_heading(LocalizeText(v->open ? "TEXT_DISPUTE_STATUS_OPEN" : v->approved ? "TEXT_DISPUTE_STATUS_APPROVED" : "TEXT_DISPUTE_STATUS_KEPT"), v->open ? warn : v->approved ? (ImVec4){.4f, .9f, .5f, 1} : muted);
      centered_heading(LocalizeText("TEXT_DISPUTE_READ_ONLY"), muted);
      ui_social_begin_child("##dispute_messages", (ImVec2){0, fminf(igGetFontSize() * 22, igGetMainViewport()->WorkSize.y * .5f)}, 0, 0);
      if (!v->count) centered_heading(LocalizeText("TEXT_DISPUTE_NO_MESSAGES"), muted);
      for (int i = 0; i < v->count; i++) {
        const score_dispute_message* m = &v->messages[i];
        if (m->system) { dispute_wrapped(LocalizeLegacyText(m->text), (ImVec4){.75f, .75f, 1, 1}); igSeparator(); continue; }
        char stamp[40] = ""; time_t at = (time_t) m->created; struct tm* t = gmtime(&at); if (t) strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M UTC", t);
        igTextColored(m->staff ? (ImVec4){.45f, .75f, 1, 1} : (ImVec4){1, 1, 1, 1}, "%s", m->who); igSameLine(0, -1); igTextDisabled("%s", stamp);
        igPushTextWrapPos(0); igTextUnformatted(m->text, NULL); igPopTextWrapPos(); igSeparator();
      }
      igEndChild();
    }
  } else if (me) {
    dispute_wrapped(LocalizeText("TEXT_DISPUTE_EXPLAIN"), (ImVec4){1, 1, 1, 1});
    dispute_wrapped(LocalizeText("TEXT_DISPUTE_PUBLIC_WARNING"), warn);
    open_it = true;
  } else dispute_wrapped(LocalizeText("TEXT_DISPUTE_SIGN_IN"), muted);
  igSeparator();
  bool show_button = v->answered && !v->failed && v->exists && !v->gone && !dispute_show_ticket && !dispute_opened;
  center_row(action_width(LocalizeText(open_it ? "TEXT_CANCEL_19766ED6" : "TEXT_CLOSE_7D9EB7AC")) + (open_it ? action_width(LocalizeText("TEXT_DISPUTE_OPEN")) + igGetStyle()->ItemSpacing.x : 0) + (show_button ? action_width(LocalizeText("TEXT_DISPUTE_SHOW_TICKET")) + igGetStyle()->ItemSpacing.x : 0));
  if (show_button) { if (colored_action(LocalizeLabel("TEXT_DISPUTE_SHOW_TICKET"), true)) dispute_show_ticket = true; igSameLine(0, -1); }
  if (open_it) {
    if (colored_action(LocalizeLabel("TEXT_DISPUTE_OPEN"), true) && run((social_command){.action = SOCIAL_OPEN_DISPUTE, .text = dispute_record})) { dispute_opened = true; score_dispute_want(dispute_record, true); }
    igSameLine(0, -1);
  }
  if (igButton(LocalizeLabel(open_it ? "TEXT_CANCEL_19766ED6" : "TEXT_CLOSE_7D9EB7AC"), (ImVec2){0, 0})) igCloseCurrentPopup();
  igEndPopup();
}
static void flags_row(const char* label, const char* value, ImVec4 color) { igTableNextRow(0, 0); igTableSetColumnIndex(0); igTextDisabled("%s", label); igTableSetColumnIndex(1); igTextColored(color, "%s", value); }
// A bullet whose text wraps inside the window (igBulletText never wraps, so long lines ran past the edges).
static void wrapped_bullet(const char* text) {
  igBullet(); igSameLine(0, igGetStyle()->ItemInnerSpacing.x);
  igPushTextWrapPos(0); igTextUnformatted(text, NULL); igPopTextWrapPos();
}
static void rivalless_details(const score_flags* f) {
  char value[96], a[32], b[32];
  igPushTextWrapPos(0); igTextDisabled("%s", LocalizeText("TEXT_RIVALLESS_HINT")); igPopTextWrapPos();
  if (!f->has_rivals) { igTextDisabled("%s", LocalizeText("TEXT_FLAGS_NO_DETAILS")); return; }
  if (igBeginTable("##rivalless_details", 2, ImGuiTableFlags_SizingStretchProp, (ImVec2){0, 0}, 0)) {
    for (int k = 0; k < f->span_count; k++) { clan_dotted_number(f->span_from[k], a, sizeof(a)); clan_dotted_number(f->span_to[k], b, sizeof(b)); snprintf(value, sizeof(value), "%s -> %s", a, b); flags_row(LocalizeText("TEXT_RIVALLESS_WITHOUT_RIVALS"), value, flag_orange); }
    bool alone_won = f->alone >= f->with;
    clan_dotted_number(f->alone, value, sizeof(value)); flags_row(LocalizeText("TEXT_RIVALLESS_POINTS_ALONE"), value, alone_won ? flag_red : flag_plain);
    clan_dotted_number(f->with, value, sizeof(value)); flags_row(LocalizeText("TEXT_RIVALLESS_POINTS_WITH"), value, alone_won ? flag_plain : flag_green);
    if (f->players_max) {
      if (f->players_min == f->players_max) snprintf(value, sizeof(value), "%d", f->players_max); else snprintf(value, sizeof(value), "%d - %d", f->players_min, f->players_max);
      flags_row(LocalizeText("TEXT_RIVALLESS_PLAYERS"), value, f->players_min < 70 ? flag_red : f->players_min < 120 ? flag_orange : flag_plain);
    }
    if (f->fifth >= 0) { clan_dotted_number(f->fifth, value, sizeof(value)); flags_row(LocalizeText("TEXT_RIVALLESS_FIFTH"), value, f->fifth < 2500 ? flag_red : flag_plain); }
    if (f->top_min >= 0) { snprintf(value, sizeof(value), "%d", f->top_min); flags_row(LocalizeText("TEXT_RIVALLESS_TOP_MIN"), value, f->top_min < 7 ? flag_red : flag_plain); }
    if (f->snakes > 0) { double bots = 100.0 * f->bots / f->snakes;
      snprintf(value, sizeof(value), "%.1f%%", bots); flags_row(LocalizeText("TEXT_RIVALLESS_BOTS_SEEN"), value, bots >= 90 ? flag_red : bots >= 50 ? flag_orange : flag_green);
      snprintf(value, sizeof(value), "%.1f%%", 100 - bots); flags_row(LocalizeText("TEXT_RIVALLESS_REAL_SEEN"), value, bots >= 90 ? flag_red : bots >= 50 ? flag_orange : flag_green); }
    value[0] = 0;
    if (f->sources & 1) snprintf(value, sizeof(value), "%s", LocalizeText("TEXT_RIVALLESS_BY_OBSERVER"));
    if (f->sources & 2) { size_t n = strlen(value); snprintf(value + n, sizeof(value) - n, "%s%s", n ? ", " : "", LocalizeText("TEXT_RIVALLESS_BY_GAME")); }
    if (value[0]) flags_row(LocalizeText("TEXT_RIVALLESS_READ_BY"), value, flag_plain);
    igEndTable();
  }
  if (f->rules) {
    igSeparatorText(LocalizeText("TEXT_RIVALLESS_RULES"));
    const char* rules[5] = {"TEXT_RIVALLESS_RULE_FEW", "TEXT_RIVALLESS_RULE_BOTS_90", "TEXT_RIVALLESS_RULE_BOTS_99", "TEXT_RIVALLESS_RULE_EMPTY_TOP5", "TEXT_RIVALLESS_RULE_SHORT_TOP"};
    igPushStyleColor_Vec4(ImGuiCol_Text, flag_red);
    for (int k = 0; k < 5; k++) if (f->rules & 1 << k) wrapped_bullet(LocalizeText(rules[k]));
    igPopStyleColor(1);
  }
}
static void ai_details(const score_flags* f) {
  char value[96], a[32], b[32];
  igPushTextWrapPos(0); igTextDisabled("%s", LocalizeText("TEXT_AI_FLAG_HINT")); igPopTextWrapPos();
  int total = f->ai_points + f->ai_player_points;
  if (total <= 0) return;
  if (igBeginTable("##ai_details", 2, ImGuiTableFlags_SizingStretchProp, (ImVec2){0, 0}, 0)) {
    clan_dotted_number(f->ai_points, a, sizeof(a)); clan_dotted_number(total, b, sizeof(b));
    snprintf(value, sizeof(value), "%s / %s (%.0f%%)", a, b, 100.0 * f->ai_points / total); flags_row(LocalizeText("TEXT_AI_FLAG_POINTS"), value, flag_red);
    clan_dotted_number(f->ai_player_points, value, sizeof(value)); flags_row(LocalizeText("TEXT_AI_FLAG_PLAYER_POINTS"), value, flag_plain);
    igEndTable();
  }
}
static void botted_details(const score_flags* f) {
  char value[96], span[40];
  igPushTextWrapPos(0); igTextDisabled("%s", LocalizeText("WEB_BOTTED_HINT")); igPopTextWrapPos();
  if (!f->flood_start) { igTextDisabled("%s", LocalizeText("TEXT_BOTTED_NO_DETAILS")); return; }
  if (igBeginTable("##flags_flood", 2, ImGuiTableFlags_SizingStretchProp, (ImVec2){0, 0}, 0)) {
    time_t at = (time_t) f->flood_start; struct tm* t = gmtime(&at); value[0] = 0; if (t) strftime(value, sizeof(value), "%Y-%m-%d %H:%M UTC", t);
    flags_row(LocalizeText("TEXT_BOTTED_STARTED"), value, flag_plain);
    long long lasted = f->flood_end > f->flood_start ? f->flood_end - f->flood_start : 0; duration(lasted < 60 ? 60 : lasted, span, sizeof(span)); flags_row(LocalizeText("TEXT_BOTTED_LASTED"), span, flag_plain);
    if (f->flood_peak) { snprintf(value, sizeof(value), "%d", f->flood_peak); flags_row(LocalizeText("TEXT_BOTTED_PEAK"), value, flag_red); }
    if (f->flood_peak_recent) { snprintf(value, sizeof(value), "%d", f->flood_peak_recent); flags_row(LocalizeText("TEXT_BOTTED_PEAK_RECENT"), value, f->flood_peak_recent >= 16 ? flag_red : flag_plain); }
    if (f->flood_players_peak) { if (f->flood_players_before) snprintf(value, sizeof(value), "%d -> %d", f->flood_players_before, f->flood_players_peak); else snprintf(value, sizeof(value), "? -> %d", f->flood_players_peak); flags_row(LocalizeText("TEXT_BOTTED_PLAYERS"), value, flag_plain); }
    igEndTable();
  }
  if (f->flood_name_count) { igSeparatorText(LocalizeText("TEXT_BOTTED_NAMES")); igPushStyleColor_Vec4(ImGuiCol_Text, flag_red); for (int k = 0; k < f->flood_name_count; k++) igBulletText("%s", f->flood_names[k]); igPopStyleColor(1); }
}
// The proof of a flagged score, as the game draws it: what was seen of the server as the score was flagged (by an
// observer, or the player's own game where none was): its minimap, players, bots against real players and top ten,
// bots' names in red. A [BOTTED] score has its whole flood too: what set it off, moment by moment, and the server at
// its start and its strongest, the snakes of the name that set it off as red dots on the minimap.
static bool proof_requested;
static void proof_view_block(const proof_view* v, const char* title, const flood_trigger* t, int id, const char* target, bool compact) {
  ImVec4 muted = {.65f, .7f, .75f, 1}; char value[96];
  igSeparatorText(title);
  {time_t at = (time_t) v->at; struct tm* tm = gmtime(&at); value[0] = 0; if (tm) strftime(value, sizeof(value), "%Y-%m-%d %H:%M:%S UTC", tm);
   char line[200]; snprintf(line, sizeof(line), "%s  %s  -  %s", value, v->server, LocalizeText(v->by_player ? "TEXT_PROOF_BY_PLAYER" : "TEXT_PROOF_BY_OBSERVER")); centered_heading(line, muted);}
  float across = igGetFontSize() * (compact ? 9.5f : 12); ImVec2 at; igGetCursorScreenPos(&at); ImDrawList* draw = igGetWindowDrawList();
  ImVec2 centre = {at.x + across * .5f, at.y + across * .5f};
  ImDrawList_AddCircleFilled(draw, centre, across * .5f, 0xe0201a16, 64);
  ImDrawList_AddCircle(draw, centre, across * .5f, 0x80a0a8b0, 64, 1.5f);
  if (v->size > 0) {
    float dot = across / v->size;
    for (int y = 0; y < v->size; y++) for (int x = 0; x < v->size; x++) {
      int i = y * v->size + x;
      if (v->bits[i / 8] & 0x80 >> (i % 8)) ImDrawList_AddRectFilled(draw, (ImVec2){at.x + x * dot, at.y + y * dot}, (ImVec2){at.x + (x + 1) * dot, at.y + (y + 1) * dot}, 0xd0e0e0e0, 0, 0);
    }
  } else { ImVec2 size; const char* none = LocalizeText("TEXT_PROOF_NO_MAP"); igCalcTextSize(&size, none, NULL, false, across - 16); ImDrawList_AddText_Vec2(draw, (ImVec2){centre.x - size.x * .5f, centre.y - size.y * .5f}, 0xff909090, none, NULL); }
  // The snakes that set the flood off, where they were in the world (a square of 2 grd across, as the minimap).
  if (t && t->grd > 0) for (int k = 0; k < t->snake_count; k++) {
    ImVec2 p = {at.x + t->snakes[k].x / (2.f * t->grd) * across, at.y + t->snakes[k].y / (2.f * t->grd) * across};
    ImDrawList_AddCircleFilled(draw, p, 4.5f, 0xff201a16, 12); ImDrawList_AddCircleFilled(draw, p, 3.2f, 0xff5a4dff, 12);
  }
  igDummy((ImVec2){across, across}); igSameLine(0, 16);
  igBeginGroup(); igPushID_Int(id);
  if (igBeginTable("##proof_numbers", 2, ImGuiTableFlags_SizingStretchProp, (ImVec2){0, 0}, 0)) {
    snprintf(value, sizeof(value), "%d", v->players); flags_row(LocalizeText("TEXT_RIVALLESS_PLAYERS"), value, v->players < 70 ? flag_red : v->players < 120 ? flag_orange : flag_plain);
    if (v->snakes > 0) { double bots = 100.0 * v->bots / v->snakes; snprintf(value, sizeof(value), "%.1f%%", bots); flags_row(LocalizeText("TEXT_RIVALLESS_BOTS_SEEN"), value, bots >= 90 ? flag_red : bots >= 50 ? flag_orange : flag_green); }
    snprintf(value, sizeof(value), "%d", v->top_count); flags_row(LocalizeText("TEXT_PROOF_ENTRIES"), value, v->top_count < 7 ? flag_red : flag_plain);
    igEndTable();
  }
  igSeparatorText(LocalizeText("TEXT_PROOF_TOP"));
  if (igBeginTable("##proof_top", 3, ImGuiTableFlags_SizingStretchProp, (ImVec2){0, 0}, 0)) {
    igTableSetupColumn("##place", ImGuiTableColumnFlags_WidthFixed, igGetFontSize() * 1.6f, 0); igTableSetupColumn("##nick", ImGuiTableColumnFlags_WidthStretch, 1, 0); igTableSetupColumn("##score", ImGuiTableColumnFlags_WidthFixed, igGetFontSize() * 4, 0);
    for (int i = 0; i < v->top_count; i++) {
      size_t n = strlen(v->top_names[i]); bool bot = n >= 5 && (!strcmp(v->top_names[i] + n - 5, "(bot)") || !strcmp(v->top_names[i] + n - 5, "?bot?"));
      bool is_target=target&&target[0]&&!strcmp(target,v->top_names[i]);
      igTableNextRow(0, 0);if(is_target)igTableSetBgColor(ImGuiTableBgTarget_RowBg0,igColorConvertFloat4ToU32((ImVec4){.15f,.7f,.35f,.15f}),-1);
      igTableSetColumnIndex(0);if(is_target)igTextColored(flag_green,"#%d",i+1);else igTextDisabled("#%d", i + 1);
      igTableSetColumnIndex(1);ImFont* bold=is_target&&social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;
      if(bold)igPushFont(bold,igGetFontSize());igTextColored(is_target?flag_green:bot?flag_red:flag_plain, "%s", v->top_names[i]);if(bold)igPopFont();
      igTableSetColumnIndex(2); clan_dotted_number(v->top_scores[i], value, sizeof(value)); {ImVec2 room, size; igGetContentRegionAvail(&room); igCalcTextSize(&size, value, NULL, false, -1); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, room.x - size.x));} igTextColored(is_target?flag_green:v->top_scores[i] < 2500 ? flag_red : muted, "%s", value);
    }
    igEndTable();
  }
  igPopID(); igEndGroup();
}
// A quick Quickest Rankers time's proof (2 minutes or less): the server at the game's start and as it reached its goal.
static void game_time(long long seconds, bool estimated, char* out, size_t size);
static char quick_proof_record[160], quick_proof_name[MAX_NICKNAME_LEN+1];
static bool quick_proof_requested;
static void quick_proof_ask(const char* record,const char* name,int mark) { snprintf(quick_proof_name,sizeof(quick_proof_name),"%s",name?name:""); snprintf(quick_proof_record, sizeof(quick_proof_record), "q:%d:%s", mark,record); quick_proof_requested = true; }
static void quick_proof_popup(void) {
  if (quick_proof_requested) { quick_proof_requested = false; igOpenPopup_Str("##quick_proof", 0); }
  igSetNextWindowSize((ImVec2){igGetFontSize() * 34, 0}, ImGuiCond_Always);
  if (!igBeginPopup("##quick_proof", 0)) return; popup_keep_visible();
  const score_proof* p = score_proof_want(quick_proof_record); ImVec4 muted = {.65f, .7f, .75f, 1};
  centered_heading(LocalizeText("TEXT_PROOF_TITLE"), flag_orange);
  if (!p->answered) centered_heading("...", muted);
  else if (p->expired) {igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText(p->retention_days==7?"TEXT_QUICK_PROOF_EXPIRED":"TEXT_PROOF_EXPIRED"));igPopTextWrapPos();}
  else if (p->failed) centered_heading(LocalizeText("TEXT_PROOF_NONE"), muted);
  else {
    char goal[16], time_text[32], line[200]; if (p->quick_mark >= 1000000) snprintf(goal, sizeof(goal), "%gM", p->quick_mark / 1000000.0); else snprintf(goal, sizeof(goal), "%dk", p->quick_mark / 1000);
    game_time(p->quick_seconds, false, time_text, sizeof(time_text)); snprintf(line, sizeof(line), LocalizeText("TEXT_QUICK_PROOF_ABOUT"), goal, time_text);
    igPushTextWrapPos(0); igTextDisabled("%s", line); igPopTextWrapPos();
    ui_social_begin_child("##quick_proof_body", (ImVec2){0, fminf(igGetFontSize() * 34, igGetMainViewport()->WorkSize.y * .7f)}, 0, 0);
    if (p->quick_start.present) proof_view_block(&p->quick_start, LocalizeText("TEXT_QUICK_PROOF_START"), NULL, 4,quick_proof_name,false);
    if (p->quick_finish.present) proof_view_block(&p->quick_finish, LocalizeText("TEXT_QUICK_PROOF_FINISH"), NULL, 5,quick_proof_name,false);
    igEndChild();
  }
  igSeparator();
  center_row(action_width(LocalizeText("TEXT_CLOSE_7D9EB7AC")));
  if (igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"), (ImVec2){0, 0})) igCloseCurrentPopup();
  igEndPopup();
}
static void score_proof_popup(const score_flags* f) {
  if (proof_requested) { proof_requested = false; igOpenPopup_Str("##score_proof", 0); }
  igSetNextWindowSize((ImVec2){fminf(igGetFontSize()*43,igGetMainViewport()->WorkSize.x-24), 0}, ImGuiCond_Always);
  if (!igBeginPopup("##score_proof", 0)) return; popup_keep_visible();
  const score_proof* p = score_proof_want(f->record); ImVec4 muted = {.65f, .7f, .75f, 1}; char value[96], span[40];
  centered_heading(LocalizeText("TEXT_PROOF_TITLE"), flag_orange);
  if (!p->answered) centered_heading("...", muted);
  else if (p->expired) {igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText(p->retention_days==7?"TEXT_QUICK_PROOF_EXPIRED":"TEXT_PROOF_EXPIRED"));igPopTextWrapPos();}
  else if (p->failed) centered_heading(LocalizeText("TEXT_PROOF_NONE"), muted);
  else {
    if(p->has_flood){igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){8,3});igPushStyleVar_Vec2(ImGuiStyleVar_CellPadding,(ImVec2){4,1});}
    ui_social_begin_child("##proof_body", (ImVec2){0, fminf(igGetFontSize() * 34, igGetMainViewport()->WorkSize.y * .7f)}, 0, 0);
    if (p->score.present) proof_view_block(&p->score, LocalizeText("TEXT_PROOF_WHEN_FLAGGED"), NULL, 1,f->name,p->has_flood);
    if (p->has_flood) {
      igSeparatorText(p->unsure?"UNSURE":"[BOTTED]");
      if (igBeginTable("##proof_flood", 2, ImGuiTableFlags_SizingStretchProp, (ImVec2){0, 0}, 0)) {
        time_t at = (time_t) p->flood_start; struct tm* t = gmtime(&at); value[0] = 0; if (t) strftime(value, sizeof(value), "%Y-%m-%d %H:%M UTC", t);
        flags_row(LocalizeText("TEXT_BOTTED_STARTED"), value, flag_plain);
        long long lasted = p->flood_end > p->flood_start ? p->flood_end - p->flood_start : 0; duration(lasted < 60 ? 60 : lasted, span, sizeof(span)); flags_row(LocalizeText("TEXT_BOTTED_LASTED"), span, flag_plain);
        if (p->flood_peak) { snprintf(value, sizeof(value), "%d", p->flood_peak); flags_row(LocalizeText("TEXT_BOTTED_PEAK"), value, p->flood_peak >= 10 ? flag_red : flag_plain); }
        if (p->flood_peak_recent) { snprintf(value, sizeof(value), "%d", p->flood_peak_recent); flags_row(LocalizeText("TEXT_BOTTED_PEAK_RECENT"), value, p->flood_peak_recent >= 16 ? flag_red : flag_plain); }
        if (p->players_peak) { if (p->players_before) snprintf(value, sizeof(value), "%d -> %d", p->players_before, p->players_peak); else snprintf(value, sizeof(value), "? -> %d", p->players_peak); flags_row(LocalizeText("TEXT_BOTTED_PLAYERS"), value, flag_plain); }
        igEndTable();
      }
      // What set it off: a row a moment, and the other names under it.
      if (p->trigger_count) {
        igSeparatorText(LocalizeText("TEXT_BOTTED_TRIGGERS"));
        igPushTextWrapPos(0); igTextDisabled("%s", LocalizeText("TEXT_BOTTED_RULE")); igPopTextWrapPos();
        for (int i = 0; i < p->trigger_count; i++) {
         igPushID_Int(i);
         const flood_trigger* behavior=&p->triggers[i];
         if(behavior->signals){
           igText("%s: %d / %d",LocalizeText("TEXT_BOT_SIGNALS"),(behavior->signals&1)+((behavior->signals>>1)&1)+((behavior->signals>>2)&1),behavior->required_signals);
           if (behavior->has_convergence)
             igTextWrapped("%s: %d/%d (%.0f, %.0f) | %s: %d/%d | %d s",
                           LocalizeText("TEXT_BOT_CONVERGENCE"), behavior->aligned, behavior->visible,
                           behavior->convergence_x, behavior->convergence_y, LocalizeText("TEXT_BOT_SKIN_BOOST"),
                           behavior->skin_boost, behavior->visible, behavior->held);
           else
             igTextWrapped("%s: %d/%d | %s: %d/%d | %d s",LocalizeText("TEXT_BOT_HEADING"),behavior->aligned,behavior->visible,LocalizeText("TEXT_BOT_SKIN_BOOST"),behavior->skin_boost,behavior->visible,behavior->held);
           for(int k=0;k<behavior->snake_count;k++)igTextWrapped("%s (#%d) | %.1f deg | %s | %s",behavior->snakes[k].name,behavior->snakes[k].id,behavior->snakes[k].heading*57.29578f,behavior->snakes[k].skin,behavior->snakes[k].boost?"boost":"");
           igSeparator();igPopID();continue;
         }
         if (igBeginTable("##proof_triggers", 5, ImGuiTableFlags_SizingStretchProp, (ImVec2){0, 0}, 0)) {
          igTableSetupColumn(LocalizeText("WEB_GROWTH_TIME"), 0, 1, 0); igTableSetupColumn(LocalizeText("TEXT_BOTTED_NAME"), 0, 1.6f, 0); igTableSetupColumn(LocalizeText("TEXT_BOTTED_AT_ONCE"), 0, .8f, 0);
          igTableSetupColumn(LocalizeText("TEXT_BOTTED_WITHIN_10S"), 0, .8f, 0); igTableSetupColumn(LocalizeText("TEXT_RIVALLESS_PLAYERS"), 0, .8f, 0); if(i==0)igTableHeadersRow();
            const flood_trigger* t = &p->triggers[i]; time_t at = (time_t) t->at; struct tm* tm = gmtime(&at); value[0] = 0; if (tm) strftime(value, sizeof(value), "%H:%M:%S", tm);
            igTableNextRow(0, 0); igTableSetColumnIndex(0); igTextUnformatted(value, NULL); igTableSetColumnIndex(1); igTextColored(flag_red, "%s", t->name);
            igTableSetColumnIndex(2); igTextColored(t->count >= 10 ? flag_red : flag_plain, "%d", t->count); igTableSetColumnIndex(3); igTextColored(t->recent >= 16 ? flag_red : flag_plain, "%d", t->recent);
            igTableSetColumnIndex(4); igText("%d", t->players);
            igEndTable();
         }
            // The other names seen with it. Each bot's id and score are left out: they filled the list without telling
            // anything (the minimaps below mark the bots).
            const flood_trigger* t=&p->triggers[i];
            char line[512] = ""; size_t used = 0;
            if (t->other_count) {
              used = (size_t) snprintf(line, sizeof(line), "%s ", LocalizeText("TEXT_BOTTED_OTHER_NAMES"));
              for (int k = 0; k < t->other_count && used + 48 < sizeof(line); k++) used += (size_t) snprintf(line + used, sizeof(line) - used, "%s%s (%d / %d)", k ? ", " : "", t->others[k], t->other_counts[k], t->other_recents[k]);
              igPushTextWrapPos(0); igTextDisabled("%s", line); igPopTextWrapPos();
            }
          igSeparator();igPopID();
        }
      }
      // The strongest moment's snakes on its minimap, the first one's on the start's.
      const flood_trigger* strongest = NULL;
      for (int i = 0; i < p->trigger_count; i++) if (!strongest || p->triggers[i].count * 2 + p->triggers[i].recent > strongest->count * 2 + strongest->recent) strongest = &p->triggers[i];
      if (p->flood_start_view.present) proof_view_block(&p->flood_start_view, LocalizeText("TEXT_BOTTED_PROOF_START"), p->trigger_count ? &p->triggers[0] : NULL, 2,f->name,true);
      if (p->flood_peak_view.present) proof_view_block(&p->flood_peak_view, LocalizeText("TEXT_BOTTED_PROOF_PEAK"), strongest, 3,f->name,true);
    }
    igEndChild();if(p->has_flood)igPopStyleVar(2);
  }
  igSeparator();
  center_row(action_width(LocalizeText("TEXT_CLOSE_7D9EB7AC")));
  if (igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"), (ImVec2){0, 0})) igCloseCurrentPopup();
  igEndPopup();
}
// Called from every place a flag can be clicked, some of them in one window: drawn once a frame, by the first
// call that has it open (two would draw it twice, with the same ids).
static void score_flags_popup(const social_snapshot* d) {
  static int drawn_frame = -1;
  if (drawn_frame == igGetFrameCount()) return;
  if (flags_requested) { flags_requested = false; igOpenPopup_Str("##score_flags", 0); }
  igSetNextWindowSize((ImVec2){igGetFontSize() * 26, 0}, ImGuiCond_Always);
  if (!igBeginPopup("##score_flags", 0)) return; popup_keep_visible();
  drawn_frame = igGetFrameCount();
  const score_flags* f = &flags_shown; ImVec4 muted = {.65f, .7f, .75f, 1}; char value[96], a[32];
  if(f->bot_unsure){igSeparatorText("UNSURE");igTextWrapped("%s",LocalizeText("TEXT_BOT_UNSURE"));}
  centered_heading(LocalizeText("TEXT_FLAGS_TITLE"), flag_orange);
  clan_dotted_number(f->score, a, sizeof(a));
  {char line[96]; snprintf(line, sizeof(line), "%s  %s", f->name, a); centered_heading(line, muted);}
  if (f->at) { time_t at = (time_t) f->at; struct tm* t = gmtime(&at); value[0] = 0; if (t) strftime(value, sizeof(value), "%Y-%m-%d %H:%M UTC", t);
    char line[160]; snprintf(line, sizeof(line), "%s  %s", value, f->server); centered_heading(line, muted); }
  if (f->rivalless + f->botted + f->ai_controlled > 1) {
    char rivalless_tab[64]; snprintf(rivalless_tab, sizeof(rivalless_tab), "%s###rivalless", LocalizeText("TEXT_TAG_RIVALLESS"));
    if (igBeginTabBar("##flag_tabs", 0)) {
      if (f->ai_controlled && igBeginTabItem("[AI CONTROLLED]", NULL, 0)) { ai_details(f); igEndTabItem(); }
      if (f->rivalless && igBeginTabItem(rivalless_tab, NULL, 0)) { rivalless_details(f); igEndTabItem(); }
      if (f->botted && igBeginTabItem("[BOTTED]", NULL, 0)) { botted_details(f); igEndTabItem(); }
      igEndTabBar();
    }
  } else if (f->ai_controlled) { igSeparatorText("[AI CONTROLLED]"); ai_details(f); }
  else if (f->rivalless) { igSeparatorText(LocalizeText("TEXT_TAG_RIVALLESS")); rivalless_details(f); }
  else if (f->botted) { igSeparatorText("[BOTTED]"); botted_details(f); }
  const social_profile* me = d && d->available ? social_get_profile(d, d->self_id) : NULL;
  bool can_approve = me && me->community_role >= 3 && f->record[0], has_proof = f->proof && f->record[0];
  // No proof: none is collected for games under 5k; an older one was flagged before proofs were kept.
  if (!has_proof && (f->botted || f->rivalless)) { igSeparator(); centered_heading(LocalizeText(f->score < 5000 ? "TEXT_PROOF_UNDER_5K" : "TEXT_PROOF_NONE"), (ImVec4){.65f, .7f, .75f, 1}); }
  igSeparator();
  bool can_dispute = f->record[0] != 0;
  center_row(action_width(LocalizeText("TEXT_CLOSE_7D9EB7AC")) + (can_approve ? action_width(LocalizeText("TEXT_FLAGS_APPROVE")) + igGetStyle()->ItemSpacing.x : 0) + (has_proof ? action_width(LocalizeText("TEXT_PROOF_SHOW")) + igGetStyle()->ItemSpacing.x : 0) + (can_dispute ? action_width(LocalizeText("TEXT_DISPUTE_BUTTON")) + igGetStyle()->ItemSpacing.x : 0));
  if (has_proof) {
    if (colored_action(LocalizeLabel("TEXT_PROOF_SHOW"), true)) proof_requested = true;
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_PROOF_TOOLTIP"));
    igSameLine(0, -1);
  }
  if (can_approve) {
    if (colored_action(LocalizeLabel("TEXT_FLAGS_APPROVE"), true)) approve_ask(flags_shown.record);
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_FLAGS_APPROVE_TOOLTIP"));
    igSameLine(0, -1);
  }
  if (can_dispute) {
    if (igButton(LocalizeLabel("TEXT_DISPUTE_BUTTON"), (ImVec2){0, 0})) { ui_settings_mark_seen("FLAG_DISPUTE"); dispute_ask(flags_shown.record); }
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_DISPUTE_TOOLTIP"));
    if (!ui_settings_seen("FLAG_DISPUTE")) { ImVec2 low, high; igGetItemRectMin(&low); igGetItemRectMax(&high); ui_settings_new_bubble_for(high.x - ui_settings_new_bubble_width() * .6f, low.y - (high.y - low.y) * .55f, high.y - low.y, "FLAG_DISPUTE"); }
    igSameLine(0, -1);
  }
  if (igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"), (ImVec2){0, 0})) igCloseCurrentPopup();
  if (approve_popup()) igCloseCurrentPopup();
  dispute_popup(d);
  score_proof_popup(&flags_shown);
  igEndPopup();
}
// The orange warning triangle with its "!", size across, its top left at pos.
static void draw_warning_triangle(ImDrawList* draw, ImVec2 pos, float size, ImU32 color) {
  ImDrawList_AddTriangleFilled(draw, (ImVec2){pos.x + size * .5f, pos.y + size * .06f}, (ImVec2){pos.x + size * .97f, pos.y + size * .94f}, (ImVec2){pos.x + size * .03f, pos.y + size * .94f}, color);
  ImVec2 glyph; ImFont_CalcTextSizeA(&glyph, igGetFont(), size * .72f, FLT_MAX, 0, "!", NULL, NULL);
  ImDrawList_AddText_FontPtr(draw, igGetFont(), size * .72f, (ImVec2){pos.x + (size - glyph.x) * .5f, pos.y + size * .3f}, 0xff202020, "!", NULL, 0, NULL);
}
// The triangle as a button the size of a line of text, after what it is about: hovered, why; clicked, the flags.
static void flags_warning_icon(const score_flags* f) {
  ImVec2 pos; igGetCursorScreenPos(&pos); float size = igGetFontSize();
  igPushID_Ptr(f); bool open = igInvisibleButton("##flag_warning", (ImVec2){size, size}, 0); igPopID();
  bool hovered = igIsItemHovered(0);
  draw_warning_triangle(igGetWindowDrawList(), pos, size, hovered ? 0xff60d0ff : 0xff20b0ff);
  if (hovered) { igSetMouseCursor(ImGuiMouseCursor_Hand); igSetTooltip("%s", LocalizeText("TEXT_FLAGS_WARNING_TOOLTIP")); }
  if (open) show_score_flags(f);
}
// A tag as a small rounded chip (color: 0xBBGGRR): a tint of its colour behind the text, a border, brighter
// when hovered. At pos; true when clicked.
static bool tag_chip_at(ImVec2 pos, const char* text, unsigned color, const char* tooltip, const void* id) {
  ImVec2 size; igCalcTextSize(&size, text, NULL, false, -1); ImVec2 box = {size.x + 12, size.y + 2};
  ImVec2 back; igGetCursorScreenPos(&back); igSetCursorScreenPos(pos);
  igPushID_Ptr(id); igPushID_Str(text); bool clicked = igInvisibleButton("##chip", box, 0); igPopID(); igPopID();
  bool hovered = igIsItemHovered(0); ImDrawList* draw = igGetWindowDrawList();
  ImDrawList_AddRectFilled(draw, pos, (ImVec2){pos.x + box.x, pos.y + box.y}, (hovered ? 0x60000000u : 0x30000000u) | color, box.y * .5f, 0);
  ImDrawList_AddRect(draw, pos, (ImVec2){pos.x + box.x, pos.y + box.y}, 0xb0000000u | color, box.y * .5f, 0, 1);
  ImDrawList_AddText_Vec2(draw, (ImVec2){pos.x + 6, pos.y + 1}, hovered ? 0xffffffff : 0xff000000u | color, text, NULL);
  if (hovered) { igSetMouseCursor(ImGuiMouseCursor_Hand); if (tooltip) igSetTooltip("%s", tooltip); }
  igSetCursorScreenPos(back); igDummy((ImVec2){0, 0});
  return clicked;
}
static float tag_chip_width(const char* text) { ImVec2 size; igCalcTextSize(&size, text, NULL, false, -1); return size.x + 12; }
#define CHIP_BOTTED 0x5a5aff
#define CHIP_RIVALLESS 0x43a0ff
#define CHIP_AI 0xff60c0
#define CHIP_ROUGH 0xc8c0b8
// The chips of a flagged score in a row, from the cursor: clicked, its flags.
static void flag_chips(const score_flags* f) {
  ImVec2 at; igGetCursorScreenPos(&at); float x = at.x;
  if(f->bot_unsure){if(tag_chip_at((ImVec2){x,at.y},"UNSURE",CHIP_BOTTED,LocalizeText("TEXT_BOT_UNSURE"),f))show_score_flags(f);x+=tag_chip_width("UNSURE")+4;}
  if (f->botted) { if (tag_chip_at((ImVec2){x, at.y}, "BOTTED", CHIP_BOTTED, LocalizeText("TEXT_CLAN_INVALID_DETAILS"), f)) show_score_flags(f); x += tag_chip_width("BOTTED") + 4; }
  if (f->rivalless) { if (tag_chip_at((ImVec2){x, at.y}, LocalizeText("TEXT_TAG_RIVALLESS"), CHIP_RIVALLESS, LocalizeText("TEXT_CLAN_INVALID_DETAILS"), f)) show_score_flags(f); x += tag_chip_width(LocalizeText("TEXT_TAG_RIVALLESS")) + 4; }
  if (f->ai_controlled) { if (tag_chip_at((ImVec2){x, at.y}, "AI CONTROLLED", CHIP_AI, LocalizeText("TEXT_CLAN_INVALID_DETAILS"), f)) show_score_flags(f); x += tag_chip_width("AI CONTROLLED"); }
  igDummy((ImVec2){x - at.x, igGetTextLineHeight() + 2});
}
// A profile's best score, with the warning after it when that score was flagged (f, NULL for none).
static void profile_flagged_number(const char* locale, int number, const score_flags* f) {
  if (!f || f->score != number) { profile_number(locale, number); return; }
  const char* format = LocalizeText(locale), *end = strstr(format, "%d"); if (!end) end = strstr(format, "%s"); if (!end) end = format + strlen(format); while (end > format && end[-1] == ' ') end--;
  igTableNextRow(0, 0); igTableSetColumnIndex(0); igTextUnformatted(format, end); igTableSetColumnIndex(1);
  char value[32]; snprintf(value, sizeof(value), "%d", number);
  ImVec2 room, size; igGetContentRegionAvail(&room); igCalcTextSize(&size, value, NULL, false, -1); float icon = igGetFontSize() + 5;
  igSetCursorPosX(igGetCursorPosX() + fmaxf(0, room.x - size.x - icon)); flags_warning_icon(f); igSameLine(0, 5); igTextUnformatted(value, NULL);
}
// A length of time on the boards: 1h 02m, 4m 05s, 38s; an observers' estimate starts with ~.
static void game_time(long long seconds, bool estimated, char* out, size_t size) {
  long long n = seconds < 0 ? 0 : seconds, h = n / 3600, m = n % 3600 / 60, s = n % 60; const char* about = estimated ? "~" : "";
  if (h) snprintf(out, size, "%s%lldh %02lldm", about, h, m); else if (m) snprintf(out, size, "%s%lldm %02llds", about, m, s); else snprintf(out, size, "%s%llds", about, s);
}
// How long ago, as the boards say it: minutes under an hour, hours under a day, else days.
static void ago_span(long long seconds, char* out, size_t size) {
  if (seconds < 0) seconds = 0;
  if (seconds < 3600) snprintf(out, size, "%lldm", seconds / 60); else if (seconds < 86400) snprintf(out, size, "%lldh", seconds / 3600); else snprintf(out, size, "%lldd", seconds / 86400);
}
// Games as branches of a tree hanging from what is above them (trunk: its x; from: where it starts), newest
// first, the score and how long ago right-aligned in columns of their own. A game left out of its clan's score
// (flags) is red, with the warning before its name that shows why, and its tags after it when chips is set.
// links: names link to whose games they are (account, else the unclaimed account reserved, else the name alone).
// approve: a developer's Approve button.
// timed: the row's game length (seconds, estimated by the observers when set) gets a column of its own.
// dot (a clan's contributions): after the score, green for a valid game that counts towards the clan's points,
// orange for one discarded or nerfed (flagged), red for one too small to count; 0 none.
enum { TREE_DOT_NONE, TREE_DOT_COUNTED, TREE_DOT_FLAGGED, TREE_DOT_LOW };
static void live_score_play(const char* server) {
      bool can_join = social_env->usr->gdata.conn == DISCONNECTED;
      igPushID_Str("live_score_play");
      igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.10f, .38f, .22f, 1});
      igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){.14f, .52f, .29f, 1});
      igPushStyleColor_Vec4(ImGuiCol_ButtonActive, (ImVec4){.08f, .30f, .17f, 1});
      igPushStyleColor_Vec4(ImGuiCol_Text, (ImVec4){1, 1, 1, 1});
      igBeginDisabled(!can_join);
      if (igButton(LocalizeLabel("TEXT_PLAY_86B9FB70"), (ImVec2){0, 0}) && can_join) join_social_server(server);
      igEndDisabled(); igPopStyleColor(4);
      if (!can_join && igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", LocalizeText("TEXT_JOIN_DISCONNECT_FROM_YOUR_CURRENT_GAME_FIRST_4375E6E3"));
      igPopID();
}
typedef struct score_tree_row { const char* name; int score; long long at; const score_flags* flags; bool timed, estimated; long long seconds; int dot; const char* live_server; const score_board_entry* entry; /* set: the score opens its window */ const char* nick; /* set: a Nickname column */ } score_tree_row;
// A header over score_tree's columns that sorts (Total Scores' games, B3): set for one call, column -1 = server order.
// Columns: 0 name, 1 length, 2 score, 3 time ago, 4 nickname; dir 1 high to low, -1 low to high.
static struct { bool on; int column, dir; } score_tree_sort;
static void score_tree_head(int index, const char* label, int column) {
  igTableSetColumnIndex(index); igPushID_Int(column);
  bool active = score_tree_sort.column == column; char text[96];
  snprintf(text, sizeof(text), "%s%s", label, active ? (score_tree_sort.dir > 0 ? " \xe2\x96\xbc" : " \xe2\x96\xb2") : "");
  if (active) igPushStyleColor_Vec4(ImGuiCol_Text, (ImVec4){.45f, .72f, 1, 1});
  if (igSelectable_Bool(text, active, 0, (ImVec2){0, 0})) { if (active) score_tree_sort.dir = -score_tree_sort.dir; else { score_tree_sort.column = column; score_tree_sort.dir = 1; } }
  if (active) igPopStyleColor(1);
  if (igIsItemHovered(0)) { igSetMouseCursor(ImGuiMouseCursor_Hand); igSetTooltip("%s", LocalizeText("TEXT_TOTAL_GAMES_SORT_TIP")); }
  igPopID();
}
static void score_tree(const social_snapshot* d, const score_tree_row* rows, int count, float trunk, float from, social_id account, social_id reserved, bool links, bool chips, bool approve) {
  ImVec4 muted = {.65f, .7f, .75f, 1};
  ImDrawList* draw = igGetWindowDrawList(); ImU32 branch = 0x80a0a8b0; float line = igGetTextLineHeight();
  float score_width = 0, ago_width = 0; char (*ago)[64] = calloc(count ? count : 1, 64); if (!ago) return;
  float time_width = 0; bool timed = false; char (*times)[32] = calloc(count ? count : 1, 32); if (!times) { free(ago); return; }
  for (int k = 0; k < count; k++) if (rows[k].timed) { timed = true; if (rows[k].seconds > 0) game_time(rows[k].seconds, rows[k].estimated, times[k], 32); else snprintf(times[k], 32, "-"); ImVec2 size; igCalcTextSize(&size, times[k], NULL, false, -1); time_width = fmaxf(time_width, size.x); }
  for (int k = 0; k < count; k++) { char span[40]; long long seconds = time(NULL) - rows[k].at; if (seconds < 0) seconds = 0; if (seconds < 60) snprintf(ago[k], 64, "%s", LocalizeText("TEXT_TOP_SCORES_JUST_NOW")); else { ago_span(seconds, span, sizeof(span)); snprintf(ago[k], 64, LocalizeText("TEXT_TOP_SCORES_AGO"), span); } ImVec2 size; igCalcTextSize(&size, ago[k], NULL, false, -1); ago_width = fmaxf(ago_width, size.x); char score[32]; clan_dotted_number(rows[k].score, score, sizeof(score)); igCalcTextSize(&size, score, NULL, false, -1); score_width = fmaxf(score_width, size.x); }
  // Room for the dots after the scores, kept on every row so the scores stay in line.
  bool dots = false; for (int k = 0; k < count; k++) dots = dots || rows[k].dot;
  float dot_room = dots ? 14 : 0;
  bool live=false;for(int k=0;k<count;k++)live|=rows[k].live_server&&rows[k].live_server[0];
  bool nicks=false;for(int k=0;k<count;k++)nicks|=rows[k].nick!=NULL;
  const social_profile* me = d && d->available ? social_get_profile(d, d->self_id) : NULL; approve = approve && me && me->community_role >= 3;
  igPushStyleVar_Vec2(ImGuiStyleVar_CellPadding, (ImVec2){10, 4});
  // The columns: the branch, the name, (the game's length,) the score, how long ago (, Approve).
  int time_column = timed ? 2 : -1, score_column = timed ? 3 : 2, ago_column = score_column + 1, nick_column = nicks ? ago_column + 1 : -1, play_column = ago_column + 1 + (nicks ? 1 : 0), approve_column = play_column + (live?1:0);
  if (score_tree_sort.on) {
    // the header labels need room too
    const char* heads[3] = {"TEXT_TOTAL_GAMES_DURATION", "TEXT_TOP_SCORES_SCORE", "TEXT_TOTAL_GAMES_AGO"}; float* widths[3] = {&time_width, &score_width, &ago_width};
    for (int h = 0; h < 3; h++) { ImVec2 size; igCalcTextSize(&size, LocalizeText(heads[h]), NULL, false, -1); *widths[h] = fmaxf(*widths[h], size.x + igGetFontSize()); }
  }
  if (igBeginTable("##score_tree", 4 + (approve ? 1 : 0) + (timed ? 1 : 0) + (live ? 1 : 0) + (nicks ? 1 : 0), ImGuiTableFlags_SizingFixedFit, (ImVec2){0, 0}, 0)) {
    igTableSetupColumn("##tree", ImGuiTableColumnFlags_WidthFixed, 44, 0); igTableSetupColumn("##name", ImGuiTableColumnFlags_WidthStretch, 1, 0);
    if (timed) igTableSetupColumn("##time", ImGuiTableColumnFlags_WidthFixed, time_width + 16, 0);
    igTableSetupColumn("##score", ImGuiTableColumnFlags_WidthFixed, score_width + 8 + dot_room, 0); igTableSetupColumn("##ago", ImGuiTableColumnFlags_WidthFixed, ago_width + 8, 0);
    if (nicks) igTableSetupColumn("##nick", ImGuiTableColumnFlags_WidthStretch, .8f, 0);
    if (score_tree_sort.on) {
      igTableNextRow(0, 0);
      score_tree_head(1, LocalizeText("TEXT_TOTAL_GAMES_IP"), 0);
      if (timed) score_tree_head(time_column, LocalizeText("TEXT_TOTAL_GAMES_DURATION"), 1);
      score_tree_head(score_column, LocalizeText("TEXT_TOP_SCORES_SCORE"), 2);
      score_tree_head(ago_column, LocalizeText("TEXT_TOTAL_GAMES_AGO"), 3);
      if (nicks) score_tree_head(nick_column, LocalizeText("TEXT_NICKNAME_D720F61C"), 4);
      // the trunk starts under the header
      ImVec2 below; igGetCursorScreenPos(&below); from = below.y;
    }
    if (live) igTableSetupColumn("##play",ImGuiTableColumnFlags_WidthFixed,action_width(LocalizeText("TEXT_PLAY_86B9FB70")),0);
    if (approve) igTableSetupColumn("##approve", ImGuiTableColumnFlags_WidthFixed, action_width(LocalizeText("TEXT_FLAGS_APPROVE")), 0);
    for (int k = 0; k < count; k++) {
      const score_tree_row* g = &rows[k]; igPushID_Int(k); igTableNextRow(0, 0); igTableSetColumnIndex(0);
      // The branch: down the trunk from the one above, then across to this game.
      ImVec2 at; igGetCursorScreenPos(&at); float mid = at.y + line * .5f;
      ImDrawList_AddLine(draw, (ImVec2){trunk, from}, (ImVec2){trunk, mid}, branch, 1.5f); ImDrawList_AddLine(draw, (ImVec2){trunk, mid}, (ImVec2){trunk + 14, mid}, branch, 1.5f); ImDrawList_AddCircleFilled(draw, (ImVec2){trunk + 16, mid}, 2.5f, branch, 8); from = mid;
      igTableSetColumnIndex(1);
      const char* shown_name = g->name && g->name[0] ? g->name : LocalizeText("TEXT_SCORE_NO_NAME");
      if (g->flags) {
        flags_warning_icon(g->flags); igSameLine(0, 5); igTextColored(flag_red, "%s", shown_name);
        if (chips) { igSameLine(0, 8); flag_chips(g->flags); }
      } else if (links && account) user_link(d, account, shown_name);
      else if (links) unclaimed_link(shown_name, reserved, g->name, (ImVec4){.85f, .88f, .9f, 1});
      else igTextUnformatted(shown_name, NULL);
      // The score in its tier's colour, glowing like the server list's addresses: 50k bronze, 100k silver, 200k
      // gold, 300k diamond. A discarded one red.
      // The length right-aligned, so an estimate's ~ stands apart from the digits.
      if (timed) { igTableSetColumnIndex(time_column); ImVec2 room, size; igGetContentRegionAvail(&room); igCalcTextSize(&size, times[k], NULL, false, -1); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, room.x - size.x)); igTextColored(muted, "%s", times[k]); if (g->estimated && igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_TOP_SCORES_ESTIMATED")); }
      igTableSetColumnIndex(score_column); {char score[32]; clan_dotted_number(g->score, score, sizeof(score)); ImVec2 room, size; igGetContentRegionAvail(&room); igCalcTextSize(&size, score, NULL, false, -1); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, room.x - size.x - dot_room));
        // The dot after the score, with what it means.
        if (g->dot) {
          ImVec2 cursor; igGetCursorScreenPos(&cursor); ImVec2 dot = {cursor.x + size.x + dot_room * .55f, cursor.y + line * .5f};
          ImU32 colors[4] = {0, 0xff73d95c, 0xff42a1ff, 0xff5a5aff}; const char* tips[4] = {NULL, "TEXT_CLAN_COUNTED_DOT", "TEXT_CLAN_FLAGGED_DOT", "TEXT_CLAN_LOW_DOT"};
          ImDrawList_AddCircleFilled(draw, dot, 3.5f, colors[g->dot], 12);
          if (igIsMouseHoveringRect((ImVec2){dot.x - 6, dot.y - 6}, (ImVec2){dot.x + 6, dot.y + 6}, true)) igSetTooltip("%s", LocalizeText(tips[g->dot]));
        }
        int tier = g->score >= 300000 ? 3 : g->score >= 200000 ? 2 : g->score >= 100000 ? 1 : g->score >= 50000 ? 0 : -1;
        if (g->flags) igTextColored(flag_red, "%s", score);
        else if (tier < 0) igTextUnformatted(score, NULL); else { ImVec4 c = achievement_tier_color(tier); ui_glow_text(score, (const float[3]){c.x, c.y, c.z}, social_env && social_env->usr->usrs.enhanced_visuals); }
        if (g->entry && g->entry->record[0] && score_info_hover(g->flags ? flag_red : tier < 0 ? (ImVec4){1, 1, 1, 1} : achievement_tier_color(tier))) show_score_info(g->entry, 0);}
      igTableSetColumnIndex(ago_column); {ImVec2 room, size; igGetContentRegionAvail(&room); igCalcTextSize(&size, ago[k], NULL, false, -1); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, room.x - size.x)); igTextColored(g->flags ? flag_red : muted, "%s", ago[k]);}
      if (nicks) { igTableSetColumnIndex(nick_column); igTextColored(g->flags ? flag_red : muted, "%s", g->nick && g->nick[0] ? g->nick : "-"); }
      if (live && g->live_server && g->live_server[0]) {igTableSetColumnIndex(play_column);live_score_play(g->live_server);}
      if (approve) { igTableSetColumnIndex(approve_column);
        if (g->flags && g->flags->record[0]) {
          if (colored_action(LocalizeLabel("TEXT_FLAGS_APPROVE"), true)) approve_ask(g->flags->record);
          if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_FLAGS_APPROVE_TOOLTIP"));
        } }
      igPopID();
    }
    igEndTable();
  }
  approve_popup();
  igPopStyleVar(1);
  free(ago); free(times);
}
// A centred header button that unfolds what is under it: the warning triangle and the label in orange, the count
// at its right end, a little arrow; a tint behind it, brighter when hovered. As wide as its text. True when clicked.
static bool warning_header(const char* label, const char* digits, bool open, const char* tooltip) {
  ImVec2 pos, room; igGetCursorScreenPos(&pos); igGetContentRegionAvail(&room); float height = igGetFrameHeight();
  {ImVec2 text, num; igCalcTextSize(&text, label, NULL, false, -1); igCalcTextSize(&num, digits, NULL, false, -1);
   float size = igGetFontSize(), wide = 8 + size * .56f + 8 + size + 8 + text.x + 24 + num.x + 10;
   if (wide < room.x) { pos.x += (room.x - wide) * .5f; room.x = wide; igSetCursorScreenPos(pos); }}
  bool clicked = igInvisibleButton("##warning_header", (ImVec2){fmaxf(room.x, 1), height}, 0), hovered = igIsItemHovered(0);
  ImDrawList* draw = igGetWindowDrawList(); ImU32 orange = 0xff43a0ff;
  ImDrawList_AddRectFilled(draw, pos, (ImVec2){pos.x + room.x, pos.y + height}, hovered ? 0x4043a0ff : 0x2243a0ff, 5, 0);
  ImDrawList_AddRect(draw, pos, (ImVec2){pos.x + room.x, pos.y + height}, 0x8043a0ff, 5, 0, 1);
  float size = igGetFontSize(), y = pos.y + (height - size) * .5f;
  // The arrow: right when folded, down when open.
  float ax = pos.x + 8, ac = pos.y + height * .5f, s = size * .28f;
  if (open) ImDrawList_AddTriangleFilled(draw, (ImVec2){ax, ac - s * .6f}, (ImVec2){ax + s * 2, ac - s * .6f}, (ImVec2){ax + s, ac + s * .8f}, orange);
  else ImDrawList_AddTriangleFilled(draw, (ImVec2){ax + s * .3f, ac - s}, (ImVec2){ax + s * .3f, ac + s}, (ImVec2){ax + s * 1.8f, ac}, orange);
  draw_warning_triangle(draw, (ImVec2){pos.x + 8 + s * 2 + 8, y}, size, 0xff20b0ff);
  ImDrawList_AddText_Vec2(draw, (ImVec2){pos.x + 8 + s * 2 + 8 + size + 8, y}, orange, label, NULL);
  ImVec2 width; igCalcTextSize(&width, digits, NULL, false, -1);
  ImDrawList_AddText_Vec2(draw, (ImVec2){pos.x + room.x - width.x - 10, y}, orange, digits, NULL);
  if (hovered) { igSetMouseCursor(ImGuiMouseCursor_Hand); if (tooltip) igSetTooltip("%s", tooltip); }
  return clicked;
}
// A clan's points, how they are made: its Real Points (its clean games) and Nerfed Points (its games tagged
// [RIVALLESS] alone, at 10% of their score), and the rules. Hovered: the two; clicked: this popup.
static clan_board_entry clan_points_entry;
static bool clan_points_requested;
static void clan_points_hover(const clan_board_entry* e) {
  if (!igIsItemHovered(0)) return;
  igSetMouseCursor(ImGuiMouseCursor_Hand);
  igSetTooltip(LocalizeText("TEXT_CLAN_POINTS_TOOLTIP_LOST"), e->real_points, e->nerfed_points, e->lost_points);
  if (igIsMouseClicked_Bool(0, false)) { clan_points_entry = *e; clan_points_requested = true; }
}
static void clan_points_popup(void) {
  static int drawn_frame = -1;
  if (drawn_frame == igGetFrameCount()) return;
  if (clan_points_requested) { clan_points_requested = false; igOpenPopup_Str("##clan_points", 0); }
  igSetNextWindowSize((ImVec2){igGetFontSize() * 26, 0}, ImGuiCond_Always);
  if (!igBeginPopup("##clan_points", 0)) return; popup_keep_visible();
  drawn_frame = igGetFrameCount();
  const clan_board_entry* e = &clan_points_entry; char value[32];
  centered_heading(LocalizeText("TEXT_CLAN_POINTS_TITLE"), (ImVec4){.79f, .64f, 1, 1});
  {char line[96]; snprintf(line, sizeof(line), "[%s] %s", e->tag, e->name); centered_heading(line, (ImVec4){.65f, .7f, .75f, 1});}
  if (igBeginTable("##clan_points_numbers", 2, ImGuiTableFlags_SizingStretchProp, (ImVec2){0, 0}, 0)) {
    snprintf(value, sizeof(value), "%d", e->points); flags_row(LocalizeText("TEXT_TOP_CLANS_POINTS"), value, flag_plain);
    snprintf(value, sizeof(value), "%d", e->real_points); flags_row(LocalizeText("TEXT_CLAN_REAL_POINTS"), value, flag_green);
    snprintf(value, sizeof(value), "%d", e->nerfed_points); flags_row(LocalizeText("TEXT_CLAN_NERFED_POINTS"), value, flag_orange);
    // B9: Nerfed stays tiny (square root of the day's score), so what flagging cost is shown apart
    snprintf(value, sizeof(value), "%d", e->lost_points); flags_row(LocalizeText("TEXT_CLAN_LOST_POINTS"), value, flag_red);
    igEndTable();
  }
  igPushTextWrapPos(0); igTextDisabled("%s", LocalizeText("TEXT_CLAN_POINTS_SPLIT2")); igPopTextWrapPos();
  igSeparatorText(LocalizeText("TEXT_CLAN_POINTS_HOW"));
  igPushTextWrapPos(0);
  const char* rules[4] = {"TEXT_CLAN_POINTS_RULE_DAY", "TEXT_CLAN_POINTS_RULE_MILESTONES", "TEXT_CLAN_POINTS_RULE_AVERAGE", "TEXT_CLAN_POINTS_RULE_FLAGS"};
  for (int k = 0; k < 4; k++) wrapped_bullet(LocalizeText(rules[k]));
  igPopTextWrapPos();
  igSeparatorText(LocalizeText("TEXT_CLAN_POINTS_EXAMPLES"));
  igPushTextWrapPos(0);
  for (int k = 1; k <= 5; k++) { char key[40]; snprintf(key, sizeof(key), "TEXT_CLAN_POINTS_EXAMPLE_%d", k); wrapped_bullet(LocalizeText(key)); }
  igPopTextWrapPos();
  igSeparator();
  center_row(action_width(LocalizeText("TEXT_CLOSE_7D9EB7AC")));
  if (igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"), (ImVec2){0, 0})) igCloseCurrentPopup();
  igEndPopup();
}
// The head of a clan's unfolded Discarded Scores: the points discarded, their share of all the points its games
// made in the period, and how many games; each a label over its value, in three centred columns.
static void clan_invalid_totals(const clan_invalid_scores* v) {
  char points[32], share[32], entries[64];
  clan_dotted_number(v->points, points, sizeof(points));
  snprintf(share, sizeof(share), "%.1f%%", v->total_points > 0 ? 100.0 * v->points / v->total_points : 0);
  // Those under 10k are only counted: how many, after the number.
  if (v->hidden > 0) snprintf(entries, sizeof(entries), LocalizeText("TEXT_CLAN_DISCARDED_HIDDEN"), v->entries, v->hidden); else snprintf(entries, sizeof(entries), "%d", v->entries);
  const char* labels[3] = {LocalizeText("TEXT_CLAN_DISCARDED_POINTS"), LocalizeText("TEXT_CLAN_DISCARDED_SHARE"), LocalizeText("TEXT_CLAN_DISCARDED_ENTRIES")};
  const char* values[3] = {points, share, entries};
  ImVec4 colors[3] = {flag_red, flag_orange, flag_plain};
  if (igBeginTable("##discarded_totals", 3, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_BordersInnerV, (ImVec2){0, 0}, 0)) {
    for (int row = 0; row < 2; row++) {
      igTableNextRow(0, 0);
      for (int k = 0; k < 3; k++) {
        igTableSetColumnIndex(k); const char* text = row ? values[k] : labels[k];
        ImVec2 room, size; igGetContentRegionAvail(&room); igCalcTextSize(&size, text, NULL, false, -1); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - size.x) * .5f));
        if (row) igTextColored(colors[k], "%s", text); else igTextDisabled("%s", text);
      }
    }
    igEndTable();
  }
  // What of them still counts: the [RIVALLESS]-only games at 10% of their score.
  {char counted[32]; clan_dotted_number(v->counted, counted, sizeof(counted)); igPushTextWrapPos(0); igTextColored(flag_orange, LocalizeText("TEXT_CLAN_DISCARDED_NERFED"), counted); igPopTextWrapPos();}
  igSpacing();
}
// A Load More button in the middle of the row; true when pressed.
static bool load_more_button(void) { center_row(action_width(LocalizeText("TEXT_LOAD_MORE"))); return igButton(LocalizeLabel("TEXT_LOAD_MORE"), (ImVec2){0, 0}); }
// The players with discarded games, each a node of a tree (how many and their points on the right): opened,
// their games hang from it as branches, a page at a time. One player open at a time.
static void clan_invalid_players_tree(const social_snapshot* d, const clan_invalid_scores* v) {
  for (int i = 0; i < v->player_count; i++) {
    const clan_invalid_player* p = &v->players[i]; igPushID_Int(i);
    bool open = p->key[0] && !strcmp(v->player, p->key);
    const char* name = p->reserved_name[0] ? p->reserved_name : p->name;
    char right[96], points[32]; clan_dotted_number(p->points, points, sizeof(points)); snprintf(right, sizeof(right), LocalizeText("TEXT_CLAN_DISCARDED_PLAYER"), p->count, points);
    igSetNextItemOpen(open, ImGuiCond_Always);
    ImVec2 row; igGetCursorScreenPos(&row); ImVec2 room; igGetContentRegionAvail(&room);
    bool shown = igTreeNodeEx_Str(name, ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_FramePadding);
    if (p->handle[0] && igIsItemHovered(0)) igSetTooltip("@%s", p->handle);
    if (shown != open) clan_invalid_open_player(shown ? p->key : "");
    {ImVec2 size; igCalcTextSize(&size, right, NULL, false, -1); ImDrawList_AddText_Vec2(igGetWindowDrawList(), (ImVec2){row.x + room.x - size.x - 8, row.y + igGetStyle()->FramePadding.y}, igGetColorU32_Vec4(flag_red), right, NULL);}
    if (shown) {
      ImVec2 after; igGetCursorScreenPos(&after);
      if (open && v->game_count) {
        score_tree_row rows[CLAN_INVALID_GAMES];
        for (int k = 0; k < v->game_count; k++) rows[k] = (score_tree_row){v->games[k].reserved_name[0] ? v->games[k].reserved_name : v->games[k].name, v->games[k].score, v->games[k].at, &v->games[k].flags, false, false, 0, TREE_DOT_FLAGGED};
        score_tree(d, rows, v->game_count, after.x + 4, after.y - 4, 0, 0, false, true, true);
      }
      if (!open || !v->games_answered || v->games_loading) igTextDisabled("%s", LocalizeText("TEXT_UPDATING_0A4E0B71"));
      else if (v->game_count < v->games_total && v->game_count < CLAN_INVALID_GAMES && load_more_button()) clan_invalid_more_games();
      igTreePop();
    }
    igPopID();
  }
  if (v->players_loading) igTextDisabled("%s", LocalizeText("TEXT_UPDATING_0A4E0B71"));
  else if (v->player_count < v->players_total && v->player_count < CLAN_INVALID_PLAYERS) { igPushID_Str("players"); if (load_more_button()) clan_invalid_more_players(); igPopID(); }
}
// A clan's Discarded Scores: hidden when it has none in the period; else a header with how many of its games
// were left out of its score, which unfolds a tree of them: each with why ([BOTTED], [RIVALLESS], which open
// the flags) and for a developer a button to approve it.
// points, share: the discarded points together and their % of all the clan's points then, on the header's right.
static void clan_invalid_section(const social_snapshot* d, const char* key, int invalid, long long points, float share, int period, int region, long long day) {
  static char open_key[12];
  if (invalid > 0) {
    igPushID_Str(key); bool open = !strcmp(open_key, key);
    ImVec2 header; igGetCursorScreenPos(&header);
    char sum[48], dotted[32]; clan_dotted_number(points, dotted, sizeof(dotted)); snprintf(sum, sizeof(sum), "%s (%.1f%%)", dotted, share);
    if (warning_header(LocalizeText("TEXT_CLAN_INVALID_SCORES"), sum, open, LocalizeText("TEXT_CLAN_INVALID_TOOLTIP"))) { open = !open; snprintf(open_key, sizeof(open_key), "%s", open ? key : ""); }
    if (open) {
      const clan_invalid_scores* v = clan_invalid_want(key, period, region, day);
      if (!v->answered) igTextDisabled("%s", LocalizeText("TEXT_UPDATING_0A4E0B71"));
      else if (!v->entries) igTextDisabled("%s", LocalizeText("TEXT_CLAN_INVALID_NONE"));
      else { clan_invalid_totals(v); clan_invalid_players_tree(d, v); }
      igSpacing();
    }
    igPopID();
  }
  score_flags_popup(d);
}
// A profile's games over 50k, 100k or 300k: each count with Show More, which unfolds the games behind it (those
// the backend keeps, days of them) as a tree; a flagged one red with its warning. The table the rows are in is
// ended for the tree and begun again after it (id: the table's), so the rows below stay in their columns.
static void profile_marks_rows(const social_snapshot* d, const char* id, social_id account, social_id reserved, const int counts[3]) {
  static social_id open_account, open_reserved; static int open_mark;
  static const char* labels[3] = {"TEXT_PROFILE_50K", "TEXT_PROFILE_100K", "TEXT_PROFILE_300K"}; static const int marks[3] = {50000, 100000, 300000};
  for (int k = 0; k < 3; k++) {
    bool open = open_mark == marks[k] && open_account == account && open_reserved == reserved;
    const char* format = LocalizeText(labels[k]), *end = strstr(format, "%d"); if (!end) end = strstr(format, "%s"); if (!end) end = format + strlen(format); while (end > format && end[-1] == ' ') end--;
    // The whole row opens the games, the label underlined while hovered (B5: also at 0, the counter can be behind
    // the games kept; the larger of the two is shown once the list is here). Its 50k, 100k or
    // 300k in the tier's colour with the glow of the Saved Servers addresses: bronze, silver, diamond.
    igTableNextRow(0, 0); igTableSetColumnIndex(0);
    ImVec2 start; igGetCursorScreenPos(&start); float line = igGetTextLineHeight();
    int known = player_games_known(account, reserved, marks[k]), count = known > counts[k] ? known : counts[k];
    igPushID_Int(k);
    // In an unclaimed account's popup too: a click must not close it.
    if (igSelectable_Bool("##games_over", open, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap | ImGuiSelectableFlags_NoAutoClosePopups, (ImVec2){0, line})) { open = !open; open_account = open ? account : 0; open_reserved = open ? reserved : 0; open_mark = open ? marks[k] : 0; }
    bool hovered = igIsItemHovered(0); igPopID();
    if (hovered) igSetMouseCursor(ImGuiMouseCursor_Hand);
    igSetCursorScreenPos(start);
    {static const char* tiers[3] = {"50k", "100k", "300k"}; const char* mark = strstr(format, tiers[k]); if (mark && mark >= end) mark = NULL;
     const char* mark_end = mark ? mark + strlen(tiers[k]) : end;
     if (mark) { igTextUnformatted(format, mark); igSameLine(0, 0); ImVec4 c = achievement_tier_color(k == 2 ? 3 : k); ui_glow_text(tiers[k], (const float[3]){c.x, c.y, c.z}, social_env && social_env->usr->usrs.enhanced_visuals); igSameLine(0, 0); }
     igTextUnformatted(mark ? mark_end : format, end);
     if (hovered) { ImVec2 label; igCalcTextSize(&label, format, end, false, -1); while (*format == ' ') { ImVec2 space; igCalcTextSize(&space, " ", NULL, false, -1); start.x += space.x; label.x -= space.x; format++; }
       ImDrawList_AddLine(igGetWindowDrawList(), (ImVec2){start.x, start.y + line}, (ImVec2){start.x + label.x, start.y + line}, igGetColorU32_Col(ImGuiCol_Text, 1), 1); }}
    igTableSetColumnIndex(1);
    char value[32]; snprintf(value, sizeof(value), "%d", count); profile_value(value);
    if (!open) continue;
    igEndTable();
    const player_games* games = player_games_want(account, reserved, marks[k]);
    ImVec2 after; igGetCursorScreenPos(&after);
    if (!games->answered) igTextDisabled("%s", LocalizeText("TEXT_UPDATING_0A4E0B71"));
    else if (!games->count) { char line[160]; snprintf(line, sizeof(line), LocalizeText(games->days?"TEXT_PROFILE_GAMES_NONE":"TEXT_PERMANENT_GAMES_NONE"), games->days); igPushTextWrapPos(0); igTextDisabled("%s", line); igPopTextWrapPos(); }
    else {
      score_tree_row rows[PLAYER_GAMES_MAX];
      for (int i = 0; i < games->count; i++) rows[i] = (score_tree_row){games->games[i].name, games->games[i].score, games->games[i].at, games->games[i].flagged ? &games->games[i].flags : NULL};
      igPushID_Int(k); score_tree(d, rows, games->count, after.x + 14, after.y - 4, 0, 0, false, true, false);
      // the last 10, Load More for 10 more
      if (games->count < games->total && games->count < PLAYER_GAMES_MAX) { if (games->refreshing) centered_heading("...", (ImVec4){.65f, .7f, .75f, 1}); else if (load_more_button()) player_games_more(account, reserved, marks[k]); }
      igPopID();
      char line[128]; snprintf(line, sizeof(line), LocalizeText(games->days?"TEXT_PROFILE_GAMES_KEPT":"TEXT_PERMANENT_GAMES_KEPT"), games->days); igPushTextWrapPos(0); igTextDisabled("%s", line); igPopTextWrapPos();
    }
    // Why the list can be shorter than the count: games played anonymously are counted, never listed; and the count
    // is of all time, the list of the days kept.
    if (games->answered && games->total + games->private_count < count) {
      char line[200]; snprintf(line, sizeof(line), LocalizeText(games->days?"TEXT_PROFILE_GAMES_WHY":"TEXT_PERMANENT_GAMES_WHY"), count - games->total, games->private_count, games->days);
      igPushTextWrapPos(0); igTextDisabled("%s", line); igPopTextWrapPos();
    } else if (games->answered && games->private_count) {
      char line[160]; snprintf(line, sizeof(line), LocalizeText("TEXT_PROFILE_GAMES_PRIVATE"), games->private_count);
      igPushTextWrapPos(0); igTextDisabled("%s", line); igPopTextWrapPos();
    }
    char again[48]; snprintf(again, sizeof(again), "%s_%d", id, k);
    igBeginTable(again, 2, ImGuiTableFlags_SizingStretchProp, (ImVec2){0, 0}, 0);
    igTableSetupColumn("##stat_label", ImGuiTableColumnFlags_WidthStretch, 1, 0); igTableSetupColumn("##stat_value", ImGuiTableColumnFlags_WidthStretch, 1, 0);
  }
}

// The game a developer's X picked; asked once more in a popup opened where it is drawn (the X's own ID scope differs).
static score_board_entry top_score_remove;
static bool top_score_remove_asked;
// One row of a Top Scores board: place is its place in its list (the medals), i its index among the board's entries.
// The player whose games are open under their row on Total Score or Game Time (their entry's key), "" for none.
static char top_score_open[40];
static void top_score_toggle(const score_board_entry* e) { if (!strcmp(top_score_open, e->key)) top_score_open[0] = 0; else snprintf(top_score_open, sizeof(top_score_open), "%s", e->key); }
// Sorts score_tree rows by a score_tree_sort column (text columns compare case-insensitively).
static int tree_sort_column, tree_sort_dir;
static int tree_row_compare(const void* a, const void* b) {
  const score_tree_row* x = a; const score_tree_row* y = b; long long u = 0, v = 0;
  switch (tree_sort_column) {
    case 0: { int c = strcasecmp(x->name ? x->name : "", y->name ? y->name : ""); return c * tree_sort_dir; }
    case 4: { int c = strcasecmp(x->nick ? x->nick : "", y->nick ? y->nick : ""); return c * tree_sort_dir; }
    case 1: u = x->seconds; v = y->seconds; break;
    case 2: u = x->score; v = y->score; break;
    default: u = -x->at; v = -y->at; break; // time ago: high = oldest
  }
  return (u < v ? 1 : u > v ? -1 : 0) * tree_sort_dir;
}
static void qsort_r_rows(score_tree_row* rows, int count, int column, int dir) { tree_sort_column = column; tree_sort_dir = dir; qsort(rows, count, sizeof(*rows), tree_row_compare); }
// Under an opened player's row: their games of the board's period as branches of a tree, fifty at a time.
static void top_score_games(tenv* env, const social_snapshot* d, const score_board_entry* e, int period, int region) {
  igTableNextRow(0, 0); igTableSetColumnIndex(1);
  score_games_poll(env, e->key, period, region, false);
  const score_games* g = score_games_get(); ImVec4 muted = {.65f, .7f, .75f, 1};
  if (strcmp(g->key, e->key) || !g->answered) { igTextColored(muted, "%s", LocalizeText("TEXT_UPDATING_0A4E0B71")); return; }
  if (!g->count) { igTextColored(muted, "%s", LocalizeText("TEXT_TOP_SCORES_EMPTY")); return; }
  static char labels[SCORE_GAMES_MAX][96]; static score_tree_row rows[SCORE_GAMES_MAX];
  // B3: IP | Duration | Score | Time Ago | Nickname, sortable; the nickname is what they played as unless their
  // privacy keeps the display name (the backend leaves playedAs out then).
  static int sort_column = -1, sort_dir = 1;
  for (int k = 0; k < g->count; k++) {
    const score_board_entry* x = &g->entries[k];
    snprintf(labels[k], sizeof(labels[k]), "%s", x->server);
    rows[k] = (score_tree_row){labels[k], x->score, x->at, x->botted || x->flags.bot_unsure || x->rivalless || x->flags.ai_controlled ? &x->flags : NULL, true, x->estimated, x->seconds, 0, x->live&&x->server[0]?x->server:NULL, x, x->played_as[0] ? x->played_as : x->name};
  }
  if (sort_column >= 0) qsort_r_rows(rows, g->count, sort_column, sort_dir);
  ImVec2 at; igGetCursorScreenPos(&at);
  score_tree_sort.on = true; score_tree_sort.column = sort_column; score_tree_sort.dir = sort_dir;
  score_tree(d, rows, g->count, at.x + 6, at.y, 0, 0, false, true, true);
  sort_column = score_tree_sort.column; sort_dir = score_tree_sort.dir; score_tree_sort.on = false;
  if (g->count < g->total && g->count + 50 <= SCORE_GAMES_MAX) {
    char more[64]; snprintf(more, sizeof(more), "%s##top_score_games_more", g->refreshing ? LocalizeText("TEXT_UPDATING_0A4E0B71") : LocalizeText("TEXT_TOP_SCORES_LOAD_MORE"));
    if (igButton(more, (ImVec2){0, 0}) && !g->refreshing) score_games_poll(env, e->key, period, region, true);
  }
}
// Quickest Rankers: a time opens how its game grew until it reached the goal (score_growth_want), asked for only then.
// One line of points over time, the goal dashed, under the mouse a crosshair with the nearest point's time and points.
static score_board_entry growth_entry;
static bool growth_requested;
static void growth_label(int value, char* out, size_t size) {
  if (value >= 1000000) snprintf(out, size, "%gM", roundf(value / 100000.f) / 10); else if (value >= 1000) snprintf(out, size, "%gk", roundf(value / 100.f) / 10); else snprintf(out, size, "%d", value);
}
static float growth_step(float span, int count) { float raw = span / (count > 0 ? count : 1), power = powf(10, floorf(log10f(raw > 0 ? raw : 1))), f = raw / power; return (f <= 1 ? 1 : f <= 2 ? 2 : f <= 5 ? 5 : 10) * power; }
static void growth_popup(void) {
  if (growth_requested) { growth_requested = false; igOpenPopup_Str("##score_growth", 0); }
  igSetNextWindowSize((ImVec2){igGetFontSize() * 34, 0}, ImGuiCond_Always);
  if (!igBeginPopup("##score_growth", 0)) return; popup_keep_visible();
  const score_board_entry* e = &growth_entry; ImVec4 muted = {.65f, .7f, .75f, 1};
  char goal[16], title[64]; growth_label(e->mark, goal, sizeof(goal)); snprintf(title, sizeof(title), LocalizeText("WEB_GROWTH_TITLE"), goal);
  centered_heading(title, (ImVec4){.34f, .8f, .78f, 1});
  {char took[32], line[96]; game_time(e->seconds, e->estimated, took, sizeof(took)); snprintf(line, sizeof(line), "%s  \xc2\xb7  %s", e->reserved ? e->reserved_name : e->name, took); centered_heading(line, muted);}
  if (e->rough) { igPushTextWrapPos(0); igTextDisabled("%s", LocalizeText("TEXT_ROUGH_HINT")); igPopTextWrapPos(); }
  const score_growth* g = score_growth_want(e->record, e->mark);
  if (!g->answered) centered_heading(LocalizeText("TEXT_UPDATING_0A4E0B71"), muted);
  else if (g->failed) centered_heading(LocalizeText("WEB_GROWTH_GONE"), muted);
  else {
    ImDrawList* draw = igGetWindowDrawList(); ImVec2 room, at; igGetContentRegionAvail(&room); igGetCursorScreenPos(&at);
    float width = room.x, height = igGetFontSize() * 15, left = igGetFontSize() * 3.4f, right = 10, top = 10, bottom = igGetFontSize() * 2;
    igInvisibleButton("##growth_chart", (ImVec2){width, height}, 0);
    bool hovered = igIsItemHovered(0);
    int end = g->seconds[g->count - 1] > 0 ? g->seconds[g->count - 1] : 1, most = e->mark;
    for (int i = 0; i < g->count; i++) if (g->points[i] > most) most = g->points[i];
    float ystep = growth_step((float) most, 4), ymax = ceilf(most / ystep) * ystep;
    int xstep = 0; {const int steps[] = {5, 10, 15, 30, 60, 120, 300, 600, 900, 1800, 3600, 7200}; for (int k = 0; k < 12 && !xstep; k++) if (end / steps[k] <= 6) xstep = steps[k]; if (!xstep) xstep = 3600 * ((end / 3600 + 5) / 6);}
    float x0 = at.x + left, x1 = at.x + width - right, y0 = at.y + top, y1 = at.y + height - bottom;
    #define GX(t) (x0 + (x1 - x0) * (float)(t) / end)
    #define GY(v) (y1 - (y1 - y0) * (float)(v) / ymax)
    ImU32 grid = 0x30ffffff, axis = igColorConvertFloat4ToU32(muted), accent = igColorConvertFloat4ToU32((ImVec4){.34f, .8f, .78f, 1}), fill = igColorConvertFloat4ToU32((ImVec4){.34f, .8f, .78f, .12f});
    for (float v = 0; v <= ymax + .5f; v += ystep) {
      char label[16]; growth_label((int) v, label, sizeof(label)); ImVec2 size; igCalcTextSize(&size, label, NULL, false, -1);
      ImDrawList_AddLine(draw, (ImVec2){x0, GY(v)}, (ImVec2){x1, GY(v)}, v == 0 ? axis : grid, 1);
      ImDrawList_AddText_Vec2(draw, (ImVec2){x0 - size.x - 8, GY(v) - size.y * .5f}, axis, label, NULL);
    }
    for (int t = 0; t <= end; t += xstep) {
      // Its units that are not 0 (15m, 1h 30m, 1m 30s, 45s), 0s at the start.
      char label[24] = ""; int h = t / 3600, m = t % 3600 / 60, sec = t % 60; size_t n = 0;
      if (h) n += (size_t) snprintf(label + n, sizeof(label) - n, "%dh", h);
      if (m) n += (size_t) snprintf(label + n, sizeof(label) - n, "%s%dm", n ? " " : "", m);
      if (sec || !n) snprintf(label + n, sizeof(label) - n, "%s%ds", n ? " " : "", sec); ImVec2 size; igCalcTextSize(&size, label, NULL, false, -1);
      ImDrawList_AddText_Vec2(draw, (ImVec2){GX(t) - size.x * .5f, y1 + 6}, axis, label, NULL);
    }
    // The goal, dashed, named at its right end.
    for (float x = x0; x < x1; x += 9) ImDrawList_AddLine(draw, (ImVec2){x, GY(e->mark)}, (ImVec2){fminf(x + 5, x1), GY(e->mark)}, axis, 1.5f);
    {char label[48]; snprintf(label, sizeof(label), "%s %s", LocalizeText("WEB_GROWTH_GOAL"), goal); ImVec2 size; igCalcTextSize(&size, label, NULL, false, -1); ImDrawList_AddText_Vec2(draw, (ImVec2){x1 - size.x, GY(e->mark) - size.y - 3}, axis, label, NULL);}
    // The area under the line in pieces (each one convex), then the line, and a dot on its end.
    for (int i = 1; i < g->count; i++) {
      ImVec2 quad[4] = {{GX(g->seconds[i - 1]), GY(g->points[i - 1])}, {GX(g->seconds[i]), GY(g->points[i])}, {GX(g->seconds[i]), y1}, {GX(g->seconds[i - 1]), y1}};
      ImDrawList_AddConvexPolyFilled(draw, quad, 4, fill);
    }
    for (int i = 1; i < g->count; i++) ImDrawList_AddLine(draw, (ImVec2){GX(g->seconds[i - 1]), GY(g->points[i - 1])}, (ImVec2){GX(g->seconds[i]), GY(g->points[i])}, accent, 2);
    ImVec2 last = {GX(g->seconds[g->count - 1]), GY(g->points[g->count - 1])};
    ImDrawList_AddCircleFilled(draw, last, 7, 0xff202020, 0); ImDrawList_AddCircleFilled(draw, last, 5, accent, 0);
    if (hovered) {
      float t = (igGetIO_Nil()->MousePos.x - x0) / (x1 - x0) * end; int best = 0;
      for (int i = 0; i < g->count; i++) if (fabsf(g->seconds[i] - t) < fabsf(g->seconds[best] - t)) best = i;
      ImVec2 p = {GX(g->seconds[best]), GY(g->points[best])};
      ImDrawList_AddLine(draw, (ImVec2){p.x, y0}, (ImVec2){p.x, y1}, axis, 1);
      ImDrawList_AddCircleFilled(draw, p, 7, 0xff202020, 0); ImDrawList_AddCircleFilled(draw, p, 5, accent, 0);
      char when[24]; game_time(g->seconds[best], false, when, sizeof(when));
      igSetTooltip("%d %s\n%s %s", g->points[best], LocalizeText("WEB_GROWTH_POINTS"), LocalizeText("WEB_GROWTH_TIME"), when);
    }
    #undef GX
    #undef GY
    // A quick time (2 minutes or less): its proof under the graph, the server at the game's start and its finish.
    if (e->quick_proof && e->record[0]) {
      const char* show = LocalizeText("TEXT_PROOF_SHOW"); center_row(action_width(show));
      if (colored_action(LocalizeLabel("TEXT_PROOF_SHOW"), true)) quick_proof_ask(e->record,e->name,e->mark);
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_QUICK_PROOF_TOOLTIP"));
    }
    if (g->estimated) { igPushTextWrapPos(0); igTextColored(muted,"Observer baseline: %d points. Goal requires %d total points.",g->base,g->base+e->mark); igPopTextWrapPos(); }
    if (!g->detailed) { igPushTextWrapPos(0); igTextColored(muted, "%s", LocalizeText("WEB_GROWTH_COARSE")); igPopTextWrapPos(); }
    // The same as a table.
    if (igTreeNode_Str(LocalizeLabel("WEB_GROWTH_TABLE"))) {
      if (igBeginTable("##growth_table", 2, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchSame, (ImVec2){0, 0}, 0)) {
        igTableSetupColumn(LocalizeText("WEB_GROWTH_TIME"), 0, 1, 0); igTableSetupColumn(LocalizeText("WEB_GROWTH_POINTS"), 0, 1, 0); igTableHeadersRow();
        for (int i = 0; i < g->count; i++) { char when[24]; game_time(g->seconds[i], false, when, sizeof(when)); igTableNextRow(0, 0); igTableSetColumnIndex(0); igTextUnformatted(when, NULL); igTableSetColumnIndex(1); igText("%d", g->points[i]); }
        igEndTable();
      }
      igTreePop();
    }
  }
  igSeparator();
  {const char* close = LocalizeLabel("TEXT_CLOSE_7D9EB7AC"); center_row(action_width(close)); if (igButton(close, (ImVec2){0, 0}) || igIsKeyPressed_Bool(ImGuiKey_Escape, false) && !igIsPopupOpen_Str("##quick_proof", 0)) igCloseCurrentPopup();}
  // Opened over the graph's popup, from its button.
  quick_proof_popup();
  igEndPopup();
}
// A score's own window (a Top Scores game, or one of an opened player's games): on top the card of whose it is,
// which opens that profile (a Vlither account, an unclaimed account, a name nobody registered, or Unknown), under
// it the score, its place, server, region, when and how long the game lasted, and its flags.
static score_board_entry score_info_entry;
static int score_info_place;
static bool score_info_requested;
static void show_score_info(const score_board_entry* e, int place) { score_info_entry = *e; score_info_place = place; score_info_requested = true; }
// The score as a link: underlined under the mouse, its details on a click.
static bool score_info_hover(ImVec4 color) {
  if (!igIsItemHovered(0)) return false;
  ImVec2 low, high; igGetItemRectMin(&low); igGetItemRectMax(&high); igSetMouseCursor(ImGuiMouseCursor_Hand);
  ImDrawList_AddLine(igGetWindowDrawList(), (ImVec2){low.x, high.y}, high, igColorConvertFloat4ToU32(color), 1);
  igSetTooltip("%s", LocalizeText("TEXT_SCORE_INFO_HINT"));
  return igIsMouseClicked_Bool(0, false);
}
static void score_info_popup(const social_snapshot* d, long long now) {
  if (score_info_requested) { score_info_requested = false; igOpenPopup_Str("##score_info", 0); }
  float em = igGetFontSize();
  igSetNextWindowSize((ImVec2){em * 25, 0}, ImGuiCond_Always);
  if (!igBeginPopup("##score_info", 0)) return; popup_keep_visible();
  const score_board_entry* e = &score_info_entry; ImVec4 muted = {.65f, .7f, .75f, 1};
  ImFont* bold = social_env ? social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size] : NULL;
  centered_heading(LocalizeText("TEXT_SCORE_INFO_TITLE"), muted); igSpacing();
  // The profile card: picture, name, handle and what kind of account, an arrow at its right end.
  const social_profile* p = e->account && d->available ? social_get_profile(d, e->account) : NULL;
  const char* name = e->anonymous ? LocalizeText("TEXT_ANONYMOUS_SCORE_PROFILE") : p ? p->name : e->reserved ? e->reserved_name : e->name;
  char under[64] = "";
  if (e->account) snprintf(under, sizeof(under), "@%s", p ? p->handle : e->handle);
  else if (e->reserved) snprintf(under, sizeof(under), "@unclaimed_user");
  else if (!e->anonymous) snprintf(under, sizeof(under), "%s", LocalizeText("TEXT_TOP_SCORES_UNREGISTERED"));
  const char* kind = LocalizeText(e->anonymous ? "TEXT_ANONYMOUS_SCORE_PROFILE" : e->account ? "TEXT_SCORE_INFO_VLITHER" : "TEXT_UNCLAIMED_ACCOUNT");
  ImU32 kind_color = e->anonymous ? 0xffb0a090 : e->account ? 0xffc7cd57 : 0xff6eb4ee;
  {ImVec2 at, room; igGetCursorScreenPos(&at); igGetContentRegionAvail(&room);
   float line = igGetTextLineHeight(), height = fmaxf(em * 3.6f, line * 3 + 20), radius = fminf(24, height * .5f - 8);
   bool clicked = igInvisibleButton("##score_info_card", (ImVec2){room.x, height}, 0), hovered = igIsItemHovered(0);
   ImDrawList* draw = igGetWindowDrawList(); ImVec2 end = {at.x + room.x, at.y + height};
   ImDrawList_AddRectFilled(draw, at, end, hovered ? 0xff3e3425 : 0xff32291d, 10, 0);
   ImDrawList_AddRect(draw, at, end, hovered ? 0xffc7cd57 : 0xff4b4032, 10, 0, 1);
   ImVec2 center = {at.x + 14 + radius, at.y + height * .5f};
   if (p) draw_avatar(d, p, center, radius); else unclaimed_avatar(center, radius);
   float x = center.x + radius + 14, arrow = 22, width = fmaxf(1, end.x - x - arrow - 8), y = at.y + (height - line * 3 - 6) * .5f;
   ImDrawList_PushClipRect(draw, (ImVec2){x, at.y}, (ImVec2){x + width, end.y}, true);
   ImDrawList_AddText_FontPtr(draw, bold ? bold : igGetFont(), em, (ImVec2){x, y}, 0xffffffff, name, NULL, 0, NULL);
   if (under[0]) ImDrawList_AddText_Vec2(draw, (ImVec2){x, y + line + 3}, 0xffa0a8b0, under, NULL);
   {ImVec2 size; igCalcTextSize(&size, kind, NULL, false, -1); ImVec2 chip = {x, y + (line + 3) * (under[0] ? 2 : 1)};
    ImDrawList_AddRect(draw, (ImVec2){chip.x - 1, chip.y - 1}, (ImVec2){chip.x + size.x * .85f + 11, chip.y + line * .85f + 3}, kind_color & 0x80ffffff, 4, 0, 1);
    ImDrawList_AddText_FontPtr(draw, igGetFont(), em * .85f, (ImVec2){chip.x + 5, chip.y + 1}, kind_color, kind, NULL, 0, NULL);}
   ImDrawList_PopClipRect(draw);
   if (e->reserved && !e->account) {ImVec2 size; igCalcTextSize(&size, name, NULL, false, -1); if (size.x + line + 4 < width) draw_claimable_badge((ImVec2){x + size.x + 5, y + line * .1f}, line * .85f);}
   {float cx = end.x - arrow * .5f - 6, cy = center.y, s = 5; ImU32 c = hovered ? 0xffc7cd57 : 0xffb0a090;
    ImDrawList_AddLine(draw, (ImVec2){cx - s * .5f, cy - s}, (ImVec2){cx + s * .5f, cy}, c, 2); ImDrawList_AddLine(draw, (ImVec2){cx + s * .5f, cy}, (ImVec2){cx - s * .5f, cy + s}, c, 2);}
   if (hovered) { igSetMouseCursor(ImGuiMouseCursor_Hand); igSetTooltip("%s", LocalizeText("TEXT_SCORE_INFO_OPEN_PROFILE")); }
   if (clicked) {
     if (e->account) { if (p) { social_open = true; open_profile(e->account); igCloseCurrentPopup(); } }
     else { unclaimed_entry = *e; unclaimed_requested = true; igCloseCurrentPopup(); }
   }}
  igSpacing();
  // The score, large, its place before it; red when flagged.
  {bool flagged = e->botted || e->flags.bot_unsure || e->rivalless || e->flags.ai_controlled;
   char score[32], place[16] = ""; clan_dotted_number(e->score, score, sizeof(score));
   if (score_info_place > 0 && score_info_place <= 3) snprintf(place, sizeof(place), "%s", score_info_place == 1 ? "\xF0\x9F\xA5\x87" : score_info_place == 2 ? "\xF0\x9F\xA5\x88" : "\xF0\x9F\xA5\x89");
   else if (score_info_place > 0) snprintf(place, sizeof(place), "#%d", score_info_place);
   const char* points = LocalizeText("TEXT_SERVER_POINTS_WORD");
   float big = em * 2.1f; ImFont* font = bold ? bold : igGetFont();
   ImVec2 score_size, place_size = {0, 0}, points_size; ImFont_CalcTextSizeA(&score_size, font, big, FLT_MAX, 0, score, NULL, NULL); igCalcTextSize(&points_size, points, NULL, false, -1);
   if (place[0]) igCalcTextSize(&place_size, place, NULL, false, -1);
   float total = score_size.x + points_size.x + 8 + (place[0] ? place_size.x + 10 : 0);
   ImVec2 at, room; igGetCursorScreenPos(&at); igGetContentRegionAvail(&room); igDummy((ImVec2){room.x, score_size.y + 4});
   ImDrawList* draw = igGetWindowDrawList(); float x = at.x + fmaxf(0, (room.x - total) * .5f), base = at.y + score_size.y;
   if (place[0]) { ImDrawList_AddText_Vec2(draw, (ImVec2){x, base - place_size.y - 4}, 0xffb0a8a0, place, NULL); x += place_size.x + 10; }
   ImDrawList_AddText_FontPtr(draw, font, big, (ImVec2){x, at.y}, flagged ? 0xff7169ff : 0xffffffff, score, NULL, 0, NULL); x += score_size.x + 8;
   ImDrawList_AddText_Vec2(draw, (ImVec2){x, base - points_size.y - 4}, igColorConvertFloat4ToU32(muted), points, NULL);
   if (flagged) { igSpacing(); const score_flags* f = &e->flags; float w = (f->bot_unsure ? tag_chip_width("UNSURE") + 4 : 0) + (f->botted ? tag_chip_width("BOTTED") + 4 : 0) + (f->rivalless ? tag_chip_width(LocalizeText("TEXT_TAG_RIVALLESS")) + 4 : 0) + (f->ai_controlled ? tag_chip_width("AI CONTROLLED") : 0); center_row(w); flag_chips(f); }}
  igSeparator();
  // Where and when, as a two-column table.
  if (igBeginTable("##score_info_details", 2, ImGuiTableFlags_SizingStretchProp, (ImVec2){0, 0}, 0)) {
    igTableSetupColumn("##label", ImGuiTableColumnFlags_WidthStretch, 1, 0); igTableSetupColumn("##value", ImGuiTableColumnFlags_WidthStretch, 1.6f, 0);
    #define SCORE_INFO_ROW(label) igTableNextRow(0, 0); igTableSetColumnIndex(0); igTextColored(muted, "%s", LocalizeText(label)); igTableSetColumnIndex(1);
    // The snake name it was played under, unless the player hides it (backend scoreEntry PlayedAs).
    if (e->played_as[0] && !e->anonymous) { SCORE_INFO_ROW("TEXT_PLAYED_AS") igTextUnformatted(e->played_as, NULL); }
    SCORE_INFO_ROW("TEXT_TOP_SCORES_SERVER") igTextUnformatted(e->server[0] ? e->server : "-", NULL);
    if (e->region > 0) { SCORE_INFO_ROW("WEB_064") igTextUnformatted(ui_social_region_label(e->region), NULL); }
    // Game Client (backend game_client.go). One its player hides is asked for by admins and that player, in orange.
    {static const char* const clients[] = {NULL, "TEXT_GAME_CLIENT_PC", "TEXT_GAME_CLIENT_MOBILE", "TEXT_GAME_CLIENT_EXTENSION", "TEXT_GAME_CLIENT_THIRD_PARTY", "TEXT_GAME_CLIENT_VLITHER"};
     const social_profile* viewer = d->available ? social_get_profile(d, d->self_id) : NULL;
     if (e->client > 0 && e->client <= 5) { SCORE_INFO_ROW("TEXT_GAME_CLIENT") igTextUnformatted(LocalizeText(clients[e->client]), NULL); }
     else if (e->client_hidden && e->record[0] && viewer && (viewer->community_role >= 2 || e->account == d->self_id)) {
       const score_client* c = score_client_want(e->record, service.session.token);
       SCORE_INFO_ROW("TEXT_GAME_CLIENT") igTextColored((ImVec4){1, .62f, .2f, 1}, "%s", c->client > 0 && c->client <= 5 ? LocalizeText(clients[c->client]) : c->answered ? "-" : "...");
       if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_GAME_CLIENT_HIDDEN_TIP"));
     }}
    SCORE_INFO_ROW("TEXT_TOP_SCORES_WHEN")
    if (e->live) igTextColored((ImVec4){.35f, .9f, .45f, 1}, "%s", LocalizeText("TEXT_TOP_SCORES_ACTIVE_NOW"));
    else { char when[64], ago[48]; date_text((time_t) e->at, when, sizeof(when)); long long seconds = now - e->at; if (seconds < 0) seconds = 0;
      if (seconds < 60) snprintf(ago, sizeof(ago), "%s", LocalizeText("TEXT_TOP_SCORES_JUST_NOW")); else { char span[40]; ago_span(seconds, span, sizeof(span)); snprintf(ago, sizeof(ago), LocalizeText("TEXT_TOP_SCORES_AGO"), span); }
      igTextUnformatted(when, NULL); igTextColored(seconds >= 3600 ? (ImVec4){1, .62f, .2f, 1} : muted, "%s", ago); }
    if (e->seconds > 0 && !e->games) { char took[32]; game_time(e->seconds, e->estimated, took, sizeof(took)); SCORE_INFO_ROW("TEXT_SCORE_INFO_LENGTH") igTextUnformatted(took, NULL); if (e->estimated && igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_TOP_SCORES_ESTIMATED")); }
    #undef SCORE_INFO_ROW
    igEndTable();
  }
  if (e->live && e->server[0]) { igSpacing(); center_row(action_width(LocalizeText("TEXT_PLAY_86B9FB70"))); live_score_play(e->server); }
  igSeparator();
  {const char* close = LocalizeLabel("TEXT_CLOSE_7D9EB7AC"); center_row(action_width(close)); if (igButton(close, (ImVec2){0, 0}) || igIsKeyPressed_Bool(ImGuiKey_Escape, false) && !igIsPopupOpen_Str("##score_flags", 0)) igCloseCurrentPopup();}
  score_flags_popup(d);
  igEndPopup();
}
static void top_score_row(tenv* env, const social_snapshot* d, const score_board_entry* e, int i, int place, int kind, int period, int region, long long now, bool developer, float row_height, ImVec4 muted) {
    bool own = d->available && e->account && e->account == d->self_id;
    igTableNextRow(0, row_height);
    if (own) igTableSetBgColor(ImGuiTableBgTarget_RowBg0, 0x40ffb060, -1);
    // The first three: their medal, the strip and shine in its colour, the score in it (place_mark).
    int medal_tier = place_tier(place);
    ImVec4 tint = medal_tier >= 0 ? achievement_tier_color(medal_tier) : (ImVec4){1, 1, 1, 1};
    if (place < 3) ranking_row_strip(place, medal_tier, row_height); else igTableSetColumnIndex(0);
    place_mark(place, row_height, false);
    igTableSetColumnIndex(1);
    {ImVec2 at; igGetCursorScreenPos(&at); ImDrawList* draw = igGetWindowDrawList(); float line = igGetTextLineHeight();
     // The name the player is listed under, and under it who that is: an account's handle, a reserved account
     // waiting to be claimed, or nobody's.
     char composed[96]; bool multi = e->reserved && !e->account && multi_clan_compose(composed, sizeof(composed), e->reserved_name, e->multi_tag);
     const char* name = multi ? composed : e->reserved ? e->reserved_name : e->name;
     char under[96];
     if (e->anonymous) under[0]=0;
     else if (e->account) snprintf(under, sizeof(under), "@%s", e->handle);
     else if (e->reserved) snprintf(under, sizeof(under), "%s", LocalizeText("TEXT_TOP_SCORES_UNCLAIMED"));
     else snprintf(under, sizeof(under), "%s", LocalizeText("TEXT_TOP_SCORES_UNREGISTERED"));
     // An unclaimed account keeps the usual colour and gets the verified check after its name.
     ImU32 name_color = own ? 0xff80ffb0 : e->account || e->reserved ? 0xffffffff : 0xffd0d4d8;
     ImVec2 name_size, under_size, cell; igCalcTextSize(&name_size,name,NULL,false,-1);igCalcTextSize(&under_size,under,NULL,false,-1);igGetContentRegionAvail(&cell);
     bool show_warning=kind!=SCORE_KIND_TIME&&kind!=SCORE_KIND_TOTAL&&kind!=SCORE_KIND_DOMINATION&&(e->botted||e->flags.bot_unsure||e->rivalless||e->flags.ai_controlled);
     float badge=e->reserved?line+8:0,warning=show_warning?igGetFontSize()+8:0;
     float name_width=fminf(name_size.x,fmaxf(1,cell.x-badge-warning-4)),name_y=at.y+row_height*.5f-line;
     ImDrawList_PushClipRect(draw,at,(ImVec2){at.x+name_width,at.y+row_height},true);
     ImDrawList_AddText_Vec2(draw,(ImVec2){at.x,name_y},name_color,name,NULL);ImDrawList_PopClipRect(draw);
     bool on_plus = multi && multi_clan_plus(draw, (ImVec2){at.x, name_y}, e->multi_tag, at.x + name_width);
     ImDrawList_AddText_Vec2(draw,(ImVec2){at.x,at.y+row_height*.5f},e->account||e->reserved?0xffa0a8b0:0xff808890,under,NULL);
     if(e->reserved)draw_claimable_badge((ImVec2){at.x+name_width+4,name_y+line*.1f},line*.85f);
     float botted_x=at.x+name_width+badge+6;
     float reach=fminf(fmaxf(cell.x,1),fmaxf(name_width,under_size.x));
     if(show_warning)reach=fminf(reach,fmaxf(1,botted_x-at.x-2));
     igPushID_Int(i); bool clicked = igInvisibleButton("##top_score_player", (ImVec2){reach, row_height}, 0); igPopID();
     bool name_hovered = igIsItemHovered(0);
     // Whatever the entry is tagged with: one orange warning after the name, which opens every flag (a player's sum
     // of many games: their games, which keep the full tags). Centred top to bottom in the row.
     if (show_warning) {
       float size = igGetFontSize(); ImVec2 pos = {botted_x, name_y + (line-size)*.5f}, back; igGetCursorScreenPos(&back);
       igSetCursorScreenPos(pos); igPushID_Int(i); bool open = igInvisibleButton("##top_score_flags", (ImVec2){size, size}, 0); igPopID();
       bool hovered = igIsItemHovered(0);
       draw_warning_triangle(draw, pos, size, hovered ? 0xff60d0ff : 0xff20b0ff);
       if (hovered) { igSetMouseCursor(ImGuiMouseCursor_Hand); igSetTooltip("%s", LocalizeText(e->record[0] ? "TEXT_FLAGS_WARNING_TOOLTIP" : "TEXT_FLAGS_SUM_TOOLTIP")); }
       if (open) { if (e->record[0]) show_score_flags(&e->flags); else top_score_toggle(e); }
       // Back where the cell was, with an item after it: ImGui stops a cell that ends on a moved cursor alone.
       igSetCursorScreenPos(back); igDummy((ImVec2){0, 0});
     }
     if (name_hovered) { igSetMouseCursor(ImGuiMouseCursor_Hand); ImDrawList_AddLine(draw, (ImVec2){at.x, at.y + row_height * .5f - 1}, (ImVec2){at.x + name_width, at.y + row_height * .5f - 1}, name_color, 1); }
     if (clicked) {
       if (e->account && d->available && social_get_profile(d, e->account)) { social_open = true; open_profile(e->account); igCloseCurrentPopup(); }
       else if (on_plus) multi_clan_open(e->reserved, "");
       else if (!e->account) { unclaimed_entry = *e; unclaimed_requested = true; }
     }}
    igTableSetColumnIndex(2); igSetCursorPosY(igGetCursorPosY() + (row_height - igGetTextLineHeight()) * .5f);
    // The board's number: a score, a total, or a time (an observers' estimate starts with ~).
    {char value[48];
     if (kind == SCORE_KIND_QUICKEST || kind == SCORE_KIND_TIME || kind == SCORE_KIND_DOMINATION) game_time(e->seconds, e->estimated, value, sizeof(value));
     else snprintf(value, sizeof(value), "%d", e->score);
     if (medal_tier >= 0) igTextColored(tint, "%s", value); else igTextUnformatted(value, NULL);
     // A Highest Scores game opens its own window.
     if (kind == SCORE_KIND_HIGHEST && e->record[0] && score_info_hover(medal_tier >= 0 ? tint : (ImVec4){1, 1, 1, 1})) show_score_info(e, place + 1);
     // A Quickest Rankers time opens its game's growth.
     bool growth = kind == SCORE_KIND_QUICKEST && e->record[0] && e->mark;
     if (igIsItemHovered(0)) {
       if (growth) {
         ImVec2 low, high; igGetItemRectMin(&low); igGetItemRectMax(&high); igSetMouseCursor(ImGuiMouseCursor_Hand);
         ImDrawList_AddLine(igGetWindowDrawList(), (ImVec2){low.x, high.y}, high, igColorConvertFloat4ToU32(medal_tier >= 0 ? tint : (ImVec4){1, 1, 1, 1}), 1);
         if (igIsMouseClicked_Bool(0, false)) { growth_entry = *e; growth_requested = true; }
       }
       if (growth && e->estimated) igSetTooltip("%s\n%s", LocalizeText("WEB_GROWTH_HINT"), LocalizeText("TEXT_TOP_SCORES_ESTIMATED"));
       else if (growth) igSetTooltip("%s", LocalizeText("WEB_GROWTH_HINT"));
       else if (e->estimated) igSetTooltip("%s", LocalizeText("TEXT_TOP_SCORES_ESTIMATED"));
     }
     // [ROUGH]: after the time; it opens the game's growth, which has the proof there is.
     if (kind == SCORE_KIND_QUICKEST && e->rough && growth) {
       char tip[320]; snprintf(tip, sizeof(tip), "%s\n%s", LocalizeText("TEXT_ROUGH_HINT"), LocalizeText("TEXT_ROUGH_CLICK"));
       igSameLine(0, 6); ImVec2 chip; igGetCursorScreenPos(&chip);
       if (tag_chip_at(chip, LocalizeText("TEXT_TAG_ROUGH"), CHIP_ROUGH, tip, e)) { growth_entry = *e; growth_requested = true; }
     }}
    igTableSetColumnIndex(3); igSetCursorPosY(igGetCursorPosY() + (row_height - igGetTextLineHeight()) * .5f);
    if (kind == SCORE_KIND_TOTAL) igTextColored(muted, "%d", e->games);
    else if (kind == SCORE_KIND_TIME || kind == SCORE_KIND_DOMINATION) { char longest[32]; game_time(e->longest, false, longest, sizeof(longest)); igTextUnformatted(longest, NULL); if (kind == SCORE_KIND_DOMINATION && igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_TOP_SCORES_DOMINATION_LONGEST_HINT")); }
    else { igTextColored(muted, "%s", e->server); if (e->region > 0 && igIsItemHovered(0)) igSetTooltip("%s", ui_social_region_label(e->region));
}
    // A player's sum (Total Score, Game Time): the arrow at the row's end opens their games under it.
    bool sums = kind == SCORE_KIND_TOTAL || kind == SCORE_KIND_TIME;
    if (kind == SCORE_KIND_TOTAL) igSameLine(0, 8);
    else { igTableSetColumnIndex(4); igSetCursorPosY(igGetCursorPosY() + (row_height - igGetTextLineHeight()) * .5f); }
    if (kind != SCORE_KIND_TOTAL) {
    // Playing right now: the live dot and LIVE in green. Else how long ago, orange after an hour.
    if (e->live) { igTextUnformatted("\xF0\x9F\x94\xB4", NULL); igSameLine(0, 4); igTextColored((ImVec4){.35f, .9f, .45f, 1}, "%s", LocalizeText("TEXT_TOP_SCORES_ACTIVE_NOW")); }
    else {char ago[48]; long long seconds = now - e->at; if (seconds < 0) seconds = 0;
     if (seconds < 60) snprintf(ago, sizeof(ago), "%s", LocalizeText("TEXT_TOP_SCORES_JUST_NOW"));
     else { char span[40]; ago_span(seconds, span, sizeof(span)); snprintf(ago, sizeof(ago), LocalizeText("TEXT_TOP_SCORES_AGO"), span); }
     igTextColored(seconds >= 3600 ? (ImVec4){1, .62f, .2f, 1} : muted, "%s", ago);}
    }
    if (!sums && e->live && e->server[0]) { igSameLine(0,8); igPushID_Int(i); live_score_play(e->server); igPopID(); }
    if (sums && e->key[0]) {
      bool open = !strcmp(top_score_open, e->key);
      if (kind != SCORE_KIND_TOTAL) igSameLine(0, 8);
      ImVec2 cell; igGetContentRegionAvail(&cell); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, cell.x - igGetFrameHeight()));
      igPushID_Int(i); if (igArrowButton("##top_score_open", open ? ImGuiDir_Down : ImGuiDir_Right)) top_score_toggle(e); igPopID();
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_TOP_SCORES_SHOW_GAMES"));
      if (open) top_score_games(env, d, e, period, region);
    }
    // A developer's red X at the row's end: that one game off the board, asked once more first (a total is many games: none).
    if (developer && e->record[0]) {
      igSameLine(0, 8); float side = igGetFrameHeight(); ImVec2 cell; igGetContentRegionAvail(&cell); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, cell.x - side));
      igPushID_Int(i); igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.32f, .08f, .08f, 1}); igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){.55f, .15f, .15f, 1}); igPushStyleColor_Vec4(ImGuiCol_Text, (ImVec4){1, .4f, .4f, 1});
      if (igButton("X##remove_score", (ImVec2){side, side})) { top_score_remove = *e; top_score_remove_asked = true; }
      igPopStyleColor(3); if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_SCORE_REMOVE_TOOLTIP")); igPopID();
    }
}
// A Top Scores table: its columns for the board kind. False when ImGui does not show it.
// Game Time sorts by a click on Total Time or Longest Game (order: 1 the longest game).
static bool top_scores_table(const char* id, int kind, bool scroll, int* order) {
  bool timed = kind == SCORE_KIND_TIME;
  ImVec2 cell_padding=igGetStyle()->CellPadding;cell_padding.x=fmaxf(8,cell_padding.x);
  igPushStyleVar_Vec2(ImGuiStyleVar_CellPadding,cell_padding);
  bool opened=igBeginTable(id, kind == SCORE_KIND_TOTAL ? 4 : 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_PadOuterX | (scroll ? ImGuiTableFlags_ScrollY : 0) | ImGuiTableFlags_SizingStretchProp | (timed ? ImGuiTableFlags_Sortable : 0), (ImVec2){0, 0}, 0);
  igPopStyleVar(1);if(!opened)return false;
  if (scroll) igTableSetupScrollFreeze(0, 1);
  bool held = kind == SCORE_KIND_DOMINATION;
  const char* value = kind == SCORE_KIND_TOTAL ? "TEXT_TOP_SCORES_TOTAL_HEAD" : kind == SCORE_KIND_QUICKEST ? "TEXT_TOP_SCORES_TIME_HEAD" : timed ? "TEXT_TOP_SCORES_TOTAL_TIME_HEAD" : held ? "TEXT_TOP_SCORES_DOMINATION_HELD" : "TEXT_TOP_SCORES_SCORE";
  const char* second = kind == SCORE_KIND_TOTAL ? "TEXT_TOP_SCORES_GAMES_HEAD" : timed ? "TEXT_TOP_SCORES_LONGEST_GAME_HEAD" : held ? "TEXT_TOP_SCORES_DOMINATION_LONGEST" : "TEXT_TOP_SCORES_SERVER";
  int fixed = ImGuiTableColumnFlags_NoSort;
  igTableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed | fixed, igGetFontSize() * 2.2f + 16, 0);
  igTableSetupColumn(LocalizeText("TEXT_PLAYER_RANKING_PLAYER"), fixed, 3, 0);
  igTableSetupColumn(LocalizeText(value), timed ? ImGuiTableColumnFlags_PreferSortDescending | (order && *order == 0 ? ImGuiTableColumnFlags_DefaultSort : 0) : fixed, 1.3f, 0);
  igTableSetupColumn(LocalizeText(second), timed ? ImGuiTableColumnFlags_PreferSortDescending | (order && *order == 1 ? ImGuiTableColumnFlags_DefaultSort : 0) : fixed, 1.6f, 0);
  if (kind != SCORE_KIND_TOTAL) igTableSetupColumn(LocalizeText("TEXT_TOP_SCORES_WHEN"), fixed, 1.3f, 0);
  igTableHeadersRow();
  if (timed && order) { ImGuiTableSortSpecs* specs = igTableGetSortSpecs(); if (specs && specs->SpecsDirty) { if (specs->SpecsCount > 0) *order = specs->Specs[0].ColumnIndex == 3 ? 1 : 0; specs->SpecsDirty = false; } }
  return true;
}
static void top_score_remove_popup(void) {
  if (top_score_remove_asked) { top_score_remove_asked = false; igOpenPopup_Str("##remove_score_entry", 0); }
  if (igBeginPopup("##remove_score_entry", 0)) {
    char line[160]; snprintf(line, sizeof(line), LocalizeText("TEXT_SCORE_REMOVE_CONFIRM"), top_score_remove.reserved ? top_score_remove.reserved_name : top_score_remove.name);
    igTextUnformatted(line, NULL);
    center_row(action_width(LocalizeText("TEXT_DELETE_E2D0A549")) + action_width(LocalizeText("TEXT_CANCEL_19766ED6")) + igGetStyle()->ItemSpacing.x);
    if (colored_action(LocalizeLabel("TEXT_DELETE_E2D0A549"), false) && run((social_command){.action = SOCIAL_DELETE_SCORE_ENTRY, .text = top_score_remove.record[0] ? top_score_remove.record : top_score_remove.key})) { score_board_invalidate(); igCloseCurrentPopup(); }
    igSameLine(0, -1); if (igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"), (ImVec2){0, 0})) igCloseCurrentPopup();
    igEndPopup();
  }
}

// When a board's period starts over (days in UTC, weeks from Monday) for period 0 today, 1 this week, 2 this month:
// as "Resets in 17d 12h 31m 05s" centred on its own line, ticking. Nothing for all time or a past day.
static long long days_from_civil(int y, int m, int d) { y -= m <= 2; long long era = (y >= 0 ? y : y - 399) / 400; unsigned yoe = (unsigned)(y - era * 400), doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy; return era * 146097 + (long long) doe - 719468; }
static void board_reset_line(int period) {
  if (period < 0 || period > 2) return;
  long long now = (long long) time(NULL), today = now - now % 86400, at = today + 86400;
  if (period == 1) { long long dow = (today / 86400 + 3) % 7; at = today + (7 - dow) * 86400; }
  if (period == 2) { time_t t = (time_t) now; struct tm* g = gmtime(&t); if (!g) return; int y = g->tm_year + 1900, m = g->tm_mon + 2; if (m > 12) { m = 1; y++; } at = days_from_civil(y, m, 1) * 86400; }
  long long n = at - now; if (n < 0) n = 0;
  char left[48]; long long days = n / 86400, h = n % 86400 / 3600, mi = n % 3600 / 60, sec = n % 60;
  if (days) snprintf(left, sizeof(left), "%lldd %lldh %02lldm %02llds", days, h, mi, sec); else if (h) snprintf(left, sizeof(left), "%lldh %02lldm %02llds", h, mi, sec); else snprintf(left, sizeof(left), "%02lldm %02llds", mi, sec);
  char line[96]; snprintf(line, sizeof(line), LocalizeText("TEXT_BOARD_RESETS_IN"), left);
  centered_heading(line, (ImVec4){.65f, .7f, .75f, 1});
}
// The Top Scores board, in the leaderboard window. Four boards: Highest Scores (each game's score), Total Score (each
// player's games added up), Quickest Rankers (how soon each player's quickest game reached each score goal: the
// first few of each, a goal's whole list when opened) and Game Time (each player's time played and longest game;
// a player's row of Total Score or Game Time opens their games); today, this week, this month, a day picked
// in the calendar or all time, in every region or one. A registered player's name opens their
// profile; another's the window above.
static int top_scores_forced = -1;
void ui_social_top_scores_kind(int kind) { top_scores_forced = kind; }
void ui_social_top_scores(tenv* env) {
  const social_snapshot* d = social_service_get(&service); ImGuiStyle* style = igGetStyle(); ImVec4 muted = {.65f, .7f, .75f, 1};
  static int period, region = -1, kind, mark, order;
  static long long day;
  if (region < 0) { int own = d->available ? region_of_self(d) : 0; region = own > 0 && own < SOCIAL_REGIONS ? own : 0; }
  // The board the page chose; else the boards, centred on their own row.
  if (top_scores_forced >= 0) { if (kind != top_scores_forced) { kind = top_scores_forced; mark = 0;  } }
  else {const char* kinds[5] = {LocalizeLabel("TEXT_TOP_SCORES_HIGHEST"), LocalizeLabel("TEXT_TOP_SCORES_TOTAL"), LocalizeLabel("TEXT_TOP_SCORES_QUICKEST"), LocalizeLabel("TEXT_TOP_SCORES_GAME_TIME"), LocalizeLabel("TEXT_TOP_SCORES_DOMINATION")};
   float total = style->ItemSpacing.x * 4; for (int i = 0; i < 5; i++) total += action_width(kinds[i]);
   ImVec2 room; igGetContentRegionAvail(&room); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - total) * .5f));
   for (int i = 0; i < 5; i++) {
     if (i) igSameLine(0, -1);
     bool selected = kind == i;
     if (selected) igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.25f, .35f, .45f, 1});
     if (igButton(kinds[i], (ImVec2){0, 0}) && kind != i) { kind = i; mark = 0;  }
     if (selected) igPopStyleColor(1);
   }}
  // The period's buttons, the calendar and the globe, centred as one row. Top10 Domination keeps running totals of
  // today, this week, this month and all time only: no calendar, and a day picked on another board shows today.
  bool dated_board = kind != SCORE_KIND_DOMINATION;
  if (!dated_board && period == SCORE_BOARD_DATE) period = 0;
  {const char* periods[4] = {LocalizeText("TEXT_TOP_SCORES_DAY"), LocalizeText("TEXT_TOP_SCORES_WEEK"), LocalizeText("TEXT_TOP_SCORES_MONTH"), LocalizeText("TEXT_TOP_SCORES_ALL_TIME")};
   int values[4] = {0, 1, 2, SCORE_BOARD_ALL_TIME}, shown = 4;   // The calendar's button: its icon, and the day chosen while one is shown.
   char calendar[64];
   if (period == SCORE_BOARD_DATE) { time_t at = (time_t) day; struct tm* t = gmtime(&at); char shown[24] = ""; if (t) snprintf(shown, sizeof(shown), "%04d-%02d-%02d", t->tm_year + 1900, t->tm_mon + 1, t->tm_mday); snprintf(calendar, sizeof(calendar), "\xee\xa5\x93  %s###top_scores_calendar", shown); }
   else snprintf(calendar, sizeof(calendar), "\xee\xa5\x93###top_scores_calendar");
   float total = ui_social_region_globe_width(region) + style->ItemSpacing.x * 4; ImVec2 room;
   for (int i = 0; i < shown; i++) { ImVec2 size; igCalcTextSize(&size, periods[i], NULL, false, -1); total += size.x + style->FramePadding.x * 2 + (i ? style->ItemSpacing.x : 0); }
   if (dated_board) {ImVec2 size; igCalcTextSize(&size, calendar, NULL, true, -1); total += size.x + style->FramePadding.x * 2 + style->ItemSpacing.x;}
   igGetContentRegionAvail(&room);
   igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - total) * .5f));
   for (int i = 0; i < shown; i++) {
     if (i) igSameLine(0, -1);
     bool selected = period == values[i];
     igPushID_Int(400 + i);
     if (selected) igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.12f, .36f, .70f, 1});
     if (igButton(periods[i], (ImVec2){0, 0})) period = values[i];
     if (selected) igPopStyleColor(1);
     igPopID();
   }
   if (dated_board) {
   igSameLine(0, -1);
   {bool selected = period == SCORE_BOARD_DATE;
    if (selected) igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.12f, .36f, .70f, 1});
    if (period == SCORE_BOARD_DATE ? igButton(calendar,(ImVec2){0,0}) : ui_social_icon_button("###top_scores_calendar",0xe953,(ImVec2){igGetFrameHeight(),igGetFrameHeight()})) igOpenPopup_Str("##top_scores_days", 0);
    if (selected) igPopStyleColor(1);
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_TOP_SCORES_CALENDAR_TOOLTIP"));
    long long chosen = top_scores_calendar(period == SCORE_BOARD_DATE ? day : 0,true);
    if (chosen) { day = chosen; period = SCORE_BOARD_DATE; }}
   }
   igSameLine(0, style->ItemSpacing.x * 4);
   ui_social_region_globe("top_scores_region", &region, NULL);}
  board_reset_line(period);
  // The developers' Delete All, on the right of its own row.
  {const social_profile* me = d->available ? social_get_profile(d, d->self_id) : NULL;
   if (me && me->community_role >= 3 && kind == SCORE_KIND_HIGHEST) { ImVec2 room; igGetContentRegionAvail(&room); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, room.x - action_width(LocalizeText("TEXT_DELETE_ALL_EF85AFA1")))); if (developer_delete_all(d, 1, "TEXT_DEV_DELETE_SCORES")) score_board_invalidate(); }}
  // Show Approved only, centred on its own row (for this session).
  static bool approved_only;
  {const char* label = LocalizeLabel("TEXT_TOP_SCORES_APPROVED_ONLY"); ImVec2 size; igCalcTextSize(&size, label, NULL, true, -1);
   center_row(igGetFrameHeight() + style->ItemInnerSpacing.x + size.x);
   igCheckbox(label, &approved_only);
   if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_TOP_SCORES_APPROVED_TOOLTIP"));}
  score_board_set_approved(approved_only);
  // The player search (not on Quickest Rankers), centred, with a red ✕ that clears it; asked for once typing rests.
  static char typed[33], searched[33];
  static double typed_at;
  if (kind != SCORE_KIND_QUICKEST && kind != SCORE_KIND_DOMINATION) {
    ImVec2 room; igGetContentRegionAvail(&room); float width = fminf(360, room.x), clear = igGetFrameHeight();
    center_row(width);
    igSetNextItemWidth(width - clear - style->ItemSpacing.x);
    if (igInputTextWithHint("##top_scores_search", LocalizeText("WEB_SEARCH_PLAYERS"), typed, sizeof(typed), 0, NULL, NULL)) typed_at = igGetTime();
    igSameLine(0, -1);
    // A cross drawn in red (the font has no ✕), as the settings' search has.
    igBeginDisabled(!typed[0]);
    if (igButton("##top_scores_search_clear", (ImVec2){clear, 0})) { typed[0] = 0; typed_at = 0; }
    igEndDisabled();
    {ImVec2 low, high; igGetItemRectMin(&low); igGetItemRectMax(&high); bool hovered = typed[0] && igIsItemHovered(0);
     ImU32 color = !typed[0] ? 0x604d4de6 : hovered ? 0xff6666ff : 0xd04d4de6; float half = (high.y - low.y) * (hovered ? .2f : .17f);
     ImVec2 centre = {(low.x + high.x) * .5f, (low.y + high.y) * .5f}; ImDrawList* draw = igGetWindowDrawList();
     ImDrawList_AddLine(draw, (ImVec2){centre.x - half, centre.y - half}, (ImVec2){centre.x + half, centre.y + half}, color, 2);
     ImDrawList_AddLine(draw, (ImVec2){centre.x - half, centre.y + half}, (ImVec2){centre.x + half, centre.y - half}, color, 2);
     if (hovered) { igSetMouseCursor(ImGuiMouseCursor_Hand); igSetTooltip("%s", LocalizeText("TEXT_SETTINGS_SEARCH_CLEAR")); }}
    if (strcmp(typed, searched) && igGetTime() - typed_at >= .35) snprintf(searched, sizeof(searched), "%s", typed);
  }
  // As the network side keeps it: no spaces at either end.
  char search[33]; {const char* from = searched; while (*from == ' ') from++; snprintf(search, sizeof(search), "%s", kind == SCORE_KIND_QUICKEST || kind == SCORE_KIND_DOMINATION ? "" : from); size_t n = strlen(search); while (n && search[n - 1] == ' ') search[--n] = 0;}
  if (period == SCORE_BOARD_DATE) score_board_set_day(day);
  score_board_set_kind(kind, mark, order);
  score_board_set_search(search);
  score_board_poll(env, period, region);
  const score_board* b = score_board_get();
  bool current = b->answered && b->period == period && b->region == region && (period != SCORE_BOARD_DATE || b->day == day) && b->kind == kind && b->mark == mark && !strcmp(b->search, search) && b->approved == approved_only;
  igSeparator();
  if (!current || !b->count && kind != SCORE_KIND_QUICKEST) {
    igDummy((ImVec2){0, 20});
    centered_heading(!current ? b->status : LocalizeText(search[0] ? "TEXT_TOP_SCORES_SEARCH_NONE" : "TEXT_TOP_SCORES_EMPTY"), muted);
    unclaimed_popup(d);
    return;
  }
  float row_height = igGetTextLineHeight() * 2 + 4;
  long long now = b->server_now + ((long long)time(NULL) - b->fetched_at);
  const social_profile* self = d->available ? social_get_profile(d, d->self_id) : NULL; bool developer = self && self->community_role >= 3;
  if (kind != SCORE_KIND_QUICKEST) {
    if (top_scores_table("##top_scores", kind, true, &order)) {
      // A search's players at their places on the whole board.
      // Top10 Domination: each row is the place its time was held at (a place nobody held is left out).
      for (int i = 0; i < b->count; i++) top_score_row(env, d, &b->entries[i], i, kind == SCORE_KIND_DOMINATION && b->entries[i].mark > 0 ? b->entries[i].mark - 1 : b->search[0] && b->entries[i].place > 0 ? b->entries[i].place - 1 : i, kind, period, region, now, developer, row_height, muted);
      top_score_remove_popup();
      igEndTable();
    }
  } else {
    // Quickest Rankers: each goal with the first few to reach it and how many did; an opened goal, its whole list.
    igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){16,12}));
    ui_social_begin_child("##quickest", (ImVec2){0, 0}, 0, 0);igPopStyleVar(1);
    if (mark && igButton(LocalizeLabel("TEXT_TOP_SCORES_ALL_MARKS"), (ImVec2){0, 0})) mark = 0;
    for (int k = 0; k < b->mark_count; k++) {
      int goal = b->marks[k]; if (mark && goal != mark) continue;
      char title[64]; if (goal >= 1000000) snprintf(title, sizeof(title), "%gM", goal / 1000000.0); else snprintf(title, sizeof(title), "%dk", goal / 1000);
      char players[48]; snprintf(players, sizeof(players), LocalizeText("TEXT_TOP_SCORES_REACHED"), b->mark_players[k]);
      igDummy((ImVec2){0, 8});
      ImFont* goal_font=env->usr->imgui_data.regular_font_bold[env->usr->usrs.ui_font_size];
      igPushFont(goal_font?goal_font:igGetFont(),igGetFontSize()*1.25f);
      igTextColored((ImVec4){.4f,.86f,.83f,1},"%s",title);igPopFont();
      igSameLine(0,12);igTextColored(muted,"%s",players);igSpacing();
      int rows = 0; for (int i = 0; i < b->count; i++) if (b->entries[i].mark == goal) rows++;
      if (!rows) { igTextColored(muted, "%s", LocalizeText("TEXT_TOP_SCORES_MARK_NONE")); continue; }
      char id[32]; snprintf(id, sizeof(id), "##quickest_%d", goal);
      if (top_scores_table(id, kind, false, NULL)) {
        for (int i = 0, place = 0; i < b->count; i++) if (b->entries[i].mark == goal) top_score_row(env, d, &b->entries[i], i, place++, kind, period, region, now, developer, row_height, muted);
        top_score_remove_popup();
        igEndTable();
      }
      igPushID_Int(goal);
      // Show all and Load more, centred under their goal's list.
      if (!mark && b->mark_players[k] > rows) { char all[48]; snprintf(all, sizeof(all), LocalizeText("TEXT_TOP_SCORES_SHOW_ALL"), b->mark_players[k]); center_row(action_width(all)); if (igButton(all, (ImVec2){0, 0})) mark = goal; }
      else if (mark && b->mark_players[k] > rows && b->count + SCORE_BOARD_PAGE <= SCORE_BOARD_ENTRIES) { const char* more = b->refreshing ? LocalizeText("TEXT_UPDATING_0A4E0B71") : LocalizeText("TEXT_TOP_SCORES_LOAD_MORE"); center_row(action_width(more)); if (igButton(more, (ImVec2){0, 0}) && !b->refreshing) score_board_more(env); }
      igPopID();
    }
    igEndChild();
  }
  (void)style;
  score_info_popup(d, now);
  unclaimed_popup(d);
  botted_popup(d, now);
  growth_popup();
  score_flags_popup(d);
}

// The Top Clans board (the backend's clan_board.go), in the leaderboard window: per clan, the players who played
// under its tag today, this week, this month or on a day of the calendar, and their games over 50k, 100k and
// 300k. A Vlither-Social clan's tag opens its dashboard; Players lists everyone collected for a clan; a
// claimable clan (made by the admins for a clan without one here) can be claimed by a clan's owner or admin.
static char clan_list_key[12], clan_list_title[96];
static bool clan_list_requested;
// The players list of a clan: Vlither-Social accounts, then unclaimed accounts, then the others. Its own list's
// height: inside a popup, in the dashboard's tab.
// A player's share against the median share of the players who contributed (one big player does not pull it up as
// he would an average): the median or more green, half of it yellow, a third orange, less red.
static ImVec4 clan_contribution_color(float percent,float median){float ratio=median>0?percent/median:1;return ratio>=1?(ImVec4){.35f,.9f,.45f,1}:ratio>=.5f?(ImVec4){1,.86f,.25f,1}:ratio>=1.f/3?(ImVec4){1,.6f,.2f,1}:(ImVec4){1,.3f,.3f,1};}
static int float_order(const void* a,const void* b){float x=*(const float*)a,y=*(const float*)b;return (x>y)-(x<y);}
static ImVec4 clan_score_color(long long score){return score>2000000?(ImVec4){.4f,.82f,1,1}:score>1000000?(ImVec4){1,.82f,.3f,1}:score>500000?(ImVec4){.78f,.81f,.85f,1}:score>100000?(ImVec4){.8f,.5f,.3f,1}:(ImVec4){.9f,.93f,.96f,1};}
// One game's score: bronze 50k, silver 100k, gold 200k, diamond 300k (the website's scoreGlow).
static ImVec4 milestone_score_color(long long score){return score>=300000?achievement_tier_color(3):score>=200000?achievement_tier_color(2):score>=100000?achievement_tier_color(1):score>=50000?achievement_tier_color(0):(ImVec4){.9f,.93f,.96f,1};}
static void clan_dotted_number(long long value,char* out,size_t size){ui_dotted(value,out,size);}
static bool clan_period_buttons(int* period){const char* keys[4]={"TEXT_CLAN_PERIOD_TODAY","TEXT_CLAN_PERIOD_WEEK","TEXT_CLAN_PERIOD_MONTH","TEXT_CLAN_PERIOD_ALL"};int values[4]={0,1,2,CLAN_BOARD_ALL_TIME};float width=igGetStyle()->ItemSpacing.x*3;for(int i=0;i<4;i++)width+=action_width(LocalizeText(keys[i]));ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-width)*.5f));bool changed=false;for(int i=0;i<4;i++){if(i)igSameLine(0,-1);bool active=*period==values[i];if(active)igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.25f,.35f,.45f,1});if(igButton(LocalizeLabel(keys[i]),(ImVec2){0,0})){*period=values[i];changed=true;}if(active)igPopStyleColor(1);if(i==3&&igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_CLAN_ALL_RETAINED"));}return changed;}
// A developer's removal of a tracked player, asked once more: the player, the clan and the name shown.
static char remove_player[64],remove_clan[12],remove_name[40];static bool remove_asked;
static void remove_tracked_popup(void){
  if(remove_asked){remove_asked=false;igOpenPopup_Str("##remove_tracked_player",0);}
  if(!igBeginPopup("##remove_tracked_player",0))return;
  char line[160];snprintf(line,sizeof(line),LocalizeText("WEB_CLAN_PLAYER_REMOVE_CONFIRM"),remove_name);igPushTextWrapPos(igGetFontSize()*22);igTextUnformatted(line,NULL);igPopTextWrapPos();
  igSeparator();
  if(colored_action(LocalizeLabel("TEXT_DELETE_E2D0A549"),false)){if(run((social_command){.action=SOCIAL_REMOVE_CLAN_PLAYER,.text=remove_clan,.code=remove_player})){clan_board_invalidate();}igCloseCurrentPopup();}
  igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))igCloseCurrentPopup();
  igEndPopup();
}
static void clan_comp_bar(ImVec2 at,float width,float height,float fill,ImVec4 color);
static void clan_players_table(const social_snapshot* d, const clan_players* list, float height) {
  ImVec4 muted = {.65f, .7f, .75f, 1};
  if (!list->answered) { centered_heading("...", muted); return; }
  if (!list->count) { centered_heading(LocalizeText(list->failed?"TEXT_LEADERBOARD_DATA_UNAVAILABLE_E92C8FF4":"TEXT_TOP_CLANS_NO_PLAYERS"), muted);if(list->failed&&load_more_button())clan_players_more(list); return; }
  static char expanded[64], context[128];
  float median=list->median,top=0;
  for(int i=0;i<list->count;i++)top=fmaxf(top,list->list[i].percent);
  char current[128];snprintf(current,sizeof(current),"%s/%d/%d/%lld",list->key,list->period,list->region,list->day);
  if(strcmp(current,context)){snprintf(context,sizeof(context),"%s",current);expanded[0]=0;}
  ui_social_begin_child("##clan_players",(ImVec2){0,height},0,0);
  static const char* groups[3]={"TEXT_TOP_CLANS_GROUP_ACCOUNTS","TEXT_TOP_CLANS_GROUP_UNCLAIMED","TEXT_TOP_CLANS_GROUP_OTHERS"};
  for(int group=0;group<3;group++){
  bool heading=false;
  for (int i = 0; i < list->count; i++) {
    const clan_player* p = &list->list[i];
    if((p->account?0:p->reserved?1:2)!=group)continue;
    if(!heading){igSeparatorText(LocalizeText(groups[group]));heading=true;}
    igPushID_Int(i);
    const social_profile* profile=p->account?social_get_profile(d,p->account):NULL;
    social_profile icon={0};if(profile)icon=*profile;
    char composed[96];bool multi=!p->account&&p->reserved&&p->reserved_name[0]&&multi_clan_compose(composed,sizeof(composed),p->reserved_name,p->multi_tag);
    const char* shown=multi?composed:p->reserved&&p->reserved_name[0]?p->reserved_name:profile?profile->name:p->name;
    snprintf(icon.name,sizeof(icon.name),"%s",shown);if(!profile)snprintf(icon.handle,sizeof(icon.handle),"unknown-user");
    char subtitle[128];snprintf(subtitle,sizeof(subtitle),LocalizeText("TEXT_CLAN_CONTRIBUTION_SUBTITLE"),p->games,p->best);
    ImVec2 start,room,after;igGetCursorScreenPos(&start);igGetContentRegionAvail(&room);
    bool open=!strcmp(expanded,p->key)&&p->key[0];
    char total[96];snprintf(total,sizeof(total),"%lld (%.1f%%)",p->contribution,p->percent);
    // A developer's red cross takes the player off the clan's tracked players (asked once more).
    const social_profile* viewer=d->available?social_get_profile(d,d->self_id):NULL;bool developer=viewer&&viewer->community_role>=3&&p->key[0];float remove_room=developer?igGetFrameHeight()+8:0;
    ImVec2 text_size;igCalcTextSize(&text_size,total,NULL,false,-1);float controls=text_size.x+fmaxf(action_width(LocalizeText("WEB_CLAN_EXPAND")),action_width(LocalizeText("WEB_CLAN_COLLAPSE")))+24+remove_room;member_controls_width=controls;member_card_name=shown;member_card_unknown_avatar=!profile;
    bool card_clicked=user_card_base(d,&icon,subtitle,NULL,0);
    // The share as a bar along the card's foot, against the top contributor so the list reads at a glance.
    {float h=fmaxf(54,igGetFontSize()*2+18),x0=start.x+54,x1=start.x+room.x-controls-12;
     if(x1>x0+20&&top>0)clan_comp_bar((ImVec2){x0,start.y+h-5},x1-x0,3,p->percent/top,clan_contribution_color(p->percent,median));}
    // Its [+] sits in the card's name (drawn at 54, 7 from the card's corner).
    bool on_plus=multi&&multi_clan_plus(igGetWindowDrawList(),(ImVec2){start.x+54,start.y+7},p->multi_tag,start.x+room.x-controls);
    if(card_clicked&&on_plus)multi_clan_open(p->reserved,list->key);
    else if(card_clicked&&!p->other){
      if(profile){social_open=true;open_profile(p->account);}
      else {memset(&unclaimed_entry,0,sizeof(unclaimed_entry));unclaimed_entry.reserved=p->reserved;snprintf(unclaimed_entry.name,sizeof(unclaimed_entry.name),"%s",p->name);unclaimed_requested=true;}
    }
    member_controls_width=0;member_card_name=NULL;member_card_unknown_avatar=false;igGetCursorScreenPos(&after);
    igSetCursorScreenPos((ImVec2){start.x+room.x-controls,start.y+(fmaxf(54,igGetFontSize()*2+18)-igGetFrameHeight())*.5f});igText("%lld",p->contribution);igSameLine(0,4);igTextColored(clan_contribution_color(p->percent,median),"(%.1f%%)",p->percent);igSameLine(0,8);
    igBeginDisabled(!p->games||!p->key[0]);if(igSmallButton(LocalizeLabel(open?"WEB_CLAN_COLLAPSE":"WEB_CLAN_EXPAND"))){snprintf(expanded,sizeof(expanded),"%s",open?"":p->key);open=!open;}igEndDisabled();
    if(developer){igSameLine(0,8);float side=igGetFrameHeight();igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.32f,.08f,.08f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.55f,.15f,.15f,1});igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.4f,.4f,1});
      if(igButton("X##remove_tracked",(ImVec2){side,side})){snprintf(remove_player,sizeof(remove_player),"%s",p->key);snprintf(remove_clan,sizeof(remove_clan),"%s",list->key);snprintf(remove_name,sizeof(remove_name),"%s",shown);remove_asked=true;}
      igPopStyleColor(3);if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_CLAN_PLAYER_REMOVE_TOOLTIP"));}
    igSetCursorScreenPos(after);igDummy((ImVec2){0,0});
    // Show More: the player's games as branches of a tree hanging from their card, newest first, the score and
    // how long ago right-aligned in columns of their own.
    if(open){
      const clan_contributions* detail=clan_contributions_want(list,p->key);
      if(!detail->answered)centered_heading("...",muted);
      else {
        // Discarded games stay in the list: red, with the warning that shows why. Ten at a time, Load More for
        // the next ten.
        static score_tree_row rows[CLAN_CONTRIBUTIONS_MAX];int shown=detail->count;
        for(int k=0;k<shown;k++)rows[k]=(score_tree_row){detail->games[k].name,detail->games[k].score,detail->games[k].at,detail->games[k].flagged?&detail->games[k].flags:NULL,false,false,0,detail->games[k].flagged?TREE_DOT_FLAGGED:detail->games[k].score<5000?TREE_DOT_LOW:TREE_DOT_COUNTED};
        score_tree(d,rows,shown,after.x+27,after.y-6,profile?p->account:0,p->reserved,true,false,false);
        if(detail->refreshing)centered_heading("...",muted);
        else if(detail->count<detail->total&&detail->count<CLAN_CONTRIBUTIONS_MAX&&load_more_button())clan_contributions_more();
        igSpacing();
      }
    }
    igPopID();
  }
  }
  if(list->refreshing)centered_heading("...",muted);
  else if(list->failed){centered_heading(LocalizeText("TEXT_LEADERBOARD_DATA_UNAVAILABLE_E92C8FF4"),muted);if(load_more_button())clan_players_more(list);}
  else if(list->next_offset<list->total&&load_more_button())clan_players_more(list);
  igEndChild();
  remove_tracked_popup();
}
// Stats tiles, in the look of the Clan Member Card (clan_competition.inc, defined further down): a muted name over
// a bold value in its own colour, the frame in the clan's colour. An insight's tile adds a meter and a rating word.
static void clan_comp_tile_frame(ImVec2 at,ImVec2 end,ImVec4 accent,bool lit,bool selected);
static ImVec2 clan_comp_size(const char* text,float scale,bool bold);
static void clan_comp_text(ImDrawList* draw,ImVec2 at,float scale,bool bold,ImU32 color,const char* text);
static ImU32 clan_comp_muted(void);
static ImU32 clan_comp_alpha(ImVec4 color,float alpha);
static void clan_comp_bar(ImVec2 at,float width,float height,float fill,ImVec4 color);
static void clan_comp_glyph(ImDrawList* draw,ImVec2 at,float scale,ImU32 color,ImWchar icon);
// The clan's colour for the tiles; the claimable clan window (clan_info_modern.inc) keeps the board's purple.
static ImVec4 clan_stats_accent = {.79f, .64f, 1, 1};
// 50000/100000/300000 while a tier tile is picked: the right column lists those games' players instead of the tracked
// ones. Came later than the Stats section, so it has its own CLAN_STATS_TIER_LIST bubble.
static int clan_stats_tier;
typedef struct { ImVec2 origin; float w, h, gap; int cols; } clan_tile_grid;
// As many columns as fit tiles of min_width, then evened out (6 tiles on 4 columns become two rows of 3).
static clan_tile_grid clan_tile_grid_begin(int count, float min_width, float height) {
  ImVec2 at, room; igGetCursorScreenPos(&at); igGetContentRegionAvail(&room); float gap = 8;
  int cols = (int) ((room.x + gap) / (min_width + gap)); if (cols < 1) cols = 1; if (cols > count) cols = count;
  int rows = (count + cols - 1) / cols; cols = (count + rows - 1) / rows;
  return (clan_tile_grid){at, (room.x - gap * (cols - 1)) / cols, height, gap, cols};
}
static ImVec2 clan_tile_at(const clan_tile_grid* g, int i) { return (ImVec2){g->origin.x + (i % g->cols) * (g->w + g->gap), g->origin.y + (i / g->cols) * (g->h + g->gap)}; }
static void clan_tile_grid_end(const clan_tile_grid* g, int count) { int rows = (count + g->cols - 1) / g->cols; igSetCursorScreenPos((ImVec2){g->origin.x, g->origin.y + rows * (g->h + g->gap) - g->gap}); igDummy((ImVec2){0, 6}); }
static float clan_tile_height(bool meter) { float font = igGetFontSize(); return font * 2.4f + 26 + (meter ? 12 : 0); }
// One tile; level 1..4 (red..green) draws the meter and its word, 0 none. Returns hovered, for tooltips and clicks.
static bool clan_stat_tile(ImVec2 at, ImVec2 size, ImWchar icon, const char* name, const char* value, ImVec4 color, int level) {
  ImDrawList* draw = igGetWindowDrawList(); ImVec2 end = {at.x + size.x, at.y + size.y};
  igSetCursorScreenPos(at); igDummy(size); bool hovered = igIsItemHovered(0);
  clan_comp_tile_frame(at, end, clan_stats_accent, hovered, false);
  float pad = 12, font = igGetFontSize();
  if (icon) clan_comp_glyph(draw, (ImVec2){end.x - pad - font, at.y + pad}, 1, igColorConvertFloat4ToU32((ImVec4){clan_stats_accent.x, clan_stats_accent.y, clan_stats_accent.z, .8f}), icon);
  // long names (Insight, other languages) shrink a bit, then end in "..." with the whole name on hover
  float name_room = size.x - pad * 2 - (icon ? font + 4 : 0), name_scale = .86f, name_wide = clan_comp_size(name, 1, false).x;
  if (name_wide * name_scale > name_room) name_scale = fmaxf(.72f, name_room / fmaxf(1, name_wide));
  char short_name[160]; const char* shown = name;
  if (name_wide * name_scale > name_room) {
    size_t len = strlen(name); if (len > sizeof(short_name) - 4) len = sizeof(short_name) - 4;
    float dots = clan_comp_size("...", name_scale, false).x;
    while (len > 0) {
      while (len > 0 && (name[len] & 0xC0) == 0x80) len--; // stay on a UTF-8 boundary
      memcpy(short_name, name, len); short_name[len] = 0;
      if (clan_comp_size(short_name, name_scale, false).x + dots <= name_room) break;
      len--;
    }
    while (len > 0 && name[len - 1] == ' ') len--;
    memcpy(short_name, name, len); memcpy(short_name + len, "...", 4); shown = short_name;
  }
  ImDrawList_PushClipRect(draw, at, (ImVec2){end.x - pad - (icon ? font + 4 : 0), end.y}, true);
  clan_comp_text(draw, (ImVec2){at.x + pad, at.y + pad + (.86f - name_scale) * font * .5f}, name_scale, false, clan_comp_muted(), shown);
  ImDrawList_PopClipRect(draw);
  if (hovered && shown != name) igSetTooltip("%s", name); // callers' own tooltips come later and win
  // big numbers shrink to fit narrow tiles instead of being cut
  float scale = 1.45f, wide = clan_comp_size(value, 1, true).x; if (wide * scale > size.x - pad * 2) scale = fmaxf(.9f, (size.x - pad * 2) / fmaxf(1, wide));
  ImDrawList_PushClipRect(draw, at, (ImVec2){end.x - 4, end.y}, true);
  clan_comp_text(draw, (ImVec2){at.x + pad, at.y + pad + font + 2}, scale, true, igColorConvertFloat4ToU32(color), value);
  if (level > 0) {
    static const char* words[4] = {"TEXT_CLAN_INSIGHT_WEAK", "TEXT_CLAN_INSIGHT_FAIR", "TEXT_CLAN_INSIGHT_GOOD", "TEXT_CLAN_INSIGHT_STRONG"};
    const char* word = LocalizeText(words[level - 1]); ImVec2 ws = clan_comp_size(word, .8f, false);
    clan_comp_text(draw, (ImVec2){end.x - pad - ws.x, end.y - pad - ws.y + 2}, .8f, false, igColorConvertFloat4ToU32(color), word);
    clan_comp_bar((ImVec2){at.x + pad, end.y - pad - 4}, fmaxf(10, size.x - pad * 3 - ws.x), 5, level / 4.f, color);
  }
  ImDrawList_PopClipRect(draw);
  return hovered;
}
// Insight: the period's average daily points, the average player's share of the clan's score, how long a player
// plays on a day they play and how long a game lasts, each rated from weak (red) to strong (green).
static void insight_time(double seconds, char* out, size_t size) { long long n = (long long) (seconds + .5); if (n >= 3600) snprintf(out, size, "%lldh %02lldm", n / 3600, n % 3600 / 60); else snprintf(out, size, "%lldm %02llds", n / 60, n % 60); }
static int insight_level(double value, double red, double orange, double yellow) { return value < red ? 1 : value < orange ? 2 : value < yellow ? 3 : 4; }
static ImVec4 insight_level_color(int level) { return level == 1 ? flag_red : level == 2 ? flag_orange : level == 3 ? (ImVec4){1, .86f, .25f, 1} : flag_green; }
static void clan_insights_section(const char* key, int period) {
  const clan_insights* in = clan_insights_want(key, period, service.session.token);
  igSeparatorText(LocalizeText("TEXT_CLAN_INSIGHT"));
  ImVec4 muted = igGetStyle()->Colors[ImGuiCol_TextDisabled];
  if (!in->answered) { centered_heading(LocalizeText("TEXT_UPDATING_0A4E0B71"), muted); return; }
  if (in->refused) { centered_heading(LocalizeText("TEXT_CLAN_INSIGHT_PRIVATE"), muted); return; }
  if (in->failed) { centered_heading(LocalizeText("TEXT_LEADERBOARD_DATA_UNAVAILABLE_E92C8FF4"), muted); return; }
  struct { const char* name; char value[48]; int level; const char* hint; } tiles[6]; int n = 0;
  tiles[n].name = LocalizeText("TEXT_CLAN_INSIGHT_DAILY"); clan_dotted_number((long long) (in->daily_points + .5), tiles[n].value, sizeof(tiles[n].value)); tiles[n].level = insight_level(in->daily_points, 20000, 50000, 100000); tiles[n++].hint = NULL;
  // One player carrying the clan (a large share each) is weaker than many playing.
  if (in->players) { tiles[n].name = LocalizeText("TEXT_CLAN_INSIGHT_SHARE"); snprintf(tiles[n].value, sizeof(tiles[n].value), "%.1f%%", in->contribution); tiles[n].level = in->contribution > 60 ? 1 : in->contribution > 35 ? 2 : in->contribution > 20 ? 3 : 4; tiles[n++].hint = NULL; }
  if (in->play_per_day > 0) { tiles[n].name = LocalizeText("TEXT_CLAN_INSIGHT_PLAY"); insight_time(in->play_per_day, tiles[n].value, sizeof(tiles[n].value)); tiles[n].level = insight_level(in->play_per_day, 1800, 3600, 7200); tiles[n++].hint = NULL; }
  if (in->game_length > 0) { tiles[n].name = LocalizeText("TEXT_CLAN_INSIGHT_GAME"); insight_time(in->game_length, tiles[n].value, sizeof(tiles[n].value)); tiles[n].level = insight_level(in->game_length, 300, 600, 1200); tiles[n++].hint = NULL; }
  tiles[n].name = LocalizeText("TEXT_CLAN_INSIGHT_COUNTS"); snprintf(tiles[n].value, sizeof(tiles[n].value), "%d | %d", in->players, in->games); tiles[n].level = 0; tiles[n++].hint = NULL;
  // Of its games of 10k or more, those tagged [BOTTED] or [RIVALLESS] and not approved.
  if (in->infraction_games) { tiles[n].name = LocalizeText("TEXT_CLAN_INSIGHT_INFRACTIONS"); snprintf(tiles[n].value, sizeof(tiles[n].value), "%.1f%%", in->infractions); tiles[n].level = in->infractions >= 25 ? 1 : in->infractions >= 10 ? 2 : in->infractions > 0 ? 3 : 4; tiles[n++].hint = LocalizeText("TEXT_CLAN_INSIGHT_INFRACTIONS_HINT"); }
  clan_tile_grid g = clan_tile_grid_begin(n, igGetFontSize() * 11, clan_tile_height(true));
  for (int i = 0; i < n; i++) {
    igPushID_Int(i);
    ImVec4 color = tiles[i].level ? insight_level_color(tiles[i].level) : igGetStyle()->Colors[ImGuiCol_Text];
    if (clan_stat_tile(clan_tile_at(&g, i), (ImVec2){g.w, g.h}, 0, tiles[i].name, tiles[i].value, color, tiles[i].level)) { igSetTooltip("%s", tiles[i].hint ? tiles[i].hint : tiles[i].name); if (igIsMouseClicked_Bool(ImGuiMouseButton_Left, false)) clan_stats_tier = 0; }
    igPopID();
  }
  clan_tile_grid_end(&g, n);
  if (!in->revealed) centered_heading(LocalizeText("TEXT_CLAN_INSIGHT_MEMBERS_ONLY"), muted);
}
// The clan's Stats section: the numbers of the period chosen as tiles (total, rank and MVP first), Insight, and the
// players Top Clans tracked. Wide enough, the players fill a column of their own at full height, so the page
// itself does not scroll.
static void clan_mvp_link(const social_snapshot* d, const clan_board_entry* e, bool centered);
static int clan_tracked_period=2;
// Stats works on a board key: "t<id>" for a Vlither-Social clan, a claimable clan's own key otherwise.
// clan_stats_fallback: the entry to show when the key is not on the loaded board (a claimable clan opened from
// another period or region), so its page is never empty.
static const clan_board_entry* clan_stats_fallback;
static const clan_board_entry* clan_stats_entry(const char* key, int* rank) {
  const clan_board* b = clan_board_want(1, clan_tracked_period, 0, 0);
  for (int i = 0; i < b->count; i++) if (!strcmp(b->entries[i].key, key)) { if (rank) *rank = i + 1; return &b->entries[i]; }
  if (rank) *rank = 0;
  return clan_stats_fallback && !strcmp(clan_stats_fallback->key, key) ? clan_stats_fallback : NULL;
}
static void clan_top_clans_section(const social_snapshot* d, const char* key) {
  int rank = 0; const clan_board_entry* e = clan_stats_entry(key, &rank);
  ImVec4 ink = igGetStyle()->Colors[ImGuiCol_Text];
  // Hero row: everything its games made, its place on the board and the MVP.
  {
    // the MVP's name (badges make it taller) and score need more room than one number: measured last frame
    static float mvp_height;
    clan_tile_grid g = clan_tile_grid_begin(3, igGetFontSize() * 7, fmaxf(clan_tile_height(false), igGetFontSize() + 30 + mvp_height));
    char total[32], place[16]; long long all = e ? e->total_score : 0; clan_dotted_number(all, total, sizeof(total));
    if (rank) snprintf(place, sizeof(place), "#%d", rank); else snprintf(place, sizeof(place), "-");
    if (clan_stat_tile(clan_tile_at(&g, 0), (ImVec2){g.w, g.h}, 0xe99e, LocalizeText("TEXT_TOP_CLANS_TOTAL_SCORE"), total, clan_score_color(all), 0) && igIsMouseClicked_Bool(ImGuiMouseButton_Left, false)) clan_stats_tier = 0;
    ImVec4 podium[3] = {{1, .82f, .3f, 1}, {.78f, .81f, .85f, 1}, {.8f, .5f, .3f, 1}};
    if (clan_stat_tile(clan_tile_at(&g, 1), (ImVec2){g.w, g.h}, 0xe9d9, LocalizeText("TEXT_CLAN_PERIOD_RANK"), place, rank >= 1 && rank <= 3 ? podium[rank - 1] : ink, 0) && igIsMouseClicked_Bool(ImGuiMouseButton_Left, false)) clan_stats_tier = 0;
    // The MVP's tile holds a link, so its frame is drawn without taking the clicks.
    ImVec2 at = clan_tile_at(&g, 2), end = {at.x + g.w, at.y + g.h}; float pad = 12;
    clan_comp_tile_frame(at, end, clan_stats_accent, false, false);
    clan_comp_text(igGetWindowDrawList(), (ImVec2){at.x + pad, at.y + pad}, .86f, false, clan_comp_muted(), "MVP \xF0\x9F\x91\x91");
    igSetCursorScreenPos((ImVec2){at.x + pad, at.y + pad + igGetFontSize() + 6});
    igPushClipRect((ImVec2){at.x, at.y}, (ImVec2){end.x - 4, end.y}, true);
    if (e && e->mvp_name[0]) { igBeginGroup(); clan_mvp_link(d, e, false); igEndGroup(); ImVec2 used; igGetItemRectSize(&used); mvp_height = used.y; } else igTextDisabled("-");
    igPopClipRect();
    clan_tile_grid_end(&g, 3);
  }
  {
    const char* names[6] = {LocalizeText("TEXT_TOP_CLANS_TODAY_SCORE"), LocalizeText("TEXT_TOP_CLANS_POINTS"), LocalizeText("TEXT_TOP_CLANS_TRACKED"), "50k+", "100k+", "300k+"};
    char values[6][32]; clan_dotted_number(e ? e->today_score : 0, values[0], sizeof(values[0]));
    clan_dotted_number(e ? e->points : 0, values[1], sizeof(values[1])); clan_dotted_number(e ? e->players : 0, values[2], sizeof(values[2]));
    snprintf(values[3], 32, "%d", e ? e->score_50k : 0); snprintf(values[4], 32, "%d", e ? e->score_100k : 0); snprintf(values[5], 32, "%d", e ? e->score_300k : 0);
    ImVec4 colors[6] = {clan_score_color(e ? e->today_score : 0), ink, ink, achievement_tier_color(0), achievement_tier_color(1), achievement_tier_color(3)};
    ImWchar icons[6] = {0xe99e, 0xe99e, 0xe971, 0, 0, 0};
    clan_tile_grid g = clan_tile_grid_begin(6, igGetFontSize() * 7.5f, clan_tile_height(false));
    for (int k = 0; k < 6; k++) {
      igPushID_Int(k);
      static const int tiers[6] = {0, 0, 0, 50000, 100000, 300000};
      ImVec2 at = clan_tile_at(&g, k);
      bool hovered = clan_stat_tile(at, (ImVec2){g.w, g.h}, icons[k], names[k], values[k], colors[k], 0);
      bool bubble = false;
      if (k == 3 && !ui_settings_seen("CLAN_STATS_TIER_LIST")) { ui_settings_new_bubble_for(at.x + g.w - ui_settings_new_bubble_width() - 8, at.y + 6, igGetFontSize(), "CLAN_STATS_TIER_LIST"); bubble = ui_settings_new_bubble_clicked(); }
      if (tiers[k] && clan_stats_tier == tiers[k]) ImDrawList_AddRect(igGetWindowDrawList(), at, (ImVec2){at.x + g.w, at.y + g.h}, clan_comp_alpha(social_theme.highlight, .95f), 9, 0, 2);
      // a tier tile shows its list on the right, clicking it again (or any other tile) brings the players back
      if (hovered && !bubble && igIsMouseClicked_Bool(ImGuiMouseButton_Left, false)) clan_stats_tier = clan_stats_tier == tiers[k] ? 0 : tiers[k];
      if (k == 1 && e) clan_points_hover(e);
      else if (hovered && k >= 3) { igSetMouseCursor(ImGuiMouseCursor_Hand); igSetTooltip("%s\n%s", LocalizeText("TEXT_CLAN_STATS_TIER_TIP"), LocalizeText(clan_stats_tier == tiers[k] ? "TEXT_CLAN_STATS_TIER_BACK" : "TEXT_CLAN_STATS_TIER_CLICK")); }
      igPopID();
    }
    clan_tile_grid_end(&g, 6);
  }
  clan_points_popup();
  clan_insights_section(key, clan_tracked_period);
  // Apart from Insight above it: its own row, with room around it.
  if (e && e->invalid > 0) { igSpacing(); igSeparator(); igSpacing(); }
  clan_invalid_section(d, key, e ? e->invalid : 0, e ? e->invalid_points : 0, e ? e->invalid_share : 0, clan_tracked_period, 0, 0);
}
// The players of a clan with games of mark or more in the time, each opening into those games. Shared by the
// claimable clan page (clan_info_modern.inc) and Stats, where the 50k+/100k+/300k+ tiles open it. height 0: the rest.
static void clan_milestone_list(const social_snapshot* d,const char* id,const char* key,int period,int region,long long day,int mark,float height){
 const clan_players* list=clan_milestone_players_want(key,period,region,day,mark);
 static char expanded[64],context[128];char current[128];snprintf(current,sizeof(current),"%s/%d/%d/%lld/%d",key,period,region,day,mark);
 if(strcmp(current,context)){snprintf(context,sizeof(context),"%s",current);expanded[0]=0;}
 ui_social_begin_child(id,(ImVec2){0,height},0,0);
 ImVec4 muted={.65f,.7f,.75f,1};
 if(!list->answered)centered_heading(LocalizeText("TEXT_UPDATING_0A4E0B71"),muted);
 else if(!list->count)centered_heading(LocalizeText("TEXT_PERMANENT_GAMES_NONE"),muted);
 else{
  char count[96];snprintf(count,sizeof(count),LocalizeText("TEXT_CLAN_MILESTONE_PLAYERS"),mark,list->total);igTextUnformatted(count,NULL);igSpacing();
  for(int i=0;i<list->count;i++){
   const clan_player* p=&list->list[i];bool open=!strcmp(expanded,p->key);igPushID_Str(p->key);
   const social_profile* profile=p->account?social_get_profile(d,p->account):NULL;
   const char* shown=p->reserved&&p->reserved_name[0]?p->reserved_name:profile?profile->name:p->name;
   // B8: each player as a profile card (as the tracked players are), the count, best and +/- on its right
   social_profile icon={0};if(profile)icon=*profile;
   snprintf(icon.name,sizeof(icon.name),"%s",shown);if(!profile)snprintf(icon.handle,sizeof(icon.handle),"%s",p->account&&p->handle[0]?p->handle:"unknown-user");
   char count[64],best[32];snprintf(count,sizeof(count),LocalizeText("TEXT_CLAN_MILESTONE_COUNT"),p->games);clan_dotted_number(p->best,best,sizeof(best));
   const char* subtitle=p->account?NULL:LocalizeText(p->reserved?"TEXT_TOP_SCORES_UNCLAIMED":"TEXT_TOP_SCORES_UNREGISTERED");
   ImVec2 start,room,after,count_size,best_size;igGetCursorScreenPos(&start);igGetContentRegionAvail(&room);igCalcTextSize(&count_size,count,NULL,false,-1);igCalcTextSize(&best_size,best,NULL,false,-1);
   float controls=fmaxf(count_size.x,best_size.x)+igGetFrameHeight()+28;member_controls_width=controls;member_card_name=shown;member_card_unknown_avatar=!profile;
   bool card_clicked=user_card_base(d,&icon,subtitle,NULL,0);
   member_controls_width=0;member_card_name=NULL;member_card_unknown_avatar=false;igGetCursorScreenPos(&after);
   if(card_clicked&&!p->other){
    if(p->account){social_open=true;open_profile(p->account);}
    else{memset(&unclaimed_entry,0,sizeof(unclaimed_entry));unclaimed_entry.reserved=p->reserved;snprintf(unclaimed_entry.name,sizeof(unclaimed_entry.name),"%s",p->name);unclaimed_requested=true;}
   }
   {float h=fmaxf(54,igGetFontSize()*2+18),x=start.x+room.x-controls,line=igGetTextLineHeight();
    igSetCursorScreenPos((ImVec2){x,start.y+(h-line*2)*.5f});igTextUnformatted(count,NULL);
    igSetCursorScreenPos((ImVec2){x,start.y+(h-line*2)*.5f+line});igTextColored(milestone_score_color(p->best),"%s",best);
    igSetCursorScreenPos((ImVec2){start.x+room.x-igGetFrameHeight()-6,start.y+(h-igGetFrameHeight())*.5f});
    igBeginDisabled(p->other);if(igSmallButton(open?"-##expand":"+##expand")){snprintf(expanded,sizeof(expanded),"%s",open?"":p->key);open=!open;}igEndDisabled();}
   igSetCursorScreenPos(after);igDummy((ImVec2){0,0});
   if(open){
    const clan_contributions* detail=clan_milestone_games_want(list,p->key,mark);
    if(!detail->answered)centered_heading(LocalizeText("TEXT_UPDATING_0A4E0B71"),muted);
    else{static score_tree_row rows[CLAN_CONTRIBUTIONS_MAX];for(int k=0;k<detail->count;k++)rows[k]=(score_tree_row){detail->games[k].name,detail->games[k].score,detail->games[k].at,detail->games[k].flagged?&detail->games[k].flags:NULL};ImVec2 at;igGetCursorScreenPos(&at);score_tree(d,rows,detail->count,at.x+20,at.y,p->account,p->reserved,true,false,false);if(detail->refreshing)igTextDisabled("...");else if(detail->count<detail->total&&detail->count<CLAN_CONTRIBUTIONS_MAX&&load_more_button())clan_contributions_more();}
    igSpacing();
   }
   igPopID();
  }
 }
 if(list->refreshing)centered_heading("...",muted);else if((list->next_offset<list->total||list->failed)&&load_more_button())clan_players_more(list);
 igEndChild();
}
static void clan_tracked_players_section(const social_snapshot* d, const char* key, float height) {
  const clan_board_entry* e = clan_stats_entry(key, NULL);
  char heading[96]; snprintf(heading, sizeof(heading), "%s (%d)", LocalizeText("TEXT_TOP_CLANS_TRACKED_PLAYERS"), e ? e->players : 0);
  float top = igGetCursorPosY();
  if (clan_stats_tier) {
    ui_settings_mark_seen("CLAN_STATS_TIER_LIST");
    int games = !e ? 0 : clan_stats_tier == 50000 ? e->score_50k : clan_stats_tier == 100000 ? e->score_100k : e->score_300k;
    snprintf(heading, sizeof(heading), "%dk+ (%d)", clan_stats_tier / 1000, games);
    igSeparatorText(heading);
    clan_milestone_list(d, "##clan_stats_tier_list", key, clan_tracked_period, 0, 0, clan_stats_tier, fmaxf(igGetFontSize() * 12, height - (igGetCursorPosY() - top)));
    unclaimed_popup(d);
    return;
  }
  igSeparatorText(heading);
  clan_players_table(d, clan_players_want(1, key, clan_tracked_period, 0, 0), fmaxf(igGetFontSize() * 12, height - (igGetCursorPosY() - top)));
  unclaimed_popup(d);
  score_flags_popup(d);
}
static void clan_stats_view_key(const social_snapshot* d, const char* key, ImVec4 accent) {
  clan_stats_accent = accent;
  igSpacing(); clan_period_buttons(&clan_tracked_period); igSpacing();
  ImVec2 room; igGetContentRegionAvail(&room); float em = igGetFontSize();
  if (room.x >= em * 50) {
    // Summary on the left (its own scroll when short of room), the players on the right at full height.
    float height = fmaxf(room.y - 4, em * 22), left = fmaxf(em * 23, (room.x - 12) * .48f);
    ui_social_begin_child("##clan_stats_summary", (ImVec2){left, height}, 0, 0);
    clan_top_clans_section(d, key);
    igEndChild();
    igSameLine(0, 12);
    igBeginGroup(); clan_tracked_players_section(d, key, height); igEndGroup();
  } else {
    clan_top_clans_section(d, key);
    igSpacing();
    clan_tracked_players_section(d, key, fmaxf(em * 26, room.y * .8f));
  }
  clan_stats_accent = (ImVec4){.79f, .64f, 1, 1};
}
static void clan_stats_view(const social_snapshot* d, const social_team* team) {
  char key[12]; snprintf(key, sizeof(key), "t%u", (unsigned)team->id);
  clan_stats_view_key(d, key, clan_tag_color(team));
}
// Tag inputs side by side, in capitals, letters and digits only: the first required when first is set.
static int clan_board_tag_filter(ImGuiInputTextCallbackData* data) { ImWchar c = data->EventChar; if (c >= 'a' && c <= 'z') data->EventChar = c - 32; else if (!(c >= 'A' && c <= 'Z' || c >= '0' && c <= '9')) return 1; return 0; }
static void clan_tag_inputs(char tags[][15], int count, bool first) {
  ImVec2 room; igGetContentRegionAvail(&room); float width = (room.x - igGetStyle()->ItemSpacing.x * (count - 1)) / count;
  for (int k = 0; k < count; k++) {
    if (k) igSameLine(0, -1); igPushID_Int(k); igSetNextItemWidth(width);
    igInputTextWithHint("##clan_tag", LocalizeText(k == 0 && first ? "TEXT_TOP_CLANS_TAG_HINT" : "TEXT_TOP_CLANS_TAG_OPTIONAL"), tags[k], 15, ImGuiInputTextFlags_CallbackCharFilter, clan_board_tag_filter, NULL);
    igPopID();
  }
}
// The colour of a board entry's tag: its own (a clan's clan colour, a claimable clan's chosen), else the board's purple.
static ImVec4 clan_entry_color(const clan_board_entry* e) {
  if (!e->has_color) return (ImVec4){.79f, .64f, 1, 1};
  return (ImVec4){((e->color >> 16) & 255) / 255.f, ((e->color >> 8) & 255) / 255.f, (e->color & 255) / 255.f, 1};
}
// Copy canonical profile/clan links so websites can generate embed previews.
// The link icon (a chain) that copies a link to the profile or clan on slither-social.com: side x side, where
// the cursor is.
static void share_link_button(const char* kind, unsigned id, float side) {
  if (!id) return;
  igPushID_Str(kind);
  if (icon_button("##share_link", 0xe9cb, side)) { char url[96]; snprintf(url, sizeof(url), "https://slither-social.com/%s/%u", kind, id); igSetClipboardText(url); show_toast(LocalizeText("TEXT_SHARE_LINK_COPIED"), false); }
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_SHARE_LINK_TOOLTIP"));
  igPopID();
}
// The same in the top right corner of what starts at origin and is width wide; the cursor stays where it was.
static void corner_link_button(const char* kind, unsigned id, ImVec2 origin, float width) {
  ImVec2 after; igGetCursorScreenPos(&after); float side = igGetFrameHeight();
  igSetCursorScreenPos((ImVec2){origin.x + width - side, origin.y});
  share_link_button(kind, id, side);
  igSetCursorScreenPos(after);
}
// A clan's MVP as a link: an account's profile, else what Top Scores shows of the name; its score after it.
static void clan_mvp_link(const social_snapshot* d, const clan_board_entry* e, bool centered) {
  if (!e->mvp_name[0]) { igTextDisabled("-"); return; }
  float left=igGetCursorPosX();
  if(centered){const char* name=e->mvp_reserved&&e->mvp_reserved_name[0]?e->mvp_reserved_name:e->mvp_name;ImVec2 name_size,crown;igCalcTextSize(&name_size,name,NULL,false,-1);igCalcTextSize(&crown,"\xF0\x9F\x91\x91",NULL,false,-1);center_row(name_size.x+crown.x+8);igTextUnformatted("\xF0\x9F\x91\x91",NULL);igSameLine(0,8);}
  ImVec4 gold = {.93f, .86f, .68f, 1}; // a pale gold: the name stands out without shouting
  if (e->mvp_account && d->available && social_get_profile(d, e->mvp_account)) { igPushStyleColor_Vec4(ImGuiCol_Text, gold); user_link(d, e->mvp_account, e->mvp_name); igPopStyleColor(1); }
  else { const char* name = e->mvp_reserved && e->mvp_reserved_name[0] ? e->mvp_reserved_name : e->mvp_name; unclaimed_link(name, e->mvp_reserved, name, gold); }
  // Dotted, and from 50k in its tier's colour with the glow of the server list's addresses: bronze, silver, gold, diamond.
  {char points[32];clan_dotted_number(e->mvp_contribution,points,sizeof(points));long long c=e->mvp_contribution;int tier=c>=300000?3:c>=200000?2:c>=100000?1:c>=50000?0:-1;
   if(centered){char percent[32];snprintf(percent,sizeof(percent),"(%.1f%%)",e->mvp_percent);ImVec2 a,b;igCalcTextSize(&a,points,NULL,false,-1);igCalcTextSize(&b,percent,NULL,false,-1);igSetCursorPosX(left);center_row(a.x+b.x+4);}
   if(tier<0)igTextDisabled("%s",points);else{ImVec4 color=achievement_tier_color(tier);ui_glow_text(points,(const float[3]){color.x,color.y,color.z},social_env&&social_env->usr->usrs.enhanced_visuals);}}igSameLine(0,4);igTextColored(clan_contribution_color(e->mvp_percent,0),"(%.1f%%)",e->mvp_percent);
}
// A claimable clan opened from the board, as a clan's page: its tags, what the board counted in the time shown,
// its MVP and every player collected.
static clan_board_entry clan_info_entry;
static bool clan_info_requested;
static bool clan_info_classic_layout,clan_info_fullscreen;
static void clan_info_popup_classic(const social_snapshot* d, int period, int region, long long day) {
  static int tracked_period;
  if (clan_info_requested) { tracked_period=period;clan_info_requested = false; igOpenPopup_Str("##clan_info", 0); }
  ImGuiViewport* view = igGetMainViewport();
  igSetNextWindowPos((ImVec2){view->WorkPos.x + view->WorkSize.x * .5f, view->WorkPos.y + view->WorkSize.y * .5f}, ImGuiCond_Appearing, (ImVec2){.5f, .5f});
  igSetNextWindowSize((ImVec2){fminf(640, view->Size.x - 40), 0}, ImGuiCond_Always);
  if (!igBeginPopup("##clan_info", 0)) return; popup_keep_visible();
  const clan_board_entry* e = &clan_info_entry; ImVec4 purple = {.79f, .64f, 1, 1}, muted = {.65f, .7f, .75f, 1};
  const clan_board_art* art=e->claimable?clan_board_art_want(e->claimable):NULL;
 if(art&&art->id==e->claimable){ImVec2 pos,room;igGetContentRegionAvail(&room);if(art->has_banner){igGetCursorScreenPos(&pos);float h=fminf(160,room.x/4);draw_picture(art->banner,512,128,pos,(ImVec2){room.x,h});igDummy((ImVec2){room.x,h});}if(art->has_icon){igGetCursorScreenPos(&pos);draw_picture(art->icon,64,64,pos,(ImVec2){64,64});igDummy((ImVec2){64,64});}}
 // The link to its page on the website, in the top right corner.
  {ImVec2 origin, room; igGetCursorScreenPos(&origin); igGetContentRegionAvail(&room); corner_link_button(e->claimable ? "claimable" : "clan", e->claimable ? e->claimable : e->team, origin, room.x);}
  {char title[96]; snprintf(title, sizeof(title), "[%s] %s", e->tag, e->name);
   ImFont* bold = social_env ? social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size] : NULL;
   if (bold) igPushFont(bold, bold->LegacySize * 1.3f); centered_heading(title, clan_entry_color(e)); if (bold) igPopFont();}
  {char tags[64] = ""; for (int k = 1; k < e->tag_count; k++) { strncat(tags, "[", sizeof(tags) - strlen(tags) - 1); strncat(tags, e->tags[k], sizeof(tags) - strlen(tags) - 1); strncat(tags, "] ", sizeof(tags) - strlen(tags) - 1); }
   char line[128]; snprintf(line, sizeof(line), "%s  %s", e->claimable ? LocalizeText("TEXT_TOP_CLANS_CLAIMABLE") : LocalizeText("TEXT_TOP_CLANS_SOCIAL_CLAN"), tags); centered_heading(line, (ImVec4){1, .72f, .3f, 1});}
  igSeparatorText(LocalizeText("TEXT_BOARD_TOP_CLANS"));
  if (igBeginTable("##clan_info_stats", 2, ImGuiTableFlags_SizingStretchProp, (ImVec2){0, 0}, 0)) {
    igTableSetupColumn("##label", ImGuiTableColumnFlags_WidthStretch, 1, 0); igTableSetupColumn("##value", ImGuiTableColumnFlags_WidthStretch, 1, 0);
    char value[24];
    snprintf(value, sizeof(value), "%d", e->points); profile_stat("TEXT_TOP_CLANS_POINTS", value); clan_points_hover(e);
    clan_dotted_number(e->total_score,value,sizeof(value));igPushStyleColor_Vec4(ImGuiCol_Text,clan_score_color(e->total_score));profile_stat("TEXT_TOP_CLANS_TOTAL_SCORE",value);igPopStyleColor(1);
    clan_dotted_number(e->today_score,value,sizeof(value));igPushStyleColor_Vec4(ImGuiCol_Text,clan_score_color(e->today_score));profile_stat("TEXT_TOP_CLANS_TODAY_SCORE",value);igPopStyleColor(1);
    snprintf(value, sizeof(value), "%d", e->players); profile_stat("TEXT_TOP_CLANS_TRACKED", value);
    igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.8f,.5f,.3f,1});snprintf(value, sizeof(value), "%d", e->score_50k); profile_stat("TEXT_PROFILE_50K", value);igPopStyleColor(1);
    igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.78f,.81f,.85f,1});snprintf(value, sizeof(value), "%d", e->score_100k); profile_stat("TEXT_PROFILE_100K", value);igPopStyleColor(1);
    igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.4f,.82f,1,1});snprintf(value, sizeof(value), "%d", e->score_300k); profile_stat("TEXT_PROFILE_300K", value);igPopStyleColor(1);
    snprintf(value, sizeof(value), "%d", e->best); profile_stat("TEXT_BEST_SCORE_603E8742", value);
    igEndTable(); clan_points_popup();
  }
  // Insight for the same time (claimable clans' are open to every signed-in player; a clan may keep its own to its members).
  if (service.session.token[0]) {
    clan_insights_section(e->key, period);
    if (e->invalid > 0) { igSpacing(); igSeparator(); igSpacing(); }
  }
  clan_invalid_section(d, e->key, e->invalid, e->invalid_points, e->invalid_share, period, region, day);
  igSeparatorText("MVP");
  // In the middle (its width as the last frame measured it).
  {static float width; ImVec2 room; igGetContentRegionAvail(&room); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - width) * .5f)); igBeginGroup(); igText("\xF0\x9F\x91\x91"); igSameLine(0, 6); clan_mvp_link(d, e, false); igEndGroup();
   ImVec2 low, high; igGetItemRectMin(&low); igGetItemRectMax(&high); width = high.x - low.x;}
  igSeparatorText(LocalizeText("TEXT_TOP_CLANS_TRACKED_PLAYERS"));
  clan_period_buttons(&tracked_period);
  const clan_players* list = clan_players_want(0, e->key, tracked_period, region, day);
  char count[64]; snprintf(count, sizeof(count), LocalizeText("TEXT_TOP_CLANS_PLAYER_COUNT"), list->tracked ? list->tracked : list->total); centered_heading(count, muted);
  clan_players_table(d, list, fminf(360, view->Size.y - 360));
  if (e->claimable) { igPushTextWrapPos(0); igTextDisabled("%s", LocalizeText("TEXT_TOP_CLANS_CLAIM_INTRO")); igPopTextWrapPos(); }
  if (e->claimable && igButton(LocalizeLabel("TEXT_CLAN_INFO_FULLSCREEN"),(ImVec2){-1,0})){clan_info_classic_layout=false;clan_info_requested=true;igCloseCurrentPopup();}
  if (igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"), (ImVec2){-1, 0})) igCloseCurrentPopup();
  igEndPopup();
}
static void clan_info_popup(const social_snapshot* d,int period,int region,long long day); // clan_info_modern.inc, after the clan page
#include "clan_leagues_ui.inc"
// Developers: a claimable clan assigned at once to a Vlither-Social clan (backend clan_twins.go, action 217): its
// games and tags become the clan's, and the clan's owner and admins are told. The twin it is paused for comes first.
static unsigned assign_clan, assign_team; static bool assign_art, assign_pending; static char assign_title[96], assign_team_name[96];
static void assign_open(const clan_board* b, unsigned id) {
  assign_clan = id; assign_team = 0; assign_art = false; assign_title[0] = assign_team_name[0] = 0;
  for (int k = 0; k < b->claimable_count; k++) if (b->claimable[k].id == id) { const clan_board_claimable* c = &b->claimable[k];
    snprintf(assign_title, sizeof(assign_title), "[%s] %s", c->tag, c->name);
    if (c->paused) { assign_team = c->paused; snprintf(assign_team_name, sizeof(assign_team_name), "[%s] %s", c->paused_tag, c->paused_name); } }
  assign_pending = true;
}
static void assign_popup(const clan_board* b) {
  if (assign_pending) { assign_pending = false; igOpenPopup_Str("##assign_claimable", 0); }
  igSetNextWindowSize((ImVec2){420, 0}, ImGuiCond_Always);
  if (!igBeginPopup("##assign_claimable", 0)) return;
  centered_heading(LocalizeText("TEXT_TOP_CLANS_ASSIGN_TITLE"), (ImVec4){.79f, .64f, 1, 1});
  centered_heading(assign_title, (ImVec4){.74f, .64f, .5f, 1});
  igSetNextItemWidth(-1);
  if (igBeginCombo("##assign_team", assign_team ? assign_team_name : LocalizeText("TEXT_TOP_CLANS_ASSIGN_PICK"), ImGuiComboFlags_HeightLarge)) {
    for (int k = 0; k < b->count; k++) { const clan_board_entry* e = &b->entries[k]; if (!e->team) continue;
      char line[96]; snprintf(line, sizeof(line), "[%s] %s##assign_%u", e->tag, e->name, e->team);
      if (igSelectable_Bool(line, e->team == assign_team, 0, (ImVec2){0, 0})) { assign_team = e->team; snprintf(assign_team_name, sizeof(assign_team_name), "[%s] %s", e->tag, e->name); } }
    igEndCombo();
  }
  igCheckbox(LocalizeLabel("TEXT_CLAIM_CLAN_ART"), &assign_art);
  igPushTextWrapPos(0); igTextDisabled("%s", LocalizeText("TEXT_TOP_CLANS_ASSIGN_ABOUT")); igPopTextWrapPos();
  igBeginDisabled(!assign_team);
  if (colored_action(LocalizeLabel("TEXT_TOP_CLANS_ASSIGN"), true) && run((social_command){.action = SOCIAL_ASSIGN_CLAIMABLE_CLAN, .item_id = assign_clan, .team_id = assign_team, .value = assign_art ? 1 : 0})) { clan_board_invalidate(); igCloseCurrentPopup(); }
  igEndDisabled();
  igSameLine(0, -1); if (igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"), (ImVec2){0, 0})) igCloseCurrentPopup();
  igEndPopup();
}
void ui_social_top_clans(tenv* env) {
  (void)env;
  const social_snapshot* d = social_service_get(&service); ImGuiStyle* style = igGetStyle(); ImVec4 muted = {.65f, .7f, .75f, 1};
  static int period, region = -1; static long long day;
  if (region < 0) { int own = d->available ? region_of_self(d) : 0; region = own > 0 && own < SOCIAL_REGIONS ? own : 0; }
  const social_profile* me = d->available ? social_get_profile(d, d->self_id) : NULL; bool admin = me && me->community_role >= 2;
  // Classic / Leagues (clan_leagues_ui.inc): the switch shows while the leagues are open to this player.
  if (clan_leagues_switch()) { clan_leagues_view(d, &region); clan_info_popup(d, period, region, day); return; }
  // The period's buttons, the calendar and the globe, as on Top Scores; the admins' Add on the right.
  {const char* periods[4] = {LocalizeText("TEXT_TOP_SCORES_DAY"), LocalizeText("TEXT_TOP_SCORES_WEEK"), LocalizeText("TEXT_TOP_SCORES_MONTH"),LocalizeText("TEXT_TOP_CLANS_ALL_TIME")};
   char calendar[64];
   if (period == SCORE_BOARD_DATE) { time_t at = (time_t) day; struct tm* t = gmtime(&at); char shown[24] = ""; if (t) snprintf(shown, sizeof(shown), "%04d-%02d-%02d", t->tm_year + 1900, t->tm_mon + 1, t->tm_mday); snprintf(calendar, sizeof(calendar), "\xee\xa5\x93  %s###top_clans_calendar", shown); }
   else snprintf(calendar, sizeof(calendar), "\xee\xa5\x93###top_clans_calendar");
   float total = ui_social_region_globe_width(region) + style->ItemSpacing.x * 4; ImVec2 room;
   for (int i = 0; i < 4; i++) { ImVec2 size; igCalcTextSize(&size, periods[i], NULL, false, -1); total += size.x + style->FramePadding.x * 2 + (i ? style->ItemSpacing.x : 0)+(i==3&&!ui_settings_seen("TEXT_TOP_CLANS_ALL_TIME")?2*(ui_settings_new_bubble_width()+8):0); }
   {ImVec2 size; igCalcTextSize(&size, calendar, NULL, true, -1); total += size.x + style->FramePadding.x * 2 + style->ItemSpacing.x;}
   igGetContentRegionAvail(&room);
   igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - total) * .5f));
   for (int i = 0; i < 4; i++) {
     float button_width=action_width(periods[i])+(i==3&&!ui_settings_seen("TEXT_TOP_CLANS_ALL_TIME")?2*(ui_settings_new_bubble_width()+8):0);
     if (i) {igSameLine(0,-1);ImVec2 left;igGetContentRegionAvail(&left);if(left.x<button_width)igNewLine();}
     int value=i==3?CLAN_BOARD_ALL_TIME:i;bool selected = period == value; igPushID_Int(500 + i);
     if (selected) igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.42f, .24f, .70f, 1});
     if (igButton(periods[i], (ImVec2){button_width, 0})){period = value;if(i==3)ui_settings_mark_seen("TEXT_TOP_CLANS_ALL_TIME");}
     if(i==3&&!ui_settings_seen("TEXT_TOP_CLANS_ALL_TIME")){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()-6,lo.y,igGetTextLineHeight(),"TEXT_TOP_CLANS_ALL_TIME");}
     if (selected) igPopStyleColor(1);
     igPopID();
   }
   igSameLine(0,-1);{ImVec2 left;igGetContentRegionAvail(&left);if(left.x<action_width(calendar)+ui_social_region_globe_width(region)+style->ItemSpacing.x*4)igNewLine();}
   {bool selected = period == SCORE_BOARD_DATE;
    if (selected) igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.42f, .24f, .70f, 1});
    if (period == SCORE_BOARD_DATE ? igButton(calendar,(ImVec2){0,0}) : ui_social_icon_button("###top_clans_calendar",0xe953,(ImVec2){igGetFrameHeight(),igGetFrameHeight()})) igOpenPopup_Str("##top_scores_days", 0);
    if (selected) igPopStyleColor(1);
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_TOP_SCORES_CALENDAR_TOOLTIP"));
    long long chosen = top_scores_calendar(period == SCORE_BOARD_DATE ? day : 0,false);
    if (chosen) { day = chosen; period = SCORE_BOARD_DATE; }}
   igSameLine(0, style->ItemSpacing.x * 4);
   ui_social_region_globe("top_clans_region", &region, NULL);}
  board_reset_line(period);
  // The admins' editor of a claimable clan: id 0 a new one.
  static unsigned edit_id; static char edit_name[64], edit_tags[3][15]; static float edit_color[3] = {.79f, .64f, 1}; static int edit_region;
  static unsigned tags_team; static char tags_title[96];
  if (admin) {
    // The developers' Delete All before it.
    bool developer = me->community_role >= 3;
    const char* add = LocalizeText("TEXT_TOP_CLANS_ADD"); ImVec2 room; igGetContentRegionAvail(&room);
    // The developers' paused claimable clans (backend clan_twins.go), to assign to their twins.
    const clan_board* top = clan_board_want(0, period, region, day); int paused = 0;
    if (developer) for (int k = 0; k < top->claimable_count; k++) if (top->claimable[k].paused) paused++;
    char paused_label[64]; snprintf(paused_label, sizeof(paused_label), LocalizeText("TEXT_TOP_CLANS_PAUSED"), paused);
    float paused_width = paused ? action_width(paused_label) + style->ItemSpacing.x + (ui_settings_seen("TEXT_TOP_CLANS_ASSIGN") ? 0 : ui_settings_new_bubble_width() + 8) : 0;
    igSetCursorPosX(igGetCursorPosX() + fmaxf(0, room.x - action_width(add) - paused_width - (developer ? action_width(LocalizeText("TEXT_DELETE_ALL_EF85AFA1")) + style->ItemSpacing.x : 0)));
    if (paused) {
      if (igButton(paused_label, (ImVec2){0, 0})) igOpenPopup_Str("##paused_claimables", 0);
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_TOP_CLANS_PAUSED_TIP"));
      if (!ui_settings_seen("TEXT_TOP_CLANS_ASSIGN")) { ImVec2 lo, hi; igGetItemRectMin(&lo); igGetItemRectMax(&hi); ui_settings_new_bubble_for(hi.x + 4, lo.y, igGetTextLineHeight(), "TEXT_TOP_CLANS_ASSIGN"); igSameLine(0, ui_settings_new_bubble_width() + 12); }
      else igSameLine(0, -1);
    }
    if (developer) { if (developer_delete_all(d, 2, "TEXT_DEV_DELETE_CLANS")) clan_board_invalidate(); igSameLine(0, -1); }
    if (igButton(LocalizeLabel("TEXT_TOP_CLANS_ADD"), (ImVec2){0, 0})) { edit_id = 0; edit_region = region; edit_name[0] = 0; memset(edit_tags, 0, sizeof(edit_tags)); edit_color[0] = .79f; edit_color[1] = .64f; edit_color[2] = 1; igOpenPopup_Str("##claimable_clan", 0); }
  }
  const clan_board* b = clan_board_want(0, period, region, day);
  igSeparator();
  if (!b->answered || !b->count) {
    igDummy((ImVec2){0, 20});
    centered_heading(!b->answered ? b->status : LocalizeText("TEXT_TOP_CLANS_EMPTY"), muted);
  } else if (igBeginTable("##top_clans", 9, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp, (ImVec2){0, -igGetTextLineHeightWithSpacing() * 3}, 0)) {
    igTableSetupScrollFreeze(0, 1);
    igTableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, igGetFontSize() * 2.2f + 16, 0);
    igTableSetupColumn(LocalizeText("TEXT_TOP_CLANS_CLAN"), 0, 3, 0);
    igTableSetupColumn(LocalizeText("TEXT_TOP_CLANS_POINTS"), 0, 1, 0);
    igTableSetupColumn(LocalizeText("TEXT_TOP_CLANS_PLAYERS"), 0, 1, 0);
    igTableSetupColumn("50k+", 0, .8f, 0); igTableSetupColumn("100k+", 0, .8f, 0); igTableSetupColumn("300k+", 0, .8f, 0);
    igTableSetupColumn("MVP", 0, 1.8f, 0);
    igTableSetupColumn("##actions", 0, 2.2f, 0);
    // The headers of the 50k+, 100k+ and 300k+ columns in their tier's colour, the points' in theirs.
    {ImVec4 heads[9] = {muted, muted, muted, muted, muted, muted, muted, muted, muted};
     igTableNextRow(ImGuiTableRowFlags_Headers, 0);
     for (int c = 0; c < 9; c++) { if (!igTableSetColumnIndex(c)) continue; igPushStyleColor_Vec4(ImGuiCol_Text, heads[c]); igTableHeader(igTableGetColumnName_Int(c)); igPopStyleColor(1); }}
    float row_height = igGetTextLineHeight() * 2 + 4;
    for (int i = 0; i < b->count; i++) {
      const clan_board_entry* e = &b->entries[i];
      igPushID_Int(i); igTableNextRow(0, row_height);
      int medal_tier = place_tier(i);
      // The podium: a faint tint of the medal's colour fading across the row, and a thin bar of it at the left.
      if (i < 3) {
        ImU32 medal = igColorConvertFloat4ToU32(achievement_tier_color(medal_tier)) & 0x00ffffff;
        for (int c = 0; c < 9; c++) igTableSetBgColor(ImGuiTableBgTarget_CellBg, medal | ((ImU32)(0x24 * (9 - c) / 9) << 24), c);
        igTableSetColumnIndex(0);
        ImVec2 at; igGetCursorScreenPos(&at); ImGuiStyle* pad = igGetStyle();
        ImDrawList_AddRectFilled(igGetWindowDrawList(), (ImVec2){at.x - pad->CellPadding.x, at.y - pad->CellPadding.y}, (ImVec2){at.x - pad->CellPadding.x + 3, at.y + row_height + pad->CellPadding.y}, medal | 0xd0000000, 0, 0);
      } else igTableSetColumnIndex(0);
      place_mark(i, row_height, false);
      igTableSetColumnIndex(1);
      {char tag[24]; snprintf(tag, sizeof(tag), "[%s]", e->tag);
       const social_team* team = e->team && d->available ? social_get_team(d, e->team) : NULL;
       // A Vlither-Social clan: its tag in its own clan colour, and the verified check after its name.
       // Its name opens its dashboard too, as its tag does.
       if (team) {
         clan_tag_link(team); igSameLine(0, 6);
         char name[96]; snprintf(name, sizeof(name), "%s##clan_name", e->name); ImVec2 size; igCalcTextSize(&size, name, NULL, true, -1);
         if (igSelectable_Bool(name, false, 0, size)) { team_id = team->id; social_open = true; raise_window(&dashboard_open); }
         if (igIsItemHovered(0)) igSetMouseCursor(ImGuiMouseCursor_Hand);
         igSameLine(0, 4); draw_verified_check();
         if (e->level > 0) { igSameLine(0, 6); clan_level_pill(e->level); }
       }
       else {
         // A claimable clan opens its own page; its tag in the colour the admins chose.
         char label[96]; snprintf(label, sizeof(label), "%s %s##clan_info", tag, e->name); ImVec2 size; igCalcTextSize(&size, label, NULL, true, -1);
         igPushStyleColor_Vec4(ImGuiCol_Text, clan_entry_color(e));
         if (igSelectable_Bool(label, false, 0, size)) { clan_info_entry = *e; clan_info_requested = true; }
         igPopStyleColor(1); if (igIsItemHovered(0)) igSetMouseCursor(ImGuiMouseCursor_Hand);
       }
       // The kind of clan, quietly: a claimable one in a muted amber, a Vlither-Social one in grey.
       if (e->claimable) igTextColored((ImVec4){.74f, .64f, .5f, 1}, "%s", LocalizeText("TEXT_TOP_CLANS_CLAIMABLE"));
       else igTextDisabled("%s", LocalizeText("TEXT_TOP_CLANS_SOCIAL_CLAN"));
       // Its other tags, after the kind of clan.
       for (int k = 1; k < e->tag_count; k++) { igSameLine(0, 8); igTextColored((ImVec4){.72f, .64f, .86f, 1}, "[%s]", e->tags[k]); }}
      // Calm numbers: the points in white, the players in a lighter grey, the 50k+, 100k+ and 300k+ games in soft
      // bronze, silver and blue, and nothing (0) dimmed.
      int numbers[5] = {e->points, e->players, e->score_50k, e->score_100k, e->score_300k};
      ImVec4 shades[5] = {{.95f, .96f, .98f, 1}, {.78f, .82f, .86f, 1}, {.84f, .68f, .55f, 1}, {.8f, .83f, .87f, 1}, {.6f, .8f, .93f, 1}};
      ImVec4 zero = {.42f, .46f, .5f, 1};
      for (int k = 0; k < 5; k++) {
        igTableSetColumnIndex(2 + k); igSetCursorPosY(igGetCursorPosY() + (row_height - igGetTextLineHeight()) * .5f);
        igTextColored(numbers[k] ? shades[k] : zero, "%d", numbers[k]);
        if (!k) clan_points_hover(e);
      }
      igTableSetColumnIndex(7); igBeginGroup(); clan_mvp_link(d, e, false); igEndGroup();
      igTableSetColumnIndex(8); igSetCursorPosY(igGetCursorPosY() + (row_height - igGetFrameHeight()) * .5f);
      if (igButton(LocalizeLabel("TEXT_TOP_CLANS_PLAYERS"), (ImVec2){0, 0})) { snprintf(clan_list_key, sizeof(clan_list_key), "%s", e->key); snprintf(clan_list_title, sizeof(clan_list_title), "[%s] %s", e->tag, e->name); clan_list_requested = true; }
      if (e->claimable && admin) {
        igSameLine(0, -1); if (igButton(LocalizeLabel("TEXT_RESERVED_EDIT"), (ImVec2){0, 0})) { edit_id = e->claimable; edit_region = e->region; snprintf(edit_name, sizeof(edit_name), "%s", e->name); memset(edit_tags, 0, sizeof(edit_tags)); for (int k = 0; k < e->tag_count && k < 3; k++) snprintf(edit_tags[k], sizeof(edit_tags[k]), "%s", e->tags[k]); if (!e->tag_count) snprintf(edit_tags[0], sizeof(edit_tags[0]), "%s", e->tag);
          {ImVec4 c = clan_entry_color(e); edit_color[0] = c.x; edit_color[1] = c.y; edit_color[2] = c.z;} igOpenPopup_Str("##claimable_clan", 0); }
        if (me->community_role >= 3) { igSameLine(0, -1); if (igButton(LocalizeLabel("TEXT_TOP_CLANS_ASSIGN"), (ImVec2){0, 0})) { ui_settings_mark_seen("TEXT_TOP_CLANS_ASSIGN"); assign_open(b, e->claimable); }
          if (!ui_settings_seen("TEXT_TOP_CLANS_ASSIGN")) { ImVec2 lo, hi; igGetItemRectMin(&lo); igGetItemRectMax(&hi); ui_settings_new_bubble_for(hi.x - ui_settings_new_bubble_width() - 2, lo.y - igGetTextLineHeight() * .5f, igGetTextLineHeight(), "TEXT_TOP_CLANS_ASSIGN"); } }
      } else if (e->team && admin) {
        // The tags a Vlither-Social clan is tracked by besides its own.
        igSameLine(0, -1); if (igButton(LocalizeLabel("TEXT_TOP_CLANS_TAGS"), (ImVec2){0, 0})) { tags_team = e->team; snprintf(tags_title, sizeof(tags_title), "[%s] %s", e->tag, e->name); memset(edit_tags, 0, sizeof(edit_tags)); for (int k = 1; k < e->tag_count && k < 4; k++) snprintf(edit_tags[k - 1], sizeof(edit_tags[k - 1]), "%s", e->tags[k]); igOpenPopup_Str("##clan_tags", 0); }
      }
      igPopID();
    }
    igEndTable();
    clan_points_popup();
  }
  igPushTextWrapPos(0); igTextColored(muted, "%s", LocalizeText("TEXT_TOP_CLANS_HOW")); igPopTextWrapPos();
  clan_info_popup(d, period, region, day);
  // The players of the clan picked.
  static int list_period;
  if (clan_list_requested) { list_period=period;clan_list_requested = false; igOpenPopup_Str("##clan_players_popup", 0); }
  ImGuiViewport* view = igGetMainViewport();
  igSetNextWindowSize((ImVec2){fminf(640, view->Size.x - 40), 0}, ImGuiCond_Always);
  if (igBeginPopup("##clan_players_popup", 0)) { popup_keep_visible();
    centered_heading(clan_list_title, (ImVec4){.79f, .64f, 1, 1});
    clan_period_buttons(&list_period);
    const clan_players* list = clan_players_want(0, clan_list_key, list_period, region, day);
    char count[64]; snprintf(count, sizeof(count), LocalizeText("TEXT_TOP_CLANS_PLAYER_COUNT"), list->tracked ? list->tracked : list->total); centered_heading(count, muted);
    clan_players_table(d, list, fminf(440, view->Size.y - 220));
    if (igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"), (ImVec2){-1, 0})) igCloseCurrentPopup();
    igEndPopup();
  }
  // The developers' list of paused claimable clans, and the assigning of one to a Vlither-Social clan.
  igSetNextWindowSize((ImVec2){fminf(520, view->Size.x - 40), 0}, ImGuiCond_Always);
  if (igBeginPopup("##paused_claimables", 0)) { popup_keep_visible();
    centered_heading(LocalizeText("TEXT_TOP_CLANS_PAUSED_TITLE"), (ImVec4){.79f, .64f, 1, 1});
    igPushTextWrapPos(0); igTextDisabled("%s", LocalizeText("TEXT_TOP_CLANS_PAUSED_TIP")); igPopTextWrapPos(); igSeparator();
    int shown = 0;
    for (int k = 0; k < b->claimable_count; k++) { const clan_board_claimable* c = &b->claimable[k]; if (!c->paused) continue; shown++;
      igPushID_Int(k); igAlignTextToFramePadding(); igTextColored((ImVec4){.74f, .64f, .5f, 1}, "[%s] %s", c->tag, c->name);
      char twin[112]; snprintf(twin, sizeof(twin), LocalizeText("TEXT_CLAN_PAUSED_FOR"), c->paused_tag, c->paused_name); igSameLine(0, 8); igTextDisabled("%s", twin);
      const char* label = LocalizeLabel("TEXT_TOP_CLANS_ASSIGN"); igSameLine(0, -1); ImVec2 left; igGetContentRegionAvail(&left); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, left.x - action_width(label)));
      if (igButton(label, (ImVec2){0, 0})) { ui_settings_mark_seen("TEXT_TOP_CLANS_ASSIGN"); assign_open(b, c->id); }
      igPopID(); }
    if (!shown) centered_heading(LocalizeText("TEXT_TOP_CLANS_NONE_PAUSED"), muted);
    assign_popup(b);
    igSpacing(); if (igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"), (ImVec2){-1, 0})) igCloseCurrentPopup();
    igEndPopup();
  }
  assign_popup(b);
  // The admins' editor.
  igSetNextWindowSize((ImVec2){400, 0}, ImGuiCond_Always);
  if (igBeginPopup("##claimable_clan", 0)) {
    centered_heading(LocalizeText(edit_id ? "TEXT_TOP_CLANS_EDIT" : "TEXT_TOP_CLANS_ADD"), (ImVec4){.79f, .64f, 1, 1});
    igSetNextItemWidth(-1); igInputTextWithHint("##claimable_name", LocalizeText("TEXT_TOP_CLANS_NAME_HINT"), edit_name, sizeof(edit_name), 0, NULL, NULL);
    clan_tag_inputs(edit_tags, 3, true);
    igColorEdit3(LocalizeLabel("TEXT_CLAN_COLOR"), edit_color, ImGuiColorEditFlags_NoInputs);
    // Its region: two claimable clans may have a tag in common only when their regions differ, and none may have
    // a tag of a Vlither-Social clan of its region.
    {const char* names[SOCIAL_REGIONS]; for (int r = 0; r < SOCIAL_REGIONS; r++) names[r] = LocalizeText(r ? region_names[r] : "TEXT_CLAN_REGION_NOT_SET");
     if (edit_region < 0 || edit_region >= SOCIAL_REGIONS) edit_region = 0;
     igSetNextItemWidth(-1); igCombo_Str_arr("##claimable_region", &edit_region, names, SOCIAL_REGIONS, -1);
     if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_CLAN_REGION_CLAIMABLE_HINT"));}
    igPushTextWrapPos(0); igTextDisabled("%s", LocalizeText("TEXT_TOP_CLANS_CLAIMABLE_ABOUT")); igPopTextWrapPos();
    bool fits = edit_name[0] && strlen(edit_tags[0]) >= 2;
    char joined[48]; snprintf(joined, sizeof(joined), "%s\n%s\n%s", edit_tags[0], edit_tags[1], edit_tags[2]);
    igBeginDisabled(!fits);
    if (colored_action(LocalizeLabel("TEXT_SAVE_1509F561"), true) && run((social_command){.action = SOCIAL_SAVE_CLAIMABLE_CLAN, .item_id = edit_id, .text = edit_name, .code = joined, .duration_seconds = edit_region + 1,
        .value = (int)((((unsigned)(edit_color[0] * 255 + .5f)) << 16 | ((unsigned)(edit_color[1] * 255 + .5f)) << 8 | (unsigned)(edit_color[2] * 255 + .5f)) + 1)})) { clan_board_invalidate(); igCloseCurrentPopup(); }
    igEndDisabled();
    if (edit_id) { igSameLine(0, -1); if (colored_action(LocalizeLabel("TEXT_TOP_CLANS_REMOVE"), false) && run((social_command){.action = SOCIAL_DELETE_CLAIMABLE_CLAN, .item_id = edit_id})) { clan_board_invalidate(); igCloseCurrentPopup(); } }
    igSameLine(0, -1); if (igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"), (ImVec2){0, 0})) igCloseCurrentPopup();
    igEndPopup();
  }
  // The admins' editor of a Vlither-Social clan's other tags.
  igSetNextWindowSize((ImVec2){400, 0}, ImGuiCond_Always);
  if (igBeginPopup("##clan_tags", 0)) {
    centered_heading(tags_title, (ImVec4){.79f, .64f, 1, 1});
    clan_tag_inputs(edit_tags, 3, false);
    igPushTextWrapPos(0); igTextDisabled("%s", LocalizeText("TEXT_TOP_CLANS_TAGS_ABOUT")); igPopTextWrapPos();
    char joined[48]; snprintf(joined, sizeof(joined), "%s\n%s\n%s", edit_tags[0], edit_tags[1], edit_tags[2]);
    if (colored_action(LocalizeLabel("TEXT_SAVE_1509F561"), true) && run((social_command){.action = SOCIAL_SET_CLAN_TAGS, .team_id = tags_team, .code = joined})) { clan_board_invalidate(); igCloseCurrentPopup(); }
    igSameLine(0, -1); if (igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"), (ImVec2){0, 0})) igCloseCurrentPopup();
    igEndPopup();
  }
  unclaimed_popup(d);
}
// Clan Manage (owners and admins): claim a claimable clan of Top Clans, for its games and tags to become this clan's.
// The claimable clans as cards: a badge with its tag in its colour, its name, its place on this month's Top Clans
// and how many players it has tracked. True when clicked.
static bool claimable_card(const clan_board* b, const clan_board_claimable* c, bool chosen, float width) {
  char key[16]; snprintf(key, sizeof(key), "c%u", c->id); int rank = 0, players = 0;
  for (int i = 0; i < b->count; i++) if (!strcmp(b->entries[i].key, key)) { rank = i + 1; players = b->entries[i].players; }
  float height = igGetFontSize() * 2 + 14; ImVec2 at; igGetCursorScreenPos(&at);
  bool clicked = igSelectable_Bool("##claimable_card", chosen, 0, (ImVec2){width, height});
  ImDrawList* draw = igGetWindowDrawList(); ImVec4 color = c->has_color ? (ImVec4){((c->color >> 16) & 255) / 255.f, ((c->color >> 8) & 255) / 255.f, (c->color & 255) / 255.f, 1} : (ImVec4){.79f, .64f, 1, 1};
  float r = height * .5f - 4; ImVec2 centre = {at.x + 6 + r, at.y + height * .5f};
  ImDrawList_AddCircleFilled(draw, centre, r, igColorConvertFloat4ToU32((ImVec4){color.x * .3f, color.y * .3f, color.z * .3f, 1}), 32);
  ImDrawList_AddCircle(draw, centre, r, igColorConvertFloat4ToU32(color), 32, 1.5f);
  {char badge[8]; snprintf(badge, sizeof(badge), "%.3s", c->tag); ImVec2 size; igCalcTextSize(&size, badge, NULL, false, -1); ImDrawList_AddText_Vec2(draw, (ImVec2){centre.x - size.x * .5f, centre.y - size.y * .5f}, igColorConvertFloat4ToU32(color), badge, NULL);}
  float x = centre.x + r + 12, line = igGetTextLineHeight();
  char title[128]; snprintf(title, sizeof(title), "[%s] %s", c->tag, c->name);
  ImDrawList_AddText_Vec2(draw, (ImVec2){x, at.y + height * .5f - line - 1}, 0xffffffff, title, NULL);
  char under[96]; if (rank) snprintf(under, sizeof(under), LocalizeText("TEXT_TOP_CLANS_CLAIM_CARD"), rank, players); else snprintf(under, sizeof(under), "%s", LocalizeText("TEXT_TOP_CLANS_CLAIM_CARD_UNRANKED"));
  ImDrawList_AddText_Vec2(draw, (ImVec2){x, at.y + height * .5f + 1}, 0xffa0a8b0, under, NULL);
  return clicked;
}
static void clan_claim_settings(const social_snapshot* d, const social_team* team) {
  igSeparatorText(LocalizeText("TEXT_TOP_CLANS_CLAIM_SECTION"));
  // Claimed: a clan claims one, and that is shown instead.
  if (team->claimed_tag[0]) {
    char line[128]; snprintf(line, sizeof(line), LocalizeText("TEXT_TOP_CLANS_CLAIMED"), team->claimed_tag, team->claimed_name); centered_heading(line, (ImVec4){.4f, .9f, .5f, 1});
    return;
  }
  igPushTextWrapPos(0); igTextDisabled("%s", LocalizeText("TEXT_TOP_CLANS_CLAIM_INTRO")); igPopTextWrapPos();
  const clan_board* b = clan_board_want(1, 2, 0, 0);
  for (size_t i = 0; i < d->request_count; i++) if (d->requests[i].type == SOCIAL_CLAN_CLAIM_REQUEST && d->requests[i].team_id == team->id) {
    const char* tag = "?"; for (int k = 0; k < b->claimable_count; k++) if (b->claimable[k].id == d->requests[i].clan) tag = b->claimable[k].tag;
    char line[96]; snprintf(line, sizeof(line), LocalizeText("TEXT_TOP_CLANS_CLAIM_WAITING"), tag); centered_heading(line, (ImVec4){1, .72f, .3f, 1});
    return;
  }
  // A clan with a region claims one of that region (or one whose region is not set yet): only those are listed.
  // A clan from before regions sees them all, grouped by continent.
  int region = team->region > 0 && team->region < SOCIAL_REGIONS ? team->region : 0, listed = 0;
  #define CLAIMABLE_SHOWN(c) ((!region || !(c)->region || (c)->region == region) && (!(c)->paused || (c)->paused == team->id))
  for (int k = 0; k < b->claimable_count; k++) if (CLAIMABLE_SHOWN(&b->claimable[k])) listed++;
  if (!listed) { centered_heading(LocalizeText(b->answered ? "TEXT_TOP_CLANS_NONE_CLAIMABLE" : "TEXT_UPDATING_0A4E0B71"), (ImVec4){.65f, .7f, .75f, 1}); return; }
  static int chosen; if (chosen >= b->claimable_count || !CLAIMABLE_SHOWN(&b->claimable[chosen])) { chosen = 0; while (chosen < b->claimable_count - 1 && !CLAIMABLE_SHOWN(&b->claimable[chosen])) chosen++; }
  const clan_board_claimable* picked = &b->claimable[chosen];
  char preview[128]; snprintf(preview, sizeof(preview), "[%s] %s", picked->tag, picked->name);
  static unsigned artwork_clan;static bool transfer_art;
 if(artwork_clan!=picked->id){artwork_clan=picked->id;transfer_art=false;}
 if(igCheckbox(LocalizeLabel("TEXT_CLAIM_CLAN_ART"),&transfer_art))ui_settings_mark_seen("TEXT_CLAIM_CLAN_ART");
 if(!ui_settings_seen("TEXT_CLAIM_CLAN_ART")){ImVec2 end;igGetItemRectMax(&end);ui_settings_new_bubble_for(end.x+6,end.y-igGetTextLineHeight(),igGetTextLineHeight(),"TEXT_CLAIM_CLAN_ART");}
 const char* send = LocalizeText("TEXT_TOP_CLANS_CLAIM_SEND"); ImVec2 room; igGetContentRegionAvail(&room);
  float width = fmaxf(120, room.x - action_width(send) - igGetStyle()->ItemSpacing.x);
  igSetNextItemWidth(width);
  if (igBeginCombo("##claimable_pick", preview, ImGuiComboFlags_HeightLarge)) {
    if (region) { for (int k = 0; k < b->claimable_count; k++) if (CLAIMABLE_SHOWN(&b->claimable[k])) { igPushID_Int(k); if (claimable_card(b, &b->claimable[k], k == chosen, width - 16)) chosen = k; igPopID(); } }
    else for (int r = 0; r < SOCIAL_REGIONS; r++) {
      // Each continent a branch of its own (how many it has after its name), the picked one's open.
      int count = 0; for (int k = 0; k < b->claimable_count; k++) if (b->claimable[k].region == r && CLAIMABLE_SHOWN(&b->claimable[k])) count++;
      if (!count) continue;
      char branch[128]; snprintf(branch, sizeof(branch), "%s %s (%d)###claimable_region_%d", r ? region_globes[r] : "", LocalizeText(r ? region_names[r] : "TEXT_CLAN_REGION_NOT_SET"), count, r);
      if (picked->region == r) igSetNextItemOpen(true, ImGuiCond_Appearing);
      if (igTreeNodeEx_Str(branch, ImGuiTreeNodeFlags_SpanAvailWidth)) {
        for (int k = 0; k < b->claimable_count; k++) if (b->claimable[k].region == r && CLAIMABLE_SHOWN(&b->claimable[k])) { igPushID_Int(k); if (claimable_card(b, &b->claimable[k], k == chosen, width - 32)) chosen = k; igPopID(); }
        igTreePop();
      }
    }
    igEndCombo();
  }
  igSameLine(0, -1);
  static unsigned confirm_clan,confirm_team;static bool confirm_art;static char confirm_tags[48],confirm_name[80];
  if(colored_action(LocalizeLabel("TEXT_TOP_CLANS_CLAIM_SEND"),true)){
   confirm_clan=picked->id;confirm_team=team->id;confirm_art=transfer_art;snprintf(confirm_name,sizeof(confirm_name),"[%s] %s",picked->tag,picked->name);snprintf(confirm_tags,sizeof(confirm_tags),"%s",picked->tag);
   for(int k=0;k<picked->tag_count;k++){size_t used=strlen(confirm_tags);snprintf(confirm_tags+used,sizeof(confirm_tags)-used,"\n%s",picked->tags[k]);}
   igOpenPopup_Str("##confirm_clan_detection_tags",0);
  }
  if(igIsPopupOpen_Str("##confirm_clan_detection_tags",0))igSetNextWindowSize((ImVec2){fminf(560,igGetMainViewport()->WorkSize.x-24),0},ImGuiCond_Always);
  if(igBeginPopup("##confirm_clan_detection_tags",0)){
   igTextUnformatted(confirm_name,NULL);igSeparator();igTextWrapped("%s",LocalizeText("TEXT_CLAIM_DETECTION_CONFIRM"));igTextUnformatted(confirm_tags,NULL);igTextWrapped("%s",LocalizeText("TEXT_CLAIM_DETECTION_APPLY"));
   if(colored_action(LocalizeLabel("TEXT_TOP_CLANS_CLAIM_SEND"),true)){if(run((social_command){.action=SOCIAL_CLAIM_CLAN,.team_id=confirm_team,.item_id=confirm_clan,.value=confirm_art?1:0,.code=confirm_tags}))igCloseCurrentPopup();}
   igSameLine(0,8);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))igCloseCurrentPopup();igEndPopup();
  }
  #undef CLAIMABLE_SHOWN
}

