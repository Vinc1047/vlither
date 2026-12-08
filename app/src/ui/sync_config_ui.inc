/*
 * File:   app/src/ui/sync_config_ui.inc
 * Author: Vinc1047
 * Added:  2026-12-06
 * Last Edited by: Vinc1047 [2026-12-06]
 *
 * Notes:
 *  - Synchronization configuration: My Settings -> Account & Security, a popup with what a log in brings from the
 *    account (client_data_ui.inc, the older account prefs, Pepe Run's save) and a checkbox for each
 *  - choices are per account on this PC (sync_options.txt, "<id> <mask>"); everything is on by default
 *  - off: this PC keeps its own copy and nothing of it is sent, the account's copy on the server stays as it was
 *  - turned back on: the next sync sends this PC's items without removals (sync_rejoin), so nothing the account kept
 *    is deleted just because this PC never had it
 *  - included by social_ui.c before draw_email_settings; one New bubble on the button (ACCOUNT_SYNC_CONFIG)
 */
enum {
  SYNC_NICKNAME = 1 << 0,
  SYNC_SERVER = 1 << 1,
  SYNC_NAMES = 1 << 2,
  SYNC_FAVORITES = 1 << 3,
  SYNC_SAVED_SKINS = 1 << 4,
  SYNC_RECENT_SKINS = 1 << 5,
  SYNC_PEPE_RUN = 1 << 6,
  SYNC_ALL = (1 << 7) - 1,
};
#define SYNC_OPTIONS_FILE "sync_options.txt"
#define SYNC_CONFIG_KEY "ACCOUNT_SYNC_CONFIG"
#define SYNC_ACCOUNTS 16
static struct { social_id id; unsigned mask; } sync_options[SYNC_ACCOUNTS];
static int sync_option_count;
static bool sync_options_loaded, sync_config_open;
// Turned back on since the last sync: sent without removals once.
static unsigned sync_rejoin;

static void sync_options_load(void) {
  if (sync_options_loaded) return;
  sync_options_loaded = true;
  FILE* f = userdata_fopen(SYNC_OPTIONS_FILE, "r");
  if (!f) return;
  unsigned long long id;
  unsigned mask;
  while (sync_option_count < SYNC_ACCOUNTS && fscanf(f, "%llu %u", &id, &mask) == 2)
    if (id) { sync_options[sync_option_count].id = (social_id)id; sync_options[sync_option_count++].mask = mask & SYNC_ALL; }
  fclose(f);
}
static void sync_options_save(void) {
  FILE* f = userdata_fopen(SYNC_OPTIONS_FILE, "w");
  if (!f) return;
  for (int i = 0; i < sync_option_count; i++) fprintf(f, "%llu %u\n", (unsigned long long)sync_options[i].id, sync_options[i].mask);
  fclose(f);
}
static unsigned sync_mask_of(social_id id) {
  sync_options_load();
  for (int i = 0; i < sync_option_count; i++) if (sync_options[i].id == id) return sync_options[i].mask;
  return SYNC_ALL;
}
// What the signed-in account syncs (everything without an account: nothing is synced then anyway).
static unsigned sync_mask(void) { return sync_mask_of(service.session.user_id); }
static bool sync_on(unsigned what) { return (sync_mask() & what) == what; }
static void sync_mask_set(social_id id, unsigned mask) {
  sync_options_load();
  unsigned before = sync_mask_of(id);
  sync_rejoin |= mask & ~before;
  int at = -1;
  for (int i = 0; i < sync_option_count; i++) if (sync_options[i].id == id) at = i;
  if (at < 0) {
    if (mask == SYNC_ALL) return;
    // Full: the oldest line goes (it is only a preference).
    if (sync_option_count == SYNC_ACCOUNTS) { memmove(&sync_options[0], &sync_options[1], sizeof(sync_options[0]) * (SYNC_ACCOUNTS - 1)); sync_option_count--; }
    at = sync_option_count++;
    sync_options[at].id = id;
  }
  sync_options[at].mask = mask & SYNC_ALL;
  sync_options_save();
}

// The button on Account & Security. Opening it is what acknowledges its bubble.
static void sync_config_button(void) {
  igSeparatorText(LocalizeText("TEXT_SYNC_SECTION"));
  const char* label = LocalizeText("TEXT_SYNC_CONFIG");
  ImVec2 room;
  igGetContentRegionAvail(&room);
  float width = action_width(label) + 24;
  igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - width) * .5f));
  igBeginDisabled(!service.session.user_id);
  if (igButton(LocalizeLabel("TEXT_SYNC_CONFIG"), (ImVec2){width, 0})) { sync_config_open = true; ui_settings_mark_seen(SYNC_CONFIG_KEY); }
  igEndDisabled();
  ImVec2 lo, hi;
  igGetItemRectMin(&lo);
  igGetItemRectMax(&hi);
  if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", LocalizeText("TEXT_SYNC_CONFIG_TIP"));
  if (!ui_settings_seen(SYNC_CONFIG_KEY)) ui_settings_new_bubble_for(hi.x + 6, lo.y, hi.y - lo.y, SYNC_CONFIG_KEY);
}
static int sync_config_discovery(void) { return !ui_settings_seen(SYNC_CONFIG_KEY); }

static void sync_config_row(unsigned* mask, unsigned bit, const char* key, const char* tip) {
  bool on = (*mask & bit) != 0;
  if (igCheckbox(LocalizeLabel(key), &on)) *mask = on ? *mask | bit : *mask & ~bit;
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText(tip));
}
static void draw_sync_config(const social_snapshot* d) {
  if (sync_config_open) { igOpenPopup_Str("##sync_config", 0); sync_config_open = false; }
  ImGuiViewport* view = igGetMainViewport();
  igSetNextWindowPos((ImVec2){view->WorkPos.x + view->WorkSize.x * .5f, view->WorkPos.y + view->WorkSize.y * .5f}, ImGuiCond_Appearing, (ImVec2){.5f, .5f});
  igSetNextWindowSize((ImVec2){fminf(460, view->WorkSize.x - 24), 0}, ImGuiCond_Always);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding, ui_social_window_padding((ImVec2){14, 12}));
  if (igBeginPopupModal("##sync_config", NULL, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize)) {
    social_id id = service.session.user_id;
    centered_heading(LocalizeText("TEXT_SYNC_CONFIG"), (ImVec4){.55f, .82f, 1, 1});
    const social_profile* me = d && d->available ? social_get_profile(d, d->self_id) : NULL;
    if (me && me->id == id && me->handle[0]) {
      char who[96];
      snprintf(who, sizeof(who), LocalizeText("TEXT_SYNC_FOR_ACCOUNT"), me->handle);
      centered_verification_text(who, (ImVec4){.65f, .7f, .75f, 1});
    }
    igSeparator();
    igTextWrapped("%s", LocalizeText("TEXT_SYNC_INTRO"));
    igSpacing();
    unsigned mask = sync_mask_of(id), before = mask;
    igSeparatorText(LocalizeText("TEXT_SYNC_GROUP_PLAY"));
    sync_config_row(&mask, SYNC_NICKNAME, "TEXT_SYNC_NICKNAME", "TEXT_SYNC_NICKNAME_TIP");
    sync_config_row(&mask, SYNC_SERVER, "TEXT_SYNC_SERVER", "TEXT_SYNC_SERVER_TIP");
    sync_config_row(&mask, SYNC_NAMES, "TEXT_SYNC_NAMES", "TEXT_SYNC_NAMES_TIP");
    sync_config_row(&mask, SYNC_FAVORITES, "TEXT_SYNC_FAVORITES", "TEXT_SYNC_FAVORITES_TIP");
    igSeparatorText(LocalizeText("TEXT_SYNC_GROUP_SKINS"));
    sync_config_row(&mask, SYNC_SAVED_SKINS, "TEXT_SYNC_SAVED_SKINS", "TEXT_SYNC_SAVED_SKINS_TIP");
    sync_config_row(&mask, SYNC_RECENT_SKINS, "TEXT_SYNC_RECENT_SKINS", "TEXT_SYNC_RECENT_SKINS_TIP");
    igSeparatorText(LocalizeText("TEXT_SYNC_GROUP_OTHER"));
    sync_config_row(&mask, SYNC_PEPE_RUN, "TEXT_SYNC_PEPE_RUN", "TEXT_SYNC_PEPE_RUN_TIP");
    if (mask != before && id) sync_mask_set(id, mask);
    igSpacing();
    // Kept on this PC only, so nothing to choose: said here so nobody looks for it.
    igPushStyleColor_Vec4(ImGuiCol_Text, (ImVec4){.65f, .7f, .75f, 1});
    igTextWrapped("%s", LocalizeText("TEXT_SYNC_LOCAL_NOTE"));
    igPopStyleColor(1);
    igSeparator();
    const char* all = LocalizeText("TEXT_SYNC_ALL_ON");
    const char* close = LocalizeText("TEXT_CLOSE_7D9EB7AC");
    ImVec2 room;
    igGetContentRegionAvail(&room);
    float both = action_width(all) + action_width(close) + igGetStyle()->ItemSpacing.x;
    igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - both) * .5f));
    igBeginDisabled(mask == SYNC_ALL);
    if (igButton(LocalizeLabel("TEXT_SYNC_ALL_ON"), (ImVec2){0, 0}) && id) sync_mask_set(id, SYNC_ALL);
    igEndDisabled();
    igSameLine(0, -1);
    if (igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"), (ImVec2){0, 0}) || !id) igCloseCurrentPopup();
    igEndPopup();
  }
  igPopStyleVar(1);
}
