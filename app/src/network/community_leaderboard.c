/*
 * File:   app/src/network/community_leaderboard.c
 * Author: Vinc1047
 * Added:  before 2026-12-05
 * Last Edited by: Vinc1047 [2026-12-07]
 *
 * Notes:
 *  - HTTPS goes through WinHTTP jobs (social_https.h) on Windows and the mobile port; other builds answer "failed".
 *  - The *_want functions are called every frame: they return the cached answer and start at most one job each.
 */
#include <ctype.h>
#include "../localization.h"
#include "community_leaderboard.h"
#include <stdio.h>
#include <string.h>
#include "../user.h"
// The API answers over HTTPS only, and this build of mongoose has no TLS, so on
// Windows the request goes through WinHTTP on a worker thread, like the social
// service's requests. Other platforms still try mongoose and are told no.
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
#include "../social/social_https.h"
static social_https_job* community_job;
#endif
#include <time.h>
#include "../social/social_service.h"
#include "../social/score_flags.h"
// The social server's own leaderboard, at the origin the social features use.
#define COMMUNITY_LEADERBOARD_PATH "/v1/leaderboard"
static void community_url(char* url, size_t size) {
  char origin[256];
  social_identity_server(origin, sizeof(origin));
  snprintf(url, size, "%s" COMMUNITY_LEADERBOARD_PATH, origin);
}
#define COMMUNITY_REFRESH_SECONDS 30.0
static void copy_safe_text(char* out, size_t size, const char* value) { size_t i = 0; if (!size) return; for (; value && value[i] && i + 1 < size; i++) { unsigned char c = (unsigned char) value[i]; out[i] = c >= 32 && c <= 126 ? (char) c : '?'; } out[i] = '\0'; }
// Without the spaces some names have before or after them: they are only shown (keys never have any).
static bool copy_json_string(struct mg_str json, const char* path, char* out, size_t size) { char* value = mg_json_get_str(json, path); if (!value) return false; const char* start = value; while (*start == ' ') start++; copy_safe_text(out, size, start); mg_free(value); size_t n = strlen(out); while (n && out[n - 1] == ' ') out[--n] = 0; return true; }
static bool parse_response(community_leaderboard* leaderboard, struct mg_str body) {
  // Static: with hundreds of servers it is too big for the stack (only the main thread parses).
  static community_leaderboard parsed; memset(&parsed, 0, sizeof(parsed)); char path[96]; double now = 0;
  // An answer without the server's time is not the leaderboard.
  if (!mg_json_get_num(body, "$.now", &now) || now <= 0) return false;
  parsed.server_now = (long long) now; parsed.fetched_at = (long long) time(NULL); parsed.answered = true;
  // Each slot is read on its own piece of the answer: "$.slots[i]...." paths would scan the whole answer for
  // every field, which grows with the square of the number of servers.
  int slots_len = 0, slots_at = mg_json_get(body, "$.slots", &slots_len);
  struct mg_str slots = slots_at >= 0 && slots_len > 0 ? mg_str_n(body.buf + slots_at, (size_t) slots_len) : mg_str_n(NULL, 0);
  struct mg_str slot; size_t ofs = 0;
  while (slots.len && parsed.server_count < COMMUNITY_LEADERBOARD_MAX_SERVERS && (ofs = mg_json_next(slots, ofs, NULL, &slot)) > 0) {
    community_leaderboard_server* server = &parsed.servers[parsed.server_count]; double value = 0;
    if (!copy_json_string(slot, "$.serverKey", server->server_key, sizeof(server->server_key))) break;
    if (mg_json_get_num(slot, "$.totalPlayers", &value)) server->total_players = (int) value;
    if (mg_json_get_num(slot, "$.lastUpdated", &value)) server->last_updated = (long long) value;
    if (mg_json_get_num(slot, "$.region", &value) && value >= 0 && value <= 6) server->region = (int) value;
    copy_json_string(slot, "$.country", server->country, sizeof(server->country));
    {bool trending = false; server->trending = mg_json_get_bool(slot, "$.trending", &trending) && trending;}
    for (int ei = 0; ei < COMMUNITY_LEADERBOARD_MAX_ENTRIES; ei++) {
      snprintf(path, sizeof(path), "$.top10[%d].nick", ei);
      if (!copy_json_string(slot, path, server->entries[ei].nickname, sizeof(server->entries[ei].nickname))) break;
      snprintf(path, sizeof(path), "$.top10[%d].place", ei);
      if (mg_json_get_num(slot, path, &value)) server->entries[ei].place = (int) value;
      snprintf(path, sizeof(path), "$.top10[%d].score", ei);
      if (mg_json_get_num(slot, path, &value)) server->entries[ei].score = (int) value;
      server->entry_count++;
    }
    parsed.server_count++;
  }
  // No servers is an answer too: no observer is running.
  parsed.last_request_at = leaderboard->last_request_at; parsed.last_success_at = glfwGetTime();
  snprintf(parsed.status, sizeof(parsed.status), LocalizeText("TEXT_UPDATED_SERVER_5A58CFFB"), parsed.server_count, parsed.server_count == 1 ? "" : "s");
  *leaderboard = parsed; return true;
}
static void community_http_callback(struct mg_connection* c, int event, void* event_data) 
{
  community_leaderboard* lb = c->fn_data;
  if (event == MG_EV_HTTP_MSG) 
  { 
      struct mg_http_message* hm = event_data; 
      bool ok = hm->uri.len >= 3 && memcmp(hm->uri.buf, "200", 3) == 0; 
      if (!ok || !parse_response(lb, hm->body)) 
          snprintf(lb->status,sizeof(lb->status),"%s",LocalizeText("TEXT_LEADERBOARD_DATA_UNAVAILABLE_E92C8FF4")); 
      lb->refreshing = false; 
      c->is_closing = true; 
  }
  else if ((event == MG_EV_ERROR || event == MG_EV_CLOSE) && lb->refreshing) 
  { 
      lb->refreshing = false; 
      snprintf(lb->status,sizeof(lb->status),"%s",LocalizeText("TEXT_LEADERBOARD_REQUEST_FAILED_9E7FCD31")); 
  }
}
void community_leaderboard_init(community_leaderboard* lb) { memset(lb, 0, sizeof(*lb)); snprintf(lb->status,sizeof(lb->status),"%s",LocalizeText("TEXT_READY_5FA7AAC5")); }
void community_leaderboard_refresh(tenv* env) 
{
  community_leaderboard* lb = &env->usr->gdata.community_leaderboard; 
  if (lb->refreshing) 
      return;
  lb->last_request_at = glfwGetTime(); 
  lb->refreshing = true; 
  snprintf(lb->status,sizeof(lb->status),"%s",LocalizeText("TEXT_UPDATING_0A4E0B71"));
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  char url[320]; community_url(url, sizeof(url));
  community_job = social_https_begin(url, "", NULL);
  if (!community_job)
  {
      lb->refreshing = false;
      snprintf(lb->status,sizeof(lb->status),"%s",LocalizeText("TEXT_COULD_NOT_START_LEADERBOARD_REQUEST_D6E75BF6"));
  }
  return;
#endif
  char plain_url[320]; community_url(plain_url, sizeof(plain_url));
  struct mg_connection* c = mg_http_connect(&env->usr->gdata.network_manager, plain_url, community_http_callback, lb);
  if (!c) 
  { 
      lb->refreshing = false; 
      snprintf(lb->status,sizeof(lb->status),"%s",LocalizeText("TEXT_COULD_NOT_START_LEADERBOARD_REQUEST_D6E75BF6")); 
      return; 
  }
  struct mg_str host = mg_url_host(plain_url);
  mg_printf(c, "GET " COMMUNITY_LEADERBOARD_PATH " HTTP/1.1\r\nHost: %.*s\r\nAccept: application/json\r\nConnection: close\r\n\r\n", (int) host.len, host.buf);
}
long long community_leaderboard_age(const community_leaderboard* lb, const community_leaderboard_server* server) {
  if (!lb->answered || server->last_updated <= 0) return -1;
  long long age = lb->server_now - server->last_updated + ((long long) time(NULL) - lb->fetched_at);
  return age < 0 ? 0 : age;
}
// Takes the finished request's answer; the worker never touches the leaderboard itself.
static void community_leaderboard_collect(community_leaderboard* lb)
{
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  social_https_job* job = community_job;
  if (!job || !InterlockedCompareExchange(&job->done, 0, 0))
      return;
  community_job = NULL;
  lb->refreshing = false;
  if (!job->status)
      snprintf(lb->status,sizeof(lb->status),"%s",LocalizeText("TEXT_LEADERBOARD_REQUEST_FAILED_9E7FCD31"));
  else if (job->status != 200 || !job->response || !parse_response(lb, mg_str_n(job->response, job->length)))
      snprintf(lb->status,sizeof(lb->status),"%s",LocalizeText("TEXT_LEADERBOARD_DATA_UNAVAILABLE_E92C8FF4"));
  social_https_release(job);
#else
  (void)lb;
#endif
}
void community_leaderboard_poll(tenv* env) { community_leaderboard* lb = &env->usr->gdata.community_leaderboard; community_leaderboard_collect(lb); if (!lb->refreshing && (lb->last_request_at == 0 || glfwGetTime() < lb->last_request_at /* the game restarted the clock */ || glfwGetTime() - lb->last_request_at >= COMMUNITY_REFRESH_SECONDS)) community_leaderboard_refresh(env); }

// The Top Scores board (see community_leaderboard.h).
#define SCORE_BOARD_PATH "/v1/score-board"
#define SCORE_BOARD_REFRESH_SECONDS 60.0
static score_board board;
static int board_asked_period = -1, board_asked_region = -1, board_kind, board_mark, board_order, board_asked_kind = -1, board_asked_mark = -1, board_asked_order = -1;
static long long board_day, board_asked_day = -1;
// The player search (Highest Scores, Total Score, Game Time): what was typed, and what the board shown was asked with.
static char board_search[33], board_asked_search[33];
// Show Approved only: the boards without tagged entries (and an opened player's games too).
static bool board_approved, board_asked_approved;
void score_board_set_approved(bool approved) { board_approved = approved; }
void score_board_set_day(long long day) { board_day = day; }
void score_board_set_search(const char* text) {
  char trimmed[33]; snprintf(trimmed, sizeof(trimmed), "%s", text ? text : "");
  char* start = trimmed; while (*start == ' ') start++;
  size_t n = strlen(start); while (n && start[n - 1] == ' ') start[--n] = 0;
  snprintf(board_search, sizeof(board_search), "%s", start);
}
void score_board_set_kind(int kind, int mark, int order) { board_kind = kind >= 0 && kind <= SCORE_KIND_DOMINATION ? kind : 0; board_mark = board_kind == SCORE_KIND_QUICKEST ? mark : 0; board_order = board_kind == SCORE_KIND_TIME ? order : 0; }
static const char* const board_kinds[5] = {"", "total", "quickest", "time", "domination"};
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job* board_job;
#endif
static const char* const board_periods[5] = {"day", "week", "month", "day", "all"};
const score_board* score_board_get(void) { return &board; }
void score_board_invalidate(void) { board_asked_period = board_asked_region = -1; }
static social_reserved board_reserved[SOCIAL_RESERVED];
static int board_reserved_count;
const struct social_reserved* score_board_reserved(int* count) { *count = board_reserved_count; return board_reserved; }
// One entry of a board's answer ($.entries[i]); false when there is none.
static bool parse_score_entry(struct mg_str body, int i, score_board_entry* e) {
  double value = 0; char path[64];
  snprintf(path, sizeof(path), "$.entries[%d].name", i);
  if (!copy_json_string(body, path, e->name, sizeof(e->name))) return false;
  snprintf(path, sizeof(path), "$.entries[%d].score", i); if (mg_json_get_num(body, path, &value)) e->score = (int) value;
  snprintf(path, sizeof(path), "$.entries[%d].region", i); if (mg_json_get_num(body, path, &value) && value >= 0 && value <= 6) e->region = (int) value;
  snprintf(path, sizeof(path), "$.entries[%d].at", i); if (mg_json_get_num(body, path, &value)) e->at = (long long) value;
  value = 0; snprintf(path, sizeof(path), "$.entries[%d].account", i); if (mg_json_get_num(body, path, &value)) e->account = (unsigned) value;
  value = 0; snprintf(path, sizeof(path), "$.entries[%d].reserved", i); if (mg_json_get_num(body, path, &value)) e->reserved = (unsigned) value;
  snprintf(path, sizeof(path), "$.entries[%d].server", i); copy_json_string(body, path, e->server, sizeof(e->server));
  snprintf(path, sizeof(path), "$.entries[%d].handle", i); copy_json_string(body, path, e->handle, sizeof(e->handle));
  snprintf(path, sizeof(path), "$.entries[%d].reservedName", i); copy_json_string(body, path, e->reserved_name, sizeof(e->reserved_name));
  snprintf(path, sizeof(path), "$.entries[%d].multiTag", i); copy_json_string(body, path, e->multi_tag, sizeof(e->multi_tag));
  snprintf(path, sizeof(path), "$.entries[%d].playedAs", i); copy_json_string(body, path, e->played_as, sizeof(e->played_as));
  snprintf(path, sizeof(path), "$.entries[%d].live", i); mg_json_get_bool(body, path, &e->live);
  snprintf(path, sizeof(path), "$.entries[%d].botted", i); mg_json_get_bool(body, path, &e->botted);
  snprintf(path, sizeof(path), "$.entries[%d].key", i); copy_json_string(body, path, e->key, sizeof(e->key));
  snprintf(path, sizeof(path), "$.entries[%d].record", i); copy_json_string(body, path, e->record, sizeof(e->record));
  value = 0; snprintf(path, sizeof(path), "$.entries[%d].flood.start", i); if (mg_json_get_num(body, path, &value)) e->flood_start = (long long) value;
  value = 0; snprintf(path, sizeof(path), "$.entries[%d].flood.end", i); if (mg_json_get_num(body, path, &value)) e->flood_end = (long long) value;
  value = 0; snprintf(path, sizeof(path), "$.entries[%d].flood.peak", i); if (mg_json_get_num(body, path, &value)) e->flood_peak = (int) value;
  for (int k = 0; e->flood_start && k < SCORE_BOARD_FLOOD_NAMES; k++) {
    snprintf(path, sizeof(path), "$.entries[%d].flood.names[%d]", i, k);
    if (!copy_json_string(body, path, e->flood_names[k], sizeof(e->flood_names[k]))) break;
    e->flood_name_count++;
  }
  snprintf(path, sizeof(path), "$.entries[%d].anonymous", i); mg_json_get_bool(body, path, &e->anonymous);
  snprintf(path, sizeof(path), "$.entries[%d]", i); score_flags_parse(body, path, &e->flags); e->rivalless = e->flags.rivalless;
  {bool quick = false; snprintf(path, sizeof(path), "$.entries[%d].quickProof", i); e->quick_proof = mg_json_get_bool(body, path, &quick) && quick;}
  value = 0; snprintf(path, sizeof(path), "$.entries[%d].games", i); if (mg_json_get_num(body, path, &value)) e->games = (int) value;
  value = 0; snprintf(path, sizeof(path), "$.entries[%d].seconds", i); if (mg_json_get_num(body, path, &value)) e->seconds = (long long) value;
  value = 0; snprintf(path, sizeof(path), "$.entries[%d].mark", i); if (mg_json_get_num(body, path, &value)) e->mark = (int) value;
  snprintf(path, sizeof(path), "$.entries[%d].estimated", i); mg_json_get_bool(body, path, &e->estimated);
  snprintf(path, sizeof(path), "$.entries[%d].rough", i); mg_json_get_bool(body, path, &e->rough);
  value = 0; snprintf(path, sizeof(path), "$.entries[%d].longest", i); if (mg_json_get_num(body, path, &value)) e->longest = (long long) value;
  value = 0; snprintf(path, sizeof(path), "$.entries[%d].place", i); if (mg_json_get_num(body, path, &value)) e->place = (int) value;
  value = 0; snprintf(path, sizeof(path), "$.entries[%d].client", i); if (mg_json_get_num(body, path, &value) && value >= 0 && value <= 255) e->client = (unsigned char) value;
  snprintf(path, sizeof(path), "$.entries[%d].clientHidden", i); mg_json_get_bool(body, path, &e->client_hidden);
  return true;
}
// A page of the board: in place of the one shown, or (Load more) after its entries.
static bool parse_board(struct mg_str body) {
  static score_board parsed; double now = 0, value = 0; char path[64];
  bool appending = board.appending; board.appending = false;
  if (!mg_json_get_num(body, "$.now", &now) || now <= 0) return false;
  if (appending) parsed = board; else memset(&parsed, 0, sizeof(parsed));
  parsed.server_now = (long long) now; parsed.fetched_at = (long long) time(NULL); parsed.answered = true;
  parsed.period = board_asked_period; parsed.region = board_asked_region; parsed.day = board_asked_day; parsed.last_request_at = board.last_request_at;
  parsed.kind = board_asked_kind; parsed.mark = board_asked_mark; parsed.order = board_asked_order;
  snprintf(parsed.search, sizeof(parsed.search), "%s", board_asked_search);
  parsed.approved = board_asked_approved;
  if (!appending) for (int i = 0; i < SCORE_BOARD_MARKS; i++) {
    snprintf(path, sizeof(path), "$.marks[%d].mark", i); value = 0;
    if (!mg_json_get_num(body, path, &value)) break;
    parsed.marks[i] = (int) value;
    snprintf(path, sizeof(path), "$.marks[%d].count", i); value = 0; mg_json_get_num(body, path, &value); parsed.mark_players[i] = (int) value;
    parsed.mark_count++;
  }
  for (int i = 0, first = parsed.count; i < SCORE_BOARD_PAGE && first + i < SCORE_BOARD_ENTRIES; i++) {
    score_board_entry* e = &parsed.entries[first + i]; memset(e, 0, sizeof(*e));
    if (!parse_score_entry(body, i, e)) break;
    parsed.count++;
  }
  // The reserved accounts, replaced as a whole.
  board_reserved_count = 0;
  for (int i = 0; i < SOCIAL_RESERVED; i++) {
    social_reserved* r = &board_reserved[board_reserved_count];
    memset(r, 0, sizeof(*r));
    snprintf(path, sizeof(path), "$.reserved[%d].name", i);
    if (!copy_json_string(body, path, r->name, sizeof(r->name))) break;
    snprintf(path, sizeof(path), "$.reserved[%d].id", i); value = 0; mg_json_get_num(body, path, &value); r->id = (social_id) value;
    snprintf(path,sizeof(path),"$.reserved[%d].region",i);value=0;mg_json_get_num(body,path,&value);r->region=(int)value;
    snprintf(path, sizeof(path), "$.reserved[%d].kills", i); value = 0; mg_json_get_num(body, path, &value); r->kills = (int) value;
    snprintf(path, sizeof(path), "$.reserved[%d].deaths", i); value = 0; mg_json_get_num(body, path, &value); r->deaths = (int) value;
    snprintf(path, sizeof(path), "$.reserved[%d].bestScore", i); value = 0; mg_json_get_num(body, path, &value); r->best_score = (int) value;
    snprintf(path, sizeof(path), "$.reserved[%d].playTime", i); value = 0; mg_json_get_num(body, path, &value); r->play_time = (int64_t) value;
    snprintf(path, sizeof(path), "$.reserved[%d].bestFlags", i); r->has_best_flags = score_flags_parse(body, path, &r->best_flags);
    for (int k = 0; k < SOCIAL_RESERVED_TRIGGERS; k++) {
      snprintf(path, sizeof(path), "$.reserved[%d].triggers[%d]", i, k);
      if (!copy_json_string(body, path, r->triggers[k], sizeof(r->triggers[k]))) break;
      r->trigger_count++;
    }
    board_reserved_count++;
  }
  snprintf(parsed.status, sizeof(parsed.status), "%s", LocalizeText("TEXT_READY_5FA7AAC5"));
  board = parsed; return true;
}
static void board_failed(const char* id) { board.refreshing = false; board.appending = false; snprintf(board.status, sizeof(board.status), "%s", LocalizeText(id)); }
#if !defined(_WIN32) && !defined(VLITHER_WIN32_API)
static void board_http_callback(struct mg_connection* c, int event, void* event_data) {
  if (event == MG_EV_HTTP_MSG) {
    struct mg_http_message* hm = event_data;
    bool ok = hm->uri.len >= 3 && memcmp(hm->uri.buf, "200", 3) == 0;
    if (!ok || !parse_board(hm->body)) board_failed("TEXT_LEADERBOARD_DATA_UNAVAILABLE_E92C8FF4");
    board.refreshing = false;
    c->is_closing = true;
  } else if ((event == MG_EV_ERROR || event == MG_EV_CLOSE) && board.refreshing) board_failed("TEXT_LEADERBOARD_REQUEST_FAILED_9E7FCD31");
}
#endif
static void board_request(tenv* env, int offset);
void score_board_poll(tenv* env, int period, int region) {
  // All time is asked for on every board, Highest Scores included (it was turned into today there, so its answer
  // never matched the page and it showed "Ready" with nothing under it).
  if (period < 0 || period > SCORE_BOARD_ALL_TIME) period = 0;
  if (region < 0 || region > 6) region = 0;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  social_https_job* job = board_job;
  if (job && InterlockedCompareExchange(&job->done, 0, 0)) {
    board_job = NULL;
    board.refreshing = false;
    if (!job->status) board_failed("TEXT_LEADERBOARD_REQUEST_FAILED_9E7FCD31");
    else if (job->status != 200 || !job->response || !parse_board(mg_str_n(job->response, job->length))) board_failed("TEXT_LEADERBOARD_DATA_UNAVAILABLE_E92C8FF4");
    social_https_release(job);
  }
#endif
  bool other = period != board_asked_period || region != board_asked_region || (period == SCORE_BOARD_DATE && board_day != board_asked_day) || board_kind != board_asked_kind || board_mark != board_asked_mark || board_order != board_asked_order || strcmp(board_kind == SCORE_KIND_QUICKEST || board_kind == SCORE_KIND_DOMINATION ? "" : board_search, board_asked_search) || board_approved != board_asked_approved;
  if (board.refreshing || (!other && glfwGetTime() - board.last_request_at < SCORE_BOARD_REFRESH_SECONDS && glfwGetTime() >= board.last_request_at)) return;
  board_asked_period = period; board_asked_region = region; board_asked_day = period == SCORE_BOARD_DATE ? board_day : 0; board_asked_kind = board_kind; board_asked_mark = board_mark; board_asked_order = board_order;
  snprintf(board_asked_search, sizeof(board_asked_search), "%s", board_kind == SCORE_KIND_QUICKEST || board_kind == SCORE_KIND_DOMINATION ? "" : board_search);
  board_asked_approved = board_approved;
  board_request(env, 0);
}
void score_board_more(tenv* env) {
  if (board.refreshing || !board.answered || board.kind != SCORE_KIND_QUICKEST || !board.mark || board.count + SCORE_BOARD_PAGE > SCORE_BOARD_ENTRIES) return;
  board.appending = true;
  board_request(env, board.count);
}
static void board_request(tenv* env, int offset) {
  int period = board_asked_period, region = board_asked_region;
  board.last_request_at = glfwGetTime();
  board.refreshing = true;
  snprintf(board.status, sizeof(board.status), "%s", LocalizeText("TEXT_UPDATING_0A4E0B71"));
  char origin[256], url[640];
  social_identity_server(origin, sizeof(origin));
  // A past day: period=day&date=YYYY-MM-DD.
  char query[320];
  if (period == SCORE_BOARD_DATE) { time_t day = (time_t) board_day; struct tm* t = gmtime(&day); snprintf(query, sizeof(query), "period=day&date=%04d-%02d-%02d", t ? t->tm_year + 1900 : 1970, t ? t->tm_mon + 1 : 1, t ? t->tm_mday : 1); }
  else snprintf(query, sizeof(query), "period=%s", board_periods[period]);
  // The other boards, and Quickest Rankers' opened goal from offset.
  char kind[64] = "";
  if (board_asked_kind) snprintf(kind, sizeof(kind), board_asked_mark ? "&board=%s&mark=%d&offset=%d" : board_asked_order ? "&board=%s&order=longest" : "&board=%s", board_kinds[board_asked_kind], board_asked_mark, offset);
  strncat(query, kind, sizeof(query) - strlen(query) - 1);
  if (board_asked_approved) strncat(query, "&approved=1", sizeof(query) - strlen(query) - 1);
  // The search, its letters other than A-Z, a-z and 0-9 as %XX.
  if (board_asked_search[0]) {
    char q[3 * sizeof(board_asked_search) + 4] = "&q="; size_t n = 3;
    for (const unsigned char* c = (const unsigned char*) board_asked_search; *c && n + 4 < sizeof(q); c++) {
      if (isalnum(*c)) q[n++] = (char) *c; else n += (size_t) snprintf(q + n, sizeof(q) - n, "%%%02X", *c);
    }
    q[n] = 0;
    strncat(query, q, sizeof(query) - strlen(query) - 1);
  }
  snprintf(url, sizeof(url), "%s" SCORE_BOARD_PATH "?%s&region=%d", origin, query, region);
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  (void) env;
  board_job = social_https_begin(url, "", NULL);
  if (!board_job) board_failed("TEXT_COULD_NOT_START_LEADERBOARD_REQUEST_D6E75BF6");
#else
  struct mg_connection* c = mg_http_connect(&env->usr->gdata.network_manager, url, board_http_callback, NULL);
  if (!c) { board_failed("TEXT_COULD_NOT_START_LEADERBOARD_REQUEST_D6E75BF6"); return; }
  struct mg_str host = mg_url_host(url);
  mg_printf(c, "GET " SCORE_BOARD_PATH "?%s&region=%d HTTP/1.1\r\nHost: %.*s\r\nAccept: application/json\r\nConnection: close\r\n\r\n", query, region, (int) host.len, host.buf);
#endif
}

// One player's games, opened on Total Score or Game Time (see community_leaderboard.h): GET /v1/score-board with
// board=games, fifty at a time.
static score_games games;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job* games_job;
#endif
const score_games* score_games_get(void) { return &games; }
static bool parse_games(struct mg_str body) {
  double value = 0;
  if (!games.appending) games.count = 0;
  games.appending = false;
  for (int i = 0; games.count < SCORE_GAMES_MAX; i++) {
    score_board_entry* e = &games.entries[games.count]; memset(e, 0, sizeof(*e));
    if (!parse_score_entry(body, i, e)) break;
    games.count++;
  }
  if (mg_json_get_num(body, "$.marks[0].count", &value)) games.total = (int) value;
  games.answered = true;
  return true;
}
static void games_failed(void) { games.refreshing = false; games.appending = false; games.answered = true; }
#if !defined(_WIN32) && !defined(VLITHER_WIN32_API)
static void games_http_callback(struct mg_connection* c, int event, void* event_data) {
  if (event == MG_EV_HTTP_MSG) {
    struct mg_http_message* hm = event_data;
    bool ok = hm->uri.len >= 3 && memcmp(hm->uri.buf, "200", 3) == 0;
    if (!ok || !parse_games(hm->body)) games_failed();
    games.refreshing = false;
    c->is_closing = true;
  } else if ((event == MG_EV_ERROR || event == MG_EV_CLOSE) && games.refreshing) games_failed();
}
#endif
void score_games_poll(tenv* env, const char* key, int period, int region, bool more) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  social_https_job* job = games_job;
  if (job && InterlockedCompareExchange(&job->done, 0, 0)) {
    games_job = NULL;
    games.refreshing = false;
    if (job->status != 200 || !job->response || !parse_games(mg_str_n(job->response, job->length))) games_failed();
    social_https_release(job);
  }
#endif
  if (!key || !key[0] || games.refreshing) return;
  bool other = strcmp(key, games.key) || period != games.period || region != games.region || (period == SCORE_BOARD_DATE && board_day != games.day) || games.approved != board_approved;
  if (!other && !more) return;
  if (more && (other || !games.answered || games.count >= games.total || games.count + 50 > SCORE_GAMES_MAX)) return;
  if (other) { snprintf(games.key, sizeof(games.key), "%s", key); games.period = period; games.region = region; games.day = board_day; games.approved = board_approved; games.count = games.total = 0; games.answered = false; }
  games.appending = more; games.refreshing = true;
  // The key goes into the query as it is, but for the characters a URL cannot carry.
  char escaped[128] = ""; size_t at = 0;
  for (const char* c = key; *c && at + 4 < sizeof(escaped); c++) {
    if (isalnum((unsigned char) *c) || *c == '-' || *c == '_' || *c == '.') escaped[at++] = *c;
    else at += (size_t) snprintf(escaped + at, sizeof(escaped) - at, "%%%02X", (unsigned char) *c);
  }
  escaped[at] = 0;
  char query[256];
  if (period == SCORE_BOARD_DATE) { time_t day = (time_t) board_day; struct tm* t = gmtime(&day); snprintf(query, sizeof(query), "period=day&date=%04d-%02d-%02d", t ? t->tm_year + 1900 : 1970, t ? t->tm_mon + 1 : 1, t ? t->tm_mday : 1); }
  else snprintf(query, sizeof(query), "period=%s", board_periods[period >= 0 && period <= SCORE_BOARD_ALL_TIME ? period : 0]);
  size_t used = strlen(query); snprintf(query + used, sizeof(query) - used, "&board=games&key=%s&offset=%d&region=%d%s", escaped, more ? games.count : 0, region, games.approved ? "&approved=1" : "");
  char origin[256], url[512];
  social_identity_server(origin, sizeof(origin));
  snprintf(url, sizeof(url), "%s" SCORE_BOARD_PATH "?%s", origin, query);
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  (void) env;
  games_job = social_https_begin(url, "", NULL);
  if (!games_job) games_failed();
#else
  struct mg_connection* c = mg_http_connect(&env->usr->gdata.network_manager, url, games_http_callback, NULL);
  if (!c) { games_failed(); return; }
  struct mg_str host = mg_url_host(url);
  mg_printf(c, "GET " SCORE_BOARD_PATH "?%s HTTP/1.1\r\nHost: %.*s\r\nAccept: application/json\r\nConnection: close\r\n\r\n", query, (int) host.len, host.buf);
#endif
}

// The Top Clans board and a clan's players (see community_leaderboard.h). Windows asks with WinHTTP, as for Top
// Scores; elsewhere the boards say they are unavailable.
#define CLAN_BOARD_REFRESH_SECONDS 60.0
static clan_board clan_boards[2];
static clan_players clan_player_lists[3];
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job* clan_board_jobs[2];
static social_https_job* clan_player_jobs[3];
#endif
void clan_board_invalidate(void) { for (int i = 0; i < 2; i++) { clan_boards[i].last_request_at = -1000; clan_player_lists[i].last_request_at = -1000; } clan_player_lists[2].last_request_at=-1000; }
static void clan_query(char* out, size_t size, int period, int region, long long day) {
  if (period == CLAN_BOARD_ALL_TIME) { snprintf(out,size,"period=all&region=%d",region); return; }
  if (period == SCORE_BOARD_DATE) { time_t at = (time_t) day; struct tm* t = gmtime(&at); snprintf(out, size, "period=day&date=%04d-%02d-%02d&region=%d", t ? t->tm_year + 1900 : 1970, t ? t->tm_mon + 1 : 1, t ? t->tm_mday : 1, region); }
  else snprintf(out, size, "period=%s&region=%d", board_periods[period < 0 || period > 2 ? 0 : period], region);
}
static bool parse_clan_board(clan_board* into, struct mg_str body) {
  double now = 0, value = 0; char path[64];
  if (!mg_json_get_num(body, "$.now", &now) || now <= 0) return false;
  into->count = 0; into->claimable_count = 0;
  for (int i = 0; i < CLAN_BOARD_ENTRIES; i++) {
    clan_board_entry* e = &into->entries[into->count]; memset(e, 0, sizeof(*e));
    snprintf(path, sizeof(path), "$.clans[%d].key", i); if (!copy_json_string(body, path, e->key, sizeof(e->key))) break;
    snprintf(path, sizeof(path), "$.clans[%d].tag", i); copy_json_string(body, path, e->tag, sizeof(e->tag));
    snprintf(path, sizeof(path), "$.clans[%d].name", i); copy_json_string(body, path, e->name, sizeof(e->name));
    for (int k = 0; k < 4; k++) { snprintf(path, sizeof(path), "$.clans[%d].tags[%d]", i, k); if (!copy_json_string(body, path, e->tags[k], sizeof(e->tags[k]))) break; e->tag_count++; }
#define CLAN_NUM(field, out) value = 0; snprintf(path, sizeof(path), "$.clans[%d]." field, i); if (mg_json_get_num(body, path, &value)) out = (int) value;
    CLAN_NUM("team", e->team) CLAN_NUM("claimable", e->claimable) CLAN_NUM("players", e->players) CLAN_NUM("games", e->games)
    CLAN_NUM("score50k", e->score_50k) CLAN_NUM("score100k", e->score_100k) CLAN_NUM("score300k", e->score_300k) CLAN_NUM("best", e->best)
    value = -1; snprintf(path, sizeof(path), "$.clans[%d].color", i); if (mg_json_get_num(body, path, &value) && value >= 0) { e->color = (unsigned) value; e->has_color = true; }
    CLAN_NUM("points", e->points) CLAN_NUM("region", e->region) CLAN_NUM("invalid", e->invalid) CLAN_NUM("realPoints", e->real_points) CLAN_NUM("nerfedPoints", e->nerfed_points) CLAN_NUM("lostPoints", e->lost_points) CLAN_NUM("level", e->level)
    value = 0; snprintf(path, sizeof(path), "$.clans[%d].invalidPoints", i); if (mg_json_get_num(body, path, &value)) e->invalid_points = (long long) value;
    value = 0; snprintf(path, sizeof(path), "$.clans[%d].invalidShare", i); if (mg_json_get_num(body, path, &value)) e->invalid_share = (float) value;
    value = 0; snprintf(path, sizeof(path), "$.clans[%d].todayScore", i); if (mg_json_get_num(body, path, &value)) e->today_score = (long long) value;
    value = 0; snprintf(path, sizeof(path), "$.clans[%d].totalScore", i); if (mg_json_get_num(body, path, &value)) e->total_score = (long long) value;
    CLAN_NUM("mvp.account", e->mvp_account) CLAN_NUM("mvp.reserved", e->mvp_reserved) CLAN_NUM("mvp.score", e->mvp_score)
    value = 0; snprintf(path, sizeof(path), "$.clans[%d].mvp.contribution", i); if (mg_json_get_num(body, path, &value)) e->mvp_contribution = (long long)value;
    value = 0; snprintf(path, sizeof(path), "$.clans[%d].mvp.percent", i); if (mg_json_get_num(body, path, &value)) e->mvp_percent = (float)value;
    snprintf(path, sizeof(path), "$.clans[%d].mvp.name", i); copy_json_string(body, path, e->mvp_name, sizeof(e->mvp_name));
    snprintf(path, sizeof(path), "$.clans[%d].mvp.handle", i); copy_json_string(body, path, e->mvp_handle, sizeof(e->mvp_handle));
    snprintf(path, sizeof(path), "$.clans[%d].mvp.reservedName", i); copy_json_string(body, path, e->mvp_reserved_name, sizeof(e->mvp_reserved_name));
#undef CLAN_NUM
    into->count++;
  }
  for (int i = 0; i < CLAN_BOARD_CLAIMABLE; i++) {
    clan_board_claimable* c = &into->claimable[into->claimable_count]; memset(c, 0, sizeof(*c));
    snprintf(path, sizeof(path), "$.claimable[%d].tag", i); if (!copy_json_string(body, path, c->tag, sizeof(c->tag))) break;
    snprintf(path, sizeof(path), "$.claimable[%d].name", i); copy_json_string(body, path, c->name, sizeof(c->name));
    value = -1; snprintf(path, sizeof(path), "$.claimable[%d].color", i); if (mg_json_get_num(body, path, &value) && value >= 0) { c->color = (unsigned) value; c->has_color = true; }
    for (int k = 0; k < 2; k++) { snprintf(path, sizeof(path), "$.claimable[%d].tags[%d]", i, k); if (!copy_json_string(body, path, c->tags[k], sizeof(c->tags[k]))) break; c->tag_count++; }
    snprintf(path, sizeof(path), "$.claimable[%d].id", i); value = 0; mg_json_get_num(body, path, &value); c->id = (unsigned) value;
    snprintf(path, sizeof(path), "$.claimable[%d].region", i); value = 0; mg_json_get_num(body, path, &value); c->region = (int) value;
    snprintf(path, sizeof(path), "$.claimable[%d].paused", i); value = 0; mg_json_get_num(body, path, &value); c->paused = (unsigned) value;
    snprintf(path, sizeof(path), "$.claimable[%d].pausedTag", i); copy_json_string(body, path, c->paused_tag, sizeof(c->paused_tag));
    snprintf(path, sizeof(path), "$.claimable[%d].pausedName", i); copy_json_string(body, path, c->paused_name, sizeof(c->paused_name));
    into->claimable_count++;
  }
  into->answered = true; snprintf(into->status, sizeof(into->status), "%s", LocalizeText("TEXT_READY_5FA7AAC5"));
  return true;
}
static bool parse_clan_players(clan_players* into, struct mg_str body) {
  double value = 0; char path[64];
  if (!mg_json_get_num(body, "$.now", &value)) return false;
  clan_player page[CLAN_PLAYERS_PAGE];int count=0;
  for (int i = 0; i < CLAN_PLAYERS_PAGE; i++) {
    clan_player* p = &page[count]; memset(p, 0, sizeof(*p));
    snprintf(path, sizeof(path), "$.players[%d].name", i); if (!copy_json_string(body, path, p->name, sizeof(p->name))) break;
    snprintf(path, sizeof(path), "$.players[%d].handle", i); copy_json_string(body, path, p->handle, sizeof(p->handle));
    snprintf(path, sizeof(path), "$.players[%d].key", i); copy_json_string(body, path, p->key, sizeof(p->key));
    snprintf(path, sizeof(path), "$.players[%d].reservedName", i); copy_json_string(body, path, p->reserved_name, sizeof(p->reserved_name));
    snprintf(path, sizeof(path), "$.players[%d].multiTag", i); copy_json_string(body, path, p->multi_tag, sizeof(p->multi_tag));
#define PLAYER_NUM(field, out) value = 0; snprintf(path, sizeof(path), "$.players[%d]." field, i); if (mg_json_get_num(body, path, &value)) out = (int) value;
    PLAYER_NUM("account", p->account) PLAYER_NUM("reserved", p->reserved) PLAYER_NUM("games", p->games) PLAYER_NUM("best", p->best)
    PLAYER_NUM("score50k", p->score_50k) PLAYER_NUM("score100k", p->score_100k) PLAYER_NUM("score300k", p->score_300k)
    value = 0; snprintf(path, sizeof(path), "$.players[%d].contribution", i); if (mg_json_get_num(body, path, &value)) p->contribution = (long long)value;
    value = 0; snprintf(path, sizeof(path), "$.players[%d].percent", i); if (mg_json_get_num(body, path, &value)) p->percent = (float)value;
    // The clan's Other Members: shown under its name in the player's language, no profile behind it.
    snprintf(path, sizeof(path), "$.players[%d].other", i); if (mg_json_get_bool(body, path, &p->other) && p->other) snprintf(p->name, sizeof(p->name), "%s", LocalizeText("TEXT_CLAN_OTHER_MEMBERS"));
#undef PLAYER_NUM
    count++;
  }
  int base=into->request_offset?into->count:0;
  if(base+count>into->capacity){int capacity=base+count+CLAN_PLAYERS_PAGE;clan_player* rows=realloc(into->list,(size_t)capacity*sizeof(*rows));if(!rows)return false;into->list=rows;into->capacity=capacity;}
  into->count=base;
  for(int i=0;i<count;i++){bool found=false;for(int j=0;j<into->count;j++)if(!strcmp(into->list[j].key,page[i].key)){into->list[j]=page[i];found=true;break;}if(!found)into->list[into->count++]=page[i];}
  value=0;into->total=mg_json_get_num(body,"$.total",&value)?(int)value:into->count;
  value=0;into->tracked=mg_json_get_num(body,"$.tracked",&value)?(int)value:into->total;
  value=0;into->next_offset=mg_json_get_num(body,"$.nextOffset",&value)?(int)value:into->count;
  value=0;if(mg_json_get_num(body,"$.median",&value))into->median=(float)value;
  into->failed=false;into->answered = true;
  return true;
}
const clan_board* clan_board_want(int slot, int period, int region, long long day) {
  clan_board* b = &clan_boards[slot & 1];
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  social_https_job* job = clan_board_jobs[slot & 1];
  if (job && InterlockedCompareExchange(&job->done, 0, 0)) {
    clan_board_jobs[slot & 1] = NULL; b->refreshing = false;
    if (job->status != 200 || !job->response || !parse_clan_board(b, mg_str_n(job->response, job->length))) snprintf(b->status, sizeof(b->status), "%s", LocalizeText("TEXT_LEADERBOARD_DATA_UNAVAILABLE_E92C8FF4"));
    social_https_release(job);
  }
#endif
  if (period != SCORE_BOARD_DATE) day = 0;
  bool other = period != b->period || region != b->region || day != b->day || !b->last_request_at;
  if (b->refreshing || (!other && glfwGetTime() - b->last_request_at < CLAN_BOARD_REFRESH_SECONDS && glfwGetTime() >= b->last_request_at)) return b;
  if (other) { b->answered = false; b->count = 0; }
  b->period = period; b->region = region; b->day = day; b->last_request_at = glfwGetTime();
  snprintf(b->status, sizeof(b->status), "%s", LocalizeText("TEXT_UPDATING_0A4E0B71"));
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  char origin[256], query[96], url[512]; social_identity_server(origin, sizeof(origin)); clan_query(query, sizeof(query), period, region, day);
  snprintf(url, sizeof(url), "%s/v1/clan-board?%s", origin, query);
  b->refreshing = (clan_board_jobs[slot & 1] = social_https_begin(url, "", NULL)) != NULL;
  if (!b->refreshing) snprintf(b->status, sizeof(b->status), "%s", LocalizeText("TEXT_COULD_NOT_START_LEADERBOARD_REQUEST_D6E75BF6"));
#else
  snprintf(b->status, sizeof(b->status), "%s", LocalizeText("TEXT_LEADERBOARD_DATA_UNAVAILABLE_E92C8FF4"));
#endif
  return b;
}
static const clan_players* clan_players_want_filtered(int slot, const char* key, int period, int region, long long day,int milestone) {
  clan_players* p = &clan_player_lists[slot];
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  social_https_job* job = clan_player_jobs[slot];
  if (job && InterlockedCompareExchange(&job->done, 0, 0)) {
    clan_player_jobs[slot] = NULL; p->refreshing = false;
    if (job->status != 200 || !job->response || !parse_clan_players(p, mg_str_n(job->response, job->length))) { p->answered = true; p->failed=true; }
    social_https_release(job);
  }
#endif
  if (period != SCORE_BOARD_DATE) day = 0;
  bool other = milestone!=p->milestone || strcmp(key, p->key) || period != p->period || region != p->region || day != p->day || !p->last_request_at;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(other&&p->refreshing){social_https_release(clan_player_jobs[slot]);clan_player_jobs[slot]=NULL;p->refreshing=false;}
#endif
  if (p->refreshing || (!other && !p->more_requested && p->answered && p->last_request_at>=0)) return p;
  if (other) { p->answered = false; p->count = p->total = p->next_offset = 0; p->more_requested=false; p->failed=false; }
  p->request_offset=p->more_requested?p->next_offset:0;p->more_requested=false;
  snprintf(p->key, sizeof(p->key), "%s", key); p->milestone=milestone;p->period = period; p->region = region; p->day = day; p->last_request_at = glfwGetTime();
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  char origin[256], query[96], url[512]; social_identity_server(origin, sizeof(origin)); clan_query(query, sizeof(query), period, region, day);
  if(milestone>0)snprintf(url,sizeof(url),"%s/v1/clan-board/players?clan=%s&milestone=%d&group=players&offset=%d&limit=25&%s",origin,p->key,milestone,p->request_offset,query);else snprintf(url, sizeof(url), "%s/v1/clan-board/players?clan=%s&offset=%d&limit=25&%s", origin, p->key, p->request_offset,query);
  p->refreshing = (clan_player_jobs[slot] = social_https_begin(url, "", NULL)) != NULL;
  if (!p->refreshing) {p->answered = true;p->failed=true;}
#else
  p->answered = true;
#endif
  return p;
}

void clan_players_more(const clan_players* list){for(int i=0;i<3;i++)if(list==&clan_player_lists[i]&&!list->refreshing){clan_player_lists[i].more_requested=true;}}
const clan_players* clan_players_want(int slot,const char* key,int period,int region,long long day){return clan_players_want_filtered(slot&1,key,period,region,day,0);}
const clan_players* clan_milestone_players_want(const char* key,int period,int region,long long day,int milestone){return clan_players_want_filtered(2,key,period,region,day,milestone);}

static clan_contributions contributions;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job* contributions_job;
#endif
static void contributions_request(void) {
  clan_contributions* data = &contributions;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (contributions_job) return;
  char origin[256], query[96], url[768], encoded[256] = {0};
  size_t length = mg_url_encode(data->player, strlen(data->player), encoded, sizeof(encoded)-1); encoded[length < sizeof(encoded) ? length : sizeof(encoded)-1] = 0;
  social_identity_server(origin, sizeof(origin)); clan_query(query, sizeof(query), data->period, data->region, data->day);
  if(data->milestone>0)snprintf(url,sizeof(url),"%s/v1/clan-board/players?clan=%s&milestone=%d&player=%s&offset=%d&limit=%d&%s",origin,data->clan,data->milestone,encoded,data->count,CLAN_CONTRIBUTIONS_PAGE,query);
  else if(!strncmp(data->player,"m:",2))snprintf(url,sizeof(url),"%s/v1/clan-board/players?clan=%s&milestone=%d&offset=%d&limit=%d&%s",origin,data->clan,atoi(data->player+2),data->count,CLAN_CONTRIBUTIONS_PAGE,query);
  else snprintf(url, sizeof(url), "%s/v1/clan-board/players?clan=%s&player=%s&offset=%d&limit=%d&%s", origin, data->clan, encoded, data->count, CLAN_CONTRIBUTIONS_PAGE, query);
  data->refreshing = (contributions_job = social_https_begin(url, "", NULL)) != NULL;
  if (!data->refreshing) data->answered = true;
#else
  data->answered = true;
#endif
}
static const clan_contributions* clan_contributions_want_filtered(const clan_players* list, const char* player,int milestone) {
  clan_contributions* data = &contributions;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (contributions_job && InterlockedCompareExchange(&contributions_job->done, 0, 0)) {
    data->refreshing = false; data->answered = true;
    if (contributions_job->status == 200 && contributions_job->response) {
      struct mg_str body = mg_str_n(contributions_job->response, contributions_job->length); double value = 0; char path[64];
      if (mg_json_get_num(body, "$.total", &value)) data->total = (int)value;
      for (int i = 0; i < CLAN_CONTRIBUTIONS_PAGE && data->count < CLAN_CONTRIBUTIONS_MAX; i++) {
        clan_contribution* g = &data->games[data->count]; memset(g, 0, sizeof(*g));
        snprintf(path, sizeof(path), "$.games[%d].name", i); if (!copy_json_string(body, path, g->name, sizeof(g->name))) break;
        value = 0; snprintf(path, sizeof(path), "$.games[%d].score", i); mg_json_get_num(body, path, &value); g->score = (int)value;
        value = 0; snprintf(path, sizeof(path), "$.games[%d].at", i); mg_json_get_num(body, path, &value); g->at = (long long)value;
        snprintf(path, sizeof(path), "$.games[%d].flags", i); g->flagged = score_flags_parse(body, path, &g->flags);
        data->count++;
      }
    }
    social_https_release(contributions_job); contributions_job = NULL;
  }
#endif
  bool other = data->milestone!=milestone || strcmp(data->clan, list->key) || strcmp(data->player, player) || data->period != list->period || data->region != list->region || data->day != list->day;
  if (!other) return data;
  // Another player, clan or time: from the first page again.
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (contributions_job) { social_https_release(contributions_job); contributions_job = NULL; }
#endif
  memset(data, 0, sizeof(*data));
  snprintf(data->clan, sizeof(data->clan), "%s", list->key); snprintf(data->player, sizeof(data->player), "%s", player);
  data->milestone=milestone;data->period = list->period; data->region = list->region; data->day = list->day; data->last_request_at = glfwGetTime();
  contributions_request();
  return data;
}
const clan_contributions* clan_contributions_want(const clan_players* list,const char* player){return clan_contributions_want_filtered(list,player,0);}
const clan_contributions* clan_milestone_games_want(const clan_players* list,const char* player,int milestone){return clan_contributions_want_filtered(list,player,milestone);}
void clan_contributions_more(void) { if (!contributions.refreshing && contributions.count < contributions.total && contributions.count < CLAN_CONTRIBUTIONS_MAX) contributions_request(); }

// One look at a server from the proof's answer (base: "$.proof", "$.flood.proof"...): false when there is none.
static bool proof_view_parse(struct mg_str body, const char* base, proof_view* v) {
  char path[96]; double value = 0; memset(v, 0, sizeof(*v));
  snprintf(path, sizeof(path), "%s.at", base); if (!mg_json_get_num(body, path, &value) || value <= 0) return false;
  v->at = (long long) value; v->present = true;
  snprintf(path, sizeof(path), "%s.bits", base); char* bits = mg_json_get_str(body, path);
  snprintf(path, sizeof(path), "%s.size", base); value = 0; mg_json_get_num(body, path, &value); int size = (int) value;
  if (bits && size > 0 && size * size <= (int) sizeof(v->bits) * 8) {
    char decoded[sizeof(v->bits) + 4]; size_t n = mg_base64_decode(bits, strlen(bits), decoded, sizeof(decoded));
    if (n == (size_t)(size * size + 7) / 8) { memcpy(v->bits, decoded, n); v->size = size; }
  }
  mg_free(bits);
  snprintf(path, sizeof(path), "%s.server", base); copy_json_string(body, path, v->server, sizeof(v->server));
  snprintf(path, sizeof(path), "%s.players", base); value = 0; mg_json_get_num(body, path, &value); v->players = (int) value;
  snprintf(path, sizeof(path), "%s.snakes", base); value = 0; mg_json_get_num(body, path, &value); v->snakes = (int) value;
  snprintf(path, sizeof(path), "%s.bots", base); value = 0; mg_json_get_num(body, path, &value); v->bots = (int) value;
  char source[16] = ""; snprintf(path, sizeof(path), "%s.source", base); copy_json_string(body, path, source, sizeof(source)); v->by_player = !strcmp(source, "player");
  for (int i = 0; i < 10; i++) {
    snprintf(path, sizeof(path), "%s.top[%d].nick", base, i); if (!copy_json_string(body, path, v->top_names[i], sizeof(v->top_names[i]))) break;
    value = 0; snprintf(path, sizeof(path), "%s.top[%d].score", base, i); mg_json_get_num(body, path, &value); v->top_scores[i] = (int) value;
    v->top_count++;
  }
  return true;
}
static score_proof proof;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job* proof_job;
#endif
const score_proof* score_proof_want(const char* record) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (proof_job && InterlockedCompareExchange(&proof_job->done, 0, 0)) {
    proof.answered = true; proof.failed = true;
    if (proof_job->status == 200 && proof_job->response) {
      struct mg_str body = mg_str_n(proof_job->response, proof_job->length); double value = 0; char path[96];
      bool seen = proof_view_parse(body, "$.proof", &proof.score);
      mg_json_get_bool(body,"$.expired",&proof.expired); proof.retention_days=(int)mg_json_get_long(body,"$.retentionDays",62);
      if (!strncmp(proof.record, "q:", 2)) {
        value = 0; proof.quick = mg_json_get_num(body, "$.quick.mark", &value) && value > 0; proof.quick_mark = (int) value;
        value = 0; mg_json_get_num(body, "$.quick.seconds", &value); proof.quick_seconds = (long long) value;
        seen = proof_view_parse(body, "$.quick.start", &proof.quick_start) | proof_view_parse(body, "$.quick.finish", &proof.quick_finish);
        seen = seen && proof.quick;
      }
      value = 0; proof.has_flood = mg_json_get_num(body, "$.flood.start", &value) && value > 0; proof.flood_start = (long long) value;
      mg_json_get_bool(body,"$.flood.unsure",&proof.unsure);
      if (proof.has_flood) {
        value = 0; mg_json_get_num(body, "$.flood.end", &value); proof.flood_end = (long long) value;
        value = 0; mg_json_get_num(body, "$.flood.peak", &value); proof.flood_peak = (int) value;
        value = 0; mg_json_get_num(body, "$.flood.peakRecent", &value); proof.flood_peak_recent = (int) value;
        value = 0; mg_json_get_num(body, "$.flood.playersBefore", &value); proof.players_before = (int) value;
        value = 0; mg_json_get_num(body, "$.flood.playersPeak", &value); proof.players_peak = (int) value;
        for (int i = 0; i < FLOOD_TRIGGERS; i++) {
          flood_trigger* t = &proof.triggers[i]; char base[48]; snprintf(base, sizeof(base), "$.flood.triggers[%d]", i);
          snprintf(path, sizeof(path), "%s.at", base); value = 0; if (!mg_json_get_num(body, path, &value)) break; t->at = (long long) value;
          snprintf(path, sizeof(path), "%s.name", base); copy_json_string(body, path, t->name, sizeof(t->name));
          snprintf(path, sizeof(path), "%s.count", base); value = 0; mg_json_get_num(body, path, &value); t->count = (int) value;
          snprintf(path, sizeof(path), "%s.recent", base); value = 0; mg_json_get_num(body, path, &value); t->recent = (int) value;
          snprintf(path, sizeof(path), "%s.players", base); value = 0; mg_json_get_num(body, path, &value); t->players = (int) value;
          snprintf(path, sizeof(path), "%s.grd", base); value = 0; mg_json_get_num(body, path, &value); t->grd = (int) value;
          #define BEHAVIOR_NUM(key,field) snprintf(path,sizeof(path),"%s." key,base);value=0;mg_json_get_num(body,path,&value);t->field=value;
          BEHAVIOR_NUM("signals",signals);BEHAVIOR_NUM("visible",visible);BEHAVIOR_NUM("aligned",aligned);BEHAVIOR_NUM("skinBoost",skin_boost);BEHAVIOR_NUM("held",held);BEHAVIOR_NUM("heading",heading);
          BEHAVIOR_NUM("requiredSignals",required_signals);
          #undef BEHAVIOR_NUM
          snprintf(path, sizeof(path), "%s.convergence.x", base);
          bool has_convergence_x = mg_json_get_num(body, path, &t->convergence_x);
          snprintf(path, sizeof(path), "%s.convergence.y", base);
          t->has_convergence = mg_json_get_num(body, path, &t->convergence_y) && has_convergence_x;
          for (int k = 0; k < FLOOD_SNAKES; k++) {
            snprintf(path, sizeof(path), "%s.snakes[%d].id", base, k); value = 0; if (!mg_json_get_num(body, path, &value)) break; t->snakes[k].id = (int) value;
            snprintf(path, sizeof(path), "%s.snakes[%d].score", base, k); value = -1; mg_json_get_num(body, path, &value); t->snakes[k].score = (int) value;
            snprintf(path, sizeof(path), "%s.snakes[%d].x", base, k); value = 0; mg_json_get_num(body, path, &value); t->snakes[k].x = (float) value;
            snprintf(path, sizeof(path), "%s.snakes[%d].y", base, k); value = 0; mg_json_get_num(body, path, &value); t->snakes[k].y = (float) value;
            snprintf(path,sizeof(path),"%s.snakes[%d].name",base,k);copy_json_string(body,path,t->snakes[k].name,sizeof(t->snakes[k].name));
            snprintf(path,sizeof(path),"%s.snakes[%d].skin",base,k);copy_json_string(body,path,t->snakes[k].skin,sizeof(t->snakes[k].skin));
            snprintf(path,sizeof(path),"%s.snakes[%d].heading",base,k);value=0;mg_json_get_num(body,path,&value);t->snakes[k].heading=value;
            snprintf(path,sizeof(path),"%s.snakes[%d].boost",base,k);mg_json_get_bool(body,path,&t->snakes[k].boost);
            t->snake_count++;
          }
          for (int k = 0; t->other_count < FLOOD_OTHER_NAMES; k++) {
            char name[MAX_NICKNAME_LEN + 1]; snprintf(path, sizeof(path), "%s.names[%d].name", base, k); if (!copy_json_string(body, path, name, sizeof(name))) break;
            if (!strcmp(name, t->name)) continue;
            snprintf(t->others[t->other_count], sizeof(t->others[0]), "%s", name);
            snprintf(path, sizeof(path), "%s.names[%d].count", base, k); value = 0; mg_json_get_num(body, path, &value); t->other_counts[t->other_count] = (int) value;
            snprintf(path, sizeof(path), "%s.names[%d].recent", base, k); value = 0; mg_json_get_num(body, path, &value); t->other_recents[t->other_count] = (int) value;
            t->other_count++;
          }
          proof.trigger_count++;
        }
        proof_view_parse(body, "$.flood.proof", &proof.flood_start_view);
        proof_view_parse(body, "$.flood.peakProof", &proof.flood_peak_view);
      }
      proof.failed = !seen && !proof.has_flood && !proof.expired;
    }
    social_https_release(proof_job); proof_job = NULL;
  }
#endif
  if (!strcmp(record, proof.record)) return &proof;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (proof_job) { social_https_release(proof_job); proof_job = NULL; }
#endif
  memset(&proof, 0, sizeof(proof)); snprintf(proof.record, sizeof(proof.record), "%s", record);
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  char origin[256], url[512], encoded[256] = {0}; social_identity_server(origin, sizeof(origin));
  bool quick = !strncmp(record, "q:", 2); const char* ref = quick ? record + 2 : record; int mark=0; if(quick){const char* colon=strchr(ref,':');if(colon){mark=atoi(ref);ref=colon+1;}}
  size_t length = mg_url_encode(ref, strlen(ref), encoded, sizeof(encoded) - 1); encoded[length < sizeof(encoded) ? length : sizeof(encoded) - 1] = 0;
  snprintf(url, sizeof(url), "%s/v1/score-proof?record=%s%s&mark=%d", origin, encoded, quick ? "&quick=1" : "",mark);
  proof_job = social_https_begin(url, "", NULL);
  if (!proof_job) { proof.answered = true; proof.failed = true; }
#else
  proof.answered = true; proof.failed = true;
#endif
  return &proof;
}

static clan_insights insights;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job* insights_job;
#endif
const clan_insights* clan_insights_want(const char* key, int period, const char* token) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (insights_job && InterlockedCompareExchange(&insights_job->done, 0, 0)) {
    insights.answered = true; insights.failed = insights_job->status != 200; insights.refused = insights_job->status == 403;
    if (insights_job->status == 200 && insights_job->response) {
      struct mg_str body = mg_str_n(insights_job->response, insights_job->length); double value = 0;
      if (mg_json_get_num(body, "$.dailyPoints", &value)) insights.daily_points = value;
      value = 0; if (mg_json_get_num(body, "$.contribution", &value)) insights.contribution = value;
      value = 0; if (mg_json_get_num(body, "$.playPerDay", &value)) insights.play_per_day = value;
      value = 0; if (mg_json_get_num(body, "$.gameLength", &value)) insights.game_length = value;
      value = 0; if (mg_json_get_num(body, "$.infractions", &value)) insights.infractions = value;
      value = 0; if (mg_json_get_num(body, "$.infractionGames", &value)) insights.infraction_games = (int) value;
      value = 0; if (mg_json_get_num(body, "$.players", &value)) insights.players = (int) value;
      value = 0; if (mg_json_get_num(body, "$.games", &value)) insights.games = (int) value;
      mg_json_get_bool(body, "$.revealed", &insights.revealed);
    }
    social_https_release(insights_job); insights_job = NULL;
  }
#endif
  // The same clan and period: asked again a minute later.
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (!strcmp(key, insights.key) && period == insights.period && (insights_job || glfwGetTime() - insights.asked_at < 60)) return &insights;
#else
  if (!strcmp(key, insights.key) && period == insights.period && glfwGetTime() - insights.asked_at < 60) return &insights;
#endif
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (insights_job) return &insights;
  if (strcmp(key, insights.key) || period != insights.period) { memset(&insights, 0, sizeof(insights)); snprintf(insights.key, sizeof(insights.key), "%s", key); insights.period = period; }
  insights.asked_at = glfwGetTime();
  static const char* const periods[5] = {"day", "week", "month", "day", "all"};
  char origin[256], url[512]; social_identity_server(origin, sizeof(origin));
  snprintf(url, sizeof(url), "%s/v1/clan-insights?clan=%s&period=%s&region=0", origin, key, periods[period >= 0 && period <= 4 ? period : 0]);
  insights_job = social_https_begin(url, token ? token : "", NULL);
  if (!insights_job) { insights.answered = true; insights.failed = true; }
#else
  (void) token; snprintf(insights.key, sizeof(insights.key), "%s", key); insights.period = period; insights.answered = true; insights.failed = true;
#endif
  return &insights;
}

static score_growth growth;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job* growth_job;
#endif
const score_growth* score_growth_want(const char* record, int mark) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (growth_job && InterlockedCompareExchange(&growth_job->done, 0, 0)) {
    growth.answered = true; growth.failed = true;
    if (growth_job->status == 200 && growth_job->response) {
      struct mg_str body = mg_str_n(growth_job->response, growth_job->length); double value = 0; char path[48];
      for (int i = 0; i < SCORE_GROWTH_POINTS; i++) {
        snprintf(path, sizeof(path), "$.points[%d][0]", i); if (!mg_json_get_num(body, path, &value)) break;
        growth.seconds[i] = (int) value;
        value = 0; snprintf(path, sizeof(path), "$.points[%d][1]", i); mg_json_get_num(body, path, &value); growth.points[i] = (int) value;
        growth.count++;
      }
      value=0;mg_json_get_num(body,"$.base",&value);growth.base=(int)value;
      mg_json_get_bool(body, "$.estimated", &growth.estimated);
      mg_json_get_bool(body, "$.detailed", &growth.detailed);
      growth.failed = growth.count < 2;
    }
    social_https_release(growth_job); growth_job = NULL;
  }
#endif
  if (!strcmp(record, growth.record) && mark == growth.mark) return &growth;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (growth_job) { social_https_release(growth_job); growth_job = NULL; }
#endif
  memset(&growth, 0, sizeof(growth)); snprintf(growth.record, sizeof(growth.record), "%s", record); growth.mark = mark;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  char origin[256], url[512], encoded[256] = {0}; social_identity_server(origin, sizeof(origin));
  size_t length = mg_url_encode(record, strlen(record), encoded, sizeof(encoded) - 1); encoded[length < sizeof(encoded) ? length : sizeof(encoded) - 1] = 0;
  snprintf(url, sizeof(url), "%s/v1/score-growth?record=%s&mark=%d", origin, encoded, mark);
  growth_job = social_https_begin(url, "", NULL);
  if (!growth_job) { growth.answered = true; growth.failed = true; }
#else
  growth.answered = true; growth.failed = true;
#endif
  return &growth;
}

static score_client hidden_client;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job* client_job;
#endif
const score_client* score_client_want(const char* record, const char* token) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (client_job && InterlockedCompareExchange(&client_job->done, 0, 0)) {
    hidden_client.answered = true; hidden_client.failed = true;
    if (client_job->status == 200 && client_job->response) {
      double value = 0;
      if (mg_json_get_num(mg_str_n(client_job->response, client_job->length), "$.client", &value)) { hidden_client.client = (int) value; hidden_client.failed = false; }
    }
    social_https_release(client_job); client_job = NULL;
  }
#endif
  if (!strcmp(record, hidden_client.record)) return &hidden_client;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (client_job) { social_https_release(client_job); client_job = NULL; }
#endif
  memset(&hidden_client, 0, sizeof(hidden_client)); snprintf(hidden_client.record, sizeof(hidden_client.record), "%s", record);
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  char origin[256], url[512], encoded[256] = {0}; social_identity_server(origin, sizeof(origin));
  size_t length = mg_url_encode(record, strlen(record), encoded, sizeof(encoded) - 1); encoded[length < sizeof(encoded) ? length : sizeof(encoded) - 1] = 0;
  snprintf(url, sizeof(url), "%s/v1/score-client?record=%s", origin, encoded);
  client_job = social_https_begin(url, token ? token : "", NULL);
  if (!client_job) { hidden_client.answered = true; hidden_client.failed = true; }
#else
  (void) token; hidden_client.answered = true; hidden_client.failed = true;
#endif
  return &hidden_client;
}

static clan_invalid_scores invalid_scores;
// Which lists the answers belong to: a job begun before the clan, the period or the player changed is dropped.
static unsigned invalid_generation;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job *invalid_players_job, *invalid_games_job;
static unsigned invalid_players_generation, invalid_games_generation;
#endif
static void parse_invalid_score(struct mg_str body, int i, clan_invalid_score* x) {
  double value = 0; char path[64]; memset(x, 0, sizeof(*x));
  snprintf(path, sizeof(path), "$.scores[%d].name", i); copy_json_string(body, path, x->name, sizeof(x->name));
  snprintf(path, sizeof(path), "$.scores[%d].handle", i); copy_json_string(body, path, x->handle, sizeof(x->handle));
  snprintf(path, sizeof(path), "$.scores[%d].reservedName", i); copy_json_string(body, path, x->reserved_name, sizeof(x->reserved_name));
  value = 0; snprintf(path, sizeof(path), "$.scores[%d].account", i); if (mg_json_get_num(body, path, &value)) x->account = (unsigned) value;
  value = 0; snprintf(path, sizeof(path), "$.scores[%d].reserved", i); if (mg_json_get_num(body, path, &value)) x->reserved = (unsigned) value;
  value = 0; snprintf(path, sizeof(path), "$.scores[%d].score", i); if (mg_json_get_num(body, path, &value)) x->score = (int) value;
  value = 0; snprintf(path, sizeof(path), "$.scores[%d].at", i); if (mg_json_get_num(body, path, &value)) x->at = (long long) value;
  for (int k = 0; k < 3; k++) {
    char reason[16] = ""; snprintf(path, sizeof(path), "$.scores[%d].reasons[%d]", i, k);
    if (!copy_json_string(body, path, reason, sizeof(reason))) break;
    if (!strcmp(reason, "BOTTED")) x->reasons |= 1; else if (!strcmp(reason, "RIVALLESS")) x->reasons |= 2; else if (!strcmp(reason, "AI")) x->reasons |= 4;
  }
  snprintf(path, sizeof(path), "$.scores[%d].flags", i);
  if (!score_flags_parse(body, path, &x->flags)) {
    // No record kept: the reasons alone, and what the game was.
    x->flags.botted = x->reasons & 1; x->flags.rivalless = x->reasons & 2; x->flags.ai_controlled = x->reasons & 4; x->flags.score = x->score; x->flags.at = x->at; x->flags.fifth = -1;
    snprintf(x->flags.name, sizeof(x->flags.name), "%s", x->name);
  }
}
static void parse_invalid_players(clan_invalid_scores* v, struct mg_str body) {
  double value = 0; char path[64];
  if (mg_json_get_num(body, "$.points", &value)) v->points = (long long) value;
  value = 0; if (mg_json_get_num(body, "$.counted", &value)) v->counted = (long long) value;
  value = 0; if (mg_json_get_num(body, "$.totalPoints", &value)) v->total_points = (long long) value;
  value = 0; if (mg_json_get_num(body, "$.entries", &value)) v->entries = (int) value;
  value = 0; if (mg_json_get_num(body, "$.hidden", &value)) v->hidden = (int) value;
  value = 0; if (mg_json_get_num(body, "$.playersTotal", &value)) v->players_total = (int) value;
  for (int i = 0; i < CLAN_INVALID_PAGE && v->player_count < CLAN_INVALID_PLAYERS; i++) {
    clan_invalid_player* p = &v->players[v->player_count]; memset(p, 0, sizeof(*p));
    snprintf(path, sizeof(path), "$.players[%d].key", i); if (!copy_json_string(body, path, p->key, sizeof(p->key))) break;
    snprintf(path, sizeof(path), "$.players[%d].name", i); copy_json_string(body, path, p->name, sizeof(p->name));
    snprintf(path, sizeof(path), "$.players[%d].handle", i); copy_json_string(body, path, p->handle, sizeof(p->handle));
    snprintf(path, sizeof(path), "$.players[%d].reservedName", i); copy_json_string(body, path, p->reserved_name, sizeof(p->reserved_name));
    value = 0; snprintf(path, sizeof(path), "$.players[%d].account", i); if (mg_json_get_num(body, path, &value)) p->account = (unsigned) value;
    value = 0; snprintf(path, sizeof(path), "$.players[%d].reserved", i); if (mg_json_get_num(body, path, &value)) p->reserved = (unsigned) value;
    value = 0; snprintf(path, sizeof(path), "$.players[%d].count", i); if (mg_json_get_num(body, path, &value)) p->count = (int) value;
    value = 0; snprintf(path, sizeof(path), "$.players[%d].points", i); if (mg_json_get_num(body, path, &value)) p->points = (long long) value;
    v->player_count++;
  }
}
static void invalid_request(bool games) {
  clan_invalid_scores* v = &invalid_scores;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  char origin[256], query[96], url[768], encoded[192] = {0}; social_identity_server(origin, sizeof(origin)); clan_query(query, sizeof(query), v->period, v->region, v->day);
  if (games) {
    size_t length = mg_url_encode(v->player, strlen(v->player), encoded, sizeof(encoded) - 1); encoded[length < sizeof(encoded) ? length : sizeof(encoded) - 1] = 0;
    snprintf(url, sizeof(url), "%s/v1/clan-board/invalid?clan=%s&player=%s&offset=%d&%s", origin, v->key, encoded, v->game_count, query);
    if (invalid_games_job) return;
    v->games_loading = (invalid_games_job = social_https_begin(url, "", NULL)) != NULL; invalid_games_generation = invalid_generation;
    if (!v->games_loading) v->games_answered = true;
  } else {
    snprintf(url, sizeof(url), "%s/v1/clan-board/invalid?clan=%s&group=1&offset=%d&%s", origin, v->key, v->player_count, query);
    if (invalid_players_job) return;
    v->players_loading = (invalid_players_job = social_https_begin(url, "", NULL)) != NULL; invalid_players_generation = invalid_generation;
    if (!v->players_loading) v->answered = true;
  }
#else
  if (games) v->games_answered = true; else v->answered = true;
#endif
}
void clan_invalid_invalidate(void) { invalid_scores.asked = false; }
const clan_invalid_scores* clan_invalid_want(const char* key, int period, int region, long long day) {
  clan_invalid_scores* v = &invalid_scores;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (invalid_players_job && InterlockedCompareExchange(&invalid_players_job->done, 0, 0)) {
    if (invalid_players_generation == invalid_generation) { v->players_loading = false; v->answered = true; if (invalid_players_job->status == 200 && invalid_players_job->response) parse_invalid_players(v, mg_str_n(invalid_players_job->response, invalid_players_job->length)); }
    social_https_release(invalid_players_job); invalid_players_job = NULL;
  }
  if (invalid_games_job && InterlockedCompareExchange(&invalid_games_job->done, 0, 0)) {
    if (invalid_games_generation == invalid_generation) {
      v->games_loading = false; v->games_answered = true;
      if (invalid_games_job->status == 200 && invalid_games_job->response) {
        struct mg_str body = mg_str_n(invalid_games_job->response, invalid_games_job->length); double value = 0; char path[32];
        if (mg_json_get_num(body, "$.total", &value)) v->games_total = (int) value;
        for (int i = 0; i < CLAN_INVALID_PAGE && v->game_count < CLAN_INVALID_GAMES; i++) { snprintf(path, sizeof(path), "$.scores[%d].name", i); if (!mg_json_get_tok(body, path).len) break; parse_invalid_score(body, i, &v->games[v->game_count++]); }
      }
    }
    social_https_release(invalid_games_job); invalid_games_job = NULL;
  }
#endif
  if (period != SCORE_BOARD_DATE) day = 0;
  if (v->asked && !strcmp(key, v->key) && period == v->period && region == v->region && day == v->day) return v;
  // Another clan or time, or asked again: everything from the start.
  invalid_generation++;
  memset(v, 0, sizeof(*v));
  snprintf(v->key, sizeof(v->key), "%s", key); v->period = period; v->region = region; v->day = day; v->asked = true;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  // A job of the lists before is still out: let go of here (its thread holds its own reference).
  if (invalid_players_job) { social_https_release(invalid_players_job); invalid_players_job = NULL; }
  if (invalid_games_job) { social_https_release(invalid_games_job); invalid_games_job = NULL; }
#endif
  invalid_request(false);
  return v;
}
void clan_invalid_more_players(void) { if (!invalid_scores.players_loading && invalid_scores.player_count < invalid_scores.players_total) invalid_request(false); }
void clan_invalid_open_player(const char* player) {
  clan_invalid_scores* v = &invalid_scores;
  if (!strcmp(player, v->player)) return;
  snprintf(v->player, sizeof(v->player), "%s", player); v->game_count = v->games_total = 0; v->games_answered = false; v->games_loading = false;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (invalid_games_job) { social_https_release(invalid_games_job); invalid_games_job = NULL; }
#endif
  if (player[0]) invalid_request(true);
}
void clan_invalid_more_games(void) { if (!invalid_scores.games_loading && invalid_scores.game_count < invalid_scores.games_total) invalid_request(true); }

static player_games games_of_player[3]; // one per mark: 50k, 100k, 300k
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job* games_job; static int games_slot;
#endif
static int player_games_slot(int mark) { return mark >= 300000 ? 2 : mark >= 100000 ? 1 : 0; }
void player_games_invalidate(void) { for (int k = 0; k < 3; k++) games_of_player[k].last_request_at = -1000; }
int player_games_known(unsigned account, unsigned reserved, int mark) {
  const player_games* v = &games_of_player[player_games_slot(mark)];
  return v->answered && v->account == account && v->reserved == reserved && v->mark == mark ? v->total : -1;
}
void player_games_more(unsigned account, unsigned reserved, int mark) {
  player_games* v = &games_of_player[player_games_slot(mark)];
  if (v->account != account || v->reserved != reserved || v->mark != mark || v->refreshing || v->limit >= PLAYER_GAMES_MAX) return;
  v->limit += PLAYER_GAMES_PAGE; if (v->limit > PLAYER_GAMES_MAX) v->limit = PLAYER_GAMES_MAX;
  v->last_request_at = -1000;
}
const player_games* player_games_want(unsigned account, unsigned reserved, int mark) {
  player_games* v = &games_of_player[player_games_slot(mark)];
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (games_job && InterlockedCompareExchange(&games_job->done, 0, 0)) {
    player_games* w = &games_of_player[games_slot];
    w->refreshing = false; w->answered = true; w->count = 0;
    if (games_job->status == 200 && games_job->response) {
      struct mg_str body = mg_str_n(games_job->response, games_job->length); double value = 0; char path[64];
      if (mg_json_get_num(body, "$.days", &value)) w->days = (int) value;
      value = 0; if (mg_json_get_num(body, "$.private", &value)) w->private_count = (int) value;
      value = 0; if (mg_json_get_num(body, "$.total", &value)) w->total = (int) value;
      for (int i = 0; i < PLAYER_GAMES_MAX; i++) {
        player_game* g = &w->games[w->count]; memset(g, 0, sizeof(*g));
        snprintf(path, sizeof(path), "$.games[%d].name", i); if (!copy_json_string(body, path, g->name, sizeof(g->name))) break;
        snprintf(path, sizeof(path), "$.games[%d].server", i); copy_json_string(body, path, g->server, sizeof(g->server));
        value = 0; snprintf(path, sizeof(path), "$.games[%d].score", i); mg_json_get_num(body, path, &value); g->score = (int) value;
        value = 0; snprintf(path, sizeof(path), "$.games[%d].at", i); mg_json_get_num(body, path, &value); g->at = (long long) value;
        snprintf(path, sizeof(path), "$.games[%d].flags", i); g->flagged = score_flags_parse(body, path, &g->flags);
        w->count++;
      }
      // an old backend sends all of them and no total
      if (!w->total) w->total = w->count;
    }
    social_https_release(games_job); games_job = NULL;
  }
#endif
  bool other = account != v->account || reserved != v->reserved || mark != v->mark || !v->last_request_at;
  if (account != v->account || reserved != v->reserved) for (int k = 0; k < 3; k++) if (&games_of_player[k] != v) memset(&games_of_player[k], 0, sizeof(games_of_player[k]));
  if (v->refreshing || (!other && glfwGetTime() - v->last_request_at < CLAN_BOARD_REFRESH_SECONDS && glfwGetTime() >= v->last_request_at)) return v;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (games_job) return v; // one list at a time; this one asks when that one is back
#endif
  if (other) { v->answered = false; v->count = v->total = 0; v->limit = PLAYER_GAMES_PAGE; }
  if (v->limit < PLAYER_GAMES_PAGE) v->limit = PLAYER_GAMES_PAGE;
  v->account = account; v->reserved = reserved; v->mark = mark; v->last_request_at = glfwGetTime();
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  char origin[256], url[512]; social_identity_server(origin, sizeof(origin));
  if (account) snprintf(url, sizeof(url), "%s/v1/player-games?account=%u&mark=%d&limit=%d", origin, account, mark, v->limit);
  else snprintf(url, sizeof(url), "%s/v1/player-games?reserved=%u&mark=%d&limit=%d", origin, reserved, mark, v->limit);
  games_slot = player_games_slot(mark);
  v->refreshing = (games_job = social_https_begin(url, "", NULL)) != NULL;
  if (!v->refreshing) v->answered = true;
#else
  v->answered = true;
#endif
  return v;
}

// A flagged score's dispute (see community_leaderboard.h).
static score_dispute dispute;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job* dispute_job;
#endif
const score_dispute* score_dispute_want(const char* record, bool again) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (dispute_job && InterlockedCompareExchange(&dispute_job->done, 0, 0)) {
    dispute.answered = true; dispute.failed = true;
    if (dispute_job->status == 200 && dispute_job->response) {
      struct mg_str body = mg_str_n(dispute_job->response, dispute_job->length); char path[64];
      dispute.failed = false;
      mg_json_get_bool(body, "$.exists", &dispute.exists); mg_json_get_bool(body, "$.open", &dispute.open);
      mg_json_get_bool(body, "$.approved", &dispute.approved); mg_json_get_bool(body, "$.gone", &dispute.gone);
      copy_json_string(body, "$.reason", dispute.reason, sizeof(dispute.reason)); copy_json_string(body, "$.opener", dispute.opener, sizeof(dispute.opener));
      dispute.count = 0;
      for (int i = 0; i < SCORE_DISPUTE_MESSAGES; i++) {
        score_dispute_message* m = &dispute.messages[dispute.count]; *m = (score_dispute_message){0};
        snprintf(path, sizeof(path), "$.messages[%d].text", i);
        char* text = mg_json_get_str(body, path); if (!text) break;
        snprintf(m->text, sizeof(m->text), "%s", text); mg_free(text);
        snprintf(path, sizeof(path), "$.messages[%d].staff", i); mg_json_get_bool(body, path, &m->staff);
        snprintf(path, sizeof(path), "$.messages[%d].system", i); mg_json_get_bool(body, path, &m->system);
        snprintf(path, sizeof(path), "$.messages[%d].created", i); m->created = mg_json_get_long(body, path, 0);
        snprintf(path, sizeof(path), "$.messages[%d].handle", i); char handle[32] = ""; copy_json_string(body, path, handle, sizeof(handle));
        snprintf(path, sizeof(path), "$.messages[%d].name", i); char name[40] = ""; copy_json_string(body, path, name, sizeof(name));
        if (m->staff) snprintf(m->who, sizeof(m->who), "STAFF"); else if (handle[0]) snprintf(m->who, sizeof(m->who), "%s (@%s)", name[0] ? name : handle, handle);
        dispute.count++;
      }
    }
    social_https_release(dispute_job); dispute_job = NULL;
  }
#endif
  if (!again && !strcmp(record, dispute.record)) return &dispute;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (dispute_job) { social_https_release(dispute_job); dispute_job = NULL; }
#endif
  memset(&dispute, 0, sizeof(dispute)); snprintf(dispute.record, sizeof(dispute.record), "%s", record);
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  char origin[256], url[640], encoded[480] = {0}; social_identity_server(origin, sizeof(origin));
  size_t length = mg_url_encode(record, strlen(record), encoded, sizeof(encoded) - 1); encoded[length < sizeof(encoded) ? length : sizeof(encoded) - 1] = 0;
  snprintf(url, sizeof(url), "%s/v1/dispute?record=%s", origin, encoded);
  dispute_job = social_https_begin(url, "", NULL);
  if (!dispute_job) { dispute.answered = true; dispute.failed = true; }
#else
  dispute.answered = true; dispute.failed = true;
#endif
  return &dispute;
}

static clan_board_art claimable_art;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job* claimable_art_job;
#endif
const clan_board_art* clan_board_art_want(unsigned id){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
 if(claimable_art_job&&InterlockedCompareExchange(&claimable_art_job->done,0,0)){
  if(claimable_art_job->status==200&&claimable_art_job->response){struct mg_str json=mg_str_n(claimable_art_job->response,claimable_art_job->length);char* icon=mg_json_get_str(json,"$.icon");char* banner=mg_json_get_str(json,"$.banner");
   if(icon){claimable_art.has_icon=mg_base64_decode(icon,strlen(icon),(char*)claimable_art.icon,sizeof(claimable_art.icon))==sizeof(claimable_art.icon);mg_free(icon);}
   if(banner){claimable_art.has_banner=mg_base64_decode(banner,strlen(banner),(char*)claimable_art.banner,sizeof(claimable_art.banner))==sizeof(claimable_art.banner);mg_free(banner);}
  }social_https_release(claimable_art_job);claimable_art_job=NULL;
 }
 if(id&&claimable_art.id!=id&&!claimable_art_job){memset(&claimable_art,0,sizeof(claimable_art));claimable_art.id=id;char origin[256],url[384];social_identity_server(origin,sizeof(origin));snprintf(url,sizeof(url),"%s/v1/clan-board?art=%u",origin,id);claimable_art_job=social_https_begin(url,"",NULL);}
#else
 (void)id;
#endif
 return &claimable_art;
}

// Clan Leagues (community_leaderboard.h).
static int leagues_visible=-1;
static clan_leagues leagues_now;
static clan_season_history leagues_history;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job *leagues_probe_job,*leagues_job,*leagues_history_job;
#endif
static bool parse_clan_leagues(clan_leagues* into, struct mg_str body) {
  double value = 0; char path[72]; bool hidden = false;
  if (mg_json_get_bool(body, "$.hidden", &hidden) && hidden) { leagues_visible = 0; return false; }
  if (!mg_json_get_num(body, "$.now", &value) || value <= 0) return false;
  into->now = (long long)value;
  value = 0; mg_json_get_num(body, "$.season", &value); into->season = (int)value;
  value = 0; mg_json_get_num(body, "$.start", &value); into->start = (long long)value;
  value = 0; mg_json_get_num(body, "$.end", &value); into->end = (long long)value;
  into->preseason = false; mg_json_get_bool(body, "$.preseason", &into->preseason);
  for (int i = 0; i < 3; i++) {
    value = 0; snprintf(path, sizeof(path), "$.config.up[%d]", i); if (mg_json_get_num(body, path, &value)) into->up[i] = (int)value;
    value = 0; snprintf(path, sizeof(path), "$.config.stay[%d]", i); if (mg_json_get_num(body, path, &value)) into->stay[i] = (int)value;
  }
  value = 0; if (mg_json_get_num(body, "$.config.minimum", &value)) into->minimum = (int)value;
  into->count = 0;
  for (int i = 0; i < CLAN_LEAGUE_ROWS; i++) {
    clan_league_row* r = &into->rows[into->count]; memset(r, 0, sizeof(*r));
    snprintf(path, sizeof(path), "$.clans[%d].key", i); if (!copy_json_string(body, path, r->key, sizeof(r->key))) break;
    snprintf(path, sizeof(path), "$.clans[%d].tag", i); copy_json_string(body, path, r->tag, sizeof(r->tag));
    snprintf(path, sizeof(path), "$.clans[%d].name", i); copy_json_string(body, path, r->name, sizeof(r->name));
#define LEAGUE_NUM(field, out) value = 0; snprintf(path, sizeof(path), "$.clans[%d]." field, i); if (mg_json_get_num(body, path, &value)) out = (int)value;
    LEAGUE_NUM("team", r->team) LEAGUE_NUM("claimable", r->claimable) LEAGUE_NUM("region", r->region) LEAGUE_NUM("level", r->level)
    LEAGUE_NUM("league", r->league) LEAGUE_NUM("next", r->next) LEAGUE_NUM("points", r->points) LEAGUE_NUM("place", r->place)
    LEAGUE_NUM("stash", r->stash) LEAGUE_NUM("questPoints", r->quest_points) LEAGUE_NUM("seasonPlayers", r->season_players)
#undef LEAGUE_NUM
    value = -1; snprintf(path, sizeof(path), "$.clans[%d].color", i); if (mg_json_get_num(body, path, &value) && value >= 0) { r->color = (unsigned)value; r->has_color = true; }
    if (r->league < 0 || r->league > 3) r->league = 0;
    if (r->next < 0 || r->next > 3) r->next = r->league;
    into->count++;
  }
  leagues_visible = 1;
  return true;
}
static bool parse_clan_seasons(clan_season_history* into, struct mg_str body, bool append) {
  double value = 0; char path[112]; bool hidden = false;
  if (mg_json_get_bool(body, "$.hidden", &hidden) && hidden) { leagues_visible = 0; return false; }
  if (!mg_json_get_num(body, "$.now", &value)) return false;
  value = 0; mg_json_get_num(body, "$.total", &value); into->total = (int)value;
  if (!append) into->count = 0;
  for (int i = 0; into->count < CLAN_SEASONS_MAX; i++) {
    clan_season* s = &into->seasons[into->count];
    value = 0; snprintf(path, sizeof(path), "$.seasons[%d].number", i); if (!mg_json_get_num(body, path, &value)) break;
    memset(s, 0, sizeof(*s)); s->number = (int)value;
    value = 0; snprintf(path, sizeof(path), "$.seasons[%d].start", i); mg_json_get_num(body, path, &value); s->start = (long long)value;
    value = 0; snprintf(path, sizeof(path), "$.seasons[%d].end", i); mg_json_get_num(body, path, &value); s->end = (long long)value;
    for (int g = 0; g < CLAN_SEASON_GROUPS; g++) {
      clan_season_group* group = &s->groups[s->group_count];
      value = -1; snprintf(path, sizeof(path), "$.seasons[%d].groups[%d].region", i, g); if (!mg_json_get_num(body, path, &value)) break;
      memset(group, 0, sizeof(*group)); group->region = (int)value;
      for (int l = 0; l < 4; l++) {
        value = 0; snprintf(path, sizeof(path), "$.seasons[%d].groups[%d].leagues[%d].clans", i, g, l); if (mg_json_get_num(body, path, &value)) group->clans[l] = (int)value;
        for (int k = 0; k < 3; k++) {
          clan_season_standing* t = &group->top[l][group->top_count[l]];
          snprintf(path, sizeof(path), "$.seasons[%d].groups[%d].leagues[%d].top[%d].tag", i, g, l, k); if (!copy_json_string(body, path, t->tag, sizeof(t->tag))) break;
          snprintf(path, sizeof(path), "$.seasons[%d].groups[%d].leagues[%d].top[%d].name", i, g, l, k); copy_json_string(body, path, t->name, sizeof(t->name));
          value = 0; snprintf(path, sizeof(path), "$.seasons[%d].groups[%d].leagues[%d].top[%d].points", i, g, l, k); if (mg_json_get_num(body, path, &value)) t->points = (int)value;
          value = 0; snprintf(path, sizeof(path), "$.seasons[%d].groups[%d].leagues[%d].top[%d].participants", i, g, l, k); if (mg_json_get_num(body, path, &value)) t->participants = (int)value;
          value = -1; snprintf(path, sizeof(path), "$.seasons[%d].groups[%d].leagues[%d].top[%d].color", i, g, l, k); if (mg_json_get_num(body, path, &value) && value >= 0) { t->color = (unsigned)value; t->has_color = true; }
          group->top_count[l]++;
        }
      }
      for (int m = 0; m < CLAN_SEASON_MOVES; m++) {
        snprintf(path, sizeof(path), "$.seasons[%d].groups[%d].moves[%d].tag", i, g, m); if (!copy_json_string(body, path, group->moves[m].tag, sizeof(group->moves[m].tag))) break;
        value = 0; snprintf(path, sizeof(path), "$.seasons[%d].groups[%d].moves[%d].from", i, g, m); mg_json_get_num(body, path, &value); group->moves[m].from = (int)value;
        value = 0; snprintf(path, sizeof(path), "$.seasons[%d].groups[%d].moves[%d].to", i, g, m); mg_json_get_num(body, path, &value); group->moves[m].to = (int)value;
        group->move_count++;
      }
      s->group_count++;
    }
    into->count++;
  }
  leagues_visible = 1;
  return true;
}
int clan_leagues_visible(const char* token) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (leagues_probe_job && InterlockedCompareExchange(&leagues_probe_job->done, 0, 0)) {
    social_https_job* job = leagues_probe_job; leagues_probe_job = NULL; bool hidden = false;
    if (job->status == 200 && job->response) { struct mg_str body = mg_str_n(job->response, job->length); leagues_visible = mg_json_get_bool(body, "$.hidden", &hidden) && !hidden ? 1 : 0; }
    else leagues_visible = -1; /* asked again in 30 s */
    social_https_release(job);
  }
  static double asked_at = -1000; static char asked_token[80];
  // Asked once, and again when the player signs in or out (a developer sees hidden leagues).
  bool other = strncmp(asked_token, token ? token : "", sizeof(asked_token) - 1) != 0;
  if (!leagues_probe_job && (other || leagues_visible < 0 && glfwGetTime() - asked_at > 30)) {
    char origin[256], url[384]; social_identity_server(origin, sizeof(origin)); snprintf(url, sizeof(url), "%s/v1/clan-leagues?probe=1", origin);
    snprintf(asked_token, sizeof(asked_token), "%s", token ? token : ""); asked_at = glfwGetTime();
    if (other) leagues_visible = -1;
    leagues_probe_job = social_https_begin(url, token ? token : "", NULL);
  }
#else
  (void)token; leagues_visible = 0;
#endif
  return leagues_visible;
}
const clan_leagues* clan_leagues_want(int region, const char* token) {
  clan_leagues* b = &leagues_now;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (leagues_job && InterlockedCompareExchange(&leagues_job->done, 0, 0)) {
    social_https_job* job = leagues_job; leagues_job = NULL; b->refreshing = false;
    if (job->status != 200 || !job->response || !parse_clan_leagues(b, mg_str_n(job->response, job->length))) b->failed = true; else b->failed = false;
    b->answered = true; social_https_release(job);
  }
#endif
  bool other = region != b->region || !b->last_request_at;
  if (b->refreshing || (!other && glfwGetTime() - b->last_request_at < CLAN_BOARD_REFRESH_SECONDS && glfwGetTime() >= b->last_request_at)) return b;
  if (other) { b->answered = false; b->count = 0; }
  b->region = region; b->last_request_at = glfwGetTime();
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  char origin[256], url[384]; social_identity_server(origin, sizeof(origin)); snprintf(url, sizeof(url), "%s/v1/clan-leagues?region=%d", origin, region);
  b->refreshing = (leagues_job = social_https_begin(url, token ? token : "", NULL)) != NULL;
  if (!b->refreshing) { b->answered = true; b->failed = true; }
#else
  (void)token; b->answered = true; b->failed = true;
#endif
  return b;
}
const clan_season_history* clan_season_history_want(const char* token) {
  clan_season_history* h = &leagues_history;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  static bool appending;
  if (leagues_history_job && InterlockedCompareExchange(&leagues_history_job->done, 0, 0)) {
    social_https_job* job = leagues_history_job; leagues_history_job = NULL; h->refreshing = false;
    h->failed = job->status != 200 || !job->response || !parse_clan_seasons(h, mg_str_n(job->response, job->length), appending);
    h->answered = true; social_https_release(job);
  }
#endif
  bool more = h->more_requested && h->count < h->total && h->count < CLAN_SEASONS_MAX;
  if (h->refreshing || (!more && h->last_request_at && glfwGetTime() - h->last_request_at < CLAN_BOARD_REFRESH_SECONDS && glfwGetTime() >= h->last_request_at)) return h;
  h->more_requested = false; h->last_request_at = glfwGetTime();
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  appending = more;
  char origin[256], url[384]; social_identity_server(origin, sizeof(origin)); snprintf(url, sizeof(url), "%s/v1/clan-leagues?history=1&limit=10&offset=%d", origin, more ? h->count : 0);
  h->refreshing = (leagues_history_job = social_https_begin(url, token ? token : "", NULL)) != NULL;
  if (!h->refreshing) { h->answered = true; h->failed = true; }
#else
  (void)token; h->answered = true; h->failed = true;
#endif
  return h;
}
void clan_season_history_more(void) { leagues_history.more_requested = true; }
void clan_leagues_invalidate(void) { leagues_now.last_request_at = 0; leagues_history.last_request_at = 0; }

// An unclaimed account's clans and their last games (reserved_clans_want).
static reserved_clans reserved_clans_answer;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job* reserved_clans_job;
#endif
static bool parse_reserved_clans(reserved_clans* into, struct mg_str body) {
  struct mg_str list = mg_json_get_tok(body, "$.clans");
  if (!list.len) return false;
  into->count = 0;
  for (int i = 0; i < RESERVED_CLANS_MAX; i++) {
    reserved_clan_games* c = &into->clans[into->count]; memset(c, 0, sizeof(*c)); char path[64]; double value = 0;
    snprintf(path, sizeof(path), "$.clans[%d].tag", i); if (!copy_json_string(body, path, c->tag, sizeof(c->tag))) break;
    snprintf(path, sizeof(path), "$.clans[%d].key", i); copy_json_string(body, path, c->key, sizeof(c->key));
    snprintf(path, sizeof(path), "$.clans[%d].name", i); copy_json_string(body, path, c->name, sizeof(c->name));
    for (int k = 0; k < RESERVED_CLAN_GAMES; k++) {
      reserved_clan_game* g = &c->games[c->game_count];
      snprintf(path, sizeof(path), "$.clans[%d].games[%d].name", i, k); if (!copy_json_string(body, path, g->name, sizeof(g->name))) break;
      snprintf(path, sizeof(path), "$.clans[%d].games[%d].server", i, k); copy_json_string(body, path, g->server, sizeof(g->server));
      value = 0; snprintf(path, sizeof(path), "$.clans[%d].games[%d].score", i, k); if (mg_json_get_num(body, path, &value)) g->score = (int) value;
      value = 0; snprintf(path, sizeof(path), "$.clans[%d].games[%d].at", i, k); if (mg_json_get_num(body, path, &value)) g->at = (long long) value;
      c->game_count++;
    }
    into->count++;
  }
  return true;
}
const reserved_clans* reserved_clans_want(unsigned reserved, const char* clan, const char* token) {
  reserved_clans* r = &reserved_clans_answer;
  if (!clan) clan = "";
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (reserved_clans_job && InterlockedCompareExchange(&reserved_clans_job->done, 0, 0)) {
    social_https_job* job = reserved_clans_job; reserved_clans_job = NULL; r->refreshing = false;
    r->failed = job->status != 200 || !job->response || !parse_reserved_clans(r, mg_str_n(job->response, job->length));
    r->answered = true; social_https_release(job);
  }
#endif
  if (r->refreshing || (r->reserved == reserved && !strcmp(r->clan, clan) && r->answered)) return r;
  memset(r, 0, sizeof(*r)); r->reserved = reserved; snprintf(r->clan, sizeof(r->clan), "%s", clan);
  for (const char* c = r->clan; *c; c++) if (!(*c >= '0' && *c <= '9') && !(c == r->clan && (*c == 't' || *c == 'c'))) { r->clan[0] = 0; break; }
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  char origin[256], url[400]; social_identity_server(origin, sizeof(origin)); snprintf(url, sizeof(url), "%s/v1/clan-board/players?reservedClans=%u&clan=%s", origin, reserved, r->clan);
  r->refreshing = (reserved_clans_job = social_https_begin(url, token ? token : "", NULL)) != NULL;
  if (!r->refreshing) { r->answered = true; r->failed = true; }
#else
  (void)token; r->answered = true; r->failed = true;
#endif
  return r;
}

// Clan achievements (see community_leaderboard.h). One clan and one player's badges at a time.
static clan_achievements clan_ach_view;
static clan_badges clan_badge_view;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job *clan_ach_job, *clan_badge_job;
static void parse_clan_achievements(clan_achievements* v, struct mg_str body) {
  char path[96]; double value = 0;
  v->count = v->player_count = v->metric_count = 0;
  v->hidden = v->can_edit = v->claimable = false;
  mg_json_get_bool(body, "$.hidden", &v->hidden); mg_json_get_bool(body, "$.canEdit", &v->can_edit); mg_json_get_bool(body, "$.claimable", &v->claimable);
  v->slots = (int) mg_json_get_long(body, "$.slots", 0); v->max_slots = (int) mg_json_get_long(body, "$.maxSlots", 0); v->slot_cost = (int) mg_json_get_long(body, "$.slotCost", 0);
  for (int i = 0; i < CLAN_ACH_METRICS; i++) {
    snprintf(path, sizeof(path), "$.metrics[%d]", i);
    if (!copy_json_string(body, path, v->metrics[i], sizeof(v->metrics[i]))) break;
    v->metric_count++;
  }
  for (int i = 0; i < CLAN_ACH_MAX; i++) {
    clan_ach* a = &v->list[v->count]; memset(a, 0, sizeof(*a));
    snprintf(path, sizeof(path), "$.achievements[%d].name", i); if (!copy_json_string(body, path, a->name, sizeof(a->name))) break;
    snprintf(path, sizeof(path), "$.achievements[%d].id", i); a->id = (unsigned) mg_json_get_long(body, path, 0);
    snprintf(path, sizeof(path), "$.achievements[%d].metric", i); a->metric = (int) mg_json_get_long(body, path, 0);
    snprintf(path, sizeof(path), "$.achievements[%d].default", i); mg_json_get_bool(body, path, &a->is_default);
    for (int k = 0; k < 4; k++) { value = 0; snprintf(path, sizeof(path), "$.achievements[%d].stages[%d]", i, k); if (!mg_json_get_num(body, path, &value)) break; a->stages[k] = (long long) value; a->stage_count++; }
    v->count++;
  }
  for (int i = 0; i < CLAN_ACH_PLAYERS; i++) {
    clan_ach_player* p = &v->players[v->player_count]; memset(p, 0, sizeof(*p));
    snprintf(path, sizeof(path), "$.players[%d].name", i); if (!copy_json_string(body, path, p->name, sizeof(p->name))) break;
    snprintf(path, sizeof(path), "$.players[%d].account", i); p->account = (unsigned) mg_json_get_long(body, path, 0);
    snprintf(path, sizeof(path), "$.players[%d].reserved", i); p->reserved = (unsigned) mg_json_get_long(body, path, 0);
    for (int k = 0; k < v->count; k++) {
      value = 0; snprintf(path, sizeof(path), "$.players[%d].values[%d]", i, k); mg_json_get_num(body, path, &value); p->values[k] = (long long) value;
      snprintf(path, sizeof(path), "$.players[%d].stages[%d]", i, k); p->stages[k] = (unsigned char) mg_json_get_long(body, path, 0);
    }
    v->player_count++;
  }
}
#endif
const clan_achievements* clan_achievements_want(const char* key, const char* token) {
  clan_achievements* v = &clan_ach_view;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (clan_ach_job && InterlockedCompareExchange(&clan_ach_job->done, 0, 0)) {
    social_https_job* job = clan_ach_job; clan_ach_job = NULL; v->refreshing = false; v->answered = true;
    v->failed = job->status != 200 || !job->response;
    if (!v->failed) parse_clan_achievements(v, mg_str_n(job->response, job->length));
    social_https_release(job);
  }
#endif
  if (!key || !key[0]) return v;
  bool other = strcmp(key, v->key) != 0 || !v->last_request_at;
  if (v->refreshing || (!other && glfwGetTime() - v->last_request_at < CLAN_BOARD_REFRESH_SECONDS && glfwGetTime() >= v->last_request_at)) return v;
  if (other) { v->answered = v->failed = false; v->count = v->player_count = 0; snprintf(v->key, sizeof(v->key), "%s", key); }
  v->last_request_at = glfwGetTime();
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  char origin[256], url[384]; social_identity_server(origin, sizeof(origin)); snprintf(url, sizeof(url), "%s/v1/clan-achievements?clan=%s", origin, v->key);
  v->refreshing = (clan_ach_job = social_https_begin(url, token ? token : "", NULL)) != NULL;
  if (!v->refreshing) { v->answered = true; v->failed = true; }
#else
  (void) token; v->answered = true; v->failed = true;
#endif
  return v;
}
void clan_achievements_invalidate(void) { clan_ach_view.last_request_at = -1e9; clan_badge_view.last_request_at = -1e9; }
const clan_badges* clan_badges_want(unsigned account, const char* token) {
  clan_badges* b = &clan_badge_view;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (clan_badge_job && InterlockedCompareExchange(&clan_badge_job->done, 0, 0)) {
    social_https_job* job = clan_badge_job; clan_badge_job = NULL; b->refreshing = false; b->answered = true; b->count = 0; b->hidden = false;
    if (job->status == 200 && job->response) {
      struct mg_str body = mg_str_n(job->response, job->length); char path[64];
      mg_json_get_bool(body, "$.hidden", &b->hidden);
      for (int i = 0; i < CLAN_BADGES_MAX; i++) {
        clan_badge* x = &b->list[b->count]; memset(x, 0, sizeof(*x));
        snprintf(path, sizeof(path), "$.badges[%d].name", i); if (!copy_json_string(body, path, x->name, sizeof(x->name))) break;
        snprintf(path, sizeof(path), "$.badges[%d].tag", i); copy_json_string(body, path, x->tag, sizeof(x->tag));
        snprintf(path, sizeof(path), "$.badges[%d].clanName", i); copy_json_string(body, path, x->clan_name, sizeof(x->clan_name));
        snprintf(path, sizeof(path), "$.badges[%d].metric", i); x->metric = (int) mg_json_get_long(body, path, 0);
        snprintf(path, sizeof(path), "$.badges[%d].stage", i); x->stage = (int) mg_json_get_long(body, path, 0);
        snprintf(path, sizeof(path), "$.badges[%d].value", i); x->value = mg_json_get_long(body, path, 0);
        snprintf(path, sizeof(path), "$.badges[%d].former", i); mg_json_get_bool(body, path, &x->former);
        b->count++;
      }
    }
    social_https_release(job);
  }
#endif
  if (!account) return b;
  bool other = account != b->account || !b->last_request_at;
  if (b->refreshing || (!other && glfwGetTime() - b->last_request_at < CLAN_BOARD_REFRESH_SECONDS && glfwGetTime() >= b->last_request_at)) return b;
  if (other) { b->answered = false; b->count = 0; b->account = account; }
  b->last_request_at = glfwGetTime();
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  char origin[256], url[384]; social_identity_server(origin, sizeof(origin)); snprintf(url, sizeof(url), "%s/v1/clan-achievements?account=%u", origin, account);
  b->refreshing = (clan_badge_job = social_https_begin(url, token ? token : "", NULL)) != NULL;
  if (!b->refreshing) b->answered = true;
#else
  (void) token; b->answered = true;
#endif
  return b;
}
