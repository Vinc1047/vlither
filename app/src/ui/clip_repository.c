/*
 * File:   app/src/ui/clip_repository.c
 * Author: Vinc1047
 * Added:  before 2026-12-08
 * Last Edited by: Vinc1047 [2026-12-08]
 *
 * Notes:
 *  - Clip Repository browser and clip viewer with its comments
 *  - comments are threads one level deep (backend clips.go): a top comment, then its replies in the order sent
 */
#include "clip_repository.h"
#include "clip_delete_confirm.h"
#include "tour.h"
#include "dotted_number.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>

#include "../external/mongoose.h"
#include "../social/social_service.h"
#include "../killcam/clip_upload.h"
#include "../killcam/clip_viewer.h"
#include "../killcam/clip_player.h"
#include "../killcam/clip_saved_music.h"
#include "../localization.h"
#include "../rendering/texture.h"
#include "../social/social_https.h"
#ifdef __ANDROID__
#include "android_port.h"
#endif
#include "../social/social_service.h"
#include "../user.h"
#include "social_ui.h"
#include "settings.h"
#ifndef igButton
#define igButton ui_social_theme_button
#endif
#include "popup_utils.h"
#include "../../../thermite/src/external/stb/stb_image.h"
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
#include <sys/utime.h>
#endif

#define CLIP_CACHE "app/res/user/clip-cache"
#define CLIP_CACHE_BYTES (500ll << 20)  // the clips kept to watch again; the longest unwatched go first
// The Repository's list is asked for CLIP_PAGE clips at a time (Load more asks for the next ones); every clip that
// exists can be reached that way, the list grows as needed.
#define CLIP_PAGE 20
#define CLIP_COMMENTS 300
#define THUMBS 64
#define ICON_UPLOAD ""
#define ICON_PLAY ""
#define ICON_PAUSE ""
#define ICON_VOLUME ""
#define ICON_EYE ""
#define ICON_BUBBLE ""
#define ICON_PIN ""
#define ICON_FIRE ""
#define ICON_LINK "\ue9cb"
#define ICON_FLAG "\ue9cc"
#define ICON_SHARE "\uea82"
#define ICON_TRASH "\ue9ac"
#define ICON_COG "\ue994"
#define ICON_FULLSCREEN "\ue989"
#define ICON_WINDOWED "\ue98a"
#define ICON_MUTE "\uea2a"

typedef struct clip_item {
  char key[12], title[84], owner_name[64], victim[40], server[64];
  unsigned owner, pinned;
  long long created, bytes;
  int visibility, up, down, views, comments, my_vote, width, height, score;
  float seconds, fps;
  bool mine, staff, comments_off, staff_locked, owner_vip;
  // The Kill Cam's marks on the timeline: kind 1 a kill, 2 the death.
  struct { int kind; float at; } moments[64];
  int moment_count;
  // The snakes killed in it, each once (account: a Vlither-Social player's, whose profile opens on a click).
  struct { char name[68], handle[40], reserved_name[40]; unsigned account, reserved; } victims[64];
  int victim_count;
} clip_item;
typedef struct clip_comment {
  unsigned id, author, sticker;
  long long created, edited;
  char author_name[64], text[520];
  bool pinned, can_edit, can_delete, creator_heart;
  // Its censored words (backend chat_censor.go, asked for with censor=1).
  social_censor censor[SOCIAL_CENSORED];
  size_t censor_count;
  // A reply: its thread's top comment, and whom it answered when that was a reply too. replies: a top comment's.
  unsigned reply, replies;
  char reply_to_name[64], lang[8];
  ui_comment_reactions reactions;
} clip_comment;
size_t social_parse_censor(struct mg_str item, const char* text, social_censor* out, size_t max);

#if defined(_WIN32) || defined(VLITHER_WIN32_API)
// ---- Requests ------------------------------------------------------------------------------------------------
static const char* origin(void) {
  static char url[256];
  social_identity_server(url, sizeof(url));
  return url;
}
static social_https_job* request(const char* path, const char* body) {
  char url[768];
  snprintf(url, sizeof(url), "%s%s", origin(), path);
  return social_https_begin(url, ui_social_token(), body);
}
// A finished request: true once it is done (*job is then released and NULL); status and body copied out.
static bool finished(social_https_job** job, int* status, char** body, size_t* length) {
  if (!*job || !InterlockedCompareExchange(&(*job)->done, 0, 0)) return false;
  *status = (*job)->status;
  *length = (*job)->length;
  *body = NULL;
  if ((*job)->response && (*job)->length) {
    *body = malloc((*job)->length + 1);
    if (*body) memcpy(*body, (*job)->response, (*job)->length), (*body)[(*job)->length] = 0;
  }
  social_https_release(*job);
  *job = NULL;
  return true;
}
static void forget(social_https_job** job) {
  if (*job) { InterlockedExchange(&(*job)->cancelled, 1); social_https_release(*job); *job = NULL; }
}
static void json_text(struct mg_str json, const char* path, char* out, size_t size) {
  char* v = mg_json_get_str(json, path);
  snprintf(out, size, "%s", v ? v : "");
  mg_free(v);
}
static double json_number(struct mg_str json, const char* path) {
  double v = 0;
  mg_json_get_num(json, path, &v);
  return v;
}
static bool json_flag(struct mg_str json, const char* path) {
  bool v = false;
  mg_json_get_bool(json, path, &v);
  return v;
}
static void parse_clip(struct mg_str j, clip_item* c) {
  memset(c, 0, sizeof(*c));
  json_text(j, "$.key", c->key, sizeof(c->key));
  json_text(j, "$.title", c->title, sizeof(c->title));
  json_text(j, "$.ownerName", c->owner_name, sizeof(c->owner_name));
  json_text(j, "$.victim", c->victim, sizeof(c->victim));
  json_text(j, "$.server", c->server, sizeof(c->server));
  c->owner = (unsigned)json_number(j, "$.owner");
  c->pinned = (unsigned)json_number(j, "$.pinned");
  c->created = (long long)json_number(j, "$.created");
  c->bytes = (long long)json_number(j, "$.bytes");
  c->visibility = (int)json_number(j, "$.visibility");
  c->up = (int)json_number(j, "$.up"), c->down = (int)json_number(j, "$.down");
  c->views = (int)json_number(j, "$.views"), c->comments = (int)json_number(j, "$.comments");
  c->my_vote = (int)json_number(j, "$.myVote");
  c->width = (int)json_number(j, "$.width"), c->height = (int)json_number(j, "$.height");
  c->score = (int)json_number(j, "$.score");
  c->seconds = (float)json_number(j, "$.seconds"), c->fps = (float)json_number(j, "$.fps");
  c->mine = json_flag(j, "$.mine"), c->staff = json_flag(j, "$.staff");
  c->comments_off = json_flag(j, "$.commentsOff"), c->staff_locked = json_flag(j, "$.staffLocked");
  c->owner_vip = json_flag(j, "$.ownerVip");
  for (int i = 0; i < (int)(sizeof(c->victims) / sizeof(c->victims[0])); i++) {
    char path[48];
    snprintf(path, sizeof(path), "$.victims[%d].name", i);
    json_text(j, path, c->victims[i].name, sizeof(c->victims[i].name));
    if (!c->victims[i].name[0]) break;
    snprintf(path, sizeof(path), "$.victims[%d].handle", i);
    json_text(j, path, c->victims[i].handle, sizeof(c->victims[i].handle));
    snprintf(path, sizeof(path), "$.victims[%d].account", i);
    c->victims[i].account = (unsigned)json_number(j, path);
    snprintf(path, sizeof(path), "$.victims[%d].reserved", i);
    c->victims[i].reserved = (unsigned)json_number(j, path);
    snprintf(path, sizeof(path), "$.victims[%d].reservedName", i);
    json_text(j, path, c->victims[i].reserved_name, sizeof(c->victims[i].reserved_name));
    c->victim_count++;
  }
  for (int i = 0; i < 64; i++) {
    char path[40];
    snprintf(path, sizeof(path), "$.moments[%d]", i);
    struct mg_str m = mg_json_get_tok(j, path);
    if (!m.len) break;
    c->moments[c->moment_count].kind = (int)json_number(m, "$.k");
    c->moments[c->moment_count++].at = (float)json_number(m, "$.t");
  }
}
// The server's error as words (translated when it gave the text's id).
static void error_words(const char* body, size_t length, int status, char* out, size_t size) {
  struct mg_str json = mg_str_n(body ? body : "", body ? length : 0);
  char* id = mg_json_get_str(json, "$.errorLocale.id");
  const char* text = id ? LocalizeText(id) : NULL;
  if (text && strncmp(text, "unknown_", 8)) snprintf(out, size, "%s", text);
  else {
    char* error = mg_json_get_str(json, "$.error");
    if (error) snprintf(out, size, "%s", error);
    else snprintf(out, size, LocalizeText("TEXT_CLIP_UPLOAD_HTTP_FAILED"), status);
    mg_free(error);
  }
  mg_free(id);
}

static void ago(long long created, char* out, size_t size) {
  long long seconds = (long long)time(NULL) - created;
  if (seconds < 0) seconds = 0;
  char amount[24];
  if (seconds < 3600) snprintf(amount, sizeof(amount), "%lldm", seconds / 60);
  else if (seconds < 86400) snprintf(amount, sizeof(amount), "%lldh", seconds / 3600);
  else snprintf(amount, sizeof(amount), "%lldd", seconds / 86400);
  snprintf(out, size, LocalizeText("TEXT_TOP_SCORES_AGO"), amount);
}
static void clip_time(float seconds, char* out, size_t size) {
  int s = (int)(seconds + .5f);
  snprintf(out, size, "%d:%02d", s / 60, s % 60);
}
// 1.234.567, as clan scores are written.
static void dotted(long long value, char* out, size_t size) { ui_dotted(value, out, size); }
static void size_words(long long bytes, char* out, size_t size) {
  if (bytes >= 1ll << 30) snprintf(out, size, "%.1f GB", bytes / (double)(1ll << 30));
  else snprintf(out, size, "%lld MB", (bytes + (1 << 19)) >> 20);
}
static void centred_text(const char* text, ImVec4 color) {
  ImVec2 room, size;
  igGetContentRegionAvail(&room);
  igCalcTextSize(&size, text, NULL, false, -1);
  igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - size.x) * .5f));
  igTextColored(color, "%s", text);
}

// ---- Card pictures -------------------------------------------------------------------------------------------
static struct thumb {
  char key[12];
  texture* tex;
  VkDescriptorSet set;
  social_https_job* job;
  int state;  // 0 empty, 1 fetching, 2 ready, -1 failed
  int width, height, used;
} thumbs[THUMBS];
static int frame_number;
static int thumbs_fetching(void) {
  int n = 0;
  for (int i = 0; i < THUMBS; i++) n += thumbs[i].state == 1;
  return n;
}
static void thumb_release(tenv* env, struct thumb* t, bool wait) {
  forget(&t->job);
  if (t->set || t->tex) {
    if (wait) vkDeviceWaitIdle(env->ctx->device);
    if (t->set) igImplVulkan_RemoveTexture(t->set);
    if (t->tex) destroy_texture(env->ctx, t->tex);
  }
  memset(t, 0, sizeof(*t));
}
// A card's picture: drawn when it is there, asked for when it is not (three at a time).
static struct thumb* thumb_for(tenv* env, const char* key) {
  struct thumb* free_slot = NULL, *oldest = NULL;
  for (int i = 0; i < THUMBS; i++) {
    if (thumbs[i].state && !strcmp(thumbs[i].key, key)) { thumbs[i].used = frame_number; return &thumbs[i]; }
    if (!thumbs[i].state && !free_slot) free_slot = &thumbs[i];
    if (thumbs[i].state && thumbs[i].state != 1 && thumbs[i].used < frame_number - 1 && (!oldest || thumbs[i].used < oldest->used)) oldest = &thumbs[i];
  }
  if (thumbs_fetching() >= 3) return NULL;
  if (!free_slot && oldest) { thumb_release(env, oldest, true); free_slot = oldest; }
  if (!free_slot) return NULL;
  char path[96];
  snprintf(path, sizeof(path), "/v1/clip-file?key=%s&kind=thumb", key);
  free_slot->job = request(path, NULL);
  if (!free_slot->job) return NULL;
  snprintf(free_slot->key, sizeof(free_slot->key), "%s", key);
  free_slot->state = 1, free_slot->used = frame_number;
  return free_slot;
}
static void thumbs_poll(tenv* env) {
  for (int i = 0; i < THUMBS; i++) {
    struct thumb* t = &thumbs[i];
    int status = 0;
    char* body = NULL;
    size_t length = 0;
    if (t->state != 1 || !finished(&t->job, &status, &body, &length)) continue;
    int w = 0, h = 0, channels = 0;
    uint8_t* pixels = status == 200 && body ? stbi_load_from_memory((const uint8_t*)body, (int)length, &w, &h, &channels, 4) : NULL;
    free(body);
    if (pixels) {
      t->tex = create_texture_from_pixels(env->ctx, pixels, w, h);
      stbi_image_free(pixels);
      if (t->tex) t->set = igImplVulkan_AddTexture(env->usr->r->linear_sampler, t->tex->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      t->width = w, t->height = h;
    }
    t->state = t->set ? 2 : -1;
  }
}
// The picture filling the box (cut to its shape), or a dark box while it loads.
static void draw_thumb(tenv* env, ImDrawList* draw, const char* key, ImVec2 low, ImVec2 high) {
  ImDrawList_AddRectFilled(draw, low, high, 0xff161210, 6, 0);
  struct thumb* t = thumb_for(env, key);
  if (!t || t->state != 2) return;
  float box = (high.x - low.x) / fmaxf(1, high.y - low.y), picture = (float)t->width / fmaxf(1, (float)t->height);
  ImVec2 uv0 = {0, 0}, uv1 = {1, 1};
  if (picture > box) { float cut = (1 - box / picture) * .5f; uv0.x = cut, uv1.x = 1 - cut; }
  else { float cut = (1 - picture / box) * .5f; uv0.y = cut, uv1.y = 1 - cut; }
  ImDrawList_AddImageRounded(draw, (ImTextureRef){NULL, (ImTextureID)t->set}, low, high, uv0, uv1, 0xffffffff, 6, 0);
}

// ---- The Repository --------------------------------------------------------------------------------------------
typedef struct clip_repository_state {
  unsigned owner,uploaded_revision;
  int tab;     // 0 Trending, 1 New, 2 Top Clips, 3 My Uploads
  int period;  // Top Clips: 0 this week, 1 this month, 2 all time
  char search[64], asked_search[64];
  clip_item* items;
  int capacity;
  int count, total, used, limit_clips;
  long long used_bytes, limit_bytes;
  bool loaded, failed, more;
  social_https_job* job;
  double asked_at, typed_at;
  bool stale;
} clip_repository_state;
static clip_repository_state public_repo={.stale=true},uploads_repo={.tab=3,.stale=true};
static clip_repository_state* active_repo=&public_repo;
#define repo (*active_repo)

static void repo_ask(bool more) {
  forget(&repo.job);
  char query[64] = "", path[256];
  mg_url_encode(repo.search, strlen(repo.search), query, sizeof(query));
  static const char* sorts[] = {"trending", "new", "top", "new"};
  static const char* periods[] = {"week", "month", "all"};
  // The period is Top Clips' own: Trending is always the last week (the server's rule), New every clip there is.
  const char* period = repo.tab == 2 ? periods[repo.period] : repo.tab == 1 ? "all" : "week";
  unsigned self = ui_social_self_id();
  if (repo.tab == 3 && !self) repo.tab = 0;
  if (repo.tab == 3) snprintf(path, sizeof(path), "/v1/clips?sort=new&owner=%u&offset=%d&limit=%d&q=%s", self, more ? repo.count : 0, CLIP_PAGE, query);
  else snprintf(path, sizeof(path), "/v1/clips?sort=%s&period=%s&offset=%d&limit=%d&q=%s", sorts[repo.tab], period, more ? repo.count : 0, CLIP_PAGE, query);
  repo.job = request(path, NULL);
  repo.more = more;
  repo.asked_at = igGetTime();
  snprintf(repo.asked_search, sizeof(repo.asked_search), "%s", repo.search);
  repo.stale = false;
}
static void repo_poll(void) {
  int status = 0;
  char* body = NULL;
  size_t length = 0;
  if (!finished(&repo.job, &status, &body, &length)) return;
  if (status == 200 && body) {
    struct mg_str json = mg_str_n(body, length);
    if (!repo.more) repo.count = 0;
    for (int i = 0;; i++) {
      char path[32];
      snprintf(path, sizeof(path), "$.clips[%d]", i);
      struct mg_str item = mg_json_get_tok(json, path);
      if (!item.len) break;
      if (repo.count == repo.capacity) {
        int capacity = repo.capacity ? repo.capacity * 2 : 64;
        clip_item* grown = realloc(repo.items, sizeof(clip_item) * (size_t)capacity);
        if (!grown) break;
        repo.items = grown, repo.capacity = capacity;
      }
      clip_item* c = &repo.items[repo.count];
      parse_clip(item, c);
      // A clip uploaded between two pages moves the rest down by one: the one already shown is not added twice.
      bool there = false;
      for (int k = 0; k < repo.count && !there; k++) there = !strcmp(repo.items[k].key, c->key);
      if (!there) repo.count++;
    }
    repo.total = (int)json_number(json, "$.total");
    repo.used = (int)json_number(json, "$.used");
    repo.used_bytes = (long long)json_number(json, "$.usedBytes");
    repo.limit_clips = (int)json_number(json, "$.limits.clips");
    repo.limit_bytes = (long long)json_number(json, "$.limits.bytes");
    repo.loaded = true, repo.failed = false;
    // The player's whole list of uploads, unsearched: what this PC remembers uploading but the server no longer has
    // was deleted (here, on the website or by an admin), and My Clips may upload it again.
    if (repo.tab == 3 && !repo.asked_search[0] && repo.count >= repo.total) {
      static char keys[256][16];
      int known = clip_upload_keys(keys, 256);
      for (int k = 0; k < known; k++) {
        bool there = false;
        for (int i = 0; i < repo.count && !there; i++) there = !strcmp(repo.items[i].key, keys[k]);
        if (!there) clip_upload_forget(keys[k]);
      }
    }
  } else repo.failed = true;
  free(body);
}

// A row of buttons, centred: the chosen one lit. Returns the one clicked, -1 for none.
// New clips (2026-11-23): opening the Repository marks every clip seen at once (mark_seen), so nothing inside it showed
// which were new. The point a visit started from is kept (clip_visit_seen): the New tab carries the number of clips
// newer than it and each such card a NEW mark, for the whole visit; the counts on the way in (the Social toolbar's clip
// button, the Community menu) clear as before.
static long long clip_visit_seen;static int clip_visit_frame=-10;
static long long clip_seen_now(void);static int clip_unseen_since(long long since);
static int choice_row_counts(const char* id, const char* const* labels, int count, int chosen, const int* counts);
static int choice_row(const char* id, const char* const* labels, int count, int chosen) { return choice_row_counts(id, labels, count, chosen, NULL); }
static int choice_row_counts(const char* id, const char* const* labels, int count, int chosen, const int* counts) {
  ImGuiStyle* style = igGetStyle();
  float total = 0;
  for (int i = 0; i < count; i++) { ImVec2 s; igCalcTextSize(&s, labels[i], NULL, true, -1); total += s.x + style->FramePadding.x * 2 + 18 + (i ? style->ItemSpacing.x : 0); }
  ImVec2 room;
  igGetContentRegionAvail(&room);
  igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - total) * .5f));
  int clicked = -1;
  igPushID_Str(id);
  for (int i = 0; i < count; i++) {
    if (i) igSameLine(0, -1);
    bool lit = i == chosen;
    if (lit) { igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.2f, .48f, .9f, .8f}); igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){.25f, .55f, .95f, .9f}); }
    ImVec2 s;
    igCalcTextSize(&s, labels[i], NULL, true, -1);
    igPushID_Int(i);
    if (igButton(labels[i], (ImVec2){s.x + style->FramePadding.x * 2 + 18, 0})) clicked = i;
    if (counts && counts[i] > 0) { ImVec2 lo, hi; igGetItemRectMin(&lo); igGetItemRectMax(&hi); ui_social_bubble(hi.x - 2, lo.y + 2, counts[i]); }
    igPopID();
    if (lit) igPopStyleColor(2);
  }
  igPopID();
  return clicked;
}

static char personal_action_key[12];static int personal_action;
static void personal_upload_action(const char* key,int action){ui_clip_open(key);snprintf(personal_action_key,sizeof(personal_action_key),"%s",key);personal_action=action;}
static void draw_card(tenv* env, const clip_item* c, float width,bool personal) {
  ImDrawList* draw = igGetWindowDrawList();
  ImVec2 at;
  igGetCursorScreenPos(&at);
  float picture = width * 9 / 16, line = igGetTextLineHeight(), height = picture + line * 3 + 18;
  igPushID_Str(c->key);
  if(personal)igSetNextItemAllowOverlap();
  bool clicked = igInvisibleButton("##clip_card", (ImVec2){width, height}, 0), hovered = igIsItemHovered(0);
  igPopID();
  ImDrawList_AddRectFilled(draw, at, (ImVec2){at.x + width, at.y + height}, hovered ? 0xff3a2e24 : 0xff2b221b, 8, 0);
  ImDrawList_AddRect(draw, at, (ImVec2){at.x + width, at.y + height}, hovered ? 0xffffb060 : 0x40ffffff, 8, 0, 1);
  ImVec2 low = {at.x + 1, at.y + 1}, high = {at.x + width - 1, at.y + picture};
  draw_thumb(env, draw, c->key, low, high);
  char text[96];
  // The length in the bottom right corner; 60 FPS and who sees it (the player's own) on top.
  clip_time(c->seconds, text, sizeof(text));
  ImVec2 s;
  igCalcTextSize(&s, text, NULL, false, -1);
  ImDrawList_AddRectFilled(draw, (ImVec2){high.x - s.x - 12, high.y - s.y - 8}, (ImVec2){high.x - 4, high.y - 4}, 0xc0000000, 4, 0);
  ImDrawList_AddText_Vec2(draw, (ImVec2){high.x - s.x - 8, high.y - s.y - 6}, 0xffffffff, text, NULL);
  if (c->fps >= 50 && !personal) {
    igCalcTextSize(&s, "60 FPS", NULL, false, -1);
    ImDrawList_AddRectFilled(draw, (ImVec2){high.x - s.x - 12, low.y + 4}, (ImVec2){high.x - 4, low.y + s.y + 8}, 0xd0ffa73b, 4, 0);
    ImDrawList_AddText_Vec2(draw, (ImVec2){high.x - s.x - 8, low.y + 6}, 0xffffffff, "60 FPS", NULL);
  }
  // New since this visit began (clip_visit_seen).
  if (!personal && clip_visit_seen > 0 && c->created > clip_visit_seen) {
    const char* fresh_label = LocalizeText("TEXT_CLIP_NEW_MARK");
    igCalcTextSize(&s, fresh_label, NULL, false, -1);
    ImDrawList_AddRectFilled(draw, (ImVec2){low.x + 4, high.y - s.y - 8}, (ImVec2){low.x + s.x + 12, high.y - 4}, 0xff2f34e0, 4, 0);
    ImDrawList_AddText_Vec2(draw, (ImVec2){low.x + 8, high.y - s.y - 6}, 0xffffffff, fresh_label, NULL);
  }
  if (c->visibility) {
    const char* who = LocalizeText(c->visibility == 1 ? "TEXT_CLIP_UNLISTED" : "TEXT_CLIP_PRIVATE");
    igCalcTextSize(&s, who, NULL, false, -1);
    ImDrawList_AddRectFilled(draw, (ImVec2){low.x + 4, low.y + 4}, (ImVec2){low.x + s.x + 12, low.y + s.y + 8}, 0xd042a1ff, 4, 0);
    ImDrawList_AddText_Vec2(draw, (ImVec2){low.x + 8, low.y + 6}, 0xff061218, who, NULL);
  }
  if (hovered) ImDrawList_AddText_FontPtr(draw, igGetFont(), igGetFontSize() * 2.2f, (ImVec2){(low.x + high.x) * .5f - igGetFontSize() * .8f, (low.y + high.y) * .5f - igGetFontSize()}, 0xe0ffffff, ICON_PLAY, NULL, 0, NULL);
  // Title, who and when, then votes, views and comments.
  float x = at.x + 10, y = at.y + picture + 6;
  ImDrawList_PushClipRect(draw, (ImVec2){at.x, y}, (ImVec2){at.x + width - 8, at.y + height}, true);
  ImDrawList_AddText_Vec2(draw, (ImVec2){x, y}, 0xffffffff, c->title, NULL);
  char when[48];
  ago(c->created, when, sizeof(when));
  snprintf(text, sizeof(text), "%s  ·  %s", c->owner_name, when);
  ImDrawList_AddText_Vec2(draw, (ImVec2){x, y + line + 3}, 0xffb0a89c, text, NULL);
  int net = c->up - c->down;
  snprintf(text, sizeof(text), "%s %d", net >= 0 ? "\xe2\x96\xb2" : "\xe2\x96\xbc", net);
  ImDrawList_AddText_Vec2(draw, (ImVec2){x, y + line * 2 + 6}, net > 0 ? 0xff73d95c : net < 0 ? 0xff776bff : 0xffc8c0b8, text, NULL);
  igCalcTextSize(&s, text, NULL, false, -1);
  x += s.x + 16;
  snprintf(text, sizeof(text), ICON_EYE " %d", c->views);
  ImDrawList_AddText_Vec2(draw, (ImVec2){x, y + line * 2 + 6}, 0xffc8c0b8, text, NULL);
  igCalcTextSize(&s, text, NULL, false, -1);
  x += s.x + 16;
  snprintf(text, sizeof(text), ICON_BUBBLE " %d", c->comments);
  ImDrawList_AddText_Vec2(draw, (ImVec2){x, y + line * 2 + 6}, 0xffc8c0b8, text, NULL);
  ImDrawList_PopClipRect(draw);
  bool menu_hover=false;
  if(personal){float side=igGetFrameHeight();ImVec2 pos={high.x-side-6,low.y+6},mouse=igGetIO_Nil()->MousePos;menu_hover=mouse.x>=pos.x&&mouse.x<=pos.x+side&&mouse.y>=pos.y&&mouse.y<=pos.y+side;
   igPushID_Str(c->key);ImVec2 cursor;igGetCursorScreenPos(&cursor);if(igIsMouseHoveringRect(at,(ImVec2){at.x+width,at.y+height},true)&&igIsWindowHovered(ImGuiHoveredFlags_ChildWindows)){igSetCursorScreenPos(pos);if(igButton("##uploaded_clip_menu",(ImVec2){side,side}))igOpenPopup_Str("##uploaded_actions",0);for(int dot=-1;dot<=1;dot++)ImDrawList_AddCircleFilled(draw,(ImVec2){pos.x+side*.5f,pos.y+side*.5f+dot*5},1.6f,0xffffffff,12);}
   if(igBeginPopup("##uploaded_actions",0)){if(igSelectable_Bool(ICON_PLAY "  Open clip",false,0,(ImVec2){180,0}))ui_clip_open(c->key);if(igSelectable_Bool(ICON_COG "  Manage upload",false,0,(ImVec2){180,0}))personal_upload_action(c->key,1);igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.45f,.45f,1});if(igSelectable_Bool(ICON_TRASH "  Delete upload",false,0,(ImVec2){180,0}))personal_upload_action(c->key,2);igPopStyleColor(1);igEndPopup();}igSetCursorScreenPos(cursor);igPopID();
  }
  if (hovered&&!menu_hover) { igSetMouseCursor(ImGuiMouseCursor_Hand); ui_clip_preview_hover(NULL, c->key); }
  if (clicked&&!menu_hover) ui_clip_open(c->key);
}

static void mark_seen(void);
// A short tour of the Repository when a tour led here (ui/tour.c: Social's Clips button, the boards' Clip Repository).
static const tour_step clips_tour[] = {
  {"tabs", "TEXT_TOUR_CLIPS_TABS", "TEXT_TOUR_CLIPS_TABS_BODY", {"clips.tabs"}},
  {"search", "TEXT_TOUR_CLIPS_SEARCH", "TEXT_TOUR_CLIPS_SEARCH_BODY", {"clips.search"}},
  {"grid", "TEXT_TOUR_CLIPS_GRID", "TEXT_TOUR_CLIPS_GRID_BODY", {"clips.grid"}},
};
static void clip_repository_content(tenv* env,bool my_uploads) {
 if(!my_uploads)tour_offer_sub("sub_clips",clips_tour,(int)(sizeof(clips_tour)/sizeof(clips_tour[0])),false,true);
 unsigned owner=ui_social_self_id();if(repo.owner!=owner){forget(&repo.job);repo.owner=owner;repo.count=0;repo.loaded=false;repo.stale=true;}
  if(my_uploads&&repo.tab!=3){forget(&repo.job);repo.tab=3;repo.count=0;repo.loaded=false;repo.stale=true;}
  repo_poll();
  if(!my_uploads){if(clip_visit_frame<igGetFrameCount()-2)clip_visit_seen=clip_seen_now();clip_visit_frame=igGetFrameCount();mark_seen();}
  bool signed_in = ui_social_self_id() != 0;
  // Asked again when what is shown changes, a little after typing stops, once a minute, and when an upload finished.
  if (strcmp(repo.search, repo.asked_search) && igGetTime() - repo.typed_at > .4) repo.stale = true;
  {
    unsigned revision=clip_upload_revision();
    if(revision!=repo.uploaded_revision){repo.uploaded_revision=revision;repo.stale=true;}
  }
  if (!repo.job && (repo.stale || igGetTime() - repo.asked_at > 60)) repo_ask(false);
  if(!my_uploads){
    ImFont* bold = env->usr->imgui_data.regular_font_bold[env->usr->usrs.ui_font_size];
    if (bold) igPushFont(bold, bold->LegacySize * 1.3f);
    char heading[96];
    snprintf(heading, sizeof(heading), ICON_FIRE "  %s", LocalizeText("TEXT_CLIP_REPOSITORY"));
    centred_text(heading, (ImVec4){1, .62f, .45f, 1});
    if (bold) igPopFont();
    centred_text(LocalizeText("TEXT_CLIP_REPOSITORY_HINT"), (ImVec4){.65f, .7f, .75f, 1});
  }
  igSpacing();
  if(!my_uploads){
  const char* tabs[4] = {LocalizeText("TEXT_CLIP_TAB_TRENDING"), LocalizeText("TEXT_CLIP_TAB_NEW"), LocalizeText("TEXT_CLIP_TAB_TOP"), LocalizeText("TEXT_CLIP_TAB_MINE")};
  tour_area_begin();
  int tab_counts[4] = {0, my_uploads ? 0 : clip_unseen_since(clip_visit_seen), 0, 0};
  int tab = choice_row_counts("##clip_tabs", tabs, signed_in ? 4 : 3, repo.tab, tab_counts);
  tour_area_end("clips.tabs");
  if (tab >= 0 && tab != repo.tab) { repo.tab = tab; repo.count = 0; repo.loaded = false; repo.stale = true; }
  }
  if (!my_uploads && repo.tab == 2) {
    const char* periods[3] = {LocalizeText("TEXT_TOP_SCORES_WEEK"), LocalizeText("TEXT_TOP_SCORES_MONTH"), LocalizeText("TEXT_CLAN_PERIOD_ALL")};
    int period = choice_row("##clip_periods", periods, 3, repo.period);
    if (period >= 0 && period != repo.period) { repo.period = period; repo.count = 0; repo.loaded = false; repo.stale = true; }
  }
  {
    ImVec2 room;
    igGetContentRegionAvail(&room);
    float width = fminf(room.x, 420);
    igSetCursorPosX(igGetCursorPosX() + (room.x - width) * .5f);
    igSetNextItemWidth(width);
    if (igInputTextWithHint("##clip_search", LocalizeText("TEXT_CLIP_SEARCH_HINT"), repo.search, sizeof(repo.search), 0, NULL, NULL)) repo.typed_at = igGetTime();
    tour_target("clips.search");
  }
  if (repo.tab == 3 && repo.loaded) {
    char line[160], used[24], most[24];
    size_words(repo.used_bytes, used, sizeof(used));
    size_words(repo.limit_bytes, most, sizeof(most));
    if (repo.limit_clips) snprintf(line, sizeof(line), LocalizeText("TEXT_CLIP_USAGE"), repo.used, repo.limit_clips, used, most);
    else snprintf(line, sizeof(line), "%s", LocalizeText("TEXT_CLIP_VERIFY_UPLOAD"));
    centred_text(line, (ImVec4){.65f, .7f, .75f, 1});
  }
  igSpacing();
  if (ui_social_begin_child("##clip_grid", (ImVec2){0, 0}, 0, 0)) {
    if (repo.failed && !repo.count) {
      igDummy((ImVec2){0, 30});
      centred_text(LocalizeText("TEXT_CLIP_UNAVAILABLE"), (ImVec4){1, .45f, .45f, 1});
    } else if (!repo.loaded) {
      igDummy((ImVec2){0, 30});
      centred_text(LocalizeText("TEXT_UPDATING_0A4E0B71"), (ImVec4){.65f, .7f, .75f, 1});
    } else if (!repo.count) {
      igDummy((ImVec2){0, 40});
      centred_text(LocalizeText(repo.tab == 3 ? "TEXT_CLIP_NONE_MINE" : "TEXT_CLIP_NONE"), (ImVec4){1, 1, 1, 1});
      centred_text(LocalizeText(repo.tab == 3 ? "TEXT_CLIP_NONE_MINE_HINT" : "TEXT_CLIP_NONE_HINT"), (ImVec4){.65f, .7f, .75f, 1});
    } else {
      ImVec2 room;
      igGetContentRegionAvail(&room);
      float gap = 12;
      int columns = (int)fmaxf(1, floorf((room.x + gap) / (230 + gap)));
      float width = (room.x - gap * (columns - 1)) / columns;
      ImVec2 start;
      igGetCursorScreenPos(&start);
      float card_h = width * 9 / 16 + igGetTextLineHeight() * 3 + 18;
      for (int i = 0; i < repo.count; i++) {
        int row = i / columns, column = i % columns;
        igSetCursorScreenPos((ImVec2){start.x + column * (width + gap), start.y + row * (card_h + gap)});
        draw_card(env, &repo.items[i], width,my_uploads);
      }
      igSetCursorScreenPos((ImVec2){start.x, start.y + ((repo.count - 1) / columns + 1) * (card_h + gap)});
      igDummy((ImVec2){0, 0});
      if (repo.count < repo.total) {
        const char* more = LocalizeText("TEXT_LOAD_MORE");
        igGetContentRegionAvail(&room);
        igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - 160) * .5f));
        igBeginDisabled(repo.job != NULL);
        if (igButton(more, (ImVec2){160, 0})) repo_ask(true);
        igEndDisabled();
      }
    }
  }
  igEndChild();
  tour_target("clips.grid");
}

void ui_clip_repository(tenv* env){clip_repository_content(env,false);}
void ui_clip_my_uploads(tenv* env){
 if(!ui_social_self_id()){centred_text(LocalizeText("TEXT_CLIP_LIBRARY_SIGN_IN"),(ImVec4){.7f,.75f,.8f,1});return;}
 clip_repository_state* previous=active_repo;active_repo=&uploads_repo;clip_repository_content(env,true);active_repo=previous;
}

// ---- A clip's window -----------------------------------------------------------------------------------------
static struct {
  bool open, loaded, failed;
  char key[12];
  clip_item clip;
  clip_comment comments[CLIP_COMMENTS];
  int comment_count;
  social_https_job *detail_job, *action_job, *views_job;
  char deferred_action[1400],error[192];
  // The video: fetched into the cache, then played.
  int video;  // 0 to fetch, 1 fetching, 2 playing, -1 failed
  clip_viewer* viewer;
  VkDescriptorSet viewer_set;
  float volume, volume_before_mute;
  double controls_until;  // the controls over the picture show until then (they hide while it plays untouched)
  bool scrubbing, fullscreen;
  // What the player is typing or changing.
  char comment[SOCIAL_TEXT], edit[SOCIAL_TEXT], title[84], report[104];
  unsigned editing;
  // Replying: the comment answered, its thread, what is typed; and the threads whose replies show.
  char reply[SOCIAL_TEXT];
  unsigned replying, reply_thread, open_threads[32];
  bool reply_focus;
  int visibility;
  bool comments_off, reporting;
  bool ask_settings, ask_delete, ask_views, closing_viewer;
  // Who viewed it (its owner and the admins).
  struct { unsigned user; char name[64]; int source; long long at; } views[200];
  int view_count, views_total, by_source[5];
  bool views_loaded;
} view = {.volume = .8f};

static void cache_path(const char* key, char* out, size_t size) { snprintf(out, size, CLIP_CACHE "/%s.mp4", key); }
// The cache kept under its size: the clips watched longest ago go.
static void cache_trim(void) {
  WIN32_FIND_DATAA found;
  HANDLE search = FindFirstFileA(CLIP_CACHE "/*.mp4", &found);
  if (search == INVALID_HANDLE_VALUE) return;
  struct { char name[64]; long long bytes; unsigned long long at; } files[256];
  int count = 0;
  long long total = 0;
  do {
    if (count >= 256) break;
    snprintf(files[count].name, sizeof(files[count].name), "%s", found.cFileName);
    files[count].bytes = (long long)found.nFileSizeHigh << 32 | found.nFileSizeLow;
    files[count].at = (unsigned long long)found.ftLastWriteTime.dwHighDateTime << 32 | found.ftLastWriteTime.dwLowDateTime;
    total += files[count++].bytes;
  } while (FindNextFileA(search, &found));
  FindClose(search);
  // A clip not watched for a week goes (watching one again keeps it a week more).
  FILETIME now_file;
  GetSystemTimeAsFileTime(&now_file);
  unsigned long long now_at = (unsigned long long)now_file.dwHighDateTime << 32 | now_file.dwLowDateTime, week = 7ull * 86400 * 10000000;
  for (int i = 0; i < count; i++)
    if (now_at > files[i].at && now_at - files[i].at > week && strncmp(files[i].name, view.key, strlen(view.key))) {
      char path[128];
      snprintf(path, sizeof(path), CLIP_CACHE "/%s", files[i].name);
      remove(path);
      total -= files[i].bytes;
      files[i].bytes = -1;
    }
  while (total > CLIP_CACHE_BYTES) {
    int oldest = -1;
    for (int i = 0; i < count; i++)
      if (files[i].bytes >= 0 && (oldest < 0 || files[i].at < files[oldest].at)) oldest = i;
    if (oldest < 0 || !strncmp(files[oldest].name, view.key, strlen(view.key))) break;
    char path[128];
    snprintf(path, sizeof(path), CLIP_CACHE "/%s", files[oldest].name);
    remove(path);
    total -= files[oldest].bytes;
    files[oldest].bytes = -1;
  }
}

static void parse_detail(const char* body, size_t length) {
  struct mg_str json = mg_str_n(body, length);
  struct mg_str clip = mg_json_get_tok(json, "$.clip");
  if (clip.len) parse_clip(clip, &view.clip);
  view.comment_count = 0;
  for (int i = 0; view.comment_count < CLIP_COMMENTS; i++) {
    char path[32];
    snprintf(path, sizeof(path), "$.comments[%d]", i);
    struct mg_str item = mg_json_get_tok(json, path);
    if (!item.len) break;
    clip_comment* c = &view.comments[view.comment_count++];
    memset(c, 0, sizeof(*c));
    c->id = (unsigned)json_number(item, "$.id");
    c->author = (unsigned)json_number(item, "$.author");
    c->sticker = (unsigned)json_number(item, "$.sticker");
    c->created = (long long)json_number(item, "$.created");
    c->edited = (long long)json_number(item, "$.edited");
    json_text(item, "$.authorName", c->author_name, sizeof(c->author_name));
    json_text(item, "$.text", c->text, sizeof(c->text));
    c->censor_count = social_parse_censor(item, c->text, c->censor, SOCIAL_CENSORED);
    c->pinned = json_flag(item, "$.pinned");
    c->creator_heart = json_flag(item, "$.creatorHeart");
    c->can_edit = json_flag(item, "$.canEdit");
    c->can_delete = json_flag(item, "$.canDelete");
    c->reply = (unsigned)json_number(item, "$.reply");
    c->replies = (unsigned)json_number(item, "$.replies");
    json_text(item, "$.replyToName", c->reply_to_name, sizeof(c->reply_to_name));
    json_text(item, "$.lang", c->lang, sizeof(c->lang));
    ui_social_comment_reactions_read(item.buf, item.len, &c->reactions);
  }
  // The clan emojis and stickers its comments hold (asked for with emoji=1).
  ui_social_comment_extras(body, length);
  // The card in the Repository follows.
  for (int i = 0; i < repo.count; i++)
    if (!strcmp(repo.items[i].key, view.clip.key)) repo.items[i] = view.clip;
}
static void close_viewer(tenv* env) {
  if (view.viewer_set) { vkDeviceWaitIdle(env->ctx->device); igImplVulkan_RemoveTexture(view.viewer_set); view.viewer_set = 0; }
  if (view.viewer) { clip_viewer_close(env->ctx, view.viewer); view.viewer = NULL; }
}
void ui_clip_open(const char* key) {
 personal_action=0;
  if (!key || strlen(key) != 11) return;
  view.closing_viewer = view.open && strcmp(view.key, key);  // another clip: the one playing stops first
  if (view.open && !strcmp(view.key, key)) return;
  forget(&view.detail_job);
  forget(&view.action_job);
  view.deferred_action[0]=0;
  forget(&view.views_job);
  snprintf(view.key, sizeof(view.key), "%s", key);
  view.open = true, view.loaded = view.failed = false, view.comment_count = 0, view.error[0] = 0;
  view.video = 0, view.reporting = view.fullscreen = view.scrubbing = false, view.editing = 0, view.comment[0] = 0, view.replying = view.reply_thread = 0, view.reply[0] = 0;
  memset(view.open_threads, 0, sizeof(view.open_threads));
  view.controls_until = igGetTime() + 3;
  cache_trim();
  char path[64];
  snprintf(path, sizeof(path), "/v1/clip?key=%s&view=1&emoji=1&censor=1", key);
  view.detail_job = request(path, NULL);
}
// A clip by its number (a notification about it carries that): its owner's own.
void ui_clip_open_id(unsigned id) {
  if (!id) return;
  view.closing_viewer = view.open;
  forget(&view.detail_job);
  forget(&view.action_job);
  view.deferred_action[0]=0;
  forget(&view.views_job);
  view.key[0] = 0;
  view.open = true, view.loaded = view.failed = false, view.comment_count = 0, view.error[0] = 0;
  view.video = 0, view.reporting = view.fullscreen = view.scrubbing = false, view.editing = 0, view.comment[0] = 0, view.replying = view.reply_thread = 0, view.reply[0] = 0;
  memset(view.open_threads, 0, sizeof(view.open_threads));
  view.controls_until = igGetTime() + 3;
  char path[64];
  snprintf(path, sizeof(path), "/v1/clip?id=%u&view=1&emoji=1&censor=1", id);
  view.detail_job = request(path, NULL);
}
static struct {
  struct { char key[12],text[SOCIAL_TEXT+16]; unsigned sticker, author, id, parent, thread; time_t created; } rows[16];
  size_t count;
  social_https_job* job;
} pending_comments;
static struct { unsigned server,local; } clip_post_rows[128];
static size_t next_clip_post_row;
static unsigned clip_local_id=0x80000000u;

static unsigned clip_post_row(unsigned id){
  for(size_t i=0;i<sizeof(clip_post_rows)/sizeof(clip_post_rows[0]);i++)
    if(clip_post_rows[i].server==id)return clip_post_rows[i].local;
  return id;
}

static void act(const char* action, const char* extra) {
  if (view.action_job||view.deferred_action[0]) return;
  char body[1400];
  snprintf(body, sizeof(body), "{\"action\":\"%s\",\"key\":\"%s\"%s%s}", action, view.key, extra && extra[0] ? "," : "", extra ? extra : "");
  if(pending_comments.job)snprintf(view.deferred_action,sizeof(view.deferred_action),"%s",body);
  else view.action_job=request("/v1/clips/action?emoji=1&censor=1",body);
}
// A JSON string's characters, escaped.
static void escape(const char* text, char* out, size_t size) {
  size_t o = 0;
  for (const unsigned char* c = (const unsigned char*)text; *c && o + 7 < size; c++) {
    if (*c == '"' || *c == '\\') out[o++] = '\\', out[o++] = (char)*c;
    else if (*c == '\n') out[o++] = '\\', out[o++] = 'n';
    else if (*c < 32) continue;
    else out[o++] = (char)*c;
  }
  out[o] = 0;
}
// parent: the comment answered (0: a top comment), thread: its thread's top comment.
static bool send_comment(const char* text,unsigned sticker,unsigned parent,unsigned thread) {
  if(pending_comments.count>=sizeof(pending_comments.rows)/sizeof(pending_comments.rows[0]))return false;
  size_t i=pending_comments.count++;
  pending_comments.rows[i].parent=parent;
  pending_comments.rows[i].thread=thread;
  snprintf(pending_comments.rows[i].text,sizeof(pending_comments.rows[i].text),"%s",text);
  snprintf(pending_comments.rows[i].key,sizeof(pending_comments.rows[i].key),"%s",view.key);
  pending_comments.rows[i].sticker=sticker;
  pending_comments.rows[i].author=ui_social_self_id();
  pending_comments.rows[i].id=++clip_local_id;
  pending_comments.rows[i].created=time(NULL);
  return true;
}

static void pop_pending_comment(void) {
  pending_comments.count--;
  memmove(pending_comments.rows,pending_comments.rows+1,
      pending_comments.count*sizeof(pending_comments.rows[0]));
}

static void poll_pending_comments(void) {
  unsigned author=ui_social_self_id();
  if(!author)return;
  if(!pending_comments.count&&!view.deferred_action[0])return;
  if(pending_comments.count&&pending_comments.rows[0].author!=author){
    forget(&pending_comments.job);
    while(pending_comments.count&&pending_comments.rows[0].author!=author)pop_pending_comment();
    return;
  }
  if(pending_comments.job){
    int status;
    char* body;
    size_t length;
    if(!finished(&pending_comments.job,&status,&body,&length))return;
    if(status==200&&body){
      unsigned id=(unsigned)json_number(mg_str_n(body,length),"$.sentComment");
      if(id){
        size_t i=next_clip_post_row++%(sizeof(clip_post_rows)/sizeof(clip_post_rows[0]));
        clip_post_rows[i].server=id;
        clip_post_rows[i].local=pending_comments.rows[0].id;
      }
      if(view.open&&!strcmp(view.key,pending_comments.rows[0].key)){
        forget(&view.detail_job);
        parse_detail(body,length);
        view.loaded=true;
        view.failed=false;
      }
    }else{
      char words[192];
      error_words(body,length,status,words,sizeof(words));
      ui_social_notify(words,true);
    }
    free(body);
    pop_pending_comment();
  }
  if(view.action_job)return;
  if(view.deferred_action[0]){
    if(view.open)view.action_job=request("/v1/clips/action?emoji=1&censor=1",view.deferred_action);
    view.deferred_action[0]=0;
    if(view.action_job)return;
  }
  if(!pending_comments.count||pending_comments.rows[0].author!=author)return;
  char escaped[1250],body[1400];
  escape(pending_comments.rows[0].text,escaped,sizeof(escaped));
  // "comment" only on a reply: an older backend posts it as a top comment.
  char parent[32]="";
  if(pending_comments.rows[0].parent)snprintf(parent,sizeof(parent),",\"comment\":%u",pending_comments.rows[0].parent);
  snprintf(body,sizeof(body),"{\"action\":\"comment\",\"key\":\"%s\",\"text\":\"%s\",\"sticker\":%u%s}",
      pending_comments.rows[0].key,escaped,pending_comments.rows[0].sticker,parent);
  pending_comments.job=request("/v1/clips/action?emoji=1&censor=1",body);
  if(!pending_comments.job){
    char words[192];
    error_words(NULL,0,0,words,sizeof(words));
    ui_social_notify(words,true);
    pop_pending_comment();
  }
}

static void poll_window(tenv* env) {
  int status = 0;
  char* body = NULL;
  size_t length = 0;
  if (finished(&view.detail_job, &status, &body, &length)) {
    if (status == 200 && body) { parse_detail(body, length); view.loaded = true; snprintf(view.key, sizeof(view.key), "%s", view.clip.key); }
    else {
      view.failed = true;
      error_words(body, length, status, view.error, sizeof(view.error));
      // Gone, or made private: the copy kept on this PC goes too, so it cannot be watched from there.
      if (status == 404) {
        char path[96];
        cache_path(view.key, path, sizeof(path));
        remove(path);
        clip_upload_forget(view.key);  // deleted elsewhere: My Clips may upload it again
      }
    }
    free(body);
  }
  if (finished(&view.action_job, &status, &body, &length)) {
    struct mg_str json = mg_str_n(body ? body : "", body ? length : 0);
    if (status == 200 && body && json_flag(json, "$.deleted")) {
      ui_social_notify(LocalizeText("TEXT_CLIP_DELETED"), false);
      clip_upload_forget(view.key);
      view.open = false;
      repo.stale = true;
    } else if (status == 200 && body && json_flag(json, "$.reported")) {
      ui_social_notify(LocalizeText("TEXT_CLIP_REPORTED"), false);
      view.reporting = false, view.report[0] = 0;
    } else if (status == 200 && body) {
      parse_detail(body, length);
    } else {
      char words[192];
      error_words(body, length, status, words, sizeof(words));
      ui_social_notify(words, true);
    }
    free(body);
  }
  if (finished(&view.views_job, &status, &body, &length)) {
    struct mg_str json = mg_str_n(body ? body : "", body ? length : 0);
    view.view_count = 0;
    memset(view.by_source, 0, sizeof(view.by_source));
    if (status == 200 && body) {
      for (int i = 0; view.view_count < 200; i++) {
        char path[32];
        snprintf(path, sizeof(path), "$.views[%d]", i);
        struct mg_str item = mg_json_get_tok(json, path);
        if (!item.len) break;
        view.views[view.view_count].user = (unsigned)json_number(item, "$.user");
        json_text(item, "$.name", view.views[view.view_count].name, sizeof(view.views[0].name));
        view.views[view.view_count].source = (int)json_number(item, "$.source");
        view.views[view.view_count++].at = (long long)json_number(item, "$.at");
      }
      view.views_total = (int)json_number(json, "$.total");
      view.by_source[1] = (int)json_number(json, "$.desktop"), view.by_source[2] = (int)json_number(json, "$.mobile");
      view.by_source[3] = (int)json_number(json, "$.website"), view.by_source[4] = (int)json_number(json, "$.embed");
    }
    view.views_loaded = true;
    free(body);
  }
  // The video: from the cache, or fetched into it.
  if (view.open && view.loaded && view.video == 0) {
    char path[96];
    cache_path(view.key, path, sizeof(path));
    struct stat info;
    if (!stat(path, &info) && info.st_size > 0) {
      _utime(path, NULL);  // watched now: kept longest
#ifdef __ANDROID__
      view.video = 2;
#else
      view.viewer = clip_viewer_open(path);
      view.video = view.viewer ? 2 : -1;
      if (view.viewer) clip_viewer_volume(view.viewer, view.volume);
#endif
    } else {
      CreateDirectoryA("app/res/user", NULL);
      CreateDirectoryA(CLIP_CACHE, NULL);
      char url[512];
      snprintf(url, sizeof(url), "%s/v1/clip-file?key=%s&kind=video", origin(), view.key);
      clip_fetch_cancel();
      if (clip_fetch_start(url, ui_social_token(), path)) view.video = 1;
      else if (clip_fetch_done() < 0) view.video = -1;
    }
  }
  if (view.video == 1) {
    int done = clip_fetch_done();
    if (done == 1) { cache_trim(); view.video = 0; }
    else if (done < 0) view.video = done;
  }
  if (view.viewer) {
    int state = clip_viewer_update(env->ctx, view.viewer);
    if (state == -1) { close_viewer(env); view.video = -1; }
    else if (state == 1 && !view.viewer_set) {
      texture* tex = clip_viewer_texture(view.viewer, NULL, NULL);
      if (tex) view.viewer_set = igImplVulkan_AddTexture(env->usr->r->linear_sampler, tex->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
  }
}

// A button with an icon before its words, in a colour of its own (0 for the usual one).
static bool tinted_button(const char* icon, const char* label, ImVec4 tint, bool tinted) {
  char text[160];
  snprintf(text, sizeof(text), "%s  %s###%s", icon, label, label);
  if (tinted) {
    igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){tint.x * .55f, tint.y * .55f, tint.z * .55f, .9f});
    igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){tint.x * .7f, tint.y * .7f, tint.z * .7f, 1});
    igPushStyleColor_Vec4(ImGuiCol_ButtonActive, (ImVec4){tint.x * .85f, tint.y * .85f, tint.z * .85f, 1});
  }
  ImVec2 s;
  igCalcTextSize(&s, text, NULL, true, -1);
  bool pressed = igButton(text, (ImVec2){s.x + igGetStyle()->FramePadding.x * 2 + 14, 0});
  if (tinted) igPopStyleColor(3);
  return pressed;
}
static float tinted_width(const char* icon, const char* label) {
  char text[160];
  snprintf(text, sizeof(text), "%s  %s", icon, label);
  ImVec2 s;
  igCalcTextSize(&s, text, NULL, false, -1);
  return s.x + igGetStyle()->FramePadding.x * 2 + 14;
}
// An icon button drawn over the picture: a round dark backing, the icon in white.
static bool overlay_icon(const char* id, const char* icon, ImVec2 at, float side) {
  igSetCursorScreenPos(at);
  bool pressed = igInvisibleButton(id, (ImVec2){side, side}, 0), hovered = igIsItemHovered(0);
  ImDrawList* draw = igGetWindowDrawList();
  ImDrawList_AddCircleFilled(draw, (ImVec2){at.x + side * .5f, at.y + side * .5f}, side * .5f, hovered ? 0xc0303030 : 0x80000000, 24);
  ImVec2 s;
  igCalcTextSize(&s, icon, NULL, false, -1);
  ImDrawList_AddText_Vec2(draw, (ImVec2){at.x + (side - s.x) * .5f, at.y + (side - s.y) * .5f}, 0xffffffff, icon, NULL);
  if (hovered) igSetMouseCursor(ImGuiMouseCursor_Hand);
  return pressed;
}

// The picture filling `low`..`high` (its shape kept), with its controls over its bottom like a web player's: play,
// the time, a bar to seek with (the Kill Cam's kills and death marked on it), the volume and full screen; the clip's
// settings behind a cogwheel in its top right corner (its owner and the admins).
static bool* full_screen_raised;  // set again when full screen is left, so it comes to the front next time
static void draw_video(tenv* env, ImVec2 low, ImVec2 high, bool fullscreen) {
  (void)env;
  ImDrawList* draw = igGetWindowDrawList();
  float box_w = high.x - low.x, box_h = high.y - low.y;
  float aspect = view.clip.width > 0 && view.clip.height > 0 ? (float)view.clip.width / view.clip.height : 16.f / 9;
  float w = fminf(box_w, box_h * aspect), h = w / aspect;
  ImVec2 a = {low.x + (box_w - w) * .5f, low.y + (box_h - h) * .5f}, b = {a.x + w, a.y + h};
  ImDrawList_AddRectFilled(draw, low, high, 0xff000000, fullscreen ? 0 : 8, 0);
  bool ready = view.viewer && view.viewer_set;
#ifdef __ANDROID__
  bool native_ready = view.video == 2;
  draw_thumb(env, draw, view.key, a, b);
#endif
  if (ready) ImDrawList_AddImage(draw, (ImTextureRef){NULL, (ImTextureID)view.viewer_set}, a, b, (ImVec2){0, 0}, (ImVec2){1, 1}, 0xffffffff);
  else
#ifdef __ANDROID__
  if (!native_ready)
#endif
  {
    char line[96];
    if (view.video == -2) snprintf(line, sizeof(line), "%s", LocalizeText("TEXT_CLIP_LIMIT_REACHED"));
    else if (view.video == -1) snprintf(line, sizeof(line), "%s", LocalizeText(view.viewer ? "TEXT_CLIP_PLAYER_FAILED" : "TEXT_CLIP_LOAD_FAILED"));
    else snprintf(line, sizeof(line), LocalizeText("TEXT_CLIP_LOADING"), view.video == 1 ? (int)(clip_fetch_progress() * 100) : 100);
    ImVec2 s;
    igCalcTextSize(&s, line, NULL, false, -1);
    ImDrawList_AddText_Vec2(draw, (ImVec2){(low.x + high.x - s.x) * .5f, (low.y + high.y - s.y) * .5f}, view.video < 0 ? 0xff7777ff : 0xffd0d0d0, line, NULL);
  }
  // The whole picture plays and pauses when clicked; the controls show while the mouse moves over it.
  igSetCursorScreenPos(low);
  // Under the controls drawn later over it: they take their own clicks (without this the picture took them all).
  igSetNextItemAllowOverlap();
  bool clicked = igInvisibleButton("##clip_picture", (ImVec2){fmaxf(1, box_w), fmaxf(1, box_h)}, 0);
  bool over = igIsItemHovered(0);
  ImGuiIO* io = igGetIO_Nil();
  if (over && (io->MouseDelta.x != 0 || io->MouseDelta.y != 0)) view.controls_until = igGetTime() + 2.5;
  bool playing = ready && clip_viewer_playing(view.viewer);
  bool controls = !playing || view.scrubbing || igGetTime() < view.controls_until || igIsPopupOpen_Str("##clip_settings", 0);
  if (clicked && ready) clip_viewer_play(view.viewer, !playing);
#ifdef __ANDROID__
  if (clicked && native_ready) {
    char path[96];
    cache_path(view.key, path, sizeof(path));
    android_port_play_clip(path, LocalizeText("TEXT_CLOSE_7D9EB7AC"));
  }
#endif
#ifndef __ANDROID__
  if (igIsItemHovered(0) && igIsMouseDoubleClicked_Nil(0)) view.fullscreen = !view.fullscreen;
#endif
  // Space plays and pauses, F full screen, Escape leaves it; while no text field has the keyboard.
  if (ready && !io->WantTextInput && igIsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) {
    if (igIsKeyPressed_Bool(ImGuiKey_Space, false)) clip_viewer_play(view.viewer, !playing);
    if (igIsKeyPressed_Bool(ImGuiKey_F, false)) view.fullscreen = !view.fullscreen;
  }
  if (view.fullscreen && igIsKeyPressed_Bool(ImGuiKey_Escape, false)) view.fullscreen = false;
  if (!playing && (ready
#ifdef __ANDROID__
      || native_ready
#endif
      ) && !view.scrubbing) {
    float r = fminf(box_w, box_h) * .09f;
    ImVec2 c = {(low.x + high.x) * .5f, (low.y + high.y) * .5f};
    ImDrawList_AddCircleFilled(draw, c, r, 0x90000000, 32);
    ImDrawList_AddTriangleFilled(draw, (ImVec2){c.x - r * .35f, c.y - r * .5f}, (ImVec2){c.x - r * .35f, c.y + r * .5f}, (ImVec2){c.x + r * .55f, c.y}, 0xffffffff);
  }
  float side = igGetFrameHeight() * 1.15f;
  // The cogwheel: the clip's settings, for its owner and the admins.
  if ((view.clip.mine || view.clip.staff) && (controls || !ready)) {
    if (overlay_icon("##clip_cog", ICON_COG, (ImVec2){high.x - side - 10, low.y + 10}, side)) view.ask_settings = true;
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_CLIP_SETTINGS"));
  }
#ifdef __ANDROID__
  igSetCursorScreenPos((ImVec2){low.x, high.y});
  igDummy((ImVec2){0, 0});
  return;
#else
  if (!controls) { igSetCursorScreenPos((ImVec2){low.x, high.y}); igDummy((ImVec2){0, 0}); return; }
  // The bar along the bottom: a shade under it so the white shows on any picture.
  float bar_h = side + 22;
  ImDrawList_AddRectFilledMultiColor(draw, (ImVec2){low.x, high.y - bar_h - 20}, high, 0x00000000, 0x00000000, 0xc0000000, 0xc0000000);
  float y = high.y - side - 8;
  if (overlay_icon("##clip_play", playing ? ICON_PAUSE : ICON_PLAY, (ImVec2){low.x + 10, y}, side) && ready) clip_viewer_play(view.viewer, !playing);
  double length = ready ? clip_viewer_duration(view.viewer) : view.clip.seconds, position = ready ? clip_viewer_position(view.viewer) : 0;
  char now[16], total[16], label[40];
  clip_time((float)position, now, sizeof(now));
  clip_time((float)length, total, sizeof(total));
  snprintf(label, sizeof(label), "%s / %s", now, total);
  ImVec2 ls;
  igCalcTextSize(&ls, label, NULL, false, -1);
  ImDrawList_AddText_Vec2(draw, (ImVec2){low.x + 18 + side, y + (side - ls.y) * .5f}, 0xffffffff, label, NULL);
  // On the right: volume (the icon mutes), its slider, full screen.
  float right = high.x - 10;
  if (overlay_icon("##clip_full", view.fullscreen ? ICON_WINDOWED : ICON_FULLSCREEN, (ImVec2){right - side, y}, side)) view.fullscreen = !view.fullscreen;
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText(view.fullscreen ? "TEXT_CLIP_EXIT_FULLSCREEN" : "TEXT_CLIP_FULLSCREEN"));
  right -= side + 8;
  float volume_w = 80;
  igSetCursorScreenPos((ImVec2){right - volume_w, y + (side - igGetFrameHeight()) * .5f});
  igSetNextItemWidth(volume_w);
  igPushStyleColor_Vec4(ImGuiCol_FrameBg, (ImVec4){1, 1, 1, .15f});
  igPushStyleColor_Vec4(ImGuiCol_SliderGrab, (ImVec4){1, 1, 1, 1});
  if (igSliderFloat("##clip_volume", &view.volume, 0, 1, "", 0) && view.viewer) clip_viewer_volume(view.viewer, view.volume);
  igPopStyleColor(2);
  right -= volume_w + 6;
  if (overlay_icon("##clip_mute", view.volume > 0 ? ICON_VOLUME : ICON_MUTE, (ImVec2){right - side, y}, side)) {
    if (view.volume > 0) view.volume_before_mute = view.volume, view.volume = 0;
    else view.volume = view.volume_before_mute > 0 ? view.volume_before_mute : .8f;
    if (view.viewer) clip_viewer_volume(view.viewer, view.volume);
  }
  // The seek bar, above the buttons, the whole width: drag it to look through the clip.
  float bx0 = low.x + 14, bx1 = high.x - 14, by = y - 10, thick = 5;
  igSetCursorScreenPos((ImVec2){bx0, by - 8});
  igInvisibleButton("##clip_seek", (ImVec2){fmaxf(1, bx1 - bx0), 16}, 0);
  bool seek_hover = igIsItemHovered(0), seek_active = igIsItemActive();
  float fraction = length > 0 ? (float)(position / length) : 0;
  if (seek_active && ready) {
    float f = fminf(1, fmaxf(0, (io->MousePos.x - bx0) / fmaxf(1, bx1 - bx0)));
    clip_viewer_scrub(view.viewer, f * length);
    view.scrubbing = true, fraction = f;
  } else if (view.scrubbing && ready) {
    clip_viewer_scrub_end(view.viewer);
    view.scrubbing = false;
  }
  float grow = seek_hover || seek_active ? 2 : 0;
  ImDrawList_AddRectFilled(draw, (ImVec2){bx0, by - thick * .5f - grow * .5f}, (ImVec2){bx1, by + thick * .5f + grow * .5f}, 0x50ffffff, 3, 0);
  ImDrawList_AddRectFilled(draw, (ImVec2){bx0, by - thick * .5f - grow * .5f}, (ImVec2){bx0 + (bx1 - bx0) * fraction, by + thick * .5f + grow * .5f}, 0xff4a8cff, 3, 0);
  // The marks: gold for a kill, red for the death. Hovered: what and when; clicked: there.
  for (int i = 0; i < view.clip.moment_count && length > 0; i++) {
    float x = bx0 + (bx1 - bx0) * (float)fmin(1, view.clip.moments[i].at / length);
    bool death = view.clip.moments[i].kind == 2;
    ImU32 color = death ? 0xff5a5aff : 0xff4dd3ff;
    float r = 4.5f;
    ImDrawList_AddCircleFilled(draw, (ImVec2){x, by}, r + 1.5f, 0xff000000, 12);
    ImDrawList_AddCircleFilled(draw, (ImVec2){x, by}, r, color, 12);
    if (fabsf(io->MousePos.x - x) <= r + 2 && fabsf(io->MousePos.y - by) <= 9 && !seek_active) {
      char when[16], tip[64];
      clip_time(view.clip.moments[i].at, when, sizeof(when));
      snprintf(tip, sizeof(tip), "%s  %s", LocalizeText(death ? "TEXT_CLIP_MARK_DEATH" : "TEXT_CLIP_MARK_KILL"), when);
      igSetTooltip("%s", tip);
      if (igIsMouseClicked_Bool(0, false) && ready) { clip_viewer_seek(view.viewer, view.clip.moments[i].at); }
    }
  }
  ImDrawList_AddCircleFilled(draw, (ImVec2){bx0 + (bx1 - bx0) * fraction, by}, seek_hover || seek_active ? 7 : 5, 0xffffffff, 16);
  if (seek_hover && !seek_active && length > 0) {
    char at[16];
    clip_time((float)(fminf(1, fmaxf(0, (io->MousePos.x - bx0) / fmaxf(1, bx1 - bx0))) * length), at, sizeof(at));
    igSetTooltip("%s", at);
  }
  igSetCursorScreenPos((ImVec2){low.x, high.y});
  igDummy((ImVec2){0, 0});
#endif
}

// The settings, from the cogwheel: title, who sees it, comments (its owner); comments locked (an admin). Who sees it
// is three cards to pick from, each with its icon and what it means.
static void settings_popup(void) {
  const clip_item* c = &view.clip;
  if (view.ask_settings) {
    view.ask_settings = false;
    snprintf(view.title, sizeof(view.title), "%s", c->title);
    view.visibility = c->visibility, view.comments_off = c->comments_off || c->staff_locked;
    igOpenPopup_Str("##clip_settings", 0);
  }
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){18, 16}));
  igPushStyleVar_Float(ImGuiStyleVar_PopupRounding, 10);
  igPushStyleColor_Vec4(ImGuiCol_PopupBg, (ImVec4){.09f, .11f, .14f, .98f});
  igPushStyleColor_Vec4(ImGuiCol_Border, (ImVec4){.3f, .55f, .95f, .8f});
  bool open = igBeginPopup("##clip_settings", ImGuiWindowFlags_AlwaysAutoResize);
  igPopStyleColor(2);
  igPopStyleVar(2);
  if (!open) return;
  float width = igGetFontSize() * 26;
  {
    char heading[96];
    snprintf(heading, sizeof(heading), ICON_COG "  %s", LocalizeText("TEXT_CLIP_SETTINGS"));
    ImVec2 s;
    igCalcTextSize(&s, heading, NULL, false, -1);
    igSetCursorPosX(igGetCursorPosX() + (width - s.x) * .5f);
    igTextColored((ImVec4){.55f, .8f, 1, 1}, "%s", heading);
  }
  igDummy((ImVec2){width, 4});
  if (c->mine) {
    igSeparatorText(LocalizeText("TEXT_CLIP_TITLE"));
    igSetNextItemWidth(width);
    igInputText("##clip_title_edit", view.title, sizeof(view.title), 0, NULL, NULL);
    igSeparatorText(LocalizeText("TEXT_CLIP_WHO"));
    const char* who[3] = {"TEXT_CLIP_PUBLIC", "TEXT_CLIP_UNLISTED", "TEXT_CLIP_PRIVATE"}, *hints[3] = {"TEXT_CLIP_PUBLIC_HINT", "TEXT_CLIP_UNLISTED_HINT", "TEXT_CLIP_PRIVATE_HINT"};
    const char* icons[3] = {"\xee\xa7\x8a", ICON_LINK, "\xee\xa6\x8f"};
    ImU32 tints[3] = {0xff73d95c, 0xff42a1ff, 0xff7777ff};
    for (int k = 0; k < 3; k++) {
      igPushID_Int(k);
      ImVec2 at;
      igGetCursorScreenPos(&at);
      float h = igGetTextLineHeight() * 2 + 14;
      if (igInvisibleButton("##who", (ImVec2){width, h}, 0)) view.visibility = k;
      bool hovered = igIsItemHovered(0), chosen = view.visibility == k;
      ImDrawList* draw = igGetWindowDrawList();
      ImDrawList_AddRectFilled(draw, at, (ImVec2){at.x + width, at.y + h}, chosen ? (tints[k] & 0x00ffffff) | 0x30000000 : hovered ? 0x18ffffff : 0x0cffffff, 8, 0);
      ImDrawList_AddRect(draw, at, (ImVec2){at.x + width, at.y + h}, chosen ? tints[k] : 0x30ffffff, 8, 0, chosen ? 2 : 1);
      ImDrawList_AddText_FontPtr(draw, igGetFont(), igGetFontSize() * 1.3f, (ImVec2){at.x + 12, at.y + (h - igGetFontSize() * 1.3f) * .5f}, tints[k], icons[k], NULL, 0, NULL);
      ImDrawList_AddText_Vec2(draw, (ImVec2){at.x + 44, at.y + 6}, 0xffffffff, LocalizeText(who[k]), NULL);
      ImDrawList_AddText_Vec2(draw, (ImVec2){at.x + 44, at.y + 8 + igGetTextLineHeight()}, 0xffa0a0a0, LocalizeText(hints[k]), NULL);
      if (chosen) ImDrawList_AddCircleFilled(draw, (ImVec2){at.x + width - 16, at.y + h * .5f}, 5, tints[k], 12);
      if (hovered) igSetMouseCursor(ImGuiMouseCursor_Hand);
      igPopID();
    }
  }
  igSeparatorText(LocalizeText("TEXT_CLIP_COMMENTS_SETTING"));
  igCheckbox(LocalizeText(c->mine ? "TEXT_CLIP_COMMENTS_OFF" : "TEXT_CLIP_STAFF_LOCK"), &view.comments_off);
  igDummy((ImVec2){0, 6});
  igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (width - 248) * .5f));
  igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.18f, .45f, .8f, 1});
  igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){.24f, .55f, .92f, 1});
  bool save = igButton(LocalizeText("TEXT_SAVE_1509F561"), (ImVec2){120, 0});
  igPopStyleColor(2);
  if (save && (!c->mine || view.title[0])) {
    char title[200], extra[320];
    escape(c->mine ? view.title : c->title, title, sizeof(title));
    snprintf(extra, sizeof(extra), "\"title\":\"%s\",\"visibility\":%d,\"commentsOff\":%s", title, c->mine ? view.visibility : c->visibility, view.comments_off ? "true" : "false");
    act("settings", extra);
    igCloseCurrentPopup();
  }
  igSameLine(0, 8);
  if (igButton(LocalizeText("TEXT_CANCEL_19766ED6"), (ImVec2){120, 0})) igCloseCurrentPopup();
  igEndPopup();
}
// Deleting asks first, in a popup.
static void delete_popup(void) {
 bool requested=view.ask_delete;view.ask_delete=false;
 if(ui_clip_delete_confirm("###repository_clip_delete",requested,LocalizeText(view.clip.mine?"TEXT_CLIP_DELETE_CONFIRM":"TEXT_CLIP_DELETE_STAFF_CONFIRM")))act("delete",NULL);
}
// Who viewed it, and from where (its owner and the admins).
static void views_popup(void) {
  static const char* sources[5] = {"", "TEXT_CLIP_FROM_DESKTOP", "TEXT_CLIP_FROM_MOBILE", "TEXT_CLIP_FROM_WEBSITE", "TEXT_CLIP_FROM_EMBED"};
  if (view.ask_views) {
    view.ask_views = false, view.views_loaded = false;
    forget(&view.views_job);
    char path[64];
    snprintf(path, sizeof(path), "/v1/clip-views?key=%s", view.key);
    view.views_job = request(path, NULL);
    igOpenPopup_Str("##clip_views", 0);
  }
  if (!igBeginPopup("##clip_views", ImGuiWindowFlags_AlwaysAutoResize)) return;
  igDummy((ImVec2){igGetFontSize() * 26, 0});
  char heading[64];
  snprintf(heading, sizeof(heading), ICON_EYE "  %s · %d", LocalizeText("TEXT_CLIP_VIEWS_TIP"), view.views_loaded ? view.views_total : view.clip.views);
  centred_text(heading, (ImVec4){.55f, .8f, 1, 1});
  igSeparator();
  if (!view.views_loaded) centred_text(LocalizeText("TEXT_UPDATING_0A4E0B71"), (ImVec4){.65f, .7f, .75f, 1});
  else {
    for (int k = 1; k <= 4; k++) {
      if (k > 1) igSameLine(0, 14);
      igTextDisabled("%s: %d", LocalizeText(sources[k]), view.by_source[k]);
    }
    igSpacing();
    if (ui_social_begin_child("##clip_view_list", (ImVec2){igGetFontSize() * 26, fminf(320, fmaxf(1, view.view_count) * igGetTextLineHeightWithSpacing() + 12)}, 0, 0)) {
      for (int i = 0; i < view.view_count; i++) {
        igPushID_Int(i);
        const char* who = view.views[i].user ? view.views[i].name : LocalizeText("TEXT_CLIP_VISITOR");
        if (view.views[i].user) {
          igPushStyleColor_Vec4(ImGuiCol_Text, (ImVec4){.55f, .8f, 1, 1});
          ImVec2 s;
          igCalcTextSize(&s, who, NULL, false, -1);
          if (igSelectable_Bool(who, false, 0, s)) ui_social_open_profile(view.views[i].user);
          igPopStyleColor(1);
        } else igTextUnformatted(who, NULL);
        igSameLine(igGetFontSize() * 12, 0);
        int source = view.views[i].source >= 1 && view.views[i].source <= 4 ? view.views[i].source : 1;
        igTextDisabled("%s", LocalizeText(sources[source]));
        igSameLine(igGetFontSize() * 20, 0);
        char when[48];
        ago(view.views[i].at, when, sizeof(when));
        igTextDisabled("%s", when);
        igPopID();
      }
      if (!view.view_count) centred_text(LocalizeText("TEXT_CLIP_NO_VIEWS"), (ImVec4){.65f, .7f, .75f, 1});
    }
    igEndChild();
  }
  igSpacing();
  {
    ImVec2 room;
    igGetContentRegionAvail(&room);
    igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - 120) * .5f));
    if (igButton(LocalizeText("TEXT_CLOSE_7D9EB7AC"), (ImVec2){120, 0})) igCloseCurrentPopup();
  }
  igEndPopup();
}

// Up and down votes, the total between them; the views beside (its owner and the admins click them for who and where).
static void draw_votes(bool signed_in) {
  const clip_item* c = &view.clip;
  bool verified = ui_social_self_verified();
  int net = c->up - c->down;
  for (int k = 0; k < 2; k++) {
    int value = k == 0 ? 1 : -1;
    bool lit = c->my_vote == value, allowed = signed_in && verified;
    if (k) {
      igSameLine(0, 6);
      char number[16];
      snprintf(number, sizeof(number), "%d", net);
      igAlignTextToFramePadding();
      igTextColored(net > 0 ? (ImVec4){.36f, .85f, .45f, 1} : net < 0 ? (ImVec4){1, .42f, .47f, 1} : (ImVec4){.85f, .85f, .85f, 1}, "%s", number);
      igSameLine(0, 6);
    }
    ImVec4 tint = value > 0 ? (ImVec4){.25f, .7f, .35f, 1} : (ImVec4){.8f, .28f, .32f, 1};
    igPushStyleColor_Vec4(ImGuiCol_Button, lit ? tint : (ImVec4){tint.x * .35f, tint.y * .35f, tint.z * .35f, 1});
    igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){tint.x * .8f, tint.y * .8f, tint.z * .8f, 1});
    igBeginDisabled(!allowed);
    igPushID_Int(k);
    if (ui_social_icon_button("##vote",value>0?0x25b2:0x25bc,(ImVec2){igGetFrameHeight()*1.4f,igGetFrameHeight()})) {
      char extra[32];
      snprintf(extra, sizeof(extra), "\"value\":%d", lit ? 0 : value);
      act("vote", extra);
    }
    igPopID();
    igEndDisabled();
    igPopStyleColor(2);
    if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
      igSetTooltip("%s", LocalizeText(!signed_in ? "TEXT_CLIP_SIGN_IN" : !verified ? "TEXT_CLIP_VOTE_VERIFY" : value > 0 ? "TEXT_CLIP_UPVOTE" : "TEXT_CLIP_DOWNVOTE"));
  }
  igSameLine(0, 16);
  char eye[32];
  snprintf(eye, sizeof(eye), ICON_EYE " %d", c->views);
  if (c->mine || c->staff) {
    igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){1, 1, 1, .06f});
    if (igButton(eye, (ImVec2){0, 0})) view.ask_views = true;
    igPopStyleColor(1);
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_CLIP_WHO_VIEWED"));
  } else {
    igAlignTextToFramePadding();
    igTextDisabled("%s", eye);
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_CLIP_VIEWS_TIP"));
  }
}
static float votes_width(void) {
  char eye[32];
  snprintf(eye, sizeof(eye), ICON_EYE " %d", view.clip.views);
  ImVec2 s;
  igCalcTextSize(&s, eye, NULL, false, -1);
  return igGetFrameHeight() * 2.8f + 40 + 16 + s.x + igGetStyle()->FramePadding.x * 2;
}
// A fact as a small rounded label.
static void chip(const char* text, ImU32 fill, ImU32 ink) {
  ImVec2 at, s;
  igGetCursorScreenPos(&at);
  igCalcTextSize(&s, text, NULL, false, -1);
  ImDrawList_AddRectFilled(igGetWindowDrawList(), at, (ImVec2){at.x + s.x + 14, at.y + s.y + 6}, fill, 8, 0);
  ImDrawList_AddText_Vec2(igGetWindowDrawList(), (ImVec2){at.x + 7, at.y + 3}, ink, text, NULL);
  igDummy((ImVec2){s.x + 14, s.y + 6});
}

// The buttons under the clip, centred, each with its icon and colour: Copy Link, Share in Chat, Report, Delete.
static void draw_actions(bool signed_in) {
  const clip_item* c = &view.clip;
  struct { const char* icon; const char* label; ImVec4 tint; bool shown; } items[4] = {
      {ICON_LINK, LocalizeText("TEXT_CLIP_COPY_LINK"), {.3f, .6f, 1, 1}, true},
      {ICON_SHARE, LocalizeText("TEXT_CLIP_SHARE"), {.3f, .8f, .45f, 1}, signed_in && c->visibility != 2},
      {ICON_FLAG, LocalizeText("TEXT_REPORT_B6CE788D"), {1, .62f, .25f, 1}, signed_in && !c->mine},
      {ICON_TRASH, LocalizeText("TEXT_DELETE_E2D0A549"), {1, .3f, .35f, 1}, c->mine || c->staff}};
  float total = 0, gap = igGetStyle()->ItemSpacing.x;
  for (int i = 0; i < 4; i++) if (items[i].shown) total += tinted_width(items[i].icon, items[i].label) + gap;
  ImVec2 room;
  igGetContentRegionAvail(&room);
  igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - total + gap) * .5f));
  bool first = true;
  for (int i = 0; i < 4; i++) {
    if (!items[i].shown) continue;
    if (!first) igSameLine(0, -1);
    first = false;
    if (!tinted_button(items[i].icon, items[i].label, items[i].tint, true)) continue;
    if (i == 0) {
      char link[128];
      snprintf(link, sizeof(link), "https://slither-social.com/clip/%s", c->key);
      igSetClipboardText(link);
      ui_social_notify(LocalizeText("TEXT_CLIP_LINK_COPIED"), false);
    } else if (i == 1) igOpenPopup_Str("##clip_share", 0);
    else if (i == 2) view.reporting = true;
    else view.ask_delete = true;
  }
  // Share: a card each for the global chat, the clan's chat and the link.
  if (igBeginPopup("##clip_share", ImGuiWindowFlags_AlwaysAutoResize)) {
    char heading[96];
    snprintf(heading, sizeof(heading), ICON_SHARE "  %s", LocalizeText("TEXT_CLIP_SHARE"));
    centred_text(heading, (ImVec4){.4f, .9f, .55f, 1});
    igSeparator();
    unsigned clan = ui_social_active_clan();
    struct { const char* icon; const char* label; const char* hint; ImVec4 tint; bool allowed; } ways[3] = {
        {ICON_BUBBLE, LocalizeText("TEXT_CLIP_SHARE_GLOBAL"), LocalizeText("TEXT_CLIP_SHARE_GLOBAL_HINT"), {.3f, .6f, 1, 1}, true},
        {"\ue972", LocalizeText("TEXT_CLIP_SHARE_CLAN"), LocalizeText(clan ? "TEXT_CLIP_SHARE_CLAN_HINT" : "TEXT_CLIP_SHARE_NO_CLAN"), {.3f, .8f, .45f, 1}, clan != 0},
        {ICON_LINK, LocalizeText("TEXT_CLIP_COPY_LINK"), LocalizeText("TEXT_CLIP_COPY_LINK_HINT"), {1, .7f, .3f, 1}, true}};
    float w = igGetFontSize() * 20, h = igGetTextLineHeight() * 2 + 14;
    for (int i = 0; i < 3; i++) {
      igPushID_Int(i);
      ImVec2 at;
      igGetCursorScreenPos(&at);
      igBeginDisabled(!ways[i].allowed);
      bool pressed = igInvisibleButton("##way", (ImVec2){w, h}, 0), hovered = igIsItemHovered(0);
      igEndDisabled();
      ImDrawList* draw = igGetWindowDrawList();
      ImU32 tint = igColorConvertFloat4ToU32(ways[i].tint), fill = igColorConvertFloat4ToU32((ImVec4){ways[i].tint.x, ways[i].tint.y, ways[i].tint.z, hovered ? .28f : .14f});
      ImDrawList_AddRectFilled(draw, at, (ImVec2){at.x + w, at.y + h}, ways[i].allowed ? fill : 0x10ffffff, 8, 0);
      ImDrawList_AddRect(draw, at, (ImVec2){at.x + w, at.y + h}, ways[i].allowed ? tint : 0x30ffffff, 8, 0, 1);
      ImDrawList_AddText_FontPtr(draw, igGetFont(), igGetFontSize() * 1.4f, (ImVec2){at.x + 12, at.y + (h - igGetFontSize() * 1.4f) * .5f}, ways[i].allowed ? tint : 0x60ffffff, ways[i].icon, NULL, 0, NULL);
      ImDrawList_AddText_Vec2(draw, (ImVec2){at.x + 48, at.y + 6}, ways[i].allowed ? 0xffffffff : 0x80ffffff, ways[i].label, NULL);
      ImDrawList_AddText_Vec2(draw, (ImVec2){at.x + 48, at.y + 8 + igGetTextLineHeight()}, 0xffa0a0a0, ways[i].hint, NULL);
      if (hovered && ways[i].allowed) igSetMouseCursor(ImGuiMouseCursor_Hand);
      if (pressed && ways[i].allowed) {
        if (i == 0) { ui_social_share_clip(c->key, SOCIAL_GLOBAL, 0); ui_social_notify(LocalizeText("TEXT_CLIP_SHARED"), false); }
        else if (i == 1) { ui_social_share_clip(c->key, SOCIAL_TEAM, clan); ui_social_notify(LocalizeText("TEXT_CLIP_SHARED"), false); }
        else {
          char link[128];
          snprintf(link, sizeof(link), "https://slither-social.com/clip/%s", c->key);
          igSetClipboardText(link);
          ui_social_notify(LocalizeText("TEXT_CLIP_LINK_COPIED"), false);
        }
        igCloseCurrentPopup();
      }
      igPopID();
    }
    igEndPopup();
  }
  if (view.reporting) { view.reporting = false; igOpenPopup_Str("##clip_report_popup", 0); }
  ImVec2 middle; ImGuiViewport_GetCenter(&middle, igGetMainViewport());
  igSetNextWindowPos(middle, ImGuiCond_Appearing, (ImVec2){.5f, .5f});
  if (ui_glow_popup_begin("##clip_report_popup", ImGuiWindowFlags_NoTitleBar)) {
    ui_glow_popup_text(LocalizeText("TEXT_REPORT_B6CE788D"), (ImVec4){1,.7f,.4f,1});
    igPushTextWrapPos(igGetCursorPosX() + 380);
    igTextWrapped("%s", LocalizeText("TEXT_CLIP_REPORT_HINT"));
    igPopTextWrapPos();
    if (igIsWindowAppearing()) igSetKeyboardFocusHere(0);
    igInputTextMultiline("##reason", view.report, sizeof(view.report), (ImVec2){380, igGetTextLineHeight() * 5}, 0, NULL, NULL);
    bool has_text = view.report[strspn(view.report, " \t\r\n")] != 0;
    int pressed = ui_glow_popup_buttons(LocalizeText("TEXT_REPORT_B6CE788D"), LocalizeLabel("TEXT_REPORT_B6CE788D"), 2,
        has_text && !view.action_job, GLOW_KEY("TEXT_CANCEL_19766ED6"));
    if (pressed == 1) {
      char text[220], extra[260];
      escape(view.report, text, sizeof(text));
      snprintf(extra, sizeof(extra), "\"text\":\"%s\"", text);
      act("report", extra);
      igCloseCurrentPopup();
    }
    if (pressed == 2) igCloseCurrentPopup();
    ui_dismiss_popup_outside();
    ui_glow_popup_end();
  }
  igSpacing();igGetContentRegionAvail(&room);const char* music_label=LocalizeText(clip_saved_music_busy()?"TEXT_PLAYER_MUSIC_EXPORTING":"TEXT_PLAYER_SAVE_MUSIC");float music_width=tinted_width("\ue911",music_label);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-music_width)*.5f));
  igBeginDisabled(!view.viewer||clip_saved_music_busy());if(tinted_button("\ue911",music_label,(ImVec4){.65f,.45f,.95f,1},true)){char source[260];cache_path(view.key,source,sizeof(source));bool started=clip_saved_music_start(source,c->title);ui_social_notify(LocalizeText(started?"TEXT_PLAYER_MUSIC_EXPORTING":"TEXT_PLAYER_MUSIC_EXPORT_FAILED"),!started);}igEndDisabled();
  if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_PLAYER_MUSIC_EXPORT_HINT"));

}

// Reacting: shown at once, then sent (the answer brings the real counts).
static void comment_react(unsigned id, const char* emoji, bool mine) {
  char text[120], extra[200];
  escape(emoji, text, sizeof(text));
  snprintf(extra, sizeof(extra), "\"comment\":%u,\"text\":\"%s\",\"value\":%d", id, text, mine ? 0 : 1);
  if (view.action_job || view.deferred_action[0]) return;  // act() drops it while another action runs
  act("react-comment", extra);
  for (int i = 0; i < view.comment_count; i++) {
    ui_comment_reactions* r = &view.comments[i].reactions;
    if (view.comments[i].id != id) continue;
    unsigned at = 0;
    while (at < r->count && strcmp(r->list[at].emoji, emoji)) at++;
    if (at == r->count) {
      if (mine || r->count >= sizeof(r->list) / sizeof(r->list[0])) break;
      memset(&r->list[at], 0, sizeof(r->list[at]));
      snprintf(r->list[at].emoji, sizeof(r->list[at].emoji), "%s", emoji);
      r->count++;
    }
    if (mine && r->list[at].mine) r->list[at].count--, r->list[at].mine = false;
    else if (!mine && !r->list[at].mine) r->list[at].count++, r->list[at].mine = true;
    if (!r->list[at].count) memmove(&r->list[at], &r->list[at + 1], (--r->count - at) * sizeof(r->list[0]));
  }
}
static bool thread_open(unsigned id) {
  for (size_t i = 0; i < sizeof(view.open_threads) / sizeof(view.open_threads[0]); i++)
    if (view.open_threads[i] == id) return true;
  return false;
}
static void thread_show(unsigned id, bool show) {
  size_t n = sizeof(view.open_threads) / sizeof(view.open_threads[0]);
  for (size_t i = 0; i < n; i++)
    if (view.open_threads[i] == id) {
      if (!show) view.open_threads[i] = 0;
      return;
    }
  if (!show) return;
  for (size_t i = 0; i < n; i++)
    if (!view.open_threads[i]) { view.open_threads[i] = id; return; }
  memmove(view.open_threads, view.open_threads + 1, (n - 1) * sizeof(view.open_threads[0]));
  view.open_threads[n - 1] = id;
}
// One comment: its message, the hover row (reply, react, translate) and its tools (heart, pin, edit, delete) at
// its top right. thread: the top comment of the thread it is in (itself for a top comment).
static void draw_comment(const clip_comment* m, unsigned thread, bool pending, bool discover, bool can_write) {
  const clip_item* c = &view.clip;
  unsigned row = clip_post_row(m->id);
  bool heart_new = discover && c->mine && !ui_settings_seen("TEXT_CLIP_CREATOR_HEART");
  bool pin = !m->reply && (c->mine || c->staff);
  int tools = pin + m->can_edit + m->can_delete + (c->mine || m->creator_heart);
  float side = igGetFrameHeight();
  float actions = pending ? 0 : ui_social_comment_actions_width(can_write, can_write);
  float tools_width = tools * (side + 4) + actions + (heart_new ? ui_settings_new_bubble_width() + 4 : 0);
  igPushID_Int((int)row);
  ImVec2 top, room;
  igGetCursorScreenPos(&top);
  igGetContentRegionAvail(&room);
  ImDrawList* draw = igGetWindowDrawList();
  // A pinned comment's background, added under it once its height is known.
  int under = draw->VtxBuffer.Size;
  if (m->pinned) { ImDrawList_PrimReserve(draw, 6, 4); ImDrawList_PrimRect(draw, top, top, 0x1a5cc4ed); }
  ui_comment_info info = {.id = m->id, .author = m->author, .sticker = m->sticker, .text = m->text, .lang = m->lang, .reactions = &m->reactions};
  float width = fmaxf(40, room.x - tools_width - 8);
  if (!pending && view.editing == m->id) {
    igTextColored((ImVec4){.55f, .8f, 1, 1}, "%s", m->author_name);
    igSetNextItemWidth(-1);
    igInputText("##clip_edit", view.edit, sizeof(view.edit), 0, NULL, NULL);
    if (igButton(LocalizeText("TEXT_SAVE_1509F561"), (ImVec2){110, 0})) {
      char text[900], extra[1000];
      escape(ui_social_comment_text(view.edit), text, sizeof(text));
      snprintf(extra, sizeof(extra), "\"comment\":%u,\"text\":\"%s\"", m->id, text);
      act("edit-comment", extra);
      view.editing = 0;
    }
    igSameLine(0, -1);
    if (igButton(LocalizeText("TEXT_CANCEL_19766ED6"), (ImVec2){110, 0})) view.editing = 0;
  } else {
    if (m->reply_to_name[0]) {
      char to[96];
      snprintf(to, sizeof(to), LocalizeText("TEXT_CLIP_REPLYING_TO"), m->reply_to_name);
      igTextDisabled("\xe2\x86\xb3 %s", to);
    }
    ui_social_comment(m->author, m->author_name, m->text, m->censor, m->censor_count, m->sticker, m->created, m->pinned, m->edited != 0, width, pending, row);
    if (!pending) {
      igIndent(44);
      ui_social_comment_footer(&info, can_write, width - 44, comment_react);
      igUnindent(44);
    }
  }
  if (pending) { igPopID(); igSeparator(); return; }
  ImVec2 bottom;
  igGetCursorScreenPos(&bottom);
  if (m->pinned) {
    ImDrawVert* v = &draw->VtxBuffer.Data[under];
    v[0].pos = (ImVec2){top.x - 4, top.y - 3}, v[1].pos = (ImVec2){top.x + room.x, top.y - 3};
    v[2].pos = (ImVec2){top.x + room.x, bottom.y}, v[3].pos = (ImVec2){top.x - 4, bottom.y};
  }
  // Its tools and the hover row show while it is under the mouse (as a chat message's); a heart that was given
  // always shows.
  bool hover = igIsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
      igIsMouseHoveringRect((ImVec2){top.x - 4, top.y - 3}, (ImVec2){top.x + room.x, bottom.y}, false);
  ImVec2 after;
  igGetCursorScreenPos(&after);
  float x = top.x + room.x - tools * (side + 4);
  if (ui_social_comment_actions(&info, x - 4, top.y, hover, discover, can_write, can_write, comment_react)) {
    view.replying = m->id, view.reply_thread = thread, view.reply_focus = true;
    view.reply[0] = 0;
    thread_show(thread, true);
  }
  if (c->mine || m->creator_heart) {
    if (hover || m->creator_heart || heart_new) {
      igSetCursorScreenPos((ImVec2){x, top.y});
      if (m->creator_heart) igPushStyleColor_Vec4(ImGuiCol_Text, (ImVec4){1, .3f, .45f, 1});
      igBeginDisabled(!c->mine);
      if (ui_social_icon_button("##creator_heart", 0xe9da, (ImVec2){side, side})) {
        char extra[80];
        snprintf(extra, sizeof(extra), "\"comment\":%u,\"value\":%d", m->id, m->creator_heart ? 0 : 1);
        act("heart", extra);
        ui_settings_mark_seen("TEXT_CLIP_CREATOR_HEART");
      }
      igEndDisabled();
      if (m->creator_heart) igPopStyleColor(1);
      if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", LocalizeText(m->creator_heart ? "TEXT_CLIP_HEARTED" : "TEXT_CLIP_CREATOR_HEART"));
      if (heart_new) ui_settings_new_bubble_for(x - ui_settings_new_bubble_width() - 4, top.y, side, "TEXT_CLIP_CREATOR_HEART");
    }
    x += side + 4;
  }
  if (pin) {
    if (hover || m->pinned) {
      igSetCursorScreenPos((ImVec2){x, top.y});
      if (igButton("##pin", (ImVec2){side, side})) {
        char extra[48];
        snprintf(extra, sizeof(extra), "\"comment\":%u", m->pinned ? 0u : m->id);
        act("pin", extra);
      }
      ImVec2 low;
      igGetItemRectMin(&low);
      ui_draw_pin(draw, (ImVec2){low.x + side * .2f, low.y + side * .14f}, side * .72f, m->pinned ? 0xff5cc4ed : 0xffb0b0b0);
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText(m->pinned ? "TEXT_SERVER_UNPIN" : "TEXT_PIN_FF1CEE74"));
    }
    x += side + 4;
  }
  if (m->can_edit) {
    if (hover) {
      igSetCursorScreenPos((ImVec2){x, top.y});
      if (ui_social_icon_button("##edit", 0xe905, (ImVec2){side, side})) { view.editing = m->id; snprintf(view.edit, sizeof(view.edit), "%s", m->text); }
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_CLIP_EDIT"));
    }
    x += side + 4;
  }
  if (m->can_delete && hover) {
    igSetCursorScreenPos((ImVec2){x, top.y});
    igPushStyleColor_Vec4(ImGuiCol_Text, (ImVec4){1, .45f, .45f, 1});
    if (ui_social_icon_button("##delete", 0xe9ac, (ImVec2){side, side})) {
      char extra[48];
      snprintf(extra, sizeof(extra), "\"comment\":%u", m->id);
      act("delete-comment", extra);
    }
    igPopStyleColor(1);
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_DELETE_E2D0A549"));
  }
  igSetCursorScreenPos(after);
  igSeparator();
  igPopID();
}
// A pending comment of the player's, drawn as a comment.
static clip_comment* pending_draft(size_t slot) {
  static clip_comment draft;
  memset(&draft, 0, sizeof(draft));
  draft.id = pending_comments.rows[slot].id, draft.author = ui_social_self_id(), draft.sticker = pending_comments.rows[slot].sticker;
  draft.created = pending_comments.rows[slot].created, draft.can_delete = true, draft.can_edit = !draft.sticker;
  draft.reply = pending_comments.rows[slot].thread;
  snprintf(draft.text, sizeof(draft.text), "%s", pending_comments.rows[slot].text);
  return &draft;
}
static bool pending_here(size_t slot, unsigned thread) {
  return pending_comments.rows[slot].author == ui_social_self_id() && !strcmp(pending_comments.rows[slot].key, view.key) &&
      pending_comments.rows[slot].thread == thread;
}
// A thread's replies (YouTube style: hidden behind "View N replies" until opened), then the reply field when the
// player answers in it.
static void draw_thread(const clip_comment* top, int first, bool can_write) {
  int waiting = 0;
  for (size_t i = 0; i < pending_comments.count; i++) waiting += pending_here(i, top->id);
  unsigned count = top->replies + (unsigned)waiting;
  bool open = thread_open(top->id), answering = can_write && view.replying && view.reply_thread == top->id;
  if (!count && !answering) return;
  igIndent(44);
  if (count) {
    char label[64];
    if (open) snprintf(label, sizeof(label), "\xe2\x96\xb4 %s", LocalizeText("TEXT_CLIP_HIDE_REPLIES"));
    else if (count == 1) snprintf(label, sizeof(label), "\xe2\x96\xbe %s", LocalizeText("TEXT_CLIP_VIEW_REPLY"));
    else { char n[48]; snprintf(n, sizeof(n), LocalizeText("TEXT_CLIP_VIEW_REPLIES"), count); snprintf(label, sizeof(label), "\xe2\x96\xbe %s", n); }
    char id[96];
    snprintf(id, sizeof(id), "%s##thread_%u", label, top->id);
    igPushStyleColor_Vec4(ImGuiCol_Text, (ImVec4){.45f, .72f, 1, 1});
    igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){0, 0, 0, 0});
    if (igSmallButton(id)) thread_show(top->id, !open), open = !open;
    igPopStyleColor(2);
  }
  if (open) {
    for (int i = first; i < view.comment_count && view.comments[i].reply == top->id; i++)
      draw_comment(&view.comments[i], top->id, false, false, can_write);
    for (size_t i = 0; i < pending_comments.count; i++)
      if (pending_here(i, top->id)) draw_comment(pending_draft(i), top->id, true, false, false);
  }
  if (answering) {
    char gif[SOCIAL_TEXT + 16];
    unsigned sticker = 0;
    int sent = ui_social_comment_reply_composer("clip_reply", view.reply, gif, sizeof(gif), &sticker, "CLIP_COMMENT_STICKERS",
        pending_comments.count < sizeof(pending_comments.rows) / sizeof(pending_comments.rows[0]), view.reply_focus);
    view.reply_focus = false;
    bool done = (sent == 1 && send_comment(view.reply, 0, view.replying, top->id)) || (sent == 2 && send_comment(gif, 0, view.replying, top->id)) ||
        (sent == 3 && sticker && send_comment("", sticker, view.replying, top->id));
    if (igSmallButton(LocalizeLabel("TEXT_CANCEL_19766ED6")) || done || (igIsKeyPressed_Bool(ImGuiKey_Escape, false) && !view.reply[0])) {
      view.replying = view.reply_thread = 0;
      view.reply[0] = 0;
      if (done) thread_show(top->id, true);
    }
    igSpacing();
  }
  igUnindent(44);
}

// The comments as a chat: each as a message (picture, name, time, text or GIF), its tools on the right; the composer
// (with emoji and GIFs) above them. Replies sit under their thread's top comment.
static void draw_comments(bool signed_in) {
  const clip_item* c = &view.clip;
  char heading[64];
  unsigned self = ui_social_self_id();
  int waiting = 0;
  for (size_t i = 0; i < pending_comments.count; i++)
    if (pending_comments.rows[i].author == self && !strcmp(pending_comments.rows[i].key, view.key)) waiting++;
  snprintf(heading, sizeof(heading), LocalizeText("TEXT_CLIP_COMMENTS"), view.comment_count + waiting);
  igSeparatorText(heading);
  bool locked = c->comments_off || c->staff_locked;
  bool can_write = signed_in && (!locked || c->staff);
  if (!signed_in) centred_text(LocalizeText("TEXT_CLIP_SIGN_IN"), (ImVec4){.65f, .7f, .75f, 1});
  else if (!can_write) centred_text(LocalizeText("TEXT_CLIP_COMMENTS_ARE_OFF"), (ImVec4){.65f, .7f, .75f, 1});
  else {
    char gif[SOCIAL_TEXT + 16];
    unsigned sticker = 0;
    int sent = ui_social_comment_composer("clip_comment", view.comment, gif, sizeof(gif), &sticker, "CLIP_COMMENT_STICKERS",
        pending_comments.count < sizeof(pending_comments.rows) / sizeof(pending_comments.rows[0]));
    if (sent == 1 && send_comment(view.comment, 0, 0, 0)) { view.comment[0] = 0; waiting++; }
    else if (sent == 2 && send_comment(gif, 0, 0, 0)) waiting++;
    else if (sent == 3 && sticker && send_comment("", sticker, 0, 0)) waiting++;
  }
  igSpacing();
  if (!view.comment_count && !waiting) centred_text(LocalizeText("TEXT_CLIP_NO_COMMENTS"), (ImVec4){.65f, .7f, .75f, 1});
  // The newest top comment of someone else wears the New bubbles of the comment tools.
  unsigned discover = 0;
  for (int i = 0; i < view.comment_count && !discover; i++)
    if (!view.comments[i].reply && view.comments[i].author != self) discover = view.comments[i].id;
  bool drafts = false;
  for (int i = 0; i < view.comment_count || !drafts; i++) {
    // The player's own top comments still on their way go first, under the pinned one.
    if (!drafts && (i >= view.comment_count || !view.comments[i].pinned)) {
      drafts = true;
      for (size_t k = pending_comments.count; k-- > 0;)
        if (pending_here(k, 0)) draw_comment(pending_draft(k), 0, true, false, false);
      if (i >= view.comment_count) break;
    }
    const clip_comment* m = &view.comments[i];
    if (m->reply) continue;  // drawn by its thread
    draw_comment(m, m->id, false, m->id == discover, can_write);
    draw_thread(m, i + 1, can_write);
  }
  ui_social_comment_picker();
}

// Title, who and when, the facts, the votes; then the buttons and the comments.
static void draw_details(tenv* env, bool signed_in) {
  const clip_item* c = &view.clip;
  ImVec2 room;
  igGetContentRegionAvail(&room);
  float votes_w = votes_width();
  {
    ImFont* bold = env->usr->imgui_data.regular_font_bold[env->usr->usrs.ui_font_size];
    if (bold) igPushFont(bold, bold->LegacySize * 1.25f);
    igPushTextWrapPos(igGetCursorPosX() + fmaxf(100, room.x - votes_w - 10));
    igTextUnformatted(c->title, NULL);
    igPopTextWrapPos();
    if (bold) igPopFont();
  }
  igSameLine(0, 0);
  igSetCursorPosX(igGetCursorPosX() + fmaxf(10, room.x - votes_w - igGetCursorPosX() + igGetStyle()->WindowPadding.x));
  draw_votes(signed_in);
  // Who: their profile card (picture, name, handle, badges); when, beside it.
  {
    char when[48];
    ago(c->created, when, sizeof(when));
    if (c->owner) ui_social_user_card(c->owner, c->owner_name, fminf(380, room.x * .6f), when);
    else igTextUnformatted(LocalizeText("TEXT_CLIP_ANONYMOUS_NAME"), NULL);
  }
  // The facts as a row of labels, centred.
  igSpacing();
  {
    char texts[8][96], n[32];
    ImU32 fills[8], inks[8];
    int count = 0;
    #define FACT(fill, ink, ...) (snprintf(texts[count], sizeof(texts[0]), __VA_ARGS__), fills[count] = fill, inks[count] = ink, count++)
    if (c->visibility) FACT(0xd042a1ff, 0xff061218, "%s", LocalizeText(c->visibility == 1 ? "TEXT_CLIP_UNLISTED" : "TEXT_CLIP_PRIVATE"));
    int kills = 0;
    for (int i = 0; i < c->moment_count; i++) kills += c->moments[i].kind == 1;
    if (kills) FACT(0x6040c8ff, 0xffffffff, LocalizeText(kills == 1 ? "TEXT_CLIP_ONE_KILL" : "TEXT_CLIP_KILLS"), kills);
    if (c->victim[0] && !c->victim_count) FACT(0x40ffffff, 0xffffffff, LocalizeText("TEXT_CLIP_KILLED"), c->victim);
    if (c->score) { dotted(c->score, n, sizeof(n)); FACT(0x40ffffff, 0xffffffff, LocalizeText("TEXT_CLIP_SCORE"), n); }
    FACT(0x40ffffff, 0xffd8d8d8, "%dp", c->height < c->width ? c->height : c->width);
    FACT(c->fps >= 50 ? 0xd0ffa73b : 0x40ffffff, 0xffffffff, "%d FPS", (int)(c->fps + .5f));
    clip_time(c->seconds, n, sizeof(n));
    FACT(0x40ffffff, 0xffd8d8d8, "%s", n);
    #undef FACT
    float total = 0;
    for (int i = 0; i < count; i++) { ImVec2 ts; igCalcTextSize(&ts, texts[i], NULL, false, -1); total += ts.x + 14 + (i ? 6 : 0); }
    ImVec2 avail;
    igGetContentRegionAvail(&avail);
    igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (avail.x - total) * .5f));
    for (int i = 0; i < count; i++) { if (i) igSameLine(0, 6); chip(texts[i], fills[i], inks[i]); }
  }
  if (c->victim_count) {
    igSpacing();
    const char* label = LocalizeText("TEXT_CLIP_VICTIMS");
    ImVec2 ts;
    igCalcTextSize(&ts, label, NULL, false, -1);
    float total = ts.x;
    for (int i = 0; i < c->victim_count; i++) { igCalcTextSize(&ts, c->victims[i].name, NULL, false, -1); total += ts.x + 10; }
    ImVec2 avail, at;
    igGetContentRegionAvail(&avail);
    igGetCursorScreenPos(&at);
    float right = at.x + avail.x;
    igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (avail.x - total) * .5f));
    igTextDisabled("%s", label);
    for (int i = 0; i < c->victim_count; i++) {
      const char* name = c->victims[i].name;
      unsigned account = c->victims[i].account, reserved = c->victims[i].reserved;
      if (i) { igSameLine(0, 0); igTextUnformatted(",", NULL); }
      igGetItemRectMax(&at);
      igCalcTextSize(&ts, name, NULL, false, -1);
      float gap = i ? 5 : 8;
      if (at.x + gap + ts.x <= right) igSameLine(0, gap);
      if (account || reserved) {
        igPushID_Int(i);
        if (igTextLink(name)) {
          const char* reserved_name = c->victims[i].reserved_name;
          ui_social_open_board_player(account, reserved, reserved_name[0] ? reserved_name : name);
        }
        if (c->victims[i].handle[0] && igIsItemHovered(0)) igSetTooltip("@%s", c->victims[i].handle);
        igPopID();
      } else {
        igTextUnformatted(name, NULL);
      }
    }
  }
  igSpacing();
  draw_actions(signed_in);
  igSpacing();
  draw_comments(signed_in);
}

// New clips since the player last looked at the Repository: the newest public ones are asked for every two minutes,
// those made after the last look are counted (for the bubble on the social window's button).
static struct {
  social_https_job* job;
  double asked_at;
  long long seen_at, created[24];
  int count;
  bool read, asked; // asked: a first request went out (asked_at may be 0 then: the first frame's time)
} fresh;
#define CLIPS_SEEN_FILE "app/res/user/clips_seen.txt"
static void fresh_poll(void) {
  if (!fresh.read) {
    fresh.read = true;
    FILE* f = fopen(CLIPS_SEEN_FILE, "r");
    if (f) { if (fscanf(f, "%lld", &fresh.seen_at) != 1) fresh.seen_at = 0; fclose(f); }
    if (!fresh.seen_at) {
      fresh.seen_at = (long long)time(NULL);  // a first run: nothing is new yet
      f = fopen(CLIPS_SEEN_FILE, "w");
      if (f) { fprintf(f, "%lld\n", fresh.seen_at); fclose(f); }
    }
  }
  int status = 0;
  char* body = NULL;
  size_t length = 0;
  if (finished(&fresh.job, &status, &body, &length)) {
    if (status == 200 && body) {
      struct mg_str json = mg_str_n(body, length);
      fresh.count = 0;
      for (int i = 0; i < 24; i++) {
        char path[40];
        snprintf(path, sizeof(path), "$.clips[%d].created", i);
        double at = 0;
        if (!mg_json_get_num(json, path, &at)) break;
        fresh.created[fresh.count++] = (long long)at;
      }
    }
    free(body);
  }
  if (!fresh.job && ui_social_self_id() && (!fresh.asked || igGetTime() - fresh.asked_at > 120)) {
    fresh.asked_at = igGetTime(); fresh.asked = true;
    fresh.job = request("/v1/clips?sort=new", NULL);
  }
}
int ui_clip_unseen(void) {
  int n = 0;
  for (int i = 0; i < fresh.count; i++) n += fresh.created[i] > fresh.seen_at;
  return n;
}
static long long clip_seen_now(void) { return fresh.seen_at; }
static int clip_unseen_since(long long since) {
  int n = 0;
  for (int i = 0; i < fresh.count; i++) n += since > 0 && fresh.created[i] > since;
  return n;
}
// The Repository was looked at: nothing up to now is new any more.
static void mark_seen(void) {
  long long newest = 0;
  for (int i = 0; i < fresh.count; i++) if (fresh.created[i] > newest) newest = fresh.created[i];
  for (int i = 0; i < repo.count; i++) if (repo.items[i].created > newest) newest = repo.items[i].created;
  if (newest <= fresh.seen_at) return;
  fresh.seen_at = newest;
  FILE* f = fopen(CLIPS_SEEN_FILE, "w");
  if (f) { fprintf(f, "%lld\n", fresh.seen_at); fclose(f); }
}

// The mini player: two seconds on a Repository card (half a second on a row of My Clips, a clip on this PC) and it
// plays over the mouse,
// silent and without controls, over and over, until the mouse leaves. A Repository clip plays from the cache (fetched
// once, when nothing else is being fetched); a clip of My Clips straight from its file.
static struct {
  char id[320], path[320], key[12];
  double since;
  int reported;  // the frame it was last hovered in
  clip_viewer* viewer;
  VkDescriptorSet set;
  bool fetching, target_changed;
} preview;
void ui_clip_preview_hover(const char* local_path, const char* key) {
  char id[320];
  snprintf(id, sizeof(id), "%s|%s", local_path ? local_path : "", key ? key : "");
  if (strcmp(id, preview.id)) {
    preview.target_changed = true;
    snprintf(preview.id, sizeof(preview.id), "%s", id);
    snprintf(preview.path, sizeof(preview.path), "%s", local_path ? local_path : "");
    snprintf(preview.key, sizeof(preview.key), "%s", key ? key : "");
    preview.since = igGetTime();
  }
  preview.reported = frame_number;
}
static void preview_stop(tenv* env) {
  if (preview.set) { vkDeviceWaitIdle(env->ctx->device); igImplVulkan_RemoveTexture(preview.set); preview.set = 0; }
  if (preview.viewer) { clip_viewer_close(env->ctx, preview.viewer); preview.viewer = NULL; }
  if (preview.fetching) { clip_fetch_cancel(); preview.fetching = false; }
}
static void preview_frame(tenv* env) {
#ifdef __ANDROID__
  (void)env;
  return;
#endif
  // Hover reports cannot release GPU resources; do it here before waiting on the new target.
  if (preview.target_changed) { preview_stop(env); preview.target_changed = false; }
  // Not hovered since the frame before (reports from windows drawn after this one land a frame late): gone.
  if (!preview.id[0] || preview.reported < frame_number - 1) {
    if (preview.viewer || preview.fetching) preview_stop(env);
    preview.id[0] = 0;
    return;
  }
  if (view.open || clip_player_is_open()) { preview_stop(env); return; }
  if (igGetTime() - preview.since < (preview.path[0] ? .5 : 2)) return;
  if (!preview.viewer) {
    char file[320];
    if (preview.path[0]) snprintf(file, sizeof(file), "%s", preview.path);
    else cache_path(preview.key, file, sizeof(file));
    struct stat info;
    if (!stat(file, &info) && info.st_size > 0 && !preview.fetching) {
      preview.viewer = clip_viewer_open_muted(file);
      if (!preview.viewer) { preview.id[0] = 0; return; }
    } else if (preview.key[0] && !preview.fetching) {
      CreateDirectoryA("app/res/user", NULL);
      CreateDirectoryA(CLIP_CACHE, NULL);
      char url[512];
      snprintf(url, sizeof(url), "%s/v1/clip-file?key=%s&kind=video", origin(), preview.key);
      preview.fetching = clip_fetch_start(url, ui_social_token(), file);
      return;
    } else if (preview.fetching) {
      int done = clip_fetch_done();
      if (done == 1) { preview.fetching = false; cache_trim(); }
      else if (done < 0) { preview.fetching = false; preview.id[0] = 0; }
      return;
    } else return;
  }
  int state = clip_viewer_update(env->ctx, preview.viewer);
  if (state == -1) { preview_stop(env); preview.id[0] = 0; return; }
  if (state != 1) return;
  if (!preview.set) {
    texture* tex = clip_viewer_texture(preview.viewer, NULL, NULL);
    if (tex) preview.set = igImplVulkan_AddTexture(env->usr->r->linear_sampler, tex->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  }
  if (!clip_viewer_playing(preview.viewer)) { clip_viewer_seek(preview.viewer, 0); clip_viewer_play(preview.viewer, true); }
  if (!preview.set) return;
  int w = 0, h = 0;
  clip_viewer_texture(preview.viewer, &w, &h);
  float width = 400, height = width * (h > 0 ? (float)h / fmaxf(1, (float)w) : 9.f / 16);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){4, 4}));
  igBeginTooltip();
  ImVec2 at;
  igGetCursorScreenPos(&at);
  ImDrawList_AddImageRounded(igGetWindowDrawList(), (ImTextureRef){NULL, (ImTextureID)preview.set}, at, (ImVec2){at.x + width, at.y + height}, (ImVec2){0, 0}, (ImVec2){1, 1}, 0xffffffff, 6, 0);
  igDummy((ImVec2){width, height});
  igEndTooltip();
  igPopStyleVar(1);
}

// The top of a window that covers the screen: "Back" (with its arrow) on the left, the title in the middle. Escape
// goes back too, unless a popup or a text field has the keyboard. True when it was pressed.
static bool back_header(tenv* env, const char* title) {
  char label[96];
  snprintf(label, sizeof(label), "\uea38  %s###window_back", LocalizeText("TEXT_BACK_76900F1B"));
  ImVec2 s;
  igCalcTextSize(&s, label, NULL, true, -1);
  bool back = igButton(label, (ImVec2){s.x + igGetStyle()->FramePadding.x * 2 + 32, 0});
  if (title && title[0]) {
    igSameLine(0, -1);
    ImFont* bold = env->usr->imgui_data.regular_font_bold[env->usr->usrs.ui_font_size];
    if (bold) igPushFont(bold, bold->LegacySize * 1.15f);
    ImVec2 room, ts;
    igGetContentRegionAvail(&room);
    igCalcTextSize(&ts, title, NULL, false, -1);
    igAlignTextToFramePadding();
    igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - ts.x) * .5f - s.x * .5f));
    igTextUnformatted(title, NULL);
    if (bold) igPopFont();
  }
  igSeparator();
  if (igIsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !igIsPopupOpen_Str("", ImGuiPopupFlags_AnyPopupId) && !igGetIO_Nil()->WantTextInput && igIsKeyPressed_Bool(ImGuiKey_Escape, false)) back = true;
  return back;
}

// The Repository in a window of its own (from My Clips, also in a game).
static bool repository_window;
void ui_clip_repository_open(void) { repository_window = true; repo.stale = true; }
static void draw_repository_window(tenv* env) {
  if (!repository_window) return;
  if (tour_part_done("sub_clips")) { repository_window = false; return; }
  ImGuiViewport* viewport = igGetMainViewport();
  igSetNextWindowPos(viewport->WorkPos, ImGuiCond_Always, (ImVec2){0, 0});
  igSetNextWindowSize(viewport->WorkSize, ImGuiCond_Always);
  if (igBegin("###clip_repository_window", NULL, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
    ui_social_theme_background();
    if (back_header(env, NULL)) repository_window = false;
    ui_clip_repository(env);
  }
  igEnd();
}
#include "server_stats.inc"
#include "battle_domes.inc"
static void clip_window_themed(tenv* env) {
  static unsigned music_seen;bool music_okay;if(clip_saved_music_result(&music_seen,&music_okay))ui_social_notify(LocalizeText(music_okay?"TEXT_PLAYER_MUSIC_EXPORTED":"TEXT_PLAYER_MUSIC_EXPORT_FAILED"),!music_okay);

  frame_number++;
  thumbs_poll(env);
  fresh_poll();
  preview_frame(env);
  draw_repository_window(env);
  draw_server_stats(env);
  // A part's tour ended with Done or Skip (the Clip Repository's among them): a clip opened meanwhile closes, so
  // it does not cover what the tour goes on with.
  if (tour_part_closed() && view.open) view.open = false;
  if (view.closing_viewer || (!view.open && view.viewer)) { close_viewer(env); view.closing_viewer = false; }
  if(view.open||view.action_job)poll_window(env);
  poll_pending_comments();
  if (!view.open) {
    if (view.video == 1) { clip_fetch_cancel(); view.video = 0; }
    view.fullscreen = false;
    return;
  }
  if (!view.fullscreen && full_screen_raised) *full_screen_raised = false;
  if(personal_action&&view.loaded&&!strcmp(view.key,personal_action_key)){if(view.clip.mine){if(personal_action==1)view.ask_settings=true;else view.ask_delete=true;}personal_action=0;}
  ImGuiViewport* viewport = igGetMainViewport();
  // Full screen: the picture alone over everything, its controls on it.
  if (view.fullscreen && view.loaded) {
    igSetNextWindowPos(viewport->Pos, ImGuiCond_Always, (ImVec2){0, 0});
    igSetNextWindowSize(viewport->Size, ImGuiCond_Always);
    // Brought to the front when it opens, not every frame (that would close its popups, the settings among them).
    static bool raised;
    if (!raised) igSetNextWindowFocus(), raised = true;
    full_screen_raised = &raised;
    igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){0, 0}));
    igPushStyleVar_Float(ImGuiStyleVar_WindowRounding, 0);
    if (igBegin("##clip_fullscreen", NULL, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove)) {
      draw_video(env, viewport->Pos, (ImVec2){viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y}, true);
      settings_popup();
    }
    igEnd();
    igPopStyleVar(2);
    return;
  }
  // The whole screen, a Back button at the top left: it closes the clip, showing again what was under it.
  igSetNextWindowPos(viewport->WorkPos, ImGuiCond_Always, (ImVec2){0, 0});
  igSetNextWindowSize(viewport->WorkSize, ImGuiCond_Always);
  bool open = true;
  if (igBegin("###clip_window", NULL, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
    bool signed_in = ui_social_self_id() != 0;
    if (back_header(env, view.loaded ? view.clip.title : LocalizeText("TEXT_CLIP_WINDOW"))) open = false;
    if (view.failed) {
      igDummy((ImVec2){0, 40});
      centred_text(view.error[0] ? view.error : LocalizeText("TEXT_CLIP_LOAD_FAILED"), (ImVec4){1, .45f, .45f, 1});
    } else if (!view.loaded) {
      igDummy((ImVec2){0, 40});
      centred_text(LocalizeText("TEXT_UPDATING_0A4E0B71"), (ImVec4){.65f, .7f, .75f, 1});
    } else {
      // The picture at the top, as wide as the window and at most a little over half its height.
      ImVec2 room, at;
      igGetContentRegionAvail(&room);
      igGetCursorScreenPos(&at);
      float aspect = view.clip.width > 0 && view.clip.height > 0 ? (float)view.clip.width / view.clip.height : 16.f / 9;
      float h = fminf(room.x / aspect, fmaxf(180, room.y * .56f));
      draw_video(env, at, (ImVec2){at.x + room.x, at.y + h}, false);
      igSpacing();
      if (ui_social_begin_child("##clip_below", (ImVec2){0, 0}, 0, 0)){ui_social_clip_context(true);draw_details(env,signed_in);ui_social_clip_context(false);}
      igEndChild();
      settings_popup();
      delete_popup();
      views_popup();
    }
  }
  igEnd();
  if (!open) view.open = false;
}

// In the player's UI font and size (2026-11-23): these windows had no font of their own and fell back to the monospace face.
void ui_clip_window(tenv* env){ImFont* font=env->usr->imgui_data.regular_font[env->usr->usrs.ui_font_size];if(font)igPushFont(font,font->LegacySize);
  ImGuiStyle saved=ui_social_theme_begin();clip_window_themed(env);ui_social_board_player_popups(env);ui_social_theme_end(saved);if(font)igPopFont();}
void ui_clip_chat_card(tenv* env, const char* key, const char* title, const char* victim, int score, float seconds) {
  ImVec2 room, at;
  igGetContentRegionAvail(&room);
  // As wide as the message's text column (chat text wraps 60 pixels before the right edge, beside the read mark).
  float width = fmaxf(room.x - 60, 220), picture_w = 128, height = picture_w * 9 / 16 + 12;
  igGetCursorScreenPos(&at);
  igPushID_Str(key);
  bool clicked = igInvisibleButton("##clip_chat_card", (ImVec2){width, height}, 0), hovered = igIsItemHovered(0);
  igPopID();
  ImDrawList* draw = igGetWindowDrawList();
  ImDrawList_AddRectFilled(draw, at, (ImVec2){at.x + width, at.y + height}, hovered ? 0xff3a2e24 : 0xff2b221b, 8, 0);
  ImDrawList_AddRect(draw, at, (ImVec2){at.x + width, at.y + height}, hovered ? 0xffffb060 : 0x40ffffff, 8, 0, 1);
  ImVec2 low = {at.x + 6, at.y + 6}, high = {at.x + 6 + picture_w, at.y + height - 6};
  draw_thumb(env, draw, key, low, high);
  ImDrawList_AddText_FontPtr(draw, igGetFont(), igGetFontSize() * 1.6f, (ImVec2){(low.x + high.x) * .5f - igGetFontSize() * .55f, (low.y + high.y) * .5f - igGetFontSize() * .8f}, 0xe0ffffff, ICON_PLAY, NULL, 0, NULL);
  char text[128];
  clip_time(seconds, text, sizeof(text));
  ImVec2 s;
  igCalcTextSize(&s, text, NULL, false, -1);
  ImDrawList_AddRectFilled(draw, (ImVec2){high.x - s.x - 8, high.y - s.y - 4}, (ImVec2){high.x - 2, high.y - 2}, 0xc0000000, 3, 0);
  ImDrawList_AddText_Vec2(draw, (ImVec2){high.x - s.x - 5, high.y - s.y - 3}, 0xffffffff, text, NULL);
  float x = high.x + 10, y = at.y + 8, line = igGetTextLineHeight();
  ImDrawList_PushClipRect(draw, (ImVec2){x, at.y}, (ImVec2){at.x + width - 6, at.y + height}, true);
  ImDrawList_AddText_Vec2(draw, (ImVec2){x, y}, 0xffffffff, title, NULL);
  if (victim && victim[0]) {
    char n[32] = "", killed[96];
    snprintf(killed, sizeof(killed), LocalizeText("TEXT_CLIP_KILLED"), victim);
    if (score) { dotted(score, n, sizeof(n)); snprintf(text, sizeof(text), "%s  ·  %s", killed, n); }
    else snprintf(text, sizeof(text), "%s", killed);
  } else snprintf(text, sizeof(text), "%s", LocalizeText("TEXT_CLIP_KILL_CAM"));
  ImDrawList_AddText_Vec2(draw, (ImVec2){x, y + line + 4}, 0xffb0a89c, text, NULL);
  ImDrawList_AddText_Vec2(draw, (ImVec2){x, y + line * 2 + 8}, 0xffffc58c, LocalizeText("TEXT_CLIP_CHAT_HINT"), NULL);
  ImDrawList_PopClipRect(draw);
  if (hovered) igSetMouseCursor(ImGuiMouseCursor_Hand);
  if (clicked) ui_clip_open(key);
}

void ui_clip_destroy(tenv* env) {
  close_viewer(env);
  preview_stop(env);
  forget(&public_repo.job);
  forget(&uploads_repo.job);
  forget(&battle.job);
  forget(&pending_comments.job);
  pending_comments.count=0;
  memset(clip_post_rows,0,sizeof(clip_post_rows));
  next_clip_post_row=0;
  forget(&view.detail_job);
  forget(&view.action_job);
  view.deferred_action[0]=0;
  forget(&view.views_job);
  vkDeviceWaitIdle(env->ctx->device);
  for (int i = 0; i < THUMBS; i++) thumb_release(env, &thumbs[i], false);
}
void ui_clip_reset_backend(tenv* env){
 ui_clip_destroy(env);
 memset(&public_repo,0,sizeof(public_repo));public_repo.stale=true;
 memset(&uploads_repo,0,sizeof(uploads_repo));uploads_repo.tab=3;uploads_repo.stale=true;
 active_repo=&public_repo;memset(&view,0,sizeof(view));view.volume=.8f;
 memset(&battle,0,sizeof(battle));repository_window=false;
}

#else
void ui_battle_domes(tenv* env) { (void)env; }
void ui_clip_repository(tenv* env) { (void)env; }
void ui_clip_my_uploads(tenv* env){(void)env;}
void ui_clip_open(const char* key) { (void)key; }
void ui_clip_repository_open(void) {}
void ui_clip_preview_hover(const char* local_path, const char* key) { (void)local_path, (void)key; }
void ui_clip_open_id(unsigned id) { (void)id; }
int ui_clip_unseen(void) { return 0; }
void ui_clip_window(tenv* env) { (void)env; }
void ui_clip_chat_card(tenv* env, const char* key, const char* title, const char* victim, int score, float seconds) { (void)env, (void)key, (void)title, (void)victim, (void)score, (void)seconds; }
void ui_clip_destroy(tenv* env) { (void)env; }
void ui_clip_reset_backend(tenv* env) { (void)env; }
void ui_server_stats_open(const char* server) { (void)server; }
#endif
