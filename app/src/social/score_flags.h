#ifndef SCORE_FLAGS_H
#define SCORE_FLAGS_H
// Reads a flagged record's flags (score_flags, social_service.h) from the object at base ("$.bestFlags",
// "$.entries[3]"): false when it is none of [BOTTED], [RIVALLESS] and [AI CONTROLLED]. Here, not in a .c file, for both the
// boards (community_leaderboard.c) and the snapshot (remote_social_service.c) to read it.
#include <stdio.h>
#include <string.h>
#include "../external/mongoose.h"
#include "social_service.h"
static bool score_flags_text(struct mg_str json, const char* path, char* out, size_t size) {
  char* value = mg_json_get_str(json, path); if (!value) return false;
  size_t i = 0; for (; value[i] && i + 1 < size; i++) { unsigned char c = (unsigned char) value[i]; out[i] = c >= 32 && c <= 126 ? (char) c : '?'; }
  out[i] = 0; mg_free(value); return true;
}
static bool score_flags_parse(struct mg_str body, const char* base, score_flags* f) {
  char path[160]; double value = 0; memset(f, 0, sizeof(*f));
#define FLAG_NUM(field, out) value = 0; snprintf(path, sizeof(path), "%s." field, base); if (mg_json_get_num(body, path, &value)) out = value;
#define FLAG_TEXT(field, out) snprintf(path, sizeof(path), "%s." field, base); score_flags_text(body, path, out, sizeof(out));
  snprintf(path, sizeof(path), "%s.botted", base); mg_json_get_bool(body, path, &f->botted);
  snprintf(path, sizeof(path), "%s.botUnsure", base); mg_json_get_bool(body, path, &f->bot_unsure);
  snprintf(path, sizeof(path), "%s.rivalless", base); mg_json_get_bool(body, path, &f->rivalless);
  snprintf(path, sizeof(path), "%s.aiControlled", base); mg_json_get_bool(body, path, &f->ai_controlled);
  if (!f->botted && !f->rivalless && !f->ai_controlled && !f->bot_unsure) return false;
  FLAG_NUM("aiStats.ai", f->ai_points) FLAG_NUM("aiStats.player", f->ai_player_points)
  FLAG_TEXT("record", f->record) FLAG_TEXT("name", f->name) FLAG_TEXT("server", f->server)
  FLAG_NUM("score", f->score) FLAG_NUM("at", f->at)
  snprintf(path, sizeof(path), "%s.proof", base); mg_json_get_bool(body, path, &f->proof);
  FLAG_NUM("flood.start", f->flood_start) FLAG_NUM("flood.end", f->flood_end) FLAG_NUM("flood.peak", f->flood_peak)
  FLAG_NUM("flood.peakRecent", f->flood_peak_recent) FLAG_NUM("flood.playersBefore", f->flood_players_before) FLAG_NUM("flood.playersPeak", f->flood_players_peak)
  for (int k = 0; f->flood_start && k < SCORE_FLAG_NAMES; k++) {
    snprintf(path, sizeof(path), "%s.flood.names[%d]", base, k);
    if (!score_flags_text(body, path, f->flood_names[k], sizeof(f->flood_names[k]))) break;
    f->flood_name_count++;
  }
  value = -1; snprintf(path, sizeof(path), "%s.rivals.alone", base); f->has_rivals = mg_json_get_num(body, path, &value); f->alone = (int) value;
  FLAG_NUM("rivals.with", f->with) FLAG_NUM("rivals.snakes", f->snakes) FLAG_NUM("rivals.bots", f->bots)
  FLAG_NUM("rivals.playersMin", f->players_min) FLAG_NUM("rivals.playersMax", f->players_max) FLAG_NUM("rivals.rules", f->rules) FLAG_NUM("rivals.sources", f->sources)
  f->fifth = -1; FLAG_NUM("rivals.fifth", f->fifth)
  f->top_min = -1; FLAG_NUM("rivals.topMin", f->top_min)
  for (int k = 0; k < SCORE_FLAG_SPANS; k++) {
    snprintf(path, sizeof(path), "%s.rivals.spans[%d].from", base, k); value = 0;
    if (!mg_json_get_num(body, path, &value)) break;
    f->span_from[k] = (int) value;
    snprintf(path, sizeof(path), "%s.rivals.spans[%d].to", base, k); value = 0; mg_json_get_num(body, path, &value); f->span_to[k] = (int) value;
    f->span_count++;
  }
#undef FLAG_NUM
#undef FLAG_TEXT
  return true;
}
#endif
