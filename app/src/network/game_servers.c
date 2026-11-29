#include "game_servers.h"
#include <stdio.h>
#include <string.h>
#include "../external/mongoose.h"
#include "../social/social_service.h"
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
#include "../social/social_https.h"
static social_https_job* job;
#endif
#define GAME_SERVERS_REFRESH 300.0
#define GAME_SERVERS_RETRY 30.0
static game_servers places;

static bool parse(struct mg_str body) {
  static game_servers parsed;
  memset(&parsed, 0, sizeof(parsed));
  char path[64];
  double number = 0;
  if (!mg_json_get_num(body, "$.now", &number)) return false;
  for (int i = 0; i < GAME_SERVERS_MAX; i++) {
    snprintf(path, sizeof(path), "$.servers[%d].address", i);
    char* address = mg_json_get_str(body, path);
    if (!address) break;
    game_server_place* p = &parsed.list[parsed.count];
    bool fits = strlen(address) < sizeof(p->address);
    if (fits) snprintf(p->address, sizeof(p->address), "%s", address);
    mg_free(address);
    if (!fits) continue;
    snprintf(path, sizeof(path), "$.servers[%d].id", i);
    if (mg_json_get_num(body, path, &number) && number >= 0) p->id = (unsigned)number;
    snprintf(path, sizeof(path), "$.servers[%d].load", i);
    if (mg_json_get_num(body, path, &number) && number >= 0) p->load = (int)number;
    snprintf(path, sizeof(path), "$.servers[%d].region", i);
    if (mg_json_get_num(body, path, &number) && number >= 0 && number <= 6) p->region = (int)number;
    snprintf(path, sizeof(path), "$.servers[%d].active", i);
    mg_json_get_bool(body, path, &p->active);
    snprintf(path, sizeof(path), "$.servers[%d].ipv6", i);
    mg_json_get_bool(body, path, &p->ipv6);
    snprintf(path, sizeof(path), "$.servers[%d].battleDome", i);
    mg_json_get_bool(body, path, &p->battledome);
    snprintf(path, sizeof(path), "$.servers[%d].country", i);
    char* country = mg_json_get_str(body, path);
    if (country && strlen(country) == 2) snprintf(p->country, sizeof(p->country), "%s", country);
    mg_free(country);
    double lat = 0, lon = 0;
    char lat_path[64], lon_path[64];
    snprintf(lat_path, sizeof(lat_path), "$.servers[%d].lat", i);
    snprintf(lon_path, sizeof(lon_path), "$.servers[%d].lon", i);
    if (mg_json_get_num(body, lat_path, &lat) && mg_json_get_num(body, lon_path, &lon) && lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180) {
      p->located = true;
      p->lat = (float)lat;
      p->lon = (float)lon;
    }
    parsed.count++;
  }
  parsed.answered = true;
  parsed.asked_at = places.asked_at;
  places = parsed;
  return true;
}

static void collect(void) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (!job || !InterlockedCompareExchange(&job->done, 0, 0)) return;
  social_https_job* finished = job;
  job = NULL;
  places.refreshing = false;
  bool ok = finished->status == 200 && finished->response && parse(mg_str_n(finished->response, finished->length));
  places.failed = !ok;
  social_https_release(finished);
#endif
}

const game_servers* game_servers_want(tenv* env) {
  (void)env;
  collect();
  double now = glfwGetTime(), wait = places.answered && !places.failed ? GAME_SERVERS_REFRESH : GAME_SERVERS_RETRY;
  if (!places.refreshing && (places.asked_at == 0 || now < places.asked_at || now - places.asked_at >= wait)) {
    places.asked_at = now;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
    char origin[256], url[320];
    social_identity_server(origin, sizeof(origin));
    snprintf(url, sizeof(url), "%s/v1/game-servers", origin);
    job = social_https_begin(url, "", NULL);
    places.refreshing = job != NULL;
    places.failed = job == NULL;
#else
    places.failed = true;  // HTTPS is Windows-only in this build (see community_leaderboard.c)
#endif
  }
  return &places;
}

const game_server_place* game_servers_find(const char* address) {
  for (int i = 0; i < places.count; i++)
    if (!strcmp(places.list[i].address, address)) return &places.list[i];
  return NULL;
}

// The radar's minimaps: a few servers' at once, the least recently wanted one given up for a new one.
#define MINIMAP_SLOTS 8
static server_minimap minimaps[MINIMAP_SLOTS];
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job* minimap_jobs[MINIMAP_SLOTS];
#endif
const server_minimap* server_minimap_want(const char* address) {
  double now = glfwGetTime();
  int slot = -1;
  for (int i = 0; i < MINIMAP_SLOTS && slot < 0; i++) if (!strcmp(minimaps[i].address, address)) slot = i;
  if (slot < 0) {
    for (int i = 0; i < MINIMAP_SLOTS; i++) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
      if (minimap_jobs[i]) continue;
#endif
      if (slot < 0 || minimaps[i].used_at < minimaps[slot].used_at) slot = i;
    }
    if (slot < 0) return NULL;
    memset(&minimaps[slot], 0, sizeof(minimaps[slot]));
    snprintf(minimaps[slot].address, sizeof(minimaps[slot].address), "%s", address);
  }
  server_minimap* m = &minimaps[slot];
  m->used_at = now;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  social_https_job* job = minimap_jobs[slot];
  if (job && InterlockedCompareExchange(&job->done, 0, 0)) {
    minimap_jobs[slot] = NULL;
    if (job->status == 200 && job->response) {
      struct mg_str body = mg_str_n(job->response, job->length);
      double size = 0;
      mg_json_get_num(body, "$.size", &size);
      char* bits = mg_json_get_str(body, "$.bits");
      int n = (int)size;
      m->size = 0;
      if (bits && n > 0 && n <= SERVER_MINIMAP_MAX) {
        static char decoded[SERVER_MINIMAP_MAX * SERVER_MINIMAP_MAX / 8 + 4];
        size_t length = mg_base64_decode(bits, strlen(bits), decoded, sizeof(decoded));
        if (length == (size_t)(n * n + 7) / 8) { memcpy(m->bits, decoded, length); m->size = n; }
      }
      mg_free(bits);
    }
    m->answered = true;
    social_https_release(job);
  }
  if (!minimap_jobs[slot] && (m->asked_at == 0 || now < m->asked_at || now - m->asked_at >= 30)) {
    m->asked_at = now;
    char origin[256], url[384];
    social_identity_server(origin, sizeof(origin));
    snprintf(url, sizeof(url), "%s/v1/server-minimap?server=%s", origin, address);
    minimap_jobs[slot] = social_https_begin(url, "", NULL);
    if (!minimap_jobs[slot]) m->answered = true;
  }
#else
  m->answered = true;
#endif
  return m;
}

// The player's rough place (see game_servers.h).
static struct { bool asked, known; float lat, lon; char country[3]; } my_place;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job* my_place_job;
#endif
bool game_servers_my_place(float* lat, float* lon, char country[3]) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (my_place_job && InterlockedCompareExchange(&my_place_job->done, 0, 0)) {
    if (my_place_job->status == 200 && my_place_job->response) {
      struct mg_str body = mg_str_n(my_place_job->response, my_place_job->length);
      double a = 0, b = 0;
      char* code = mg_json_get_str(body, "$.country");
      if (mg_json_get_num(body, "$.lat", &a) && mg_json_get_num(body, "$.lon", &b) && a >= -90 && a <= 90 && b >= -180 && b <= 180) {
        my_place.known = true; my_place.lat = (float)a; my_place.lon = (float)b;
        snprintf(my_place.country, sizeof(my_place.country), "%s", code && strlen(code) == 2 ? code : "");
      }
      mg_free(code);
    }
    social_https_release(my_place_job); my_place_job = NULL;
  }
  if (!my_place.asked) {
    my_place.asked = true;
    char origin[256], url[320];
    social_identity_server(origin, sizeof(origin));
    snprintf(url, sizeof(url), "%s/v1/my-place", origin);
    my_place_job = social_https_begin(url, "", NULL);
  }
#endif
  if (!my_place.known) return false;
  *lat = my_place.lat; *lon = my_place.lon;
  snprintf(country, 3, "%s", my_place.country);
  return true;
}

// The stations (see game_servers.h).
static game_stations stations;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job* stations_job;
#endif
const game_stations* game_stations_want(void) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if (stations_job && InterlockedCompareExchange(&stations_job->done, 0, 0)) {
    if (stations_job->status == 200 && stations_job->response) {
      struct mg_str body = mg_str_n(stations_job->response, stations_job->length);
      static game_stations parsed;
      memset(&parsed, 0, sizeof(parsed));
      char path[80];
      for (int i = 0; i < GAME_STATIONS_MAX; i++) {
        game_station* st = &parsed.list[parsed.count];
        double lat = 0, lon = 0;
        snprintf(path, sizeof(path), "$.stations[%d].lat", i);
        if (!mg_json_get_num(body, path, &lat)) break;
        snprintf(path, sizeof(path), "$.stations[%d].lon", i);
        mg_json_get_num(body, path, &lon);
        st->lat = (float)lat; st->lon = (float)lon;
        const char* fields[4] = {"id", "name", "kind", "country"};
        char* targets[4] = {st->id, st->name, st->kind, st->country};
        size_t sizes[4] = {sizeof(st->id), sizeof(st->name), sizeof(st->kind), sizeof(st->country)};
        for (int f = 0; f < 4; f++) {
          snprintf(path, sizeof(path), "$.stations[%d].%s", i, fields[f]);
          char* text = mg_json_get_str(body, path);
          if (text) snprintf(targets[f], sizes[f], "%s", text);
          mg_free(text);
        }
        for (int k = 0; k < GAME_STATION_SERVERS; k++) {
          snprintf(path, sizeof(path), "$.stations[%d].servers[%d]", i, k);
          char* address = mg_json_get_str(body, path);
          if (!address) break;
          snprintf(st->servers[st->server_count++], sizeof(st->servers[0]), "%s", address);
          mg_free(address);
        }
        parsed.count++;
      }
      parsed.answered = true;
      parsed.asked_at = stations.asked_at;
      stations = parsed;
    }
    social_https_release(stations_job); stations_job = NULL;
  }
  double now = glfwGetTime();
  if (!stations_job && (stations.asked_at == 0 || now < stations.asked_at || now - stations.asked_at >= 300)) {
    stations.asked_at = now;
    char origin[256], url[320];
    social_identity_server(origin, sizeof(origin));
    snprintf(url, sizeof(url), "%s/v1/stations", origin);
    stations_job = social_https_begin(url, "", NULL);
  }
#endif
  return &stations;
}
