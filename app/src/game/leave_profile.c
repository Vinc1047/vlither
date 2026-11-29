#include "leave_profile.h"
#if defined(_WIN32) && !defined(VLITHER_OBSERVER_ROUTES)
#include <stdio.h>
#include "../network/server.h"
#include "../external/mongoose.h"

// Only trace slow stages around a disconnect, keeping normal gameplay logs quiet.
static uint64_t since, until;
// Every stage of the frame being built, for the stutter trace.
static struct { const char* name; unsigned ms; } frame_stages[48];
static int frame_stage_count, hitches_logged;
void leave_profile_begin(const char* reason) {
  uint64_t now = mg_millis();
  if (now >= until) server_log("leave profile: %s", reason);
  since = now;
  until = now + 6000;
}
void leave_profile_stage(const char* name, uint64_t started) {
  uint64_t now = mg_millis();
  if (now >= started && frame_stage_count < 48) { frame_stages[frame_stage_count].name = name; frame_stages[frame_stage_count].ms = (unsigned)(now - started); frame_stage_count++; }
  if (started <= until && now >= since && until && now >= started && now - started >= 50)
    server_log("leave profile: %s blocked for %llu ms", name, (unsigned long long)(now - started));
}
// Called at the start of each frame about the previous one. At most 300 lines per run.
void hitch_frame_check(double frame_ms, double events_ms) {
  if (frame_ms >= 40 && hitches_logged < 300) {
    hitches_logged++;
    char line[1024]; int used = snprintf(line, sizeof(line), "hitch: frame %.0f ms, window events %.0f ms |", frame_ms, events_ms);
    unsigned listed = 0;
    for (int i = 0; i < frame_stage_count && used < (int)sizeof(line) - 80; i++) {
      listed += frame_stages[i].ms;
      if (frame_stages[i].ms >= 3) used += snprintf(line + used, sizeof(line) - used, " %s %u", frame_stages[i].name, frame_stages[i].ms);
    }
    server_log("%s | timed stages total %u ms", line, listed);
  }
  frame_stage_count = 0;
}
#endif
