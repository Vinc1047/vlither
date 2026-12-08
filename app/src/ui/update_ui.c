/*
 * File:   app/src/ui/update_ui.c
 * Author: Vinc1047
 * Added:  before 2026-12-05
 * Last Edited by: Vinc1047 [2026-12-05]
 *
 * Notes:
 *  - developer notice, changelog, update prompt and download progress: top-level modals on the main menu
 *  - they wait for Social's main menu popups (Welcome back, milestone, notices) and the other way round,
 *    two top-level modals opened in the same frames replace each other and flash
 */
#include "update_ui.h"
#include "social_ui.h"
#ifndef igButton
#define igButton ui_social_theme_button
#endif
#include "../localization.h"
#include "../updater.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define make_folder(path) _mkdir(path)
#else
#include <sys/stat.h>
#define make_folder(path) mkdir(path, 0755)
#endif

typedef enum update_choice { CHOICE_NONE, CHOICE_NOW, CHOICE_ON_RESTART } update_choice;
static update_choice choice;
// Postponed, cancelled or failed: not offered again until the next start.
static bool postponed, announced;
// Social has its Welcome back / milestone / notice popup up: nothing here opens over it.
static bool social_popup_up, modal_up;

static float button_width(const char* text) {
  ImVec2 size;igCalcTextSize(&size, text, NULL, true, -1);return size.x + igGetStyle()->FramePadding.x * 2;
}
// Semantic action colors remain readable in every Social Theme, including hover/press states.
static bool update_action(const char* key, ImVec2 size, ImVec4 color) {
  igPushStyleColor_Vec4(ImGuiCol_Button, color);
  igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){fminf(1,color.x*1.2f+.04f),fminf(1,color.y*1.2f+.04f),fminf(1,color.z*1.2f+.04f),1});
  igPushStyleColor_Vec4(ImGuiCol_ButtonActive, (ImVec4){color.x*.8f,color.y*.8f,color.z*.8f,1});
  igPushStyleColor_Vec4(ImGuiCol_Text, (ImVec4){1,1,1,1});
  bool pressed=igButton(LocalizeLabel(key),size);igPopStyleColor(4);return pressed;
}
static void centered_text(const char* text, ImVec4 color) {
  ImVec2 room, size;igGetContentRegionAvail(&room);igCalcTextSize(&size, text, NULL, false, -1);
  igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - size.x) * .5f));igTextColored(color, "%s", text);
}
static void center_modal(void) {
  ImGuiViewport* viewport = igGetMainViewport();
  igSetNextWindowPos((ImVec2){viewport->Pos.x + viewport->Size.x * .5f, viewport->Pos.y + viewport->Size.y * .5f}, ImGuiCond_Always, (ImVec2){.5f, .5f});
}

// What's new: UPDATER_CHANGELOG arrives with an update and opens by itself
// once, on the first start of a version it has not been shown for; after
// that the version label in the main menu opens it. Each line is one paragraph:
//   "# " heading, "## " smaller heading, "* " or "- " bullet (two leading
//   spaces per level nest it), "---" separator, ";" comment, empty for a gap.
// Inside a line, {Red} (any name in log_colors) or {#RRGGBB} colours what
// follows, {Bold} thickens it, {Regular} ends bold and {Default} ends both.
// Anything else in braces is printed as written.
#define CHANGELOG_LIMIT 65536
// Holds the version whose changelog this player has already been shown.
#define CHANGELOG_SEEN "app/res/user/changelog_seen.cfg"

typedef struct log_style { ImVec4 color;bool bold; } log_style;
static const ImVec4 log_default = {.9f, .94f, 1, 1};
static const struct { const char* name;ImVec4 color; } log_colors[] = {
  {"red", {1, .36f, .36f, 1}}, {"green", {.4f, 1, .5f, 1}}, {"blue", {.42f, .68f, 1, 1}}, {"yellow", {1, .9f, .35f, 1}},
  {"orange", {1, .62f, .25f, 1}}, {"purple", {.74f, .52f, 1, 1}}, {"pink", {1, .55f, .8f, 1}}, {"cyan", {.4f, .92f, .95f, 1}},
  {"gray", {.65f, .7f, .75f, 1}}, {"grey", {.65f, .7f, .75f, 1}}, {"white", {1, 1, 1, 1}},
};
static char* changelog;
static bool changelog_loaded, changelog_wanted;
static char changelog_seen[96];

// Earlier changelogs. An update replaces changelog.txt, so each version's is copied into
// app/res/user/changelogs under its version the first time that version runs; the What's new
// window lists them under the current one, each folded behind its version. index.txt names
// them in the order they came, oldest first; the oldest go once there are more than 64.
#define CHANGELOG_ARCHIVE "app/res/user/changelogs"
#define CHANGELOG_INDEX CHANGELOG_ARCHIVE "/index.txt"
#define CHANGELOG_KEPT 64
typedef struct old_changelog { char version[64];char* text;bool tried; } old_changelog;
static old_changelog old_changelogs[CHANGELOG_KEPT];
static int old_changelog_count;

static char* changelog_read(const char* path) {
  FILE* f = fopen(path, "rb");if (!f) return NULL;
  char* text = malloc(CHANGELOG_LIMIT + 1);size_t got = text ? fread(text, 1, CHANGELOG_LIMIT, f) : 0;fclose(f);
  if (!text) return NULL;
  text[got] = 0;
  bool blank = true;for (const char* c = text; *c; c++) if (!isspace((unsigned char)*c)) blank = false;
  if (blank) { free(text);return NULL; }
  return text;
}
// A version as a file name: "2.7 - Extended" is 2.7-Extended.txt.
static void archive_path(const char* version, char* out, size_t size) {
  char name[64];size_t n = 0;
  for (const char* c = version; *c && n + 1 < sizeof(name); c++) {
    if (isalnum((unsigned char)*c) || *c == '.' || *c == '_') name[n++] = *c;
    else if (n && name[n - 1] != '-') name[n++] = '-';
  }
  while (n && name[n - 1] == '-') n--;
  name[n] = 0;
  snprintf(out, size, CHANGELOG_ARCHIVE "/%s.txt", n ? name : "unknown");
}
static void archive_index_read(void) {
  for (int i = 0; i < old_changelog_count; i++) free(old_changelogs[i].text);
  old_changelog_count = 0;
  FILE* f = fopen(CHANGELOG_INDEX, "r");if (!f) return;
  char line[96];
  while (fgets(line, sizeof(line), f)) {
    line[strcspn(line, "\r\n")] = 0;
    if (!line[0] || strlen(line) >= sizeof(old_changelogs[0].version)) continue;
    // More than are kept: the oldest give way.
    if (old_changelog_count == CHANGELOG_KEPT) { memmove(old_changelogs, old_changelogs + 1, sizeof(old_changelogs[0]) * (CHANGELOG_KEPT - 1));old_changelog_count--; }
    old_changelogs[old_changelog_count] = (old_changelog){0};
    snprintf(old_changelogs[old_changelog_count++].version, sizeof(old_changelogs[0].version), "%s", line);
  }
  fclose(f);
}
// This version's changelog goes into the archive (again when its text was changed since).
static void archive_current(void) {
  archive_index_read();
  if (!changelog) return;
  make_folder("app/res/user");make_folder(CHANGELOG_ARCHIVE);
  char path[200];archive_path(APP_VERSION, path, sizeof(path));
  char* kept = changelog_read(path);
  if (!kept || strcmp(kept, changelog)) { FILE* f = fopen(path, "wb");if (f) { fwrite(changelog, 1, strlen(changelog), f);fclose(f); } }
  free(kept);
  bool listed = false;
  for (int i = 0; i < old_changelog_count; i++) if (!strcmp(old_changelogs[i].version, APP_VERSION)) listed = true;
  if (listed) return;
  if (old_changelog_count == CHANGELOG_KEPT) {
    // Full: the oldest one's file goes with its place in the list.
    char oldest[200];archive_path(old_changelogs[0].version, oldest, sizeof(oldest));remove(oldest);
    free(old_changelogs[0].text);
    memmove(old_changelogs, old_changelogs + 1, sizeof(old_changelogs[0]) * (CHANGELOG_KEPT - 1));old_changelog_count--;
  }
  old_changelogs[old_changelog_count] = (old_changelog){0};
  snprintf(old_changelogs[old_changelog_count++].version, sizeof(old_changelogs[0].version), "%s", APP_VERSION);
  FILE* f = fopen(CHANGELOG_INDEX, "w");
  if (f) { for (int i = 0; i < old_changelog_count; i++) fprintf(f, "%s\n", old_changelogs[i].version);fclose(f); }
}

static void changelog_load(void) {
  free(changelog);
  changelog = changelog_read(UPDATER_CHANGELOG);
  archive_current();
}
// The length of the tag at p, applied to style; 0 when p does not start one.
static size_t log_tag(const char* p, const char* end, log_style* style) {
  const char* close = *p == '{' ? memchr(p, '}', (size_t)(end - p)) : NULL;
  size_t length = close ? (size_t)(close - p - 1) : 0;char name[16];
  if (!length || length >= sizeof(name)) return 0;
  for (size_t i = 0; i < length; i++) name[i] = (char)tolower((unsigned char)p[1 + i]);
  name[length] = 0;
  if (!strcmp(name, "default")) *style = (log_style){log_default, false};
  else if (!strcmp(name, "bold")) style->bold = true;
  else if (!strcmp(name, "regular")) style->bold = false;
  else if (name[0] == '#' && length == 7 && strspn(name + 1, "0123456789abcdef") == 6) {
    unsigned rgb = (unsigned)strtoul(name + 1, NULL, 16);
    style->color = (ImVec4){(float)(rgb >> 16) / 255, (float)(rgb >> 8 & 255) / 255, (float)(rgb & 255) / 255, 1};
  } else {
    size_t i = 0, count = sizeof(log_colors) / sizeof(log_colors[0]);
    while (i < count && strcmp(name, log_colors[i].name)) i++;
    if (i == count) return 0;
    style->color = log_colors[i].color;
  }
  return length + 2;
}
// One paragraph, wrapped word by word so the colour can change inside a line.
static void log_paragraph(tenv* env, const char* p, const char* end, float scale, log_style style) {
  int font_size = env->usr->usrs.ui_font_size;float size = igGetFontSize() * scale;
  ImFont* fonts[2] = {env->usr->imgui_data.regular_font[font_size], env->usr->imgui_data.regular_font_bold[font_size]};
  ImVec2 room;igGetContentRegionAvail(&room);
  float start = igGetCursorPosX(), limit = start + room.x, x = start;bool space = false, drawn = false;
  while (p < end) {
    if (*p == ' ' || *p == '\t') { space = true;p++;continue; }
    size_t tag = log_tag(p, end, &style);if (tag) { p += tag;continue; }
    const char* word = p;log_style unused;
    do p++; while (p < end && *p != ' ' && *p != '\t' && !log_tag(p, end, &unused));
    igPushFont(fonts[style.bold] ? fonts[style.bold] : igGetFont(), size);
    ImVec2 extent, blank;igCalcTextSize(&extent, word, p, false, -1);igCalcTextSize(&blank, " ", NULL, false, -1);
    if (drawn) {
      float gap = space ? blank.x : 0;
      if (space && x + gap + extent.x > limit) { x = start;igSetCursorPosX(start); }
      else { x += gap;igSameLine(x, 0); }
    }
    igPushStyleColor_Vec4(ImGuiCol_Text, style.color);igTextUnformatted(word, p);igPopStyleColor(1);igPopFont();
    x += extent.x;drawn = true;space = false;
  }
  if (!drawn) igDummy((ImVec2){0, size * .5f});
}
// A text in the changelog's markup: "# " and "## " headings, "* " bullets, "---" rules, {Colour} and {Bold} tags.
static void markup_text(tenv* env, const char* text) {
  for (const char* line = text; *line;) {
    const char* next = strchr(line, '\n');const char* end = next ? next : line + strlen(line);
    const char* p = line;line = next ? next + 1 : end;
    if (!strncmp(p, "\xEF\xBB\xBF", 3)) p += 3;
    while (end > p && isspace((unsigned char)end[-1])) end--;
    int level = 0;while (p < end && *p == ' ') { p++;level++; }
    level /= 2;size_t length = (size_t)(end - p);
    if (length && *p == ';') continue;
    if (length >= 3 && strspn(p, "-") >= length) { igSeparator();continue; }
    if (length > 2 && !strncmp(p, "# ", 2)) { igSpacing();log_paragraph(env, p + 2, end, 1.35f, (log_style){{.4f, 1, .5f, 1}, true}); }
    else if (length > 3 && !strncmp(p, "## ", 3)) { igSpacing();log_paragraph(env, p + 3, end, 1.15f, (log_style){log_default, true}); }
    else if (length > 2 && (*p == '*' || *p == '-') && p[1] == ' ') {
      float indent = igGetFontSize() * (float)level + .01f;
      igIndent(indent);igBullet();log_paragraph(env, p + 2, end, 1, (log_style){log_default, false});igUnindent(indent);
    } else log_paragraph(env, p, end, 1, (log_style){log_default, false});
  }
}
// Disclaimers: whose the game, its artwork and everything else in the client are. Each text is a part
// of it, in the same markup.
static void disclaimers_text(tenv* env) {
  static const char* const parts[] = {"TEXT_DISCLAIMERS_GAME", "TEXT_DISCLAIMERS_CLIENT", "TEXT_DISCLAIMERS_ASSETS", "TEXT_DISCLAIMERS_SERVICES"};
  for (size_t i = 0; i < sizeof(parts) / sizeof(parts[0]); i++) markup_text(env, LocalizeText(parts[i]));
}
// There is something to read: this version's changelog, or an earlier one that was kept.
bool ui_changelog_exists(void) { return changelog != NULL || old_changelog_count > 0; }
void ui_changelog_open(void) { changelog_load();changelog_wanted = ui_changelog_exists(); }
// Returns whether the changelog is open or about to be.
static bool ui_changelog(tenv* env) {
  if (!changelog_loaded) {
    changelog_loaded = true;changelog_load();
    FILE* f = fopen(CHANGELOG_SEEN, "rb");if (f) { if (!fgets(changelog_seen, sizeof(changelog_seen), f)) changelog_seen[0] = 0;fclose(f); }
    changelog_seen[strcspn(changelog_seen, "\r\n")] = 0;
    // Edits to the file between releases do not bring it back; a new version does.
    changelog_wanted = changelog && strcmp(changelog_seen, APP_VERSION);
  }
  if (!changelog_wanted) return false;
  if (env->usr->gdata.curr_screen == TITLE_SCREEN && !social_popup_up && !igIsPopupOpen_Str("###changelog", 0)) igOpenPopup_Str("###changelog", 0);
  ImGuiViewport* viewport = igGetMainViewport();
  igSetNextWindowSize((ImVec2){fminf(fmaxf(viewport->Size.x * .6f, 760), viewport->Size.x - 40), fminf(fmaxf(viewport->Size.y * .75f, 560), viewport->Size.y - 40)}, ImGuiCond_Always);
  center_modal();
  if (igBeginPopupModal("###changelog", NULL, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize)) {
    int font_size = env->usr->usrs.ui_font_size;ImFont* font = env->usr->imgui_data.regular_font[font_size];ImFont* bold = env->usr->imgui_data.regular_font_bold[font_size];
    if (!font) font = igGetFont();
    if (!bold) bold = font;
    igPushFont(font, font->LegacySize);
    char title[200];snprintf(title, sizeof(title), LocalizeText("TEXT_CHANGELOG_TITLE"), APP_VERSION);
    igPushFont(bold, font->LegacySize * 1.5f);centered_text(title, (ImVec4){.4f, 1, .5f, 1});igPopFont();
    igSeparator();
    ImGuiStyle* style = igGetStyle();
    float thanks_size = font->LegacySize * 1.3f;
    // What's new, and beside it the disclaimers.
    float below = igGetFrameHeightWithSpacing() + thanks_size + style->ItemSpacing.y * 3 + 1;
    if (igBeginTabBar("###changelog_tabs", 0)) {
      if (igBeginTabItem(LocalizeLabel("TEXT_CHANGELOG_TAB"), NULL, 0)) {
        if (igBeginChild_Str("###changelog_text", (ImVec2){0, -below}, 0, 0)) {
          if (changelog) markup_text(env, changelog);
          // The versions before this one, newest first, each folded behind its heading.
          bool headed = false;
          for (int i = old_changelog_count - 1; i >= 0; i--) {
            old_changelog* old = &old_changelogs[i];
            if (!strcmp(old->version, APP_VERSION)) continue;
            if (!headed) { headed = true;igSpacing();igSeparatorText(LocalizeText("TEXT_CHANGELOG_EARLIER")); }
            char label[200];snprintf(label, sizeof(label), LocalizeText("TEXT_CHANGELOG_TITLE"), old->version);
            igPushID_Int(i);
            if (igCollapsingHeader_TreeNodeFlags(label, 0)) {
              // Read when first unfolded.
              if (!old->tried) { char path[200];archive_path(old->version, path, sizeof(path));old->text = changelog_read(path);old->tried = true; }
              igIndent(8);
              if (old->text) markup_text(env, old->text);
              else igTextDisabled("%s", LocalizeText("TEXT_CHANGELOG_MISSING"));
              igUnindent(8);igSpacing();
            }
            igPopID();
          }
        }
        igEndChild();
        igEndTabItem();
      }
      if (igBeginTabItem(LocalizeLabel("TEXT_DISCLAIMERS_TAB"), NULL, 0)) {
        if (igBeginChild_Str("###disclaimers_text", (ImVec2){0, -below}, 0, 0)) disclaimers_text(env);
        igEndChild();
        igEndTabItem();
      }
      igEndTabBar();
    }
    igPushFont(bold, thanks_size);centered_text(LocalizeText("TEXT_CHANGELOG_THANKS"), (ImVec4){.65f, .7f, .75f, 1});igPopFont();
    igSeparator();
    ImVec2 room;igGetContentRegionAvail(&room);
    float width = fmaxf(160, button_width(LocalizeText("TEXT_CLOSE_7D9EB7AC")));
    igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - width) * .5f));
    if (igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"), (ImVec2){width, 0})) {
      changelog_wanted = false;igCloseCurrentPopup();
      if (strcmp(changelog_seen, APP_VERSION)) {
        snprintf(changelog_seen, sizeof(changelog_seen), "%s", APP_VERSION);
        FILE* f = fopen(CHANGELOG_SEEN, "wb");if (f) { fprintf(f, "%s\n", changelog_seen);fclose(f); }
      }
    }
    igPopFont();
    igEndPopup();
  }
  return changelog_wanted;
}

bool ui_update_modal_up(void) { return modal_up; }
bool ui_update_available(void) { updater_status st;updater_status_get(&st);return st.phase == UPDATER_AVAILABLE; }
void ui_update_prompt(void) { postponed = false; }

// The developer notice: shown once, the first time this build is started on a computer, before anything
// else. It says that this is a developer build, that bugs are to be expected and that reports are welcome.
// Returns whether it is open or about to be.
#define DEVELOPER_NOTICE_SEEN "app/res/user/developer-notice-seen.cfg"
static bool ui_developer_notice(tenv* env) {
  static bool looked, wanted;
  if (!DEVELOPER_BUILD) return false;
  if (!looked) {
    looked = true;
    FILE* f = fopen(DEVELOPER_NOTICE_SEEN, "rb");
    wanted = f == NULL;
    if (f) fclose(f);
  }
  if (!wanted) return false;
  if (env->usr->gdata.curr_screen == TITLE_SCREEN && !social_popup_up && !igIsPopupOpen_Str("###developer_notice", 0)) igOpenPopup_Str("###developer_notice", 0);
  ImGuiViewport* viewport = igGetMainViewport();
  igSetNextWindowSize((ImVec2){fminf(620, viewport->Size.x - 40), 0}, ImGuiCond_Always);
  center_modal();
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding, (ImVec2){24, 18});
  igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing, (ImVec2){10, 12});
  if (igBeginPopupModal("###developer_notice", NULL, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize)) {
    int font_size = env->usr->usrs.ui_font_size;ImFont* font = env->usr->imgui_data.regular_font[font_size];ImFont* bold = env->usr->imgui_data.regular_font_bold[font_size];
    if (!font) font = igGetFont();
    if (!bold) bold = font;
    igPushFont(font, font->LegacySize);
    const ImVec4 orange = {1, .62f, .15f, 1};
    igPushFont(bold, font->LegacySize * 1.5f);centered_text(LocalizeText("TEXT_DEVELOPER_NOTICE_TITLE"), orange);igPopFont();
    char version[160];snprintf(version, sizeof(version), LocalizeText("TEXT_DEVELOPER_NOTICE_VERSION"), APP_VERSION);
    centered_text(version, (ImVec4){.65f, .7f, .75f, 1});
    igPushStyleColor_Vec4(ImGuiCol_Separator, orange);igSeparator();igPopStyleColor(1);
    static const char* const parts[] = {"TEXT_DEVELOPER_NOTICE_BUILD", "TEXT_DEVELOPER_NOTICE_BUGS", "TEXT_DEVELOPER_NOTICE_TICKETS", "TEXT_DEVELOPER_NOTICE_THANKS"};
    igPushTextWrapPos(0);
    for (size_t i = 0; i < sizeof(parts) / sizeof(parts[0]); i++) igTextUnformatted(LocalizeText(parts[i]), NULL);
    igPopTextWrapPos();
    igSeparator();
    ImVec2 room;igGetContentRegionAvail(&room);
    float width = fmaxf(200, button_width(LocalizeText("TEXT_DEVELOPER_NOTICE_OK")));
    igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - width) * .5f));
    if (igButton(LocalizeLabel("TEXT_DEVELOPER_NOTICE_OK"), (ImVec2){width, 0})) {
      wanted = false;igCloseCurrentPopup();
      FILE* f = fopen(DEVELOPER_NOTICE_SEEN, "wb");if (f) { fprintf(f, "%s\n", APP_VERSION);fclose(f); }
    }
    igPopFont();
    igEndPopup();
  }
  igPopStyleVar(2);
  return wanted;
}

static void ui_update_body(tenv* env);
// The update prompt in the player's UI font and size (2026-11-23); it fell back to the monospace face before.
void ui_update(tenv* env) {
  ImFont* font = env->usr->imgui_data.regular_font[env->usr->usrs.ui_font_size];
  if (font) igPushFont(font, font->LegacySize);
  ui_update_body(env);
  if (font) igPopFont();
}
static void ui_update_body(tenv* env) {
  // Read first: the update prompt waits behind them. The developer notice comes before the changelog.
  // Social draws first in a frame, so this is its state for this frame.
  social_popup_up = ui_social_menu_popup_up();
  bool reading = ui_developer_notice(env) || ui_changelog(env);
  ImGuiStyle update_theme=ui_social_theme_begin();
  updater_status st;updater_status_get(&st);
  const double megabyte = 1048576.0;
  const ImGuiWindowFlags modal = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove;

  // What the last download came to.
  if ((choice != CHOICE_NONE || st.required) && st.phase == UPDATER_READY) {
    if (choice == CHOICE_NOW || st.required) {
      // Closes the game; main() then installs the update and starts the new version.
      save_user_settings(&env->usr->usrs);updater_restart_on_exit();env->config.running = false;
    } else if (!announced) { announced = true;ui_social_notify(LocalizeText("TEXT_UPDATE_STAGED"), false); }
    choice = CHOICE_NONE;
  } else if (choice != CHOICE_NONE && st.phase == UPDATER_FAILED) {
    ui_social_notify(LocalizeText(st.error ? st.error : "TEXT_UPDATE_ERROR_NETWORK"), true);choice = CHOICE_NONE;postponed = true;
  } else if (choice != CHOICE_NONE && st.phase == UPDATER_AVAILABLE) {
    choice = CHOICE_NONE;postponed = true; // cancelled
  }

  // Offered in the main menu only; a player in a game sees it once they are back.
  if ((st.phase == UPDATER_AVAILABLE || st.required && st.phase == UPDATER_FAILED) && choice == CHOICE_NONE && (!postponed || st.required) && !reading && !social_popup_up && env->usr->gdata.curr_screen == TITLE_SCREEN && !igIsPopupOpen_Str("###update_prompt", 0))
    igOpenPopup_Str("###update_prompt", 0);
  ImGuiViewport* update_view=igGetMainViewport();
  center_modal();igSetNextWindowSize((ImVec2){fminf(620,update_view->WorkSize.x-24),0},ImGuiCond_Always);
  igPushStyleVar_Float(ImGuiStyleVar_WindowRounding,14);igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){24,22}));igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){12,14});
  if (igBeginPopupModal("###update_prompt", NULL, modal)) {
      if(st.beta)igTextColored((ImVec4){1,.55f,.15f,1},"BETA");
    const ImVec4 accent=st.required?(ImVec4){1,.65f,.25f,1}:igGetStyle()->Colors[ImGuiCol_ButtonActive];
    ImFont* bold=env->usr->imgui_data.regular_font_bold[env->usr->usrs.ui_font_size];if(!bold)bold=igGetFont();
    igTextColored(accent,"VLITHER / SOCIAL");igPushFont(bold,bold->LegacySize*1.35f);igTextUnformatted(LocalizeText(st.required?"TEXT_UPDATE_REQUIRED":"TEXT_UPDATE_AVAILABLE"),NULL);igPopFont();
    igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText(st.required?"TEXT_UPDATE_REQUIRED_HINT":"TEXT_UPDATE_OPTIONAL_HINT"));igPopTextWrapPos();igSeparator();
    if(igBeginTable("##update_versions",2,ImGuiTableFlags_SizingStretchSame,(ImVec2){0,0},0)){
      igTableNextColumn();igTextColored((ImVec4){1,.65f,.25f,1},"%s",LocalizeText("TEXT_UPDATE_INSTALLED"));igTextColored((ImVec4){1,.65f,.25f,1},"%s",APP_VERSION);
      igTableNextColumn();igTextColored((ImVec4){.4f,1,.5f,1},"%s",LocalizeText("TEXT_UPDATE_NEW_VERSION"));igTextColored((ImVec4){.4f,1,.5f,1},"%s",st.version[0]?st.version:"—");igEndTable();
    }
    char line[200];snprintf(line,sizeof(line),LocalizeText("TEXT_UPDATE_SIZE"),(double)st.total/megabyte);igTextDisabled("%s",line);
    if(st.phase==UPDATER_FAILED){igPushTextWrapPos(0);igTextColored((ImVec4){1,.4f,.4f,1},"%s",LocalizeText(st.error?st.error:"TEXT_UPDATE_ERROR_NETWORK"));igPopTextWrapPos();}
    igSeparator();ImVec2 room;igGetContentRegionAvail(&room);float width=st.required?(room.x-12)*.5f:room.x;
    update_choice picked=CHOICE_NONE;if(update_action("TEXT_UPDATE_NOW",(ImVec2){width,42},(ImVec4){.12f,.43f,.24f,1}))picked=CHOICE_NOW;
    if(st.required){igSameLine(0,12);if(igButton(LocalizeLabel("TEXT_QUIT_37B3DBF0"),(ImVec2){width,42}))env->config.running=false;}
#ifdef __ANDROID__
    // A phone installs through the system's installer at once: there is no "on restart".
    else{float half=room.x;if(update_action("TEXT_UPDATE_POSTPONE",(ImVec2){half,38},(ImVec4){.58f,.15f,.18f,1})){postponed=true;igCloseCurrentPopup();}}
#else
    else{float half=(room.x-12)*.5f;if(update_action("TEXT_UPDATE_ON_RESTART",(ImVec2){half,38},(ImVec4){.66f,.32f,.09f,1}))picked=CHOICE_ON_RESTART;igSameLine(0,12);if(update_action("TEXT_UPDATE_POSTPONE",(ImVec2){half,38},(ImVec4){.58f,.15f,.18f,1})){postponed=true;igCloseCurrentPopup();}}
#endif
    if(picked!=CHOICE_NONE){choice=picked;updater_download();igCloseCurrentPopup();}igEndPopup();
  }
  igPopStyleVar(3);

  // The download locks everything behind it until it finishes or is cancelled.
  if (st.phase == UPDATER_DOWNLOADING && !igIsPopupOpen_Str("###update_progress", 0)) igOpenPopup_Str("###update_progress", 0);
  center_modal();igSetNextWindowSize((ImVec2){fminf(560,update_view->WorkSize.x-24),0},ImGuiCond_Always);
  igPushStyleVar_Float(ImGuiStyleVar_WindowRounding,14);igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){24,22}));
  if (igBeginPopupModal("###update_progress", NULL, modal)) {
    if (st.phase != UPDATER_DOWNLOADING) igCloseCurrentPopup();
    char line[200];
    centered_text(LocalizeText("TEXT_UPDATE_DOWNLOADING"), (ImVec4){.9f, .94f, 1, 1});
    float fraction = st.total ? (float)((double)st.done / (double)st.total) : 0;
    igSpacing();igProgressBar(fminf(fraction, 1), (ImVec2){-1, 14}, NULL);igSpacing();
    snprintf(line, sizeof(line), LocalizeText("TEXT_UPDATE_PROGRESS"), (double)st.done / megabyte, (double)st.total / megabyte, st.speed / megabyte);
    centered_text(line, (ImVec4){.65f, .7f, .75f, 1});
#ifndef __ANDROID__ // the APK download cannot be stopped halfway
    ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - button_width(LocalizeText("TEXT_CANCEL_19766ED6"))) * .5f));
    if (igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"), (ImVec2){0, 0})) updater_cancel();
#endif
    igEndPopup();
  }
  igPopStyleVar(2);
  modal_up = reading || igIsPopupOpen_Str("###update_prompt", 0) || igIsPopupOpen_Str("###update_progress", 0);
  ui_social_theme_end(update_theme);
}
