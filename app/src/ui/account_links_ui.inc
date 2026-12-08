/*
 * File:   app/src/ui/account_links_ui.inc
 * Author: Vinc1047
 * Added:  2026-12-06
 * Last Edited by: Vinc1047 [2026-12-06]
 *
 * Notes:
 *  - included by social_ui.c after sync_config_ui.inc
 *  - Discord link popup (NEXT_FEATURE_SET_4.md A11): My Settings -> Account & Security, backend /v1/discord/account.
 *    The code is the only secret: the popup says so, and the Discord account that redeemed it has to be confirmed.
 *  - Staff Inspection (A1): a read-only window about a player for admins (backend staff_inspect.go). Opening it is
 *    logged with action 265; extra names can be switched exact/partial (action 264).
 *  - both poll only while their window is open
 */
#define DISCORD_LINK_KEY "ACCOUNT_DISCORD_LINK"
#define STAFF_INSPECT_KEY "STAFF_INSPECTION"

// ---- Discord link
static struct {
  bool open, show, loaded; char code[40], linked[24], linked_name[64], pending[24], pending_name[64], error[160]; long long expires; double asked;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  social_https_job* job; bool posting;
#endif
} dlink;

static void dlink_request(const char* action) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  char url[512], body[64];
  if (!social_remote_address(&service, "/v1/discord/account", url, sizeof(url))) return;
  if (dlink.job) social_https_release(dlink.job);
  if (action) snprintf(body, sizeof(body), "{\"action\":\"%s\"}", action);
  dlink.job = social_https_begin(url, service.session.token, action ? body : NULL);
  dlink.posting = action != NULL;
  if (action && !strcmp(action, "cancel")) dlink.code[0] = 0;
  dlink.asked = igGetTime();
#else
  (void)action;
#endif
}
static void dlink_confirm(void) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  char url[512]; char* body = mg_mprintf("{\"action\":\"confirm\",\"user\":%m}", MG_ESC(dlink.pending));
  if (body && social_remote_address(&service, "/v1/discord/account", url, sizeof(url))) {
    if (dlink.job) social_https_release(dlink.job);
    dlink.job = social_https_begin(url, service.session.token, body); dlink.posting = true; dlink.asked = igGetTime();
  }
  mg_free(body);
#endif
}
static void dlink_poll(void) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (dlink.job) {
    if (!InterlockedCompareExchange(&dlink.job->done, 0, 0)) return;
    social_https_job* j = dlink.job; dlink.job = NULL;
    struct mg_str json = mg_str_n(j->response ? j->response : "", j->length);
    if (j->status == 200) {
      char* v;
      if ((v = mg_json_get_str(json, "$.code"))) { snprintf(dlink.code, sizeof(dlink.code), "%s", v); mg_free(v); dlink.expires = mg_json_get_long(json, "$.expires", 0); }
      if (!dlink.posting) {
        dlink.loaded = true; dlink.linked[0] = dlink.linked_name[0] = dlink.pending[0] = dlink.pending_name[0] = 0;
        if ((v = mg_json_get_str(json, "$.linked.user"))) { snprintf(dlink.linked, sizeof(dlink.linked), "%s", v); mg_free(v); }
        if ((v = mg_json_get_str(json, "$.linked.name"))) { snprintf(dlink.linked_name, sizeof(dlink.linked_name), "%s", v); mg_free(v); }
        if ((v = mg_json_get_str(json, "$.pendingUser"))) { snprintf(dlink.pending, sizeof(dlink.pending), "%s", v); mg_free(v); }
        if ((v = mg_json_get_str(json, "$.pendingName"))) { snprintf(dlink.pending_name, sizeof(dlink.pending_name), "%s", v); mg_free(v); }
        if (dlink.linked[0]) dlink.code[0] = 0;
      }
      dlink.error[0] = 0;
    } else social_json_localized(json, "error", dlink.error, sizeof(dlink.error));
    bool posted = dlink.posting; dlink.posting = false; social_https_release(j);
    // After a change the state is read again at once.
    if (posted) dlink_request(NULL);
    return;
  }
  if (dlink.show && igGetTime() - dlink.asked >= 3) dlink_request(NULL);
#endif
}
static int dlink_discovery(void) { return !ui_settings_seen(DISCORD_LINK_KEY); }
static void discord_link_button(void) {
  const char* label = LocalizeText("TEXT_DISCORD_ACCOUNT");
  ImVec2 room; igGetContentRegionAvail(&room);
  float width = action_width(label) + 24;
  igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - width) * .5f));
  igBeginDisabled(!service.session.user_id);
  if (igButton(LocalizeLabel("TEXT_DISCORD_ACCOUNT"), (ImVec2){width, 0})) { dlink.open = true; ui_settings_mark_seen(DISCORD_LINK_KEY); }
  igEndDisabled();
  ImVec2 lo, hi; igGetItemRectMin(&lo); igGetItemRectMax(&hi);
  if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", LocalizeText("TEXT_DISCORD_LINK_TIP"));
  if (dlink_discovery()) ui_settings_new_bubble_for(hi.x + 6, lo.y, hi.y - lo.y, DISCORD_LINK_KEY);
}
static void centered_wrapped(const char* text, ImVec4 color) {
  igPushTextWrapPos(0); igPushStyleColor_Vec4(ImGuiCol_Text, color); igTextWrapped("%s", text); igPopStyleColor(1); igPopTextWrapPos();
}
static bool centered_buttons_begin(float width) {
  ImVec2 room; igGetContentRegionAvail(&room); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - width) * .5f)); return true;
}
// The Discord account that redeemed the code: its dummy profile when the bridge knows it, else its Discord page.
static void dlink_requester(const social_snapshot* d) {
  char label[120]; snprintf(label, sizeof(label), "%s (%s)", dlink.pending_name[0] ? dlink.pending_name : dlink.pending, dlink.pending);
  ImVec2 size; igCalcTextSize(&size, label, NULL, false, -1); ImVec2 room; igGetContentRegionAvail(&room);
  igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - size.x) * .5f));
  igPushStyleColor_Vec4(ImGuiCol_Text, (ImVec4){.55f, .62f, 1, 1});
  bool clicked = igSelectable_Bool(label, false, 0, size); igPopStyleColor(1);
  if (igIsItemHovered(0)) { igSetMouseCursor(ImGuiMouseCursor_Hand); igSetTooltip("%s", LocalizeText("TEXT_DISCORD_LINK_REQUESTER_TIP")); }
  if (!clicked) return;
  for (size_t i = 0; d && i < d->user_count; i++)
    if (d->users[i].discord && !strcmp(d->users[i].discord_user, dlink.pending)) { open_profile(d->users[i].id); return; }
  char url[96]; snprintf(url, sizeof(url), "https://discord.com/users/%s", dlink.pending);
  ImGuiPlatformIO* platform = igGetPlatformIO_Nil(); if (platform->Platform_OpenInShellFn) platform->Platform_OpenInShellFn(igGetCurrentContext(), url);
}
static void draw_discord_link(const social_snapshot* d) {
  dlink_poll();
  if (dlink.open) { igOpenPopup_Str("##discord_link", 0); dlink.open = false; dlink.show = true; dlink.loaded = false; dlink.error[0] = 0; dlink_request(NULL); }
  ImGuiViewport* view = igGetMainViewport();
  igSetNextWindowPos((ImVec2){view->WorkPos.x + view->WorkSize.x * .5f, view->WorkPos.y + view->WorkSize.y * .5f}, ImGuiCond_Appearing, (ImVec2){.5f, .5f});
  igSetNextWindowSize((ImVec2){fminf(500, view->WorkSize.x - 24), 0}, ImGuiCond_Always);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding, ui_social_window_padding((ImVec2){14, 12}));
  if (igBeginPopupModal("##discord_link", NULL, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize)) {
    centered_heading(LocalizeText("TEXT_DISCORD_ACCOUNT"), (ImVec4){.55f, .62f, 1, 1});
    igSeparator();
    bool close = false;
    if (!dlink.loaded) centered_heading(LocalizeText("TEXT_LOADING"), (ImVec4){.65f, .7f, .75f, 1});
    else if (dlink.linked[0]) {
      char line[160]; snprintf(line, sizeof(line), LocalizeText("TEXT_DISCORD_LINKED"), dlink.linked_name[0] ? dlink.linked_name : dlink.linked);
      centered_heading(line, (ImVec4){.4f, 1, .5f, 1});
      centered_wrapped(LocalizeText("TEXT_DISCORD_LINK_SAFE"), (ImVec4){.65f, .7f, .75f, 1});
      igSpacing(); centered_buttons_begin(action_width(LocalizeText("TEXT_DISCORD_UNLINK")));
      if (colored_action(LocalizeLabel("TEXT_DISCORD_UNLINK"), false)) dlink_request("unlink");
    } else if (dlink.pending[0]) {
      char line[200]; snprintf(line, sizeof(line), LocalizeText("TEXT_DISCORD_CONFIRM_IDENTITY"), dlink.pending_name[0] ? dlink.pending_name : dlink.pending);
      centered_wrapped(line, (ImVec4){1, .72f, .3f, 1});
      dlink_requester(d);
      igSpacing(); centered_wrapped(LocalizeText("TEXT_DISCORD_LINK_WARNING"), (ImVec4){1, .45f, .4f, 1});
      centered_wrapped(LocalizeText("TEXT_DISCORD_LINK_SAFE"), (ImVec4){.65f, .7f, .75f, 1});
      igSpacing(); centered_buttons_begin(action_width(LocalizeText("TEXT_DISCORD_CONFIRM")) + action_width(LocalizeText("TEXT_CANCEL_19766ED6")) + igGetStyle()->ItemSpacing.x);
      if (colored_action(LocalizeLabel("TEXT_DISCORD_CONFIRM"), true)) dlink_confirm();
      igSameLine(0, -1); if (colored_action(LocalizeLabel("TEXT_CANCEL_19766ED6"), false)) dlink_request("cancel");
    } else if (dlink.code[0]) {
      centered_wrapped(LocalizeText("TEXT_DISCORD_INSTRUCTIONS"), (ImVec4){.85f, .88f, .9f, 1});
      igSpacing();
      ImFont* big = social_env ? social_env->usr->imgui_data.regular_font_bold[0] : NULL;
      if (big) igPushFont(big, big->LegacySize * 1.3f);
      centered_heading(dlink.code, (ImVec4){1, 1, 1, 1});
      if (big) igPopFont();
      long long left = dlink.expires - (long long)time(NULL);
      if (left > 0) { char line[96]; snprintf(line, sizeof(line), LocalizeText("TEXT_DISCORD_CODE_LEFT"), (int)(left / 60), (int)(left % 60)); centered_heading(line, (ImVec4){.65f, .7f, .75f, 1}); }
      else centered_heading(LocalizeText("TEXT_DISCORD_CODE_EXPIRED"), (ImVec4){1, .45f, .4f, 1});
      centered_wrapped(LocalizeText("TEXT_DISCORD_LINK_WARNING"), (ImVec4){1, .45f, .4f, 1});
      igSpacing(); centered_buttons_begin(action_width(LocalizeText("TEXT_DISCORD_COPY_CODE")) + action_width(LocalizeText("TEXT_CANCEL_19766ED6")) + igGetStyle()->ItemSpacing.x);
      igBeginDisabled(left <= 0);
      if (colored_action(LocalizeLabel("TEXT_DISCORD_COPY_CODE"), true)) { igSetClipboardText(dlink.code); show_toast(LocalizeText("WEB_222"), false); }
      igEndDisabled();
      igSameLine(0, -1); if (colored_action(LocalizeLabel("TEXT_CANCEL_19766ED6"), false)) dlink_request("cancel");
    } else {
      centered_wrapped(LocalizeText("TEXT_DISCORD_INSTRUCTIONS"), (ImVec4){.85f, .88f, .9f, 1});
      igSpacing(); centered_buttons_begin(action_width(LocalizeText("TEXT_DISCORD_GENERATE")));
      if (colored_action(LocalizeLabel("TEXT_DISCORD_GENERATE"), true)) dlink_request("generate");
    }
    if (dlink.error[0]) centered_wrapped(dlink.error, (ImVec4){1, .45f, .4f, 1});
    igSeparator(); centered_buttons_begin(action_width(LocalizeText("TEXT_CLOSE_7D9EB7AC")));
    if (igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"), (ImVec2){0, 0}) || igIsKeyPressed_Bool(ImGuiKey_Escape, false)) close = true;
    if (close) { dlink.show = false; igCloseCurrentPopup(); }
    igEndPopup();
  }
  igPopStyleVar(1);
}

// ---- Staff Inspection
static struct {
  bool open; social_id user; char* json; size_t length; bool failed; double refetch;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  social_https_job* job;
#endif
} inspect;

static void staff_inspect_fetch(void) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  char path[64], url[512]; snprintf(path, sizeof(path), "/v1/staff-inspect?user=%llu", (unsigned long long)inspect.user);
  if (!social_remote_address(&service, path, url, sizeof(url))) { inspect.failed = true; return; }
  if (inspect.job) social_https_release(inspect.job);
  inspect.job = social_https_begin(url, service.session.token, NULL);
#endif
}
static void staff_inspect_open(social_id user) {
  free(inspect.json); memset(&inspect, 0, sizeof(inspect)); inspect.open = true; inspect.user = user;
  ui_settings_mark_seen(STAFF_INSPECT_KEY);
  run((social_command){.action = (social_action)265, .user_id = user});
  staff_inspect_fetch();
}
// The button on someone's profile, admins and up only.
static void staff_inspect_button(const social_snapshot* d, const social_profile* p) {
  const social_profile* viewer = social_get_profile(d, d->self_id);
  if (!viewer || viewer->community_role < 2 || !p || p->id == 99999 || p->discord) return;
  const char* label = LocalizeText("TEXT_STAFF_INSPECTION");
  ImVec2 room; igGetContentRegionAvail(&room); float width = action_width(label);
  igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - width) * .5f));
  if (orange_action(LocalizeLabel("TEXT_STAFF_INSPECTION"))) staff_inspect_open(p->id);
  ImVec2 lo, hi; igGetItemRectMin(&lo); igGetItemRectMax(&hi);
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_STAFF_INSPECTION_TIP"));
  if (!ui_settings_seen(STAFF_INSPECT_KEY)) ui_settings_new_bubble_for(hi.x + 6, lo.y, hi.y - lo.y, STAFF_INSPECT_KEY);
}

static const char* inspect_text(struct mg_str x, const char* path, char* out, size_t size) {
  char* v = mg_json_get_str(x, path); snprintf(out, size, "%s", v ? v : ""); mg_free(v); return out;
}
static void inspect_tile(const char* label, const char* value, ImVec4 color) {
  igTableNextColumn(); igTextDisabled("%s", LocalizeText(label)); igTextColored(color, "%s", value);
}
static void inspect_tiles_begin(const char* id) { igBeginTable(id, 4, ImGuiTableFlags_SizingStretchSame, (ImVec2){0, 0}, 0); }
static void inspect_number(const char* label, long long value) { char text[32]; snprintf(text, sizeof(text), "%lld", value); inspect_tile(label, text, (ImVec4){1, 1, 1, 1}); }
static void inspect_games(struct mg_str x, const char* path, bool misses) {
  struct mg_str list = mg_json_get_tok(x, path), g;
  if (!list.len || list.len <= 2) { centered_heading(LocalizeText(misses ? "TEXT_INSPECT_NO_MISSES" : "TEXT_INSPECT_NO_GAMES"), (ImVec4){.65f, .7f, .75f, 1}); return; }
  if (!igBeginTable(misses ? "##inspect_misses" : "##inspect_recent", misses ? 6 : 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp, (ImVec2){0, 0}, 0)) return;
  igTableSetupColumn(LocalizeText("TEXT_INSPECT_WHEN"), 0, 0, 0); igTableSetupColumn(LocalizeText("TEXT_INSPECT_SNAKE_NAME"), 0, 0, 0);
  igTableSetupColumn(LocalizeText("TEXT_INSPECT_SCORE"), 0, 0, 0); igTableSetupColumn(LocalizeText("TEXT_INSPECT_SERVER"), 0, 0, 0);
  if (misses) { igTableSetupColumn(LocalizeText("TEXT_INSPECT_WENT_TO"), 0, 0, 0); igTableSetupColumn(LocalizeText("TEXT_INSPECT_WHY"), 0, 0, 0); }
  igTableHeadersRow();
  for (size_t next = 0; (next = mg_json_next(list, next, NULL, &g)) > 0;) {
    char text[128]; igTableNextRow(0, 0);
    igTableNextColumn(); date_text((time_t)mg_json_get_long(g, "$.at", 0), text, sizeof(text)); igTextUnformatted(text, NULL);
    igTableNextColumn(); igTextUnformatted(inspect_text(g, "$.name", text, sizeof(text)), NULL);
    igTableNextColumn(); igText("%ld", mg_json_get_long(g, "$.score", 0));
    igTableNextColumn(); igTextDisabled("%s", inspect_text(g, "$.server", text, sizeof(text)));
    if (misses) {
      igTableNextColumn(); inspect_text(g, "$.owner", text, sizeof(text)); igTextUnformatted(text[0] ? text : LocalizeText("TEXT_INSPECT_NOBODY"), NULL);
      // The backend's reason in English; the lang file has the same text, so it shows translated.
      igTableNextColumn(); inspect_text(g, "$.reason", text, sizeof(text));
      const char* key = !strcmp(text, "another account's name") ? "TEXT_INSPECT_WHY_ACCOUNT" : !strcmp(text, "an unclaimed account's name") ? "TEXT_INSPECT_WHY_UNCLAIMED" : !strcmp(text, "played in another region") ? "TEXT_INSPECT_WHY_REGION" : "TEXT_INSPECT_WHY_OTHER";
      igPushTextWrapPos(0); igTextDisabled("%s", LocalizeText(key)); igPopTextWrapPos();
    }
  }
  igEndTable();
}
static void draw_staff_inspect(const social_snapshot* d) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (inspect.job && InterlockedCompareExchange(&inspect.job->done, 0, 0)) {
    social_https_job* j = inspect.job; inspect.job = NULL;
    if (j->status == 200 && j->response) { free(inspect.json); inspect.json = malloc(j->length + 1); if (inspect.json) { memcpy(inspect.json, j->response, j->length); inspect.json[j->length] = 0; inspect.length = j->length; } }
    else inspect.failed = true;
    social_https_release(j);
  }
  if (inspect.refetch > 0 && igGetTime() >= inspect.refetch) { inspect.refetch = 0; staff_inspect_fetch(); }
#endif
  if (!inspect.open) return;
  ImGuiViewport* v = igGetMainViewport();
  igSetNextWindowPos((ImVec2){v->WorkPos.x + v->WorkSize.x * .5f, v->WorkPos.y + v->WorkSize.y * .5f}, ImGuiCond_Appearing, (ImVec2){.5f, .5f});
  igSetNextWindowSize((ImVec2){fminf(860, v->WorkSize.x - 40), fminf(720, v->WorkSize.y - 40)}, ImGuiCond_Appearing);
  ImGuiStyle saved = ui_social_theme_begin(); igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding, ui_social_window_padding((ImVec2){14, 12}));
  const social_profile* p = social_get_profile(d, inspect.user);
  char title[160]; snprintf(title, sizeof(title), "%s · %s###staff_inspect", LocalizeText("TEXT_STAFF_INSPECTION"), p ? p->name : "");
  if (igBegin(title, &inspect.open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
    ui_social_theme_background();
    if (!inspect.json) centered_heading(LocalizeText(inspect.failed ? "TEXT_INSPECT_FAILED" : "TEXT_LOADING"), (ImVec4){.65f, .7f, .75f, 1});
    else {
      struct mg_str x = mg_str_n(inspect.json, inspect.length); char text[160], value[96]; const ImVec4 white = {1, 1, 1, 1};
      const char* const* regions = region_names;
      static const char* roles[] = {"TEXT_INSPECT_ROLE_PLAYER", "TEXT_INSPECT_ROLE_MODERATOR", "TEXT_INSPECT_ROLE_ADMIN", "TEXT_INSPECT_ROLE_DEVELOPER"};
      long region = mg_json_get_long(x, "$.region", 0), rank = mg_json_get_long(x, "$.rankRegion", 0), role = mg_json_get_long(x, "$.role", 0);
      if (region < 0 || region > 6) region = 0;
      if (rank < 0 || rank > 6) rank = 0;
      if (role < 0 || role > 3) role = 0;
      igSeparatorText(LocalizeText("TEXT_INSPECT_ACCOUNT"));
      inspect_tiles_begin("##inspect_account");
      snprintf(value, sizeof(value), "@%s", inspect_text(x, "$.handle", text, sizeof(text))); inspect_tile("TEXT_INSPECT_HANDLE", value, white);
      inspect_number("TEXT_INSPECT_ID", mg_json_get_long(x, "$.id", 0));
      inspect_tile("TEXT_INSPECT_REGION", LocalizeText(regions[region]), white);
      inspect_tile("TEXT_INSPECT_RANK_REGION", LocalizeText(regions[rank]), white);
      inspect_tile("TEXT_INSPECT_ROLE", LocalizeText(roles[role]), white);
      date_text((time_t)mg_json_get_long(x, "$.created", 0), value, sizeof(value)); inspect_tile("TEXT_INSPECT_JOINED", value, white);
      bool online = false; mg_json_get_bool(x, "$.online", &online);
      if (online) inspect_tile("TEXT_INSPECT_LAST_ONLINE", LocalizeText("TEXT_INSPECT_ONLINE_NOW"), (ImVec4){.4f, 1, .5f, 1});
      else { date_text((time_t)mg_json_get_long(x, "$.lastOnline", 0), value, sizeof(value)); inspect_tile("TEXT_INSPECT_LAST_ONLINE", value, white); }
      bool verified = false; mg_json_get_bool(x, "$.verified", &verified);
      inspect_tile("TEXT_INSPECT_VERIFIED", LocalizeText(verified ? "TEXT_YES" : "TEXT_NO"), verified ? (ImVec4){.4f, 1, .5f, 1} : (ImVec4){1, .72f, .3f, 1});
      igEndTable();
      long warnings = mg_json_get_long(x, "$.warnings", 0); bool suspended = false; mg_json_get_bool(x, "$.suspended", &suspended);
      if (suspended) centered_heading(LocalizeText("TEXT_INSPECT_SUSPENDED"), (ImVec4){1, .4f, .4f, 1});
      if (warnings) { snprintf(text, sizeof(text), LocalizeText("TEXT_INSPECT_WARNINGS"), (int)warnings); centered_heading(text, (ImVec4){1, .72f, .3f, 1}); }

      igSeparatorText(LocalizeText("TEXT_INSPECT_PRIVACY"));
      { static const struct { unsigned bit; const char* key; } bits[] = {{1, "TEXT_INSPECT_HIDE_ONLINE"}, {2, "TEXT_INSPECT_HIDE_SERVER"}, {4, "TEXT_INSPECT_HIDE_SCORE"}, {8, "TEXT_INSPECT_HIDE_KILLS"}, {16, "TEXT_INSPECT_HIDE_STATS"}, {32, "TEXT_INSPECT_HIDE_CLAN"}, {64, "TEXT_INSPECT_HIDE_SESSION"}};
        unsigned hidden = (unsigned)mg_json_get_long(x, "$.hidden", 0); bool any = false;
        for (size_t k = 0; k < sizeof(bits) / sizeof(bits[0]); k++) if (hidden & bits[k].bit) { igBulletText("%s", LocalizeText(bits[k].key)); any = true; }
        if (!any) igTextDisabled("%s", LocalizeText("TEXT_INSPECT_ALL_PUBLIC")); }

      igSeparatorText(LocalizeText("TEXT_INSPECT_NAMES"));
      { struct mg_str list = mg_json_get_tok(x, "$.names"), n; int count = 0; const social_profile* viewer = social_get_profile(d, d->self_id);
        bool can_edit = viewer && (viewer->community_role >= 3 || inspect.user != d->self_id);
        if (list.len) for (size_t next = 0; (next = mg_json_next(list, next, NULL, &n)) > 0; count++) {
          char name[40], kind[16], clash[64]; inspect_text(n, "$.name", name, sizeof(name)); inspect_text(n, "$.kind", kind, sizeof(kind)); inspect_text(n, "$.clash", clash, sizeof(clash));
          bool exact = false; mg_json_get_bool(n, "$.exact", &exact); igPushID_Int(count);
          igTextColored(!strcmp(kind, "waiting") ? (ImVec4){1, .72f, .3f, 1} : (ImVec4){.4f, 1, .5f, 1}, "%s", name);
          igSameLine(0, 10); igTextDisabled("%s", LocalizeText(!strcmp(kind, "waiting") ? "TEXT_IDENTIFIERS_WAITING" : !strcmp(kind, "locked") ? "TEXT_INSPECT_LOCKED" : "TEXT_INSPECT_EXTRA"));
          if (exact) { igSameLine(0, 10); igTextColored((ImVec4){.55f, .82f, 1, 1}, "%s", LocalizeText("WEB_MATCH_ENTIRETY")); }
          if (clash[0]) { igSameLine(0, 10); igTextColored((ImVec4){1, .4f, .4f, 1}, "! %s", clash); if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_INSPECT_CLASH_TIP")); }
          if (!strcmp(kind, "extra") && can_edit) {
            igSameLine(0, 14);
            if (igSmallButton(LocalizeLabel(exact ? "TEXT_INSPECT_MAKE_PARTIAL" : "TEXT_INSPECT_MAKE_EXACT"))) {
              run((social_command){.action = (social_action)264, .item_id = inspect.user, .code = name, .value = exact ? 0 : 1}); inspect.refetch = igGetTime() + 1.2;
            }
            if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText(exact ? "TEXT_INSPECT_PARTIAL_TIP" : "TEXT_INSPECT_EXACT_TIP"));
          }
          igPopID();
        }
        if (!count) igTextDisabled("%s", LocalizeText("TEXT_INSPECT_NO_NAMES")); }

      igSeparatorText(LocalizeText("TEXT_INSPECT_CLANS"));
      { struct mg_str list = mg_json_get_tok(x, "$.clans"), c; int count = 0;
        static const char* clan_roles[] = {"TEXT_INSPECT_CLAN_MEMBER", "TEXT_INSPECT_CLAN_ADMIN", "TEXT_INSPECT_CLAN_LEADER"};
        if (list.len) for (size_t next = 0; (next = mg_json_next(list, next, NULL, &c)) > 0; count++) {
          char tag[16], name[80]; inspect_text(c, "$.tag", tag, sizeof(tag)); inspect_text(c, "$.name", name, sizeof(name));
          long r = mg_json_get_long(c, "$.role", 0); if (r < 0 || r > 2) r = 0; bool active = false; mg_json_get_bool(c, "$.active", &active);
          igText("[%s] %s", tag, name); igSameLine(0, 10); igTextDisabled("%s", LocalizeText(clan_roles[r]));
          if (active) { igSameLine(0, 10); igTextColored((ImVec4){.4f, 1, .5f, 1}, "%s", LocalizeText("TEXT_INSPECT_ACTIVATED")); }
        }
        if (!count) igTextDisabled("%s", LocalizeText("TEXT_INSPECT_NO_CLANS")); }

      igSeparatorText(LocalizeText("TEXT_INSPECT_STATS"));
      inspect_tiles_begin("##inspect_stats");
      inspect_number("TEXT_INSPECT_KILLS", mg_json_get_long(x, "$.kills", 0)); inspect_number("TEXT_INSPECT_DEATHS", mg_json_get_long(x, "$.deaths", 0));
      inspect_number("TEXT_INSPECT_BEST_SCORE", mg_json_get_long(x, "$.bestScore", 0)); inspect_number("TEXT_INSPECT_BEST_KILLS", mg_json_get_long(x, "$.bestKills", 0));
      duration(mg_json_get_long(x, "$.playTime", 0), value, sizeof(value)); inspect_tile("TEXT_INSPECT_PLAY_TIME", value, white);
      inspect_number("TEXT_INSPECT_50K", mg_json_get_long(x, "$.score50k", 0)); inspect_number("TEXT_INSPECT_100K", mg_json_get_long(x, "$.score100k", 0));
      inspect_number("TEXT_INSPECT_300K", mg_json_get_long(x, "$.score300k", 0)); inspect_number("TEXT_INSPECT_DOME_KILLS", mg_json_get_long(x, "$.battleDomeKills", 0));
      inspect_number("TEXT_INSPECT_ACHIEVEMENTS", mg_json_get_long(x, "$.achievements", 0));
      igEndTable();

      igSeparatorText(LocalizeText("TEXT_INSPECT_INVENTORY"));
      inspect_tiles_begin("##inspect_inventory");
      inspect_number("TEXT_INSPECT_SCALES", mg_json_get_long(x, "$.scales", 0));
      bool vip = false; mg_json_get_bool(x, "$.vip", &vip); long level = mg_json_get_long(x, "$.vipLevel", 0);
      if (vip) snprintf(value, sizeof(value), "%s %ld", LocalizeText("TEXT_INSPECT_VIP_LEVEL"), level); else snprintf(value, sizeof(value), "%s", LocalizeText("TEXT_NO"));
      inspect_tile("TEXT_INSPECT_VIP", value, vip ? (ImVec4){.55f, .82f, 1, 1} : white);
      inspect_number("TEXT_INSPECT_VIP_POINTS", mg_json_get_long(x, "$.vipPoints", 0));
      long long until = mg_json_get_long(x, "$.vipUntil", 0);
      if (vip && until) date_text((time_t)until, value, sizeof(value)); else snprintf(value, sizeof(value), "%s", vip ? LocalizeText("TEXT_INSPECT_PERMANENT") : "-");
      inspect_tile("TEXT_INSPECT_VIP_UNTIL", value, white);
      inspect_number("TEXT_INSPECT_DECORATIONS", mg_json_get_long(x, "$.decorations", 0)); inspect_number("TEXT_INSPECT_CHESTS", mg_json_get_long(x, "$.chests", 0));
      igEndTable();

      igSeparatorText(LocalizeText("TEXT_INSPECT_RECENT"));
      inspect_games(x, "$.recent", false);
      igSeparatorText(LocalizeText("TEXT_INSPECT_MISSES"));
      igPushTextWrapPos(0); igTextDisabled("%s", LocalizeText("TEXT_INSPECT_MISSES_HINT")); igPopTextWrapPos();
      inspect_games(x, "$.misses", true);

      struct mg_str views = mg_json_get_tok(x, "$.views"), w;
      if (views.len > 2) {
        igSeparatorText(LocalizeText("TEXT_INSPECT_OPENED_BY"));
        igTextDisabled("%s", LocalizeText("TEXT_INSPECT_OPENED_BY_HINT"));
        for (size_t next = 0; (next = mg_json_next(views, next, NULL, &w)) > 0;) {
          char handle[40]; inspect_text(w, "$.handle", handle, sizeof(handle)); date_text((time_t)mg_json_get_long(w, "$.at", 0), value, sizeof(value));
          igBulletText("@%s  %s", handle, value);
        }
      }
    }
    if (igIsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && igIsKeyPressed_Bool(ImGuiKey_Escape, false)) inspect.open = false;
  }
  igEnd(); igPopStyleVar(1); ui_social_theme_end(saved);
}
