#include "../killcam/killcam.h"
#include "../localization.h"
#include "title_screen.h"
#include "tour.h"
#include "update_ui.h"
#include "../updater.h"
#include "performance_ui.h"
#include "debug_menu.h"
#include "../game/ai_training.h"
#include "../game/loop.h"
#include "social_ui.h"
#ifndef igButton
#define igButton ui_social_theme_button
#endif
#include "clip_repository.h"

#include <stdio.h>

#include "../network/server.h"
#include "../external/mongoose.h"
#include "../network/server_list.h"
#include "../network/game_servers.h"
#include "server_world_map.h"
#include "../user.h"
#include "popup_utils.h"
#include "settings.h"
#include "../rendering/animated_background.h"
#include "background_fx.h"
// The way to new settings (2026-11-23): a New bubble on the Settings button while any setting is new. Its click opens
// Settings like the button and acknowledges nothing: each setting keeps its own bubble until it is clicked.
static bool settings_button_bubble(void) {
  if (!ui_settings_any_new()) return false;
  ImVec2 low, high; igGetItemRectMin(&low); igGetItemRectMax(&high);
  ui_settings_new_bubble(high.x - ui_settings_new_bubble_width() * .6f, low.y - (high.y - low.y) * .5f, high.y - low.y);
  return ui_settings_new_bubble_clicked();
}
static const char* localized_connection_status(const char* status) {
  if(!strncmp(status,"Connection issue: ",18)) {
    static char message[160];snprintf(message,sizeof(message),LocalizeText("TEXT_GAME_CONNECTION_ISSUE"),LocalizeLegacyText(status+18));return message;
  }
  return LocalizeLegacyText(status);
}


#define MAX_SERVER_LIST_ENTRIES 1024

typedef struct latency_probe {
  char address[MAX_IPV4_LEN + 1];
  double started_at;
  double last_started_at;
  int milliseconds;
  bool pending;
  double used_at;  // the world map's probes: when last asked for (the least recent is reused)
} latency_probe;

typedef struct server_entry {
  char address[MAX_IPV4_LEN + 1];
  char id[9];
  bool pinned;
  double played;  // seconds played there, for the most-played stars
  char region[16];  // the "[SA]" header it is under in the file, "" for none
} server_entry;

static server_entry server_list[MAX_SERVER_LIST_ENTRIES];
static int server_list_count = 0;
// The IPs list shows only the player's region now (plus the favourites): its note says where the others are.
static bool server_list_regional_only;
static texture* menu_image;
static animated_background* menu_animated;  // what moves menu_image on, when it is a GIF or an MP4
static VkDescriptorSet menu_image_set;
static unsigned menu_image_revision;
static bool menu_image_attempted;

static void release_menu_image(tenv* env){
  if(menu_image){vkDeviceWaitIdle(env->ctx->device);if(menu_image_set)igImplVulkan_RemoveTexture(menu_image_set);animated_background_close(env->ctx,menu_animated);menu_animated=NULL;destroy_texture(env->ctx,menu_image);menu_image=NULL;menu_image_set=0;}
}
static latency_probe ip_probe = {.milliseconds = -1};

static bool valid_server_address(const char* line) {
  if (strlen(line) > MAX_IPV4_LEN) return false;
  bool valid = line[0] != '\0';
  bool colon_seen = false;
  for (const char* p = line; valid && *p != '\0'; p++) {
    if (*p == ':') {
      valid = !colon_seen && p != line && p[1] != '\0';
      colon_seen = true;
    } else if (*p != '.' && (*p < '0' || *p > '9')) {
      valid = false;
    }
  }
  return valid && colon_seen;
}

static server_entry* find_server(const char* address) {
  for (int i = 0; i < server_list_count; i++)
    if (!strcmp(server_list[i].address, address)) return &server_list[i];
  return NULL;
}

// Letters and digits only; an empty ID becomes 0000.
static void set_server_id(server_entry* entry, const char* id) {
  size_t n = 0;
  for (; *id && n + 1 < sizeof(entry->id); id++)
    if ((*id >= '0' && *id <= '9') || (*id >= 'a' && *id <= 'z') || (*id >= 'A' && *id <= 'Z'))
      entry->id[n++] = *id;
  entry->id[n] = '\0';
  if (!n) strcpy(entry->id, "0000");
}

// A region header's code: letters, digits and _ only, upper case ("[sa]" is SA).
static void set_server_region(char* out, size_t size, const char* code) {
  size_t n = 0;
  for (; *code && *code != ']' && n + 1 < size; code++)
    if ((*code >= '0' && *code <= '9') || (*code >= 'A' && *code <= 'Z') || *code == '_') out[n++] = *code;
    else if (*code >= 'a' && *code <= 'z') out[n++] = (char)(*code - 32);
  out[n] = '\0';
}

// A region's name in the list: TEXT_SERVER_REGION_<code> when the language has it, else the code itself.
static const char* server_region_name(const char* code) {
  char key[48];
  snprintf(key, sizeof(key), "TEXT_SERVER_REGION_%s", code);
  const char* name = LocalizeText(key);
  return strncmp(name, "unknown_", 8) ? name : code;
}

// Lines are "host:port [id] [pinned] [seconds played]"; a bare host:port is
// still accepted. A "[SA]" line starts a region: the servers under it, up to the next one, are in it.
static void load_server_file(const char* path) {
  FILE* f = fopen(path, "r");
  if (f == NULL) return;
  char line[160], region[16] = "";
  while (server_list_count < MAX_SERVER_LIST_ENTRIES &&
         fgets(line, sizeof(line), f) != NULL) {
    char address[64] = "", id[32] = "";
    int pinned = 0;
    double played = 0;
    char* start = line;
    while (*start == ' ' || *start == '\t') start++;
    if (*start == '[') { set_server_region(region, sizeof(region), start + 1); continue; }
    if (line[0] == '#' || sscanf(line, "%63s %31s %d %lf", address, id, &pinned, &played) < 1) continue;
    if (!valid_server_address(address) || find_server(address)) continue;
    server_entry* entry = &server_list[server_list_count++];
    strcpy(entry->address, address);
    set_server_id(entry, id);
    entry->pinned = pinned != 0;
    entry->played = played > 0 ? played : 0;
    strcpy(entry->region, region);
  }
  fclose(f);
}

// The player's own list; while that one is missing or empty (a fresh install), the list every release
// ships with. It becomes the player's own at the first change, when it is saved.
static void load_server_list(void) {
  load_server_file("app/res/user/servers.txt");
  if (!server_list_count) load_server_file("app/res/config/default_servers.txt");
}

static void save_server_list(void) {
  FILE* f = fopen("app/res/user/servers.txt", "w");
  if (f == NULL) return;
  fprintf(f, "# host:port id pinned(0/1) seconds-played, one server per line.\n");
  fprintf(f, "# A line like [SA] starts a region: the servers under it show in its own branch of the IPs list.\n");
  // The servers without a region first, then each region (in the order they first come) under its header.
  for (int i = 0; i < server_list_count; i++) {
    if (server_list[i].region[0]) {
      bool seen = false;
      for (int k = 0; k < i && !seen; k++) seen = !strcmp(server_list[k].region, server_list[i].region);
      if (seen) continue;
    }
    if (server_list[i].region[0]) fprintf(f, "[%s]\n", server_list[i].region);
    for (int k = i; k < server_list_count; k++)
      if (!strcmp(server_list[k].region, server_list[i].region) && (server_list[i].region[0] || k == i))
        fprintf(f, "%s %s %d %.0f\n", server_list[k].address, server_list[k].id, server_list[k].pinned, server_list[k].played);
  }
  fclose(f);
}

void ui_title_screen_record_play(const char* address, double seconds) {
  server_entry* entry = find_server(address);
  if (!entry || seconds <= 0) return;
  entry->played += seconds;
  save_server_list();
}

// Display order: the three most played, then pinned, then the rest in file
// order. Returns how many leading entries carry the star.
static int server_display_order(int* order) {
  bool used[MAX_SERVER_LIST_ENTRIES] = {0};
  int count = 0, starred = 0;
  for (; starred < 3; starred++) {
    int best = -1;
    for (int i = 0; i < server_list_count; i++)
      if (!used[i] && server_list[i].played > 0 &&
          (best < 0 || server_list[i].played > server_list[best].played))
        best = i;
    if (best < 0) break;
    used[best] = true;
    order[count++] = best;
  }
  for (int pass = 0; pass < 2; pass++)
    for (int i = 0; i < server_list_count; i++)
      if (!used[i] && server_list[i].pinned == (pass == 0)) {
        used[i] = true;
        order[count++] = i;
      }
  return starred;
}

static void ip_probe_callback(struct mg_connection* c, int ev, void* ev_data) {
  latency_probe* probe = c->fn_data;
  if (ev == MG_EV_CONNECT) {
    // On this Mongoose backend ev_data is NULL for a successful TCP connect.
    probe->pending = false;
    probe->milliseconds = (int)((glfwGetTime() - probe->started_at) * 1000.0);
    c->is_closing = true;
  } else if (ev == MG_EV_ERROR || ev == MG_EV_CLOSE) {
    if (probe->pending) probe->milliseconds = -1;
    probe->pending = false;
  } else if (ev == MG_EV_POLL &&
             glfwGetTime() - probe->started_at > 5.0) {
    probe->pending = false;
    probe->milliseconds = -1;
    c->is_closing = true;
  }
  (void)ev_data;
}

static void update_ip_probe(tenv* env, const char* address) {
  double now = glfwGetTime();
  if (strcmp(ip_probe.address, address) != 0) {
    strncpy(ip_probe.address, address, MAX_IPV4_LEN);
    ip_probe.address[MAX_IPV4_LEN] = '\0';
    ip_probe.last_started_at = 0;
    ip_probe.milliseconds = -1;
    ip_probe.pending = false;
  }
  if (address[0] == '\0' || ip_probe.pending ||
      // (a start time ahead of now means the game restarted the clock since)
      (ip_probe.last_started_at > 0 && now >= ip_probe.last_started_at &&
       now - ip_probe.last_started_at < 10.0))
    return;

  char url[128];
  snprintf(url, sizeof(url), LocalizeText("TEXT_TCP_5CAFB9AA"), address);
  ip_probe.started_at = now;
  ip_probe.last_started_at = now;
  ip_probe.pending =
      mg_connect(&env->usr->gdata.network_manager, url, ip_probe_callback,
                 &ip_probe) != NULL;
}

// The world map's pings (Show All Servers): the hovered and the selected server's, each measured as the main
// menu's (a TCP connect), again every 10 seconds while asked for. -1 while not known.
#define WORLD_PROBES 24
static latency_probe world_probes[WORLD_PROBES];
static int server_ping(tenv* env, const char* address) {
  double now = glfwGetTime();
  latency_probe* probe = NULL;
  for (int i = 0; i < WORLD_PROBES && !probe; i++) if (!strcmp(world_probes[i].address, address)) probe = &world_probes[i];
  if (!probe) {
    for (int i = 0; i < WORLD_PROBES; i++) if (!world_probes[i].pending && (!probe || world_probes[i].used_at < probe->used_at)) probe = &world_probes[i];
    if (!probe) return -1;
    *probe = (latency_probe){.milliseconds = -1};
    snprintf(probe->address, sizeof(probe->address), "%s", address);
  }
  probe->used_at = now;
  if (!probe->pending && (probe->last_started_at == 0 || now < probe->last_started_at || now - probe->last_started_at >= 10.0)) {
    char url[128];
    snprintf(url, sizeof(url), LocalizeText("TEXT_TCP_5CAFB9AA"), address);
    probe->started_at = probe->last_started_at = now;
    probe->pending = mg_connect(&env->usr->gdata.network_manager, url, ip_probe_callback, probe) != NULL;
  }
  return probe->milliseconds;
}
// Ping colours (user, 2026-11-05): green under 50 ms, yellow under 80, orange under 120, red above.
static ImVec4 ping_color(int ms) {
  return ms < 50 ? (ImVec4){.35f, .9f, .4f, 1} : ms < 80 ? (ImVec4){1, .9f, .25f, 1} : ms < 120 ? (ImVec4){1, .6f, .2f, 1} : (ImVec4){1, .3f, .3f, 1};
}

// Text in a rank's colour, as the server list shows an address: with effects the letters glow in that colour
// and a band of light runs along them. Only the letters: nothing is drawn behind them.
static void glow_text_at(ImDrawList* draw,ImVec2 at,const char* address,const float rgb[3],bool effects) {
  ImVec4 color = {rgb[0], rgb[1], rgb[2], 1};
  ImVec2 size;
  igCalcTextSize(&size, address, NULL, false, -1);

  if (!effects) { ImDrawList_AddText_Vec2(draw, at, igColorConvertFloat4ToU32(color), address, NULL); return; }
  // The glow: the same letters, faint, a little off to every side.
  ImU32 halo = igColorConvertFloat4ToU32((ImVec4){color.x, color.y, color.z, .16f});
  for (int k = 0; k < 8; k++) {
    float angle = k * .7853982f;
    ImDrawList_AddText_Vec2(draw, (ImVec2){at.x + cosf(angle) * 1.6f, at.y + sinf(angle) * 1.6f}, halo, address, NULL);
  }
  // The band of light: letter by letter, each as bright as the band is near it. It crosses the address
  // about every three seconds, a little later for each row further down so the list ripples.
  float width = size.x + 80, band = fmodf((float)igGetTime() * 70 + at.y * .6f, width + 160) - 80;
  float x = at.x;
  for (const char* c = address; *c; c++) {
    char letter[2] = {*c, 0};
    ImVec2 one;
    igCalcTextSize(&one, letter, NULL, false, -1);
    float distance = fabsf((x - at.x + one.x * .5f) - band), light = distance < 26 ? 1 - distance / 26 : 0;
    light *= light;
    ImVec4 shade = {color.x + (1 - color.x) * light, color.y + (1 - color.y) * light, color.z + (1 - color.z) * light, 1};
    ImDrawList_AddText_Vec2(draw, (ImVec2){x, at.y}, igColorConvertFloat4ToU32(shade), letter, NULL);
    x += one.x;
  }
}

void ui_glow_text(const char* address,const float rgb[3],bool effects){ImVec2 at,size;igGetCursorScreenPos(&at);igCalcTextSize(&size,address,NULL,false,-1);igDummy(size);glow_text_at(igGetWindowDrawList(),at,address,rgb,effects);}
static void ui_server_address_draw(ImDrawList* draw,ImVec2 at,const char* address,bool effects){const char* colon=strrchr(address,':');int port=colon?atoi(colon+1):0;const float* color=port==444?(const float[3]){.35f,.78f,1}:port==443?(const float[3]){.95f,.75f,.23f}:port==475?(const float[3]){.74f,.8f,.86f}:NULL;if(color)glow_text_at(draw,at,address,color,effects);else ImDrawList_AddText_Vec2(draw,at,igColorConvertFloat4ToU32(igGetStyle()->Colors[ImGuiCol_Text]),address,NULL);}
// A server's address in the list, its letters in the colour of its port's rank: 444 diamond, 443 gold,
// 475 silver; any other port as plain text.
static void server_address_text(const char* address, bool effects) {
  const char* colon = strrchr(address, ':');
  int port = colon ? atoi(colon + 1) : 0;
  if (port == 444) ui_glow_text(address, (const float[3]){.35f, .78f, 1}, effects);
  else if (port == 443) ui_glow_text(address, (const float[3]){.95f, .75f, .23f}, effects);
  else if (port == 475) ui_glow_text(address, (const float[3]){.74f, .8f, .86f}, effects);
  else igTextUnformatted(address, NULL);
}

// The menu consumes the same authoritative discovery cache used for IPv6. Keep local favorites/history.
static void merge_official_servers(void){
 static unsigned seen_revision;unsigned current=server_list_revision();if(!current||seen_revision==current)return;seen_revision=current;
 for(int i=0;i<server_list_count_all();i++){char address[32];unsigned id=0;bool active=false;if(!server_list_entry(i,address,sizeof(address),&id,&active)||!active)continue;server_entry* entry=find_server(address);if(!entry){if(server_list_count>=MAX_SERVER_LIST_ENTRIES)break;entry=&server_list[server_list_count++];memset(entry,0,sizeof(*entry));snprintf(entry->address,sizeof(entry->address),"%s",address);}if(id)snprintf(entry->id,sizeof(entry->id),"%u",id);}
}
void ui_title_screen_init(tenv* env) { load_server_list(); }
int ui_title_screen_server_count(void) { return server_list_count; }
const char* ui_title_screen_server(int index, const char** id) {
  if (index < 0 || index >= server_list_count) return "";
  if (id) *id = server_list[index].id;
  return server_list[index].address;
}

static void format_duration(char* output, size_t size, double seconds) {
  long long total = (long long)seconds;
  long long days = total / 86400;
  long long hours = (total % 86400) / 3600;
  long long minutes = (total % 3600) / 60;
  long long secs = total % 60;
  if (days > 0)
    snprintf(output, size, "%lld:%02lld:%02lld:%02lld", days, hours, minutes,
             secs);
  else
    snprintf(output, size, "%02lld:%02lld:%02lld", hours, minutes, secs);
}

static void remember_recent_name(user_settings* usrs) {
  if (usrs->nickname[0] == '\0') return;
  int existing = -1;
  for (int i = 0; i < usrs->recent_name_count; i++)
    if (strcmp(usrs->recent_names[i], usrs->nickname) == 0) existing = i;
  if (existing >= 0) {
    memmove(&usrs->recent_names[1], &usrs->recent_names[0],
            existing * sizeof(usrs->recent_names[0]));
  } else {
    if (usrs->recent_name_count < MAX_RECENT_NAMES)
      usrs->recent_name_count++;
    memmove(&usrs->recent_names[1], &usrs->recent_names[0],
            (usrs->recent_name_count - 1) * sizeof(usrs->recent_names[0]));
  }
  strncpy(usrs->recent_names[0], usrs->nickname, MAX_NICKNAME_LEN);
  usrs->recent_names[0][MAX_NICKNAME_LEN] = '\0';
}

// "21,619": scores are easier to compare with their thousands apart.
static void community_score_text(int score, char* out, size_t size) {
  char digits[16]; int length = snprintf(digits, sizeof(digits), "%d", score < 0 ? 0 : score);
  size_t used = 0;
  for (int i = 0; i < length && used + 2 < size; i++) {
    if (i && (length - i) % 3 == 0) out[used++] = ',';
    out[used++] = digits[i];
  }
  out[used] = 0;
}

// The same colour at another opacity (0..1).
static ImU32 community_fade(ImU32 color, float alpha) {
  return (color & 0x00ffffff) | ((ImU32)(fminf(1, fmaxf(0, alpha)) * 255) << 24);
}

// One server of the community leaderboard as a card: its address, a Play
// button and the player count in the header, then the top ten. The first
// three get a trophy and a strip in their medal's colour; with Enhanced
// Visuals the trophy glows and a shine travels along the strip, like an
// unlocked achievement. Returns whether Play was pressed.
// How long ago, in words: "45 s", "12 min", "3 h".
static void community_age_text(long long seconds, char* out, size_t size) {
  if (seconds < 90) snprintf(out, size, LocalizeText("TEXT_AGE_SECONDS"), (int)seconds);
  else if (seconds < 5400) snprintf(out, size, LocalizeText("TEXT_AGE_MINUTES"), (int)((seconds + 30) / 60));
  else snprintf(out, size, LocalizeText("TEXT_AGE_HOURS"), (int)((seconds + 1800) / 3600));
}
// A reading older than this says so under its list (orange, then red); one older than an hour is not shown.
#define COMMUNITY_STALE_SECONDS 120
#define COMMUNITY_OLD_SECONDS 900
#define COMMUNITY_GONE_SECONDS 3600
// A server's top ten as its leaderboard card shows them, from top left, width wide: the first three with their
// trophy and a strip in their medal's colour (with Enhanced Visuals the trophy glows and a shine runs along the
// strip), the others numbered on alternate stripes; names, and scores in the medal's colour. Also in the world map's
// hover card (Show All Servers). Returns the height used.
static float community_rows(ImDrawList* draw, ImVec2 top, float width, const community_leaderboard_server* server, int shown, bool enhanced) {
  const ImU32 stripe = 0x0cffffff, text = 0xfffff0e6, muted = 0xffbfb3a6;
  const ImU32 medals[3] = {0xff3bbff2, 0xffccc2b3, 0xff456eb8};  // gold, silver, bronze
  const float pad = 10, line = igGetTextLineHeight(), row = line + 8, icon = line + 10, now = (float)igGetTime();
  ImVec2 pos = {top.x, top.y}, end = {top.x + width, top.y + row * shown};
  const float header = 0;
  // Backgrounds of the rows, under everything else.
  for (int i = 0; i < shown; i++) {
    ImVec2 min = {pos.x + 1, pos.y + header + row * i}, max = {end.x - 1, min.y + row};
    if (i >= 3) { if (i % 2) ImDrawList_AddRectFilled(draw, min, max, stripe, 0, 0); continue; }
    ImU32 strong = community_fade(medals[i], .34f), clear = community_fade(medals[i], 0);
    ImDrawList_AddRectFilledMultiColor(draw, min, max, strong, clear, clear, strong);
    if (!enhanced) continue;
    // The shine, one row after the other.
    float band = fmaxf(40, width * .2f), period = 3.2f, travel = fmodf(now + i * .35f, period) / period;
    float x = min.x - band + (width + band * 2) * travel;
    ImU32 dark = 0x00ffffff, bright = 0x48ffffff;
    ImDrawList_PushClipRect(draw, min, max, true);
    ImDrawList_AddRectFilledMultiColor(draw, (ImVec2){x - band * .5f, min.y}, (ImVec2){x, max.y}, dark, bright, bright, dark);
    ImDrawList_AddRectFilledMultiColor(draw, (ImVec2){x, min.y}, (ImVec2){x + band * .5f, max.y}, bright, dark, dark, bright);
    ImDrawList_PopClipRect(draw);
  }
  for (int i = 0; i < shown; i++) {
    const community_leaderboard_entry* entry = &server->entries[i];
    float y = pos.y + header + row * i;
    char place[12]; snprintf(place, sizeof(place), "%d.", entry->place);
    if (i < 3) {
      if (enhanced) {
        // A halo that breathes behind the trophy.
        ImVec2 center = {pos.x + pad + line * .5f + 1, y + 4 + line * .5f};
        float pulse = .5f + .5f * sinf(now * 2.2f + i);
        for (int ring = 0; ring < 5; ring++)
          ImDrawList_AddCircleFilled(draw, center, line * (.5f + .09f * ring + .06f * pulse),
                                     community_fade(medals[i], (.2f + .12f * pulse) * (1 - ring / 5.f)), 24);
      }
      ImDrawList_AddText_Vec2(draw, (ImVec2){pos.x + pad, y + 4}, medals[i], "", NULL);
    } else ImDrawList_AddText_Vec2(draw, (ImVec2){pos.x + pad + 4, y + 4}, muted, place, NULL);
    char score[24]; community_score_text(entry->score, score, sizeof(score));
    ImVec2 score_size; igCalcTextSize(&score_size, score, NULL, false, -1);
    float score_x = end.x - pad - score_size.x;
    ImDrawList_AddText_Vec2(draw, (ImVec2){score_x, y + 4}, i < 3 ? medals[i] : text, score, NULL);
    ImDrawList_PushClipRect(draw, (ImVec2){pos.x, y}, (ImVec2){score_x - 8, y + row}, true);
    ImDrawList_AddText_Vec2(draw, (ImVec2){pos.x + pad + icon + 6, y + 4}, text, entry->nickname, NULL);
    ImDrawList_PopClipRect(draw);
  }
  return row * shown;
}

// age: how many seconds ago the server's list was read (-1 unknown).
// The server list shows every region (no region chosen): each card has its country's flag.
static bool community_all_regions;
static bool community_server_card(tenv* env, const community_leaderboard_server* server, float width, long long age) {
  const ImU32 card = 0xff2b241c, head = 0xff3b3026, edge = 0xff4a3f35, stripe = 0x0cffffff;
  const ImU32 text = 0xfffff0e6, muted = 0xffbfb3a6, accent = 0xffffad6b, online = 0xff66ff4d;
  const ImU32 medals[3] = {0xff3bbff2, 0xffccc2b3, 0xff456eb8};  // gold, silver, bronze
  const float pad = 10, line = igGetTextLineHeight(), row = line + 8, header = line + pad * 2, icon = line + 10;
  const bool stale = age > COMMUNITY_STALE_SECONDS, gone = age > COMMUNITY_GONE_SECONDS;
  const int shown = gone ? 0 : server->entry_count;
  const float footer = stale ? line + 8 : 0;
  const float height = header + row * COMMUNITY_LEADERBOARD_MAX_ENTRIES + pad + footer;
  const bool enhanced = env->usr->usrs.enhanced_visuals;
  const float now = (float)igGetTime();
  ImVec2 pos; igGetCursorScreenPos(&pos);
  ImVec2 end = {pos.x + width, pos.y + height};
  if (!igIsRectVisible_Vec2(pos, end)) { igDummy((ImVec2){width, height}); return false; }
  ImDrawList* draw = igGetWindowDrawList();
  ImDrawList_AddRectFilled(draw, pos, end, card, 6, 0);
  ImDrawList_AddRectFilled(draw, pos, (ImVec2){end.x, pos.y + header}, head, 6, ImDrawFlags_RoundCornersTop);

  // The rows (community_rows): their medal strips under everything else, their names and scores.
  community_rows(draw, (ImVec2){pos.x, pos.y + header}, width, server, shown, enhanced);
  ImDrawList_AddRect(draw, pos, end, edge, 6, 0, 1);

  // Header: server on the left; Play and the players online on the right.
  char players[16]; snprintf(players, sizeof(players), "%d", server->total_players);
  ImVec2 players_size; igCalcTextSize(&players_size, players, NULL, false, -1);
  float players_x = end.x - pad - players_size.x;
  char play[96]; snprintf(play, sizeof(play), "%s###play", LocalizeText("TEXT_PLAY_86B9FB70"));
  ImVec2 play_size; igCalcTextSize(&play_size, LocalizeText("TEXT_PLAY_86B9FB70"), NULL, false, -1);
  float play_width = play_size.x + 20, play_height = line + 6;
  float play_x = players_x - icon - 10 - play_width;
  igSetCursorScreenPos((ImVec2){play_x, pos.y + (header - play_height) * .5f});
  igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding, (ImVec2){10, 3});
  igPushStyleColor_Vec4(ImGuiCol_Text, (ImVec4){.4f, 1, .5f, 1});
  igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.08f, .28f, .12f, 1});
  igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){.12f, .48f, .2f, 1});
  igPushStyleColor_Vec4(ImGuiCol_ButtonActive, (ImVec4){.1f, .58f, .18f, 1});
  // An address longer than the main menu's input holds could not be joined as written.
  bool joinable = strlen(server->server_key) <= MAX_IPV4_LEN;
  igBeginDisabled(!joinable);
  bool pressed = igButton(play, (ImVec2){play_width, play_height}) && joinable;
  igEndDisabled();
  igPopStyleColor(4);
  igPopStyleVar(1);
  // A clan event is running on this server: the crossed swords beside Play,
  // with how many, open the Clan Events window on this server alone.
  int running_events = ui_social_server_events(server->server_key);
  if (running_events) {
    ImVec2 after_play;igGetCursorScreenPos(&after_play);
    igSetCursorScreenPos((ImVec2){play_x - play_height - 14, pos.y + (header - play_height) * .5f});
    if (igButton("##server_events", (ImVec2){play_height, play_height})) { ui_social_open_events(server->server_key); igCloseCurrentPopup(); }
    ui_social_event_button_art(running_events);
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_EVENT_SERVER_TOOLTIP"));
    igSetCursorScreenPos(after_play);
  }
  if (igIsItemHovered(0)) igSetTooltip(LocalizeText("TEXT_LEADERBOARD_PLAY_TOOLTIP"), server->server_key);
  // The address: a button over where it is drawn below; every region's list, its country's flag before it.
  ImVec2 key_size; igCalcTextSize(&key_size, server->server_key, NULL, false, -1);
  float key_x = pos.x + pad + icon;
  if (community_all_regions && server->country[0]) {
    float flag = ui_social_draw_flag(draw, (ImVec2){key_x, pos.y + pad + line * .15f}, server->country, line * .7f);
    if (flag > 0) key_x += flag + 6;
  }
  float key_w = fminf(key_size.x, play_x - 6 - key_x);
  igSetCursorScreenPos((ImVec2){key_x, pos.y + pad});
  bool page = igInvisibleButton("##server_page", (ImVec2){fmaxf(1, key_w), line}, 0), hovered = igIsItemHovered(0);
  if (hovered) { igSetMouseCursor(ImGuiMouseCursor_Hand); igSetTooltip("%s", LocalizeText("TEXT_SERVER_PAGE_TOOLTIP")); }
  if (page) ui_server_stats_open(server->server_key);
  // The card's own size is what the layout continues from.
  igSetCursorScreenPos(pos);
  igDummy((ImVec2){width, height});

  ImDrawList_AddText_Vec2(draw, (ImVec2){players_x, pos.y + pad}, online, players, NULL);
  ImDrawList_AddText_Vec2(draw, (ImVec2){players_x - icon, pos.y + pad}, online, "", NULL);
  ImDrawList_AddText_Vec2(draw, (ImVec2){pos.x + pad, pos.y + pad}, accent, "", NULL);
  // The address opens the server's page (when it is busiest, its clans, its players); the region's most trending
  // server has a fire after it.
  {
    ImDrawList_PushClipRect(draw, pos, (ImVec2){play_x - 6, pos.y + header}, true);
    ui_server_address_draw(draw,(ImVec2){key_x,pos.y+pad},server->server_key,env->usr->usrs.enhanced_visuals);
    if (hovered) ImDrawList_AddLine(draw, (ImVec2){key_x, pos.y + pad + line}, (ImVec2){key_x + key_w, pos.y + pad + line}, 0xffffd59a, 1);
    if (server->trending) ImDrawList_AddText_Vec2(draw, (ImVec2){key_x + key_w + 6, pos.y + pad}, 0xff3d8aff, "\xF0\x9F\x94\xA5", NULL);
    ImDrawList_PopClipRect(draw);
    if (server->trending) { ImVec2 fire = {key_x + key_w + 6, pos.y + pad}; ImVec2 mouse = igGetIO_Nil()->MousePos;
      if (mouse.x >= fire.x && mouse.x < fire.x + line && mouse.y >= fire.y && mouse.y < fire.y + line) igSetTooltip("%s", LocalizeText("TEXT_SERVER_TRENDING")); }
  }

  // Not read for over an hour: no list, and why.
  if (gone) {
    const char* unavailable = LocalizeText("TEXT_LEADERBOARD_UNAVAILABLE");
    ImVec2 size; igCalcTextSize(&size, unavailable, NULL, false, width - pad * 2);
    ImDrawList_AddText_FontPtr(draw, igGetFont(), igGetFontSize(), (ImVec2){pos.x + fmaxf(pad, (width - size.x) * .5f), pos.y + header + row * 4}, 0xff5050f0, unavailable, NULL, width - pad * 2, NULL);
  }
  // An old reading says how old, under the list: orange, and red once it is long ago.
  if (stale) {
    char ago[48], label[96];
    community_age_text(age, ago, sizeof(ago));
    snprintf(label, sizeof(label), LocalizeText("TEXT_LEADERBOARD_LAST_UPDATE"), ago);
    ImDrawList_AddText_Vec2(draw, (ImVec2){pos.x + pad, end.y - footer - pad * .5f + 2}, age > COMMUNITY_OLD_SECONDS ? 0xff5050f0 : 0xff30a0ff, label, NULL);
  }
  return pressed;
}

static void community_centered_text(const char* text, ImVec4 color) {
  ImVec2 room, size; igGetContentRegionAvail(&room); igCalcTextSize(&size, text, NULL, false, -1);
  igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - size.x) * .5f));
  igTextColored(color, "%s", text);
}

// The Community Leaderboards page (a screen of its own, like the settings): Back and the title on top, on the left
// every board and the Top Scores boards under their group, the board chosen on the right. The Social window opens
// over it (main.c), so a clan or a profile clicked on a board shows.
static screen community_return = TITLE_SCREEN;
static void open_community_boards(tenv* env) { community_return = env->usr->gdata.curr_screen; env->usr->gdata.curr_screen = COMMUNITY_BOARDS; }
// A board asked for from elsewhere (the Help window's Guided Tours), shown when the page draws next.
static int community_board_request = -1;
void ui_community_boards_open(tenv* env, int board) {
  if (env->usr->gdata.curr_screen != COMMUNITY_BOARDS) open_community_boards(env);
  community_board_request = board;
}
// The Pepe Runner board (2026-11-06) is new: its bubble on the Community Leaderboard button (top left, the clips'
// count keeps the top right) and on the board's own entry, until that entry is opened or a bubble clicked.
#define PEPE_BOARD_KEY "BOARD_PEPE_RUNNER"
static void pepe_board_bubble(ImVec2 low, ImVec2 high) {
  if (!ui_settings_seen(PEPE_BOARD_KEY)) ui_settings_new_bubble_for(low.x - ui_settings_new_bubble_width() * .3f, low.y - (high.y - low.y) * .55f, high.y - low.y, PEPE_BOARD_KEY);
}
// The servers' leaderboards: one card each, with Play.
static void community_servers_board(tenv* env);
// The tour of the Community Boards (ui/tour.c).
static const tour_step community_tour[] = {
  {"welcome", "TEXT_TOUR_COMMUNITY_WELCOME", "TEXT_TOUR_COMMUNITY_WELCOME_BODY", {NULL}},
  {"nav", "TEXT_TOUR_COMMUNITY_NAV", "TEXT_TOUR_COMMUNITY_NAV_BODY", {"community.nav"}},
  {"card", "TEXT_TOUR_COMMUNITY_CARD", "TEXT_TOUR_COMMUNITY_CARD_BODY", {"community.card"}},
  {"region", "TEXT_TOUR_COMMUNITY_REGION", "TEXT_TOUR_COMMUNITY_REGION_BODY", {"community.region"}},
  {"scores", "TEXT_TOUR_COMMUNITY_SCORES", "TEXT_TOUR_COMMUNITY_SCORES_BODY", {"community.scores"}},
  {"clans", "TEXT_TOUR_COMMUNITY_CLANS", "TEXT_TOUR_COMMUNITY_CLANS_BODY", {"community.clans"}},
  {"clips", "TEXT_TOUR_COMMUNITY_CLIPS", "TEXT_TOUR_COMMUNITY_CLIPS_BODY", {"community.clips"}},
};
void ui_community_boards(tenv* env) {
  ImGuiStyle theme_style=ui_social_theme_begin();ui_social_theme_background();
  // The network as the menu has it: the servers' leaderboard refreshes, and its answers come in.
  server_poll(env);
  merge_official_servers();
  ImFont* font = env->usr->imgui_data.regular_font[env->usr->usrs.ui_font_size];
  if (font) igPushFont(font, font->LegacySize);
  // The left arrow of the icon font, and some extra width so the button is easy to hit.
  char back_text[80], back_label[96]; snprintf(back_text, sizeof(back_text), "\uea38  %s", LocalizeText("TEXT_BACK_76900F1B")); snprintf(back_label, sizeof(back_label), "%s###community_back", back_text);
  ImVec2 back_size; igCalcTextSize(&back_size, back_text, NULL, true, -1);
  bool back = igButton(back_label, (ImVec2){back_size.x + igGetStyle()->FramePadding.x * 2 + 32, 0});
  igSameLine(0, 12); igAlignTextToFramePadding();
  // The title is a link to the site the rankings are also shown on.
  igText("%s", LocalizeText("TEXT_LEADERBOARD_OWN_TITLE"));
  if (igIsItemHovered(0)) {
    ImVec2 min, max; igGetItemRectMin(&min); igGetItemRectMax(&max);
    ImDrawList_AddLine(igGetWindowDrawList(), (ImVec2){min.x, max.y}, max, 0xfffff0e6, 1);
    igSetMouseCursor(ImGuiMouseCursor_Hand);
    igSetTooltip("%s", LocalizeText("TEXT_LEADERBOARD_OWN_SITE"));
    ImGuiPlatformIO* platform = igGetPlatformIO_Nil();
    if (igIsMouseClicked_Bool(ImGuiMouseButton_Left, false) && platform->Platform_OpenInShellFn)
      platform->Platform_OpenInShellFn(igGetCurrentContext(), "https://slither-social.com");
  }
  // Escape goes back too, unless a popup or a text field has the keyboard.
  if (!ui_social_game_keyboard_captured() && !igIsPopupOpen_Str("", ImGuiPopupFlags_AnyPopupId) && igIsKeyPressed_Bool(ImGuiKey_Escape, false)) back = true;
  igSeparator();
  // The boards: 0 the servers, 1 Player Ranking, 2 Top Scores (kind: its board), 3 Top Clans, 4 the Clip Repository,
  // 5 BattleDomes, 6 Pepe Runner.
  static int board, kind, board_after_tour = -1;
  if (community_board_request >= 0) { board = board_after_tour = community_board_request; community_board_request = -1; }
  // The tour shows the servers while it talks about them; a board asked for (a shortcut, a link) comes back after it.
  if (tour_offer("community", community_tour, (int)(sizeof(community_tour) / sizeof(community_tour[0])), true) &&
      (tour_entered("community", "welcome") || tour_entered("community", "card") || tour_entered("community", "region"))) board = 0;
  if (board_after_tour >= 0 && !tour_running("community")) { board = board_after_tour; board_after_tour = -1; }
  // A narrow window (a phone held upright, a narrow PC window): the boards' list is a band over the whole width,
  // and the board has the whole width under it, as on the settings page.
  bool stacked = env->ctx->size[0] < 820 || env->ctx->size[0] < env->ctx->size[1] * .9f;
  ImVec2 nav_room; igGetContentRegionAvail(&nav_room);
  float side = stacked ? nav_room.x : fmaxf(210, igGetFontSize() * 13);
  igPushStyleColor_Vec4(ImGuiCol_ChildBg, igGetStyle()->Colors[ImGuiCol_ChildBg]);
  igPushStyleVar_Float(ImGuiStyleVar_ChildRounding, 8);
  if (ui_social_begin_child("##community_nav", (ImVec2){side, stacked ? floorf(nav_room.y * .3f) : 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding, 0)) {
    struct { const char* key; int board, kind; bool group, sub; } items[] = {
      {"TEXT_BOARD_SERVERS", 0, 0, false, false}, {"TEXT_BOARD_BATTLE_DOMES",5,0,false,false}, {"TEXT_BOARD_PLAYERS", 1, 0, false, false},
      {"TEXT_BOARD_TOP_SCORES", 2, -1, true, false},
      {"TEXT_TOP_SCORES_HIGHEST", 2, SCORE_KIND_HIGHEST, false, true}, {"TEXT_TOP_SCORES_TOTAL", 2, SCORE_KIND_TOTAL, false, true},
      {"TEXT_TOP_SCORES_QUICKEST", 2, SCORE_KIND_QUICKEST, false, true}, {"TEXT_TOP_SCORES_GAME_TIME", 2, SCORE_KIND_TIME, false, true}, {"TEXT_TOP_SCORES_DOMINATION", 2, SCORE_KIND_DOMINATION, false, true},
      {"TEXT_BOARD_TOP_CLANS", 3, 0, false, false}, {"TEXT_BOARD_PEPE_RUNNER", 6, 0, false, false}, {"TEXT_CLIP_REPOSITORY", 4, 0, false, false}};
    int count = (int) (sizeof(items) / sizeof(items[0]));
    // The website's logo at the top, as on the settings page (not in a narrow window's band).
    if (!stacked) ui_settings_social_logo();
    // The list stands in the middle of the panel, top to bottom.
    float height = igGetFrameHeight() * 1.45f, gap = 6, header = igGetTextLineHeight() + 12, total = 0;
    for (int i = 0; i < count; i++) total += (items[i].group ? header : height) + gap;
    ImVec2 room; igGetContentRegionAvail(&room);
    if (!stacked && room.y > total) igSetCursorPosY(igGetCursorPosY() + (room.y - total) * .5f);
    ImDrawList* draw = igGetWindowDrawList(); float trunk = 0, branch_from = 0;
    for (int i = 0; i < count; i++) {
      igPushID_Int(i);
      ImVec2 at; igGetCursorScreenPos(&at); igGetContentRegionAvail(&room);
      if (items[i].group) {
        // The group's name, in the boards' blue, with the trunk of its boards' tree starting under it.
        ImDrawList_AddText_Vec2(draw, (ImVec2){at.x + 6, at.y + (header - igGetTextLineHeight()) * .5f}, 0xffffc58c, LocalizeText(items[i].key), NULL);
        trunk = at.x + 14; branch_from = at.y + header - 2;
        igDummy((ImVec2){room.x, header}); igDummy((ImVec2){0, gap - igGetStyle()->ItemSpacing.y});
        igPopID(); continue;
      }
      float indent = items[i].sub ? 30 : 0;
      if (items[i].sub) {
        // The tree: down the trunk from the one above, then across to this board.
        float mid = at.y + height * .5f;
        ImDrawList_AddLine(draw, (ImVec2){trunk, branch_from}, (ImVec2){trunk, mid}, 0x80a0a8b0, 1.5f);
        ImDrawList_AddLine(draw, (ImVec2){trunk, mid}, (ImVec2){at.x + indent - 4, mid}, 0x80a0a8b0, 1.5f);
        branch_from = mid;
      }
      bool selected = board == items[i].board && (!items[i].sub || kind == items[i].kind);
      ImVec2 min = {at.x + indent, at.y}, max = {at.x + room.x, at.y + height};
      igSetCursorScreenPos(min);
      bool clicked = igInvisibleButton("##community_nav_item", (ImVec2){fmaxf(1, max.x - min.x), height}, 0), hovered = igIsItemHovered(0);
      if (items[i].board == 2) tour_target("community.scores");
      if (items[i].board == 3) tour_target("community.clans");
      if (items[i].board == 4) tour_target("community.clips");
      // Selected and hovered destinations use the theme highlight; other entries use its normal button color.
      ImDrawList_AddRectFilled(draw, min, max, igGetColorU32_Col(selected||hovered?ImGuiCol_ButtonHovered:ImGuiCol_Button,1), 6, 0);
      if (selected) ImDrawList_AddRectFilled(draw, min, (ImVec2){min.x + 4, max.y}, 0xffffd59a, 6, ImDrawFlags_RoundCornersLeft);
      const char* label = LocalizeText(items[i].key);
      ImDrawList_AddText_Vec2(draw, (ImVec2){min.x + 14, min.y + (height - igGetTextLineHeight()) * .5f}, selected ? 0xffffffff : hovered ? 0xfff0f0f0 : 0xffc8d0d8, label, NULL);
      if (hovered) igSetMouseCursor(ImGuiMouseCursor_Hand);
      // The Clip Repository's new clips: gone once it is opened.
      if (items[i].board == 4) ui_social_bubble(max.x - 14, min.y + height * .5f - 4, ui_social_clip_news());
      if(items[i].board==3&&!ui_settings_seen("TEXT_TOP_CLANS_ALL_TIME"))ui_settings_new_bubble_for(max.x-ui_settings_new_bubble_width()-6,min.y+(height-igGetTextLineHeight())*.5f,igGetTextLineHeight(),"TEXT_TOP_CLANS_ALL_TIME");
      // Clan Leagues, added later to Top Clans: the path to its own bubble, while the leagues are open to this player.
      else if(items[i].board==3&&!ui_settings_seen("CLAN_LEAGUES")&&clan_leagues_visible(ui_social_token())==1)ui_settings_new_bubble_for(max.x-ui_settings_new_bubble_width()-6,min.y+(height-igGetTextLineHeight())*.5f,igGetTextLineHeight(),"CLAN_LEAGUES");
      if (items[i].board == 6 && !ui_settings_seen(PEPE_BOARD_KEY)) ui_settings_new_bubble_for(max.x - ui_settings_new_bubble_width() - 6, min.y + (height - igGetTextLineHeight()) * .5f, igGetTextLineHeight(), PEPE_BOARD_KEY);
      if (clicked) { board = items[i].board; if (items[i].sub) kind = items[i].kind; if (board == 4) ui_social_read_notices(23); if (board == 6) ui_settings_mark_seen(PEPE_BOARD_KEY); }
      igDummy((ImVec2){0, gap - igGetStyle()->ItemSpacing.y});
      igPopID();
    }
  }
  igEndChild();
  tour_target("community.nav");
  igPopStyleVar(1);
  igPopStyleColor(1);
  if (!stacked) igSameLine(0, 10);
  // Ten pixels clear of the page's edges; only the table inside scrolls.
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){10, 10}));
  if (ui_social_begin_child(board == 0 ? "##community_servers" : board == 1 ? "##community_player_ranking" : board == 2 ? "##community_top_scores" : board == 3 ? "##community_top_clans" : board == 6 ? "##community_pepe_runner" : "##community_clips", (ImVec2){0, 0}, ImGuiChildFlags_AlwaysUseWindowPadding,
                       board == 0 ? 0 : ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
    if (board == 0) community_servers_board(env);
    else if (board == 1) ui_social_player_ranking(env);
    else if (board == 2) { ui_social_top_scores_kind(kind); ui_social_top_scores(env); }
    else if (board == 3) ui_social_top_clans(env);
    else if(board==4) ui_clip_repository(env);
    else if(board==6) ui_social_pepe_leaderboard(env);
    else ui_battle_domes(env);
  }
  igEndChild();
  igPopStyleVar(1);
  if (back && env->usr->gdata.curr_screen == COMMUNITY_BOARDS) env->usr->gdata.curr_screen = community_return == COMMUNITY_BOARDS ? TITLE_SCREEN : community_return;
  if (font) igPopFont();
  ui_social_theme_end(theme_style);
}

static void community_servers_board(tenv* env) {
  community_leaderboard* leaderboard =
      &env->usr->gdata.community_leaderboard;
  ImGuiStyle* style = igGetStyle();
  int play_server = -1;

  ImVec2 room;
  {
  // The region shown: All, or one that has a server, chosen with the globe. It starts on the player's own
  // region when that one has servers.
  static int chosen_region = -1;  // -1: not chosen yet
  bool present[7] = {0};
  for (int i = 0; i < leaderboard->server_count; i++) {
    int region = leaderboard->servers[i].region;
    if (region > 0 && region < 7) present[region] = true;
  }
  if (chosen_region < 0 && leaderboard->server_count) {
    int own = ui_social_self_region();
    chosen_region = own > 0 && own < 7 && present[own] ? own : 0;
  }
  chosen_region=ui_social_board_region();
  if (chosen_region > 0 && !present[chosen_region]) chosen_region = 0;
  int shown_region = chosen_region < 0 ? 0 : chosen_region;
  // Status, the refresh button and the globe, centred as one row.
  char refresh[96]; snprintf(refresh, sizeof(refresh), "  %s", LocalizeText("TEXT_REFRESH_0E916101"));
  ImVec2 status_size, refresh_size;
  igGetContentRegionAvail(&room);
  igCalcTextSize(&status_size, leaderboard->status, NULL, false, -1);
  igCalcTextSize(&refresh_size, refresh, NULL, false, -1);
  float refresh_width = refresh_size.x + style->FramePadding.x * 2, globe_gap = style->ItemSpacing.x * 4;
  igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - status_size.x - style->ItemSpacing.x - refresh_width - globe_gap - ui_social_region_globe_width(shown_region)) * .5f));
  igAlignTextToFramePadding();
  igTextColored((ImVec4){.65f, .7f, .75f, 1}, "%s", leaderboard->status);
  igSameLine(0, -1);
  char refresh_label[128]; snprintf(refresh_label, sizeof(refresh_label), "%s###community_refresh", refresh);
  igBeginDisabled(leaderboard->refreshing);
  if (igButton(refresh_label, (ImVec2){0, 0})) community_leaderboard_refresh(env);
  igEndDisabled();
  igSameLine(0, globe_gap);
  if (ui_social_region_globe("servers_region", &shown_region, present)) chosen_region = shown_region;
  tour_target("community.region");
  igSeparator();

  // The newest reading of any server: when even that is over an hour old (or there is none), the
  // observers are down and there is no leaderboard to show.
  long long newest = -1;
  for (int i = 0; i < leaderboard->server_count; i++) {
    long long age = community_leaderboard_age(leaderboard, &leaderboard->servers[i]);
    if (age >= 0 && (newest < 0 || age < newest)) newest = age;
  }
  bool unavailable = leaderboard->answered && (leaderboard->server_count == 0 || newest < 0 || newest > COMMUNITY_GONE_SECONDS);

  if (ui_social_begin_child("##community_ranking_cards", (ImVec2){0, 0}, 0,
                       ImGuiWindowFlags_None)) {
    // Three cards side by side; two, or one, when the window is too narrow for them.
    igGetContentRegionAvail(&room);
    const float gap = 12;
    int columns = room.x >= 900 ? 3 : room.x >= 620 ? 2 : 1, play = -1;
    float width = floorf((room.x - gap * (columns - 1)) / columns);
    if (unavailable) {
      igDummy((ImVec2){0, 30});
      community_centered_text(LocalizeText("TEXT_LEADERBOARD_UNAVAILABLE"), (ImVec4){1, .35f, .35f, 1});
      if (newest >= 0) {
        char ago[48], label[96];
        community_age_text(newest, ago, sizeof(ago));
        snprintf(label, sizeof(label), LocalizeText("TEXT_LEADERBOARD_LAST_UPDATE"), ago);
        community_centered_text(label, (ImVec4){1, .35f, .35f, 1});
      }
    }
    int listed = 0;
    community_all_regions = chosen_region <= 0;
    for (int i = 0; !unavailable && i < leaderboard->server_count; i++) {
      if (chosen_region > 0 && leaderboard->servers[i].region != chosen_region) continue;
      if (listed % columns) igSameLine(0, gap);
      else if (listed) igDummy((ImVec2){0, gap - style->ItemSpacing.y});
      listed++;
      igPushID_Int(i);
      // The tour lights the first card.
      bool lit = listed == 1 && tour_running("community");
      if (lit) igBeginGroup();
      if (community_server_card(env, &leaderboard->servers[i], width, community_leaderboard_age(leaderboard, &leaderboard->servers[i]))) play = i;
      if (lit) { igEndGroup(); tour_target("community.card"); }
      igPopID();
    }
    if (!leaderboard->answered)
      community_centered_text(LocalizeText("TEXT_WAITING_FOR_THE_FIRST_UPDATE_5E12D770"), (ImVec4){.65f, .7f, .75f, 1});
    play_server = play;
  }
  igEndChild();
  }
  // Play: the server becomes the address in the main menu and the game connects to it, as its Play button does.
  if (play_server >= 0) {
    user_settings* usrs = &env->usr->usrs;
    ui_social_set_anonymous(false);
    snprintf(usrs->ipv4, sizeof(usrs->ipv4), "%s", leaderboard->servers[play_server].server_key);
    remember_recent_name(usrs);
    save_user_settings(usrs);
    env->usr->gdata.conn = CONNECTING;
    env->usr->gdata.curr_screen = PLAYING;
    glfwSetTime(0);
    server_connect(env);
  }
}

// The Names button, width wide, and the list of the names used before that it opens beside it.
static void names_button(user_settings* usrs, float width) {
  ImGuiStyle* style = igGetStyle();
  if (igButton(LocalizeLabel("TEXT_NAMES_C3B29E6E"), (ImVec2){width, 0}))
    igOpenPopup_Str(LocalizeLabel("TEXT_NAMES_C3B29E6E"), ImGuiPopupFlags_None);
  // Opens beside its button, level with it, so the inputs stay visible.
  ImVec2 names_button_min, names_button_max;
  igGetItemRectMin(&names_button_min);
  igGetItemRectMax(&names_button_max);
  float names_popup_width = 150;
  for (int i = 0; i < usrs->recent_name_count; i++) {
    ImVec2 text_size;
    igCalcTextSize(&text_size, usrs->recent_names[i], NULL, false, -1);
    float row_width = text_size.x + 48;  // text, padding, and the delete button
    if (row_width > names_popup_width) names_popup_width = row_width;
  }
  igSetNextWindowSize((ImVec2){names_popup_width, 0}, ImGuiCond_Appearing);
  igSetNextWindowPos((ImVec2){names_button_max.x + style->ItemSpacing.x, names_button_min.y},
                     ImGuiCond_Appearing, (ImVec2){0, 0});
  if (igBeginPopup(LocalizeLabel("TEXT_NAMES_C3B29E6E"), ImGuiWindowFlags_AlwaysAutoResize)) {
    igTextDisabled("%s",LocalizeText("TEXT_PREVIOUSLY_USED_NAMES_C1FB5614"));
    igSeparator();
    for (int i = 0; i < usrs->recent_name_count; i++) {
      igPushID_Int(i);
      if (igSelectable_Bool(usrs->recent_names[i], false,
                            ImGuiSelectableFlags_None, (ImVec2){names_popup_width - 30, 0})) {
        strncpy(usrs->nickname, usrs->recent_names[i], MAX_NICKNAME_LEN);
        usrs->nickname[MAX_NICKNAME_LEN] = '\0';
        igCloseCurrentPopup();
      }
      igSameLine(0, -1);
      igSetCursorPosX(igGetWindowWidth()-igGetStyle()->WindowPadding.x-24);igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.3f,.3f,1});
      bool remove_name=igInvisibleButton("##remove_name",(ImVec2){24,igGetTextLineHeight()},0);ImVec2 name_button_min,name_button_max,label_size;igGetItemRectMin(&name_button_min);igGetItemRectMax(&name_button_max);igCalcTextSize(&label_size,"X",NULL,false,-1);ImDrawList_AddText_Vec2(igGetWindowDrawList(),(ImVec2){name_button_min.x+(24-label_size.x)*.5f,name_button_min.y+(name_button_max.y-name_button_min.y-label_size.y)*.5f},igColorConvertFloat4ToU32((ImVec4){1,.3f,.3f,1}),"X",NULL);igPopStyleColor(1);
      if (remove_name) {
        memmove(&usrs->recent_names[i], &usrs->recent_names[i + 1],
                (usrs->recent_name_count - i - 1) *
                    sizeof(usrs->recent_names[0]));
        usrs->recent_name_count--;
        memset(usrs->recent_names[usrs->recent_name_count], 0,
               sizeof(usrs->recent_names[0]));
        igPopID();
        break;
      }
      igPopID();
    }
    igEndPopup();
  }
}

// One server's row of the IPs list: picking it fills the server field; its pin and remove buttons.
static void server_row(user_settings* usrs, int index, bool starred, float address_width, int* removed) {
  server_entry* entry = &server_list[index];
  const char* star = "\xee\xa7\x99";
  igPushID_Int(index);
  igTableNextRow(0, 0);
  igTableNextColumn();
  // Picking a row only fills the server field; it does not connect.
  if (igSelectable_Bool("##pick", strcmp(usrs->ipv4, entry->address) == 0,
                        ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap,
                        (ImVec2){0, 0})) {
    strncpy(usrs->ipv4, entry->address, MAX_IPV4_LEN);
    usrs->ipv4[MAX_IPV4_LEN] = '\0';
    igCloseCurrentPopup();
  }
  if (starred) {
    igSameLine(0, 0);
    igTextColored((ImVec4){1, .85f, .2f, 1}, "%s", star);
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_SERVER_MOST_PLAYED"));
  }
  igTableNextColumn();
  igTextDisabled("%s", entry->id);
  igTableNextColumn();
  ImVec2 size;
  igCalcTextSize(&size, entry->address, NULL, false, -1);
  igSetCursorPosX(igGetCursorPosX() + address_width - size.x);
  server_address_text(entry->address, usrs->enhanced_visuals);
  igTableNextColumn();
  igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){0, 0, 0, 0});
  igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding, (ImVec2){0, 0});
  // The thumbtack: blue while pinned, grey while not.
  {
    float side = igGetTextLineHeight();
    if (igButton("##pin", (ImVec2){side, side})) {
      entry->pinned = !entry->pinned;
      save_server_list();
    }
    ImVec2 low;
    igGetItemRectMin(&low);
    ui_draw_pin(igGetWindowDrawList(), (ImVec2){low.x + side * .2f, low.y + side * .14f}, side * .72f, entry->pinned ? 0xffffb359 : 0xff808080);
  }
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText(entry->pinned ? "TEXT_SERVER_UNPIN" : "TEXT_SERVER_PIN"));
  igSameLine(0, 2);
  igPushStyleColor_Vec4(ImGuiCol_Text, (ImVec4){1, .25f, .25f, 1});
  if (ui_social_icon_button("##remove",0xea0f,(ImVec2){igGetTextLineHeight(),igGetTextLineHeight()})) *removed = index;
  igPopStyleVar(1);
  igPopStyleColor(2);
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_SERVER_REMOVE"));
  igPopID();
}

// The social regions' codes in the servers file ("[SA]"), by region number (1 Africa .. 6 Oceania).
static const char* const server_region_codes[7] = {"", "AF", "AS", "EU", "NA", "SA", "OC"};

// A favourite is a pinned server: it heads the IPs list, whatever its region (user, 2026-11-05). Favouriting one
// from the world map that the list does not hold yet adds it, with its ID and region.
static void server_set_favorite(const char* address, unsigned id, int region, bool on) {
  server_entry* entry = find_server(address);
  if (!entry) {
    if (!on || server_list_count >= MAX_SERVER_LIST_ENTRIES || !valid_server_address(address)) return;
    entry = &server_list[server_list_count++];
    *entry = (server_entry){0};
    snprintf(entry->address, sizeof(entry->address), "%s", address);
    char text[16];
    snprintf(text, sizeof(text), "%u", id);
    set_server_id(entry, id ? text : "");
    if (region >= 1 && region <= 6) snprintf(entry->region, sizeof(entry->region), "%s", server_region_codes[region]);
  }
  entry->pinned = on;
  save_server_list();
}

// The favourites and the names, kept with the social account (social_ui.c syncs them through /v1/account-prefs):
// {"nickname":"..","names":[..],"favorites":[{"address":"1.2.3.4:444","id":"1234","region":"EU"}]}.
static size_t prefs_string(char* out, size_t size, size_t at, const char* text) {
  if (at < size) out[at] = '"';
  at++;
  for (const unsigned char* p = (const unsigned char*)text; *p; p++) {
    char piece[8];
    if (*p == '"' || *p == '\\') snprintf(piece, sizeof(piece), "\\%c", *p);
    else if (*p < 32 || *p == 127) snprintf(piece, sizeof(piece), "\\u%04x", *p);
    else { piece[0] = (char)*p; piece[1] = 0; }
    for (char* c = piece; *c; c++, at++) if (at < size) out[at] = *c;
  }
  if (at < size) out[at] = '"';
  return at + 1;
}

static size_t prefs_text(char* out, size_t size, size_t at, const char* text) {
  for (; *text; text++, at++) if (at < size) out[at] = *text;
  return at;
}

size_t ui_title_screen_account_prefs(const user_settings* usrs, char* out, size_t size) {
  size_t at = prefs_text(out, size, 0, "{\"nickname\":");
  at = prefs_string(out, size, at, usrs->nickname);
  at = prefs_text(out, size, at, ",\"names\":[");
  for (int i = 0; i < usrs->recent_name_count && i < MAX_RECENT_NAMES; i++) {
    if (i) at = prefs_text(out, size, at, ",");
    at = prefs_string(out, size, at, usrs->recent_names[i]);
  }
  at = prefs_text(out, size, at, "],\"favorites\":[");
  int written = 0;
  for (int i = 0; i < server_list_count && written < 64; i++) {
    if (!server_list[i].pinned) continue;
    if (written++) at = prefs_text(out, size, at, ",");
    at = prefs_text(out, size, at, "{\"address\":");
    at = prefs_string(out, size, at, server_list[i].address);
    if (strcmp(server_list[i].id, "0000")) { at = prefs_text(out, size, at, ",\"id\":"); at = prefs_string(out, size, at, server_list[i].id); }
    if (server_list[i].region[0]) { at = prefs_text(out, size, at, ",\"region\":"); at = prefs_string(out, size, at, server_list[i].region); }
    at = prefs_text(out, size, at, "}");
  }
  at = prefs_text(out, size, at, "]}");
  if (at >= size) { if (size) out[0] = 0; return 0; }  // too long: nothing rather than half
  out[at] = 0;
  return at;
}

void ui_title_screen_apply_account_prefs(user_settings* usrs, const char* json, size_t length) {
  struct mg_str doc = mg_str_n(json, length), list, item;
  char* text = mg_json_get_str(doc, "$.nickname");
  if (text) { snprintf(usrs->nickname, sizeof(usrs->nickname), "%s", text); mg_free(text); }
  list = mg_json_get_tok(doc, "$.names");
  if (list.len) {
    memset(usrs->recent_names, 0, sizeof(usrs->recent_names));
    usrs->recent_name_count = 0;
    for (size_t next = 0; usrs->recent_name_count < MAX_RECENT_NAMES && (next = mg_json_next(list, next, NULL, &item)) > 0;) {
      char* name = mg_json_get_str(item, "$");
      if (name && name[0]) snprintf(usrs->recent_names[usrs->recent_name_count++], MAX_NICKNAME_LEN + 1, "%s", name);
      mg_free(name);
    }
  }
  list = mg_json_get_tok(doc, "$.favorites");
  if (list.len) {
    // The account's favourites replace this PC's: the others are unpinned, missing ones added with ID and region.
    for (int i = 0; i < server_list_count; i++) server_list[i].pinned = false;
    for (size_t next = 0; (next = mg_json_next(list, next, NULL, &item)) > 0;) {
      char* address = mg_json_get_str(item, "$.address");
      char* id = mg_json_get_str(item, "$.id");
      char* region = mg_json_get_str(item, "$.region");
      if (address && valid_server_address(address)) {
        server_entry* entry = find_server(address);
        if (!entry && server_list_count < MAX_SERVER_LIST_ENTRIES) {
          entry = &server_list[server_list_count++];
          *entry = (server_entry){0};
          snprintf(entry->address, sizeof(entry->address), "%s", address);
          set_server_id(entry, id ? id : "");
          if (region) set_server_region(entry->region, sizeof(entry->region), region);
        }
        if (entry) entry->pinned = true;
      }
      mg_free(address); mg_free(id); mg_free(region);
    }
    save_server_list();
  }
  save_user_settings(usrs);
}

// The New bubbles on the way to the world map: the IPs button and Show All Servers keep one while either step is new.
#define SERVER_WORLD_VIEW_KEY "SERVER_WORLD_VIEW"
#define SERVER_WORLD_FAVORITE_KEY "SERVER_WORLD_FAVORITE"
#define SERVER_WORLD_PLAY_KEY "SERVER_WORLD_PLAY"
#define SERVER_WORLD_SEARCH_KEY "SERVER_WORLD_SEARCH"
static bool server_world_new(void) { return !ui_settings_seen(SERVER_WORLD_VIEW_KEY) || !ui_settings_seen(SERVER_WORLD_FAVORITE_KEY) || !ui_settings_seen(SERVER_WORLD_PLAY_KEY) || !ui_settings_seen(SERVER_WORLD_SEARCH_KEY); }

static const community_leaderboard_server* server_board_entry(const community_leaderboard* board, const char* address) {
  for (int i = 0; i < board->server_count; i++)
    if (!strcmp(board->servers[i].server_key, address)) return &board->servers[i];
  return NULL;
}

// The favourite star (the glyph the IPs list's most-played stars use): gold for a favourite, grey otherwise.
#define WORLD_STAR "\xee\xa7\x99"
static const ImVec4 world_star_on = {1, .82f, .25f, 1}, world_star_off = {.55f, .58f, .62f, 1};

// How a server answers: 1 its ping came back, -1 it did not (the probe gave up), 0 not known yet.
static int server_ping_state(const char* address) {
  for (int i = 0; i < WORLD_PROBES; i++)
    if (!strcmp(world_probes[i].address, address))
      return world_probes[i].milliseconds >= 0 ? 1 : !world_probes[i].pending && world_probes[i].last_started_at > 0 ? -1 : 0;
  return 0;
}
// A status with its neon dot (a soft glow round a bright core) at the top right of the hover card: Open (slither.io
// lists it and it answers), Closed (slither.io hides it: not in its rotation), No answer (it did not answer our ping).
static void world_status_label(float right_x, const game_server_place* p) {
  int answer = server_ping_state(p->address);
  const char* key = p->battledome ? "TEXT_SERVER_WORLD_STATUS_UNOFFICIAL" : !p->active ? "TEXT_SERVER_WORLD_STATUS_CLOSED" : answer < 0 ? "TEXT_SERVER_WORLD_STATUS_NO_ANSWER" : "TEXT_SERVER_WORLD_STATUS_OPEN";
  ImU32 color = p->battledome ? 0xffff60d0 : !p->active ? 0xff4a4aff : answer < 0 ? 0xff30b0ff : 0xff66ff39;
  const char* text = LocalizeText(key);
  ImVec2 size; igCalcTextSize(&size, text, NULL, false, -1);
  ImVec2 at; igGetCursorScreenPos(&at);
  float line = igGetTextLineHeight(), dot = line * .26f, x = right_x - size.x;
  ImDrawList* draw = igGetWindowDrawList();
  ImVec2 c = {x - dot * 3.2f, at.y + line * .5f};
  // As a found server's ring on the map, slower and smaller: a ring growing from the dot and fading, every 2.4 s.
  float u = (float)fmod(igGetTime() / 2.4, 1.0);
  ImDrawList_AddCircle(draw, c, dot + 1 + u * dot * 1.8f, (color & 0x00ffffff) | (ImU32)(200 * (1 - u)) << 24, 20, 1.6f);
  ImDrawList_AddCircleFilled(draw, c, dot * 1.6f, (color & 0x00ffffff) | 0x30000000, 16);
  ImDrawList_AddCircleFilled(draw, c, dot, color, 16);
  ImDrawList_AddCircleFilled(draw, (ImVec2){c.x - dot * .3f, c.y - dot * .3f}, dot * .35f, 0xc0ffffff, 8);
  ImDrawList_AddText_Vec2(draw, (ImVec2){x, at.y}, color, text, NULL);
}
// A section title with a line under it, width wide (the hover card's Top 10 and Minimap).
static void world_card_heading(const char* text, float width) {
  ImVec2 at; igGetCursorScreenPos(&at);
  ImDrawList* draw = igGetWindowDrawList();
  ImDrawList_AddText_Vec2(draw, at, igColorConvertFloat4ToU32(igGetStyle()->Colors[ImGuiCol_TextDisabled]), text, NULL);
  float y = at.y + igGetTextLineHeight() + 2;
  ImDrawList_AddLine(draw, (ImVec2){at.x, y}, (ImVec2){at.x + width, y}, 0x60ffffff, 1);
  igDummy((ImVec2){width, igGetTextLineHeight() + 6});
}

// What hovering a server on the map tells: the favourite star before its address and its ping, its status (neon dot)
// at the top right, ID and country, then its top ten (drawn as the servers' leaderboard cards draw them) and, in a
// panel of its own, a radar of its minimap (the observer's, the social server's 30-second copy) with the player count
// under it; where no observer watches it, the list's load. Last, what the buttons do.
static void server_world_tooltip(tenv* env, const community_leaderboard* board, const game_server_place* p, int ping) {
  const community_leaderboard_server* seen = server_board_entry(board, p->address);
  server_entry* entry = find_server(p->address);
  float width = igGetFontSize() * 17, radius = igGetFontSize() * 6.5f, gap = 16, panel_pad = 8;
  float content = seen ? width + gap + radius * 2 + 4 + panel_pad * 2 : igGetFontSize() * 22;
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding, ui_social_window_padding(igGetStyle()->WindowPadding));
  igBeginTooltip();
  ImVec2 start; igGetCursorScreenPos(&start);
  {
    ImVec2 at; igGetCursorScreenPos(&at);
    float line = igGetTextLineHeight();
    server_world_star(igGetWindowDrawList(), (ImVec2){at.x + line * .5f, at.y + line * .5f}, line * .45f, igColorConvertFloat4ToU32(entry && entry->pinned ? world_star_on : world_star_off), entry && entry->pinned);
    igDummy((ImVec2){line, line});
  }
  igSameLine(0, 6);
  igTextUnformatted(p->address, NULL);
  igSameLine(0, 12);
  if (ping >= 0) igTextColored(ping_color(ping), LocalizeText("TEXT_MS_3CAF0DDC"), ping);
  else igTextDisabled("(--)");
  igSameLine(0, 0);
  // At the card's right edge: the tooltip as wide as it was drawn last frame (its widest line), or the content.
  {
    ImVec2 window_at; igGetWindowPos(&window_at);
    float right = fmaxf(start.x + content, window_at.x + igGetWindowWidth() - ui_social_window_padding(igGetStyle()->WindowPadding).x);
    world_status_label(right, p);
  }
  igDummy((ImVec2){0, 0});
  if (p->battledome) igTextDisabled("%s%s%s", LocalizeText("TEXT_SERVER_WORLD_DOME"), p->country[0] ? " · " : "", p->country);
  else igTextDisabled("ID %u%s%s", p->id, p->country[0] ? " · " : "", p->country);
  if (p->region) { igSameLine(0, -1); igTextDisabled("(%s)", server_region_name(server_region_codes[p->region])); }
  if (seen) {
    igBeginGroup();
    world_card_heading(LocalizeText("TEXT_SERVER_WORLD_TOP"), width);
    if (seen->entry_count) {
      ImVec2 at; igGetCursorScreenPos(&at);
      float height = community_rows(igGetWindowDrawList(), at, width, seen, seen->entry_count, env->usr->usrs.enhanced_visuals);
      igDummy((ImVec2){width, height});
    } else igTextDisabled("%s", LocalizeText("TEXT_SERVER_WORLD_NO_TOP"));
    igEndGroup();
    igSameLine(0, gap);
    // The minimap in a panel of its own: its title, the radar, the players under it.
    ImVec2 box; igGetCursorScreenPos(&box);
    float box_w = radius * 2 + 4 + panel_pad * 2, line = igGetTextLineHeight();
    float box_h = panel_pad + line + 6 + radius * 2 + 4 + 4 + line + panel_pad;
    ImDrawList* draw = igGetWindowDrawList();
    ImDrawList_AddRectFilled(draw, box, (ImVec2){box.x + box_w, box.y + box_h}, 0xff120c08, 8, 0);
    ImDrawList_AddRect(draw, box, (ImVec2){box.x + box_w, box.y + box_h}, 0x9040c040, 8, 0, 1.2f);
    const char* title = LocalizeText("TEXT_SERVER_WORLD_RADAR");
    ImVec2 title_size; igCalcTextSize(&title_size, title, NULL, false, -1);
    ImDrawList_AddText_Vec2(draw, (ImVec2){box.x + (box_w - title_size.x) * .5f, box.y + panel_pad}, 0xff80e080, title, NULL);
    ImVec2 centre = {box.x + box_w * .5f, box.y + panel_pad + line + 6 + radius + 2};
    const server_minimap* map = server_minimap_want(p->address);
    server_world_radar(draw, centre, radius, map && map->size ? map->bits : NULL, map ? map->size : 0, igGetTime());
    if (!map || !map->answered || !map->size) {
      const char* note = LocalizeText(!map || !map->answered ? "TEXT_SERVER_WORLD_RADAR_LOADING" : "TEXT_SERVER_WORLD_RADAR_NONE");
      ImVec2 size; igCalcTextSize(&size, note, NULL, false, -1);
      // In the radar's middle, on a dark plate so the scanner does not run through the letters.
      ImVec2 at = {centre.x - size.x * .5f, centre.y - size.y * .5f};
      ImDrawList_AddRectFilled(draw, (ImVec2){at.x - 6, at.y - 3}, (ImVec2){at.x + size.x + 6, at.y + size.y + 3}, 0xc0081408, 4, 0);
      ImDrawList_AddText_Vec2(draw, at, 0xe080ff80, note, NULL);
    }
    char players[64];
    snprintf(players, sizeof(players), LocalizeText("TEXT_SERVER_WORLD_PLAYERS"), seen->total_players);
    ImVec2 players_size; igCalcTextSize(&players_size, players, NULL, false, -1);
    ImDrawList_AddText_Vec2(draw, (ImVec2){centre.x - players_size.x * .5f, centre.y + radius + 6}, 0xff4dff66, players, NULL);
    igDummy((ImVec2){box_w, box_h});
  } else {
    igText(LocalizeText("TEXT_SERVER_WORLD_LOAD"), p->load);
    igTextDisabled("%s", LocalizeText("TEXT_SERVER_WORLD_NO_TOP"));
    igDummy((ImVec2){content, 0});
  }
  igSeparator();
  igTextDisabled("%s", LocalizeText("TEXT_SERVER_WORLD_CLICK"));
  igEndTooltip();
  igPopStyleVar(1);
}

// Show All Servers (user, 2026-11-05): every slither.io server as a dot where it stands on the world map, in a window of
// its own (so the trends window a server's label opens comes up over it). Clicking a dot selects that server (fills the
// server field); right-clicking, or the star under the map, makes it a favourite, pinned at the top of the IPs list. The
// search over the map finds servers by address or ID: the results flash on the map, and Go zooms in on one. The
// stations (datacenter icons) show, when clicked, the servers their observers watch. Under the map the selected server
// with its star and ping, and Play below; the red cross at the top right (or Escape) closes it. The Social windows'
// edge spacing (8 px at least).
static bool server_world_play;  // Play was pressed on the world map: the game starts
static bool server_world_open, server_world_raise;
static char server_world_search[48];
static void start_game(tenv* env, bool anonymous);
static void server_world_view(tenv* env, user_settings* usrs) {
  if (!server_world_open) return;
  ImGuiViewport* vp = igGetMainViewport();
  igSetNextWindowSize((ImVec2){fminf(1100, vp->Size.x - 40), fminf(740, vp->Size.y - 40)}, ImGuiCond_Appearing);
  igSetNextWindowPos((ImVec2){vp->Pos.x + vp->Size.x * .5f, vp->Pos.y + vp->Size.y * .5f}, ImGuiCond_Appearing, (ImVec2){.5f, .5f});
  if (server_world_raise) { igSetNextWindowFocus(); server_world_raise = false; }
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding, ui_social_window_padding(igGetStyle()->WindowPadding));
  bool shown = igBegin("##server_world", NULL, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse);
  igPopStyleVar(1);
  if (!shown) { igEnd(); return; }
  const game_servers* gs = game_servers_want(env);
  const community_leaderboard* board = &env->usr->gdata.community_leaderboard;
  ImGuiStyle* style = igGetStyle();
  int located = 0;
  for (int i = 0; i < gs->count; i++) located += gs->list[i].located;
  igAlignTextToFramePadding();
  igTextUnformatted(LocalizeText("TEXT_SERVER_WORLD_TITLE"), NULL);
  igSameLine(0, 16);
  if (!gs->answered) igTextDisabled("%s", LocalizeText(gs->failed ? "TEXT_SERVER_WORLD_UNAVAILABLE" : "TEXT_SERVER_WORLD_LOADING"));
  else igTextDisabled(LocalizeText("TEXT_SERVER_WORLD_COUNT"), located, gs->count - located);
  // The red cross, top right.
  {
    float side = igGetFrameHeight();
    igSameLine(0, 0);
    igSetCursorPosX(igGetWindowWidth() - ui_social_window_padding(style->WindowPadding).x - side);
    igPushStyleColor_Vec4(ImGuiCol_Text, (ImVec4){1, .25f, .25f, 1});
    bool close = ui_social_icon_button("##world_close", 0xea0f, (ImVec2){side, side});
    igPopStyleColor(1);
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_CLOSE_7D9EB7AC"));
    if (close || (igIsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && igIsKeyPressed_Bool(ImGuiKey_Escape, false) && !server_world_search[0])) server_world_open = false;
  }
  // The search: an address (or a part of one) or an ID.
  {ImVec2 avail; igGetContentRegionAvail(&avail); igSetNextItemWidth(fminf(320, avail.x));}
  bool search_fresh = !ui_settings_seen(SERVER_WORLD_SEARCH_KEY);
  if (igInputTextWithHint("##world_search", LocalizeText("TEXT_SERVER_WORLD_SEARCH"), server_world_search, sizeof(server_world_search), ImGuiInputTextFlags_None, NULL, NULL)) ui_settings_mark_seen(SERVER_WORLD_SEARCH_KEY);
  if (igIsItemActive() && igIsKeyPressed_Bool(ImGuiKey_Escape, false)) server_world_search[0] = 0;
  ImVec2 search_low, search_high; igGetItemRectMin(&search_low); igGetItemRectMax(&search_high);
  if (search_fresh) ui_settings_new_bubble_for(search_high.x + 6, search_low.y, search_high.y - search_low.y, SERVER_WORLD_SEARCH_KEY);
  // A red cross inside the field, on its right: clears the search and its results.
  if (server_world_search[0]) {
    float side = search_high.y - search_low.y;
    ImVec2 back; igGetCursorScreenPos(&back);
    igSetCursorScreenPos((ImVec2){search_high.x - side, search_low.y});
    if (igInvisibleButton("##world_search_clear", (ImVec2){side, side}, 0)) server_world_search[0] = 0;
    bool over = igIsItemHovered(0);
    ImVec2 c = {search_high.x - side * .5f, search_low.y + side * .5f};
    float r = side * .2f;
    ImU32 red = over ? 0xff6060ff : 0xff3c3ce0;
    ImDrawList_AddLine(igGetWindowDrawList(), (ImVec2){c.x - r, c.y - r}, (ImVec2){c.x + r, c.y + r}, red, 2.2f);
    ImDrawList_AddLine(igGetWindowDrawList(), (ImVec2){c.x - r, c.y + r}, (ImVec2){c.x + r, c.y - r}, red, 2.2f);
    if (over) { igSetMouseCursor(ImGuiMouseCursor_Hand); igSetTooltip("%s", LocalizeText("TEXT_SERVER_WORLD_SEARCH_CLEAR")); }
    igSetCursorScreenPos(back);
  }

  // The map, as big as fits (server_world_map.h): favourites gold, watched servers green, closed ones grey.
  ImVec2 room;
  igGetContentRegionAvail(&room);
  float panel = igGetFrameHeightWithSpacing() * 2 + style->ItemSpacing.y * 2;
  static server_world_point points[SERVER_WORLD_MAX];
  static int point_server[SERVER_WORLD_MAX];
  int count = 0, results[8], result_count = 0;
  for (int i = 0; i < gs->count && count < SERVER_WORLD_MAX; i++) {
    const game_server_place* p = &gs->list[i];
    if (!p->located) continue;
    server_entry* entry = find_server(p->address);
    bool selected = !strcmp(usrs->ipv4, p->address), favorite = entry && entry->pinned;
    char id[16]; snprintf(id, sizeof(id), "%u", p->id);
    bool match = server_world_search[0] && (strstr(p->address, server_world_search) || (p->id && !strcmp(id, server_world_search)));
    points[count] = (server_world_point){p->lat, p->lon, p->battledome ? 0xffc050a8 : !p->active ? 0xff707070 : favorite ? 0xff40d0ff : server_board_entry(board, p->address) ? 0xff6fd36f : 0xffe0a050, selected, selected || favorite || match || p->battledome, p->address, match, p->battledome};
    if (match && result_count < 8) results[result_count++] = count;
    point_server[count++] = i;
  }
  // The stations, with the indices of the servers they watch.
  const game_stations* stations = game_stations_want();
  server_world_station_count = 0;
  for (int k = 0; k < stations->count && k < SERVER_WORLD_STATIONS; k++) {
    server_world_station* st = &server_world_stations[server_world_station_count++];
    st->lat = stations->list[k].lat; st->lon = stations->list[k].lon; st->count = 0;
    snprintf(st->id,sizeof(st->id),"%s",stations->list[k].id);
    for (int j = 0; j < stations->list[k].server_count && st->count < SERVER_WORLD_STATION_LINKS; j++)
      for (int i = 0; i < count; i++) if (!strcmp(points[i].label, stations->list[k].servers[j])) { st->servers[st->count++] = i; break; }
  }
  static const ImU32 legend_colors[5] = {0xff40d0ff, 0xff6fd36f, 0xffe0a050, 0xff707070, 0xffc050a8};
  const char* legend_texts[5] = {LocalizeText("TEXT_SERVER_WORLD_LEGEND_FAVORITE"), LocalizeText("TEXT_SERVER_WORLD_LEGEND_OBSERVED"),
                                 LocalizeText("TEXT_SERVER_WORLD_LEGEND_OTHER"), LocalizeText("TEXT_SERVER_WORLD_LEGEND_CLOSED"), LocalizeText("TEXT_SERVER_WORLD_LEGEND_DOME")};
  // The player's rough place: their connection's country, never more exact (backend my_place.go).
  char my_country[3] = "";
  server_world_pin_on = game_servers_my_place(&server_world_pin_lat, &server_world_pin_lon, my_country);
  // The line to the selected server: its live ping and how far it is from the pin (great circle, km).
  server_world_line_ping[0] = server_world_line_rest[0] = 0;
  {
    const game_server_place* target = game_servers_find(usrs->ipv4);
    if (server_world_pin_on && target && target->located) {
      int ms = server_ping(env, usrs->ipv4);
      if (ms >= 0) { snprintf(server_world_line_ping, sizeof(server_world_line_ping), LocalizeText("TEXT_SERVER_WORLD_LINE_PING"), ms); server_world_line_color = igColorConvertFloat4ToU32(ping_color(ms)); }
      else { snprintf(server_world_line_ping, sizeof(server_world_line_ping), "-- ms"); server_world_line_color = 0xffa0a0a0; }
      const float rad = 3.14159265f / 180;
      float p1 = server_world_pin_lat * rad, p2 = target->lat * rad, dp = p2 - p1, dl = (target->lon - server_world_pin_lon) * rad;
      float h = sinf(dp / 2) * sinf(dp / 2) + cosf(p1) * cosf(p2) * sinf(dl / 2) * sinf(dl / 2);
      int km = (int)roundf(2 * 6371 * asinf(sqrtf(fminf(1, h))));
      char distance[24];
      if (km >= 1000) snprintf(distance, sizeof(distance), "%d,%03d", km / 1000, km % 1000); else snprintf(distance, sizeof(distance), "%d", km);
      snprintf(server_world_line_rest, sizeof(server_world_line_rest), LocalizeText("TEXT_SERVER_WORLD_LINE_KM"), distance);
    }
  }
  bool clicked = false, right_clicked = false;
  ImVec2 map_at; igGetCursorScreenPos(&map_at);
  int hovered = server_world_map("##world_canvas", (ImVec2){room.x, fmaxf(180, room.y - panel)}, points, count, 5, legend_colors, legend_texts, LocalizeText("TEXT_SERVER_WORLD_HINT"), &clicked, &right_clicked);
  // A click on empty map or on a station unselects the server (server_world_map.h).
  if (server_world_unselect_server) { server_world_unselect_server = false; usrs->ipv4[0] = 0; }
  if (server_world_pin_hovered) igSetTooltip(LocalizeText("TEXT_SERVER_WORLD_YOU"), my_country[0] ? my_country : "?");
  if (server_world_station_hovered >= 0) {
    const game_station* st = &stations->list[server_world_station_hovered];
    igSetTooltip(LocalizeText("TEXT_SERVER_WORLD_STATION"), st->name, st->server_count);
  }
  if (hovered >= 0) {
    const game_server_place* p = &gs->list[point_server[hovered]];
    server_world_tooltip(env, board, p, server_ping(env, p->address));
    if (clicked) snprintf(usrs->ipv4, sizeof(usrs->ipv4), "%s", p->address);
    if (right_clicked) {
      server_entry* entry = find_server(p->address);
      server_set_favorite(p->address, p->id, p->region, !(entry && entry->pinned));
      ui_settings_mark_seen(SERVER_WORLD_FAVORITE_KEY);
    }
  }
  ImVec2 after_map; igGetCursorScreenPos(&after_map);
  // The search's results, over the map's top left corner: each server with Go (zooms in on it and selects it).
  if (server_world_search[0]) {
    igSetCursorScreenPos((ImVec2){map_at.x + 8, map_at.y + 8});
    float line = igGetFrameHeightWithSpacing(), list_h = (result_count ? result_count : 1) * line + style->WindowPadding.y * 2 + 2;
    igPushStyleColor_Vec4(ImGuiCol_ChildBg, (ImVec4){.06f, .07f, .09f, .94f});
    if (ui_social_begin_child("##world_results", (ImVec2){fminf(420, room.x - 16), list_h}, ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar)) {
      if (!result_count) igTextDisabled("%s", LocalizeText("TEXT_SERVER_WORLD_SEARCH_NONE"));
      // A row a result, the whole row clickable: it takes you there (zoomed in, selected). The address in its port's
      // colour, then its ID and country.
      for (int r = 0; r < result_count; r++) {
        int i = results[r];
        const game_server_place* p = &gs->list[point_server[i]];
        igPushID_Int(i);
        ImVec2 at; igGetCursorScreenPos(&at);
        if (igSelectable_Bool("##world_result", false, 0, (ImVec2){0, igGetFrameHeight()})) {
          server_world_go(points, i);
          snprintf(usrs->ipv4, sizeof(usrs->ipv4), "%s", p->address);
        }
        if (igIsItemHovered(0)) igSetMouseCursor(ImGuiMouseCursor_Hand);
        const char* colon = strrchr(p->address, ':');
        int port = colon ? atoi(colon + 1) : 0;
        ImU32 tint = port == 444 ? 0xffffc759 : port == 443 ? 0xff3bbff2 : port == 475 ? 0xffdbccbd : 0xffe6e6e6;
        float lift = (igGetFrameHeight() - igGetTextLineHeight()) * .5f;
        ImDrawList_AddText_Vec2(igGetWindowDrawList(), (ImVec2){at.x + 4, at.y + lift}, tint, p->address, NULL);
        ImVec2 size; igCalcTextSize(&size, p->address, NULL, false, -1);
        char rest[64];
        if (p->battledome) snprintf(rest, sizeof(rest), "%s%s%s", LocalizeText("TEXT_SERVER_WORLD_DOME"), p->country[0] ? " · " : "", p->country);
        else snprintf(rest, sizeof(rest), "ID %u%s%s", p->id, p->country[0] ? " · " : "", p->country);
        ImDrawList_AddText_Vec2(igGetWindowDrawList(), (ImVec2){at.x + 4 + size.x + 14, at.y + lift}, igColorConvertFloat4ToU32(style->Colors[ImGuiCol_TextDisabled]), rest, NULL);
        igPopID();
      }
    }
    igEndChild();
    igPopStyleColor(1);
  }
  igSetCursorScreenPos(after_map);
  (void)search_low; (void)search_high;

  // Under the map: the selected server's star (favourite or not), the server and its ping; Play below, centred.
  const game_server_place* chosen = game_servers_find(usrs->ipv4);
  server_entry* chosen_entry = find_server(usrs->ipv4);
  bool chosen_favorite = chosen_entry && chosen_entry->pinned, joinable = valid_server_address(usrs->ipv4);
  int ping = joinable ? server_ping(env, usrs->ipv4) : -1;
  char ping_text[32], selected[160];
  if (ping >= 0) snprintf(ping_text, sizeof(ping_text), LocalizeText("TEXT_MS_3CAF0DDC"), ping); else snprintf(ping_text, sizeof(ping_text), "(--)");
  if (chosen && chosen->battledome) snprintf(selected, sizeof(selected), "%s %s · %s%s%s", LocalizeText("TEXT_SERVER_WORLD_SELECTED"), usrs->ipv4, LocalizeText("TEXT_SERVER_WORLD_DOME"), chosen->country[0] ? " · " : "", chosen->country);
  else if (chosen) snprintf(selected, sizeof(selected), "%s %s · ID %u%s%s", LocalizeText("TEXT_SERVER_WORLD_SELECTED"), usrs->ipv4, chosen->id, chosen->country[0] ? " · " : "", chosen->country);
  else snprintf(selected, sizeof(selected), "%s %s", LocalizeText("TEXT_SERVER_WORLD_SELECTED"), usrs->ipv4[0] ? usrs->ipv4 : "-");
  ImVec2 selected_size, ping_size;
  igCalcTextSize(&selected_size, selected, NULL, false, -1);
  igCalcTextSize(&ping_size, ping_text, NULL, false, -1);
  float star = igGetFrameHeight();
  float row = star + style->ItemSpacing.x * 2 + selected_size.x + ping_size.x;
  igGetContentRegionAvail(&room);
  igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - row) * .5f));
  // The favourite star: a button whose star is drawn in its exact middle.
  igBeginDisabled(!joinable);
  bool star_pressed = igButton("##world_star", (ImVec2){star, star});
  igEndDisabled();
  {
    ImVec2 low, high; igGetItemRectMin(&low); igGetItemRectMax(&high);
    server_world_star(igGetWindowDrawList(), (ImVec2){(low.x + high.x) * .5f, (low.y + high.y) * .5f}, star * .34f, igColorConvertFloat4ToU32(chosen_favorite ? world_star_on : world_star_off), chosen_favorite);
  }
  if (star_pressed) {
    server_set_favorite(usrs->ipv4, chosen ? chosen->id : 0, chosen ? chosen->region : 0, !chosen_favorite);
    ui_settings_mark_seen(SERVER_WORLD_FAVORITE_KEY);
  }
  if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s\n%s", LocalizeText(chosen_favorite ? "TEXT_SERVER_WORLD_UNFAVORITE" : "TEXT_SERVER_WORLD_FAVORITE"), LocalizeText("TEXT_SERVER_WORLD_FAVORITE_TIP"));
  if (!ui_settings_seen(SERVER_WORLD_FAVORITE_KEY)) { ImVec2 low, high; igGetItemRectMin(&low); igGetItemRectMax(&high); ui_settings_new_bubble_for(high.x - ui_settings_new_bubble_width() * .3f, low.y - (high.y - low.y) * .55f, high.y - low.y, SERVER_WORLD_FAVORITE_KEY); }
  igSameLine(0, -1);
  igAlignTextToFramePadding();
  // The server's label opens its page (when it is busiest, its clans, its players), as the leaderboard cards do, over
  // this window.
  {
    ImVec2 at; igGetCursorScreenPos(&at);
    float lift = (igGetFrameHeight() - igGetTextLineHeight()) * .5f;
    igSetCursorScreenPos((ImVec2){at.x, at.y + lift});
    bool open_page = igInvisibleButton("##world_selected_page", (ImVec2){selected_size.x, igGetTextLineHeight()}, 0) && joinable;
    bool over = igIsItemHovered(0);
    ImDrawList_AddText_Vec2(igGetWindowDrawList(), (ImVec2){at.x, at.y + lift}, over ? 0xffffd59a : igColorConvertFloat4ToU32(style->Colors[ImGuiCol_Text]), selected, NULL);
    if (over && joinable) { igSetMouseCursor(ImGuiMouseCursor_Hand); ImDrawList_AddLine(igGetWindowDrawList(), (ImVec2){at.x, at.y + lift + igGetTextLineHeight()}, (ImVec2){at.x + selected_size.x, at.y + lift + igGetTextLineHeight()}, 0xffffd59a, 1); igSetTooltip("%s", LocalizeText("TEXT_SERVER_PAGE_TOOLTIP")); }
    if (open_page) ui_server_stats_open(usrs->ipv4);
  }
  igSameLine(0, -1);
  if (ping >= 0) igTextColored(ping_color(ping), "%s", ping_text); else igTextDisabled("%s", ping_text);
  // Play, with the clip player's play glyph: connects to the selected server at once.
  char play[96];
  snprintf(play, sizeof(play), "\xee\xa8\x9c %s###world_play", LocalizeText("TEXT_SERVER_WORLD_PLAY"));
  ImVec2 play_size;
  igCalcTextSize(&play_size, play, NULL, true, -1);
  float play_width = fmaxf(140, play_size.x + style->FramePadding.x * 2 + 24);
  igGetContentRegionAvail(&room);
  igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - play_width) * .5f));
  igBeginDisabled(!joinable);
  igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.18f, .55f, .3f, 1});
  igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){.22f, .66f, .36f, 1});
  if (igButton(play, (ImVec2){play_width, 0})) { ui_settings_mark_seen(SERVER_WORLD_PLAY_KEY); server_world_play = true; server_world_open = false; }
  igPopStyleColor(2);
  igEndDisabled();
  if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", LocalizeText("TEXT_SERVER_WORLD_PLAY_TIP"));
  if (!ui_settings_seen(SERVER_WORLD_PLAY_KEY)) { ImVec2 low, high; igGetItemRectMin(&low); igGetItemRectMax(&high); ui_settings_new_bubble_for(high.x - ui_settings_new_bubble_width() * .6f, low.y - (high.y - low.y) * .55f, high.y - low.y, SERVER_WORLD_PLAY_KEY); }
  igEnd();
  // Play on the map: as the menu's Play, on the server it selected (an online mode: Singleplayer and Pepe Runner have
  // no server, so those play the server in Normal mode).
  if (server_world_play) {
    server_world_play = false;
    if (usrs->play_mode >= 4) usrs->play_mode = 0;
    start_game(env, usrs->play_mode == 2);
  }
}

// The IPs button, width wide with its label, and the list it opens beside it: picking a row fills the server
// field; servers are pinned, removed and added there.
// light: a white button with black letters, as the NTL mod has it.
static void servers_button(tenv* env,user_settings* usrs, float width, const char* label, bool light) {
  ImGuiStyle* style = igGetStyle();
  if (light) {
    igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){1, 1, 1, 1});
    igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){.9f, .9f, .9f, 1});
    igPushStyleColor_Vec4(ImGuiCol_ButtonActive, (ImVec4){.8f, .8f, .8f, 1});
    igPushStyleColor_Vec4(ImGuiCol_Text, (ImVec4){0, 0, 0, 1});
  }
  bool open = igButton(label, (ImVec2){width, 0});
  if (light) igPopStyleColor(4);
  // The way to Show All Servers and its favourites (both new): this button's bubble stands for them both.
  if (server_world_new()) {
    ImVec2 low, high;
    igGetItemRectMin(&low);
    igGetItemRectMax(&high);
    ui_settings_new_bubble(high.x - ui_settings_new_bubble_width() * .6f, low.y - (high.y - low.y) * .5f, high.y - low.y);
    if (ui_settings_new_bubble_clicked()) { ui_settings_clear_bubble(SERVER_WORLD_VIEW_KEY); ui_settings_clear_bubble(SERVER_WORLD_FAVORITE_KEY); ui_settings_clear_bubble(SERVER_WORLD_PLAY_KEY); ui_settings_clear_bubble(SERVER_WORLD_SEARCH_KEY); open = false; }
  }
  if (open) {server_list_refresh();igOpenPopup_Str(LocalizeLabel("TEXT_SERVERS_68D7BEB6"), ImGuiPopupFlags_None);}
  ImVec2 servers_button_min, servers_button_max;
  igGetItemRectMin(&servers_button_min);
  igGetItemRectMax(&servers_button_max);
  igSetNextWindowPos((ImVec2){servers_button_max.x + style->ItemSpacing.x, servers_button_min.y},
                     ImGuiCond_Appearing, (ImVec2){0, 0});
  igSetNextWindowSizeConstraints((ImVec2){240,0},(ImVec2){igGetMainViewport()->Size.x-16,igGetMainViewport()->Size.y-32},NULL,NULL);
  if (igBeginPopup(LocalizeLabel("TEXT_SERVERS_68D7BEB6"), ImGuiWindowFlags_AlwaysAutoResize)) {
    int order[MAX_SERVER_LIST_ENTRIES], removed = -1;
    int starred = server_display_order(order);
    const char* star = "\xee\xa7\x99";
    ImVec2 star_size;
    igCalcTextSize(&star_size, star, NULL, false, -1);
    float address_width = 0;
    for (int i = 0; i < server_list_count; i++) {
      ImVec2 size;
      igCalcTextSize(&size, server_list[i].address, NULL, false, -1);
      address_width = fmaxf(address_width, size.x);
    }
    igPushStyleVar_Vec2(ImGuiStyleVar_CellPadding, (ImVec2){8, 3});
    server_list_regional_only = false;
    if (server_list_count &&
        igBeginTable("server_rows", 4, ImGuiTableFlags_SizingFixedFit, (ImVec2){0, 0}, 0)) {
      // With regions the first column also holds their branches' indent.
      bool regioned = false;
      for (int i = 0; i < server_list_count && !regioned; i++) regioned = server_list[i].region[0] != '\0';
      // Every row is under a branch now: one deep under Favorites, two under a region and its country. The column
      // holds that indent and the star after it, or the star is cut off.
      (void)regioned;
      igTableSetupColumn("star", ImGuiTableColumnFlags_WidthFixed, star_size.x + style->IndentSpacing * 2 + 2, 0);
      igTableSetupColumn("id", ImGuiTableColumnFlags_WidthFixed, 0, 0);
      igTableSetupColumn("address", ImGuiTableColumnFlags_WidthFixed, address_width, 0);
      igTableNextRow(0, 0);
      igTableSetColumnIndex(1);
      igTextDisabled("%s", LocalizeText("TEXT_SERVER_LIST_ID"));
      igTableSetColumnIndex(2);
      igTextDisabled("%s", LocalizeText("TEXT_SERVER_LIST_ADDRESS"));
      // Resolve grouping from live server metadata, retaining custom-list region hints.
      const community_leaderboard* board=&env->usr->gdata.community_leaderboard;
      int region[MAX_SERVER_LIST_ENTRIES]={0};char countries[MAX_SERVER_LIST_ENTRIES][3]={{0}};
      const char* codes[]={"","AF","AS","EU","NA","SA","OC"};
      for(int i=0;i<server_list_count;i++){
       for(int j=1;j<7;j++)if(!strcmp(server_list[i].region,codes[j]))region[i]=j;
       for(int j=0;j<board->server_count;j++)if(!strcmp(board->servers[j].server_key,server_list[i].address)){region[i]=board->servers[j].region;snprintf(countries[i],3,"%s",board->servers[j].country);break;}
      }
      // Regions the leaderboard does not know: from where the server stands (the world map's list).
      for(int i=0;i<server_list_count;i++)if(!region[i]||!countries[i][0]){const game_server_place* p=game_servers_find(server_list[i].address);if(p){if(!region[i])region[i]=p->region;if(!countries[i][0])snprintf(countries[i],3,"%s",p->country);}}
      // Favourites (pinned servers) first, open, whatever their region; then only the player's own region (user,
      // 2026-11-05: the others are on Show All Servers), or every region while the player's is not known.
      int favorites=0;for(int i=0;i<server_list_count;i++)favorites+=server_list[i].pinned;
      if(favorites){
       igTableNextRow(0,0);igTableSetColumnIndex(0);igSetNextItemOpen(true,ImGuiCond_Once);
       char branch[96];snprintf(branch,sizeof(branch),"%s (%d)###selector_favorites",LocalizeText("TEXT_SERVER_FAVORITES"),favorites);
       if(igTreeNodeEx_Str(branch,ImGuiTreeNodeFlags_SpanAllColumns|ImGuiTreeNodeFlags_LabelSpanAllColumns)){
        for(int j=0;j<server_list_count;j++){int i=order[j];if(server_list[i].pinned)server_row(usrs,i,j<starred,address_width,&removed);}
        igTreePop();
       }
      }
      int self=ui_social_self_region();bool only_self=false;
      if(self>=1&&self<=6)for(int i=0;i<server_list_count&&!only_self;i++)only_self=region[i]==self;
      server_list_regional_only=only_self;
      for(int r=0;r<7;r++){
       if(only_self&&r!=self)continue;
       int count=0;for(int i=0;i<server_list_count;i++)count+=region[i]==r&&!server_list[i].pinned;if(!count)continue;
       igTableNextRow(0,0);igTableSetColumnIndex(0);igSetNextItemOpen(r==self,ImGuiCond_Once);
       char branch[96];snprintf(branch,sizeof(branch),"%s (%d)###selector_region_%d",r?server_region_name(codes[r]):"Other servers",count,r);
       if(!igTreeNodeEx_Str(branch,ImGuiTreeNodeFlags_SpanAllColumns|ImGuiTreeNodeFlags_LabelSpanAllColumns))continue;
       bool drawn[MAX_SERVER_LIST_ENTRIES]={0};
       for(int k=0;k<server_list_count;k++){
        int first=order[k];if(region[first]!=r||drawn[first]||server_list[first].pinned)continue;
        igTableNextRow(0,0);igTableSetColumnIndex(0);char country[64];snprintf(country,sizeof(country),"%s###country_%d_%s",countries[first][0]?countries[first]:"Unknown country",r,countries[first]);
        igSetNextItemOpen(r==ui_social_self_region(),ImGuiCond_Once);
        if(igTreeNodeEx_Str(country,ImGuiTreeNodeFlags_SpanAllColumns|ImGuiTreeNodeFlags_LabelSpanAllColumns)){
         for(int j=0;j<server_list_count;j++){int i=order[j];if(region[i]==r&&!server_list[i].pinned&&!strcmp(countries[i],countries[first]))server_row(usrs,i,j<starred,address_width,&removed);}
         igTreePop();
        }
        for(int j=0;j<server_list_count;j++)if(region[j]==r&&!strcmp(countries[j],countries[first]))drawn[j]=true;
       }igTreePop();
      }
      igEndTable();
    }
    igPopStyleVar(1);
    if (removed >= 0) {
      memmove(server_list + removed, server_list + removed + 1,
              (size_t)(server_list_count - removed - 1) * sizeof(server_list[0]));
      server_list_count--;
      save_server_list();
    }
    if (server_list_regional_only) {
      // Centred, a line at a time.
      const char* note = LocalizeText("TEXT_SERVER_REGION_ONLY");
      for (const char* line = note; *line;) {
        const char* end = strchr(line, '\n');
        if (!end) end = line + strlen(line);
        ImVec2 size, room;
        igCalcTextSize(&size, line, end, false, -1);
        igGetContentRegionAvail(&room);
        igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - size.x) * .5f));
        igPushStyleColor_Vec4(ImGuiCol_Text, igGetStyle()->Colors[ImGuiCol_TextDisabled]);
        igTextUnformatted(line, end);
        igPopStyleColor(1);
        line = *end ? end + 1 : end;
      }
    }
    igSeparator();
    static char add_address[MAX_IPV4_LEN + 1], add_id[9], add_region[16];
    ImVec2 add_room;
    igGetContentRegionAvail(&add_room);
    const char* show_all = LocalizeLabel("TEXT_SERVER_SHOW_ALL");
    ImVec2 show_all_size;
    igCalcTextSize(&show_all_size, show_all, NULL, true, -1);
    float show_all_width = fmaxf(120, show_all_size.x + style->FramePadding.x * 2);
    igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (add_room.x - 120 - show_all_width - style->ItemSpacing.x) * .5f));
    if (igButton(LocalizeLabel("TEXT_ADD_9FD728C6"), (ImVec2){120, 0})) {
      add_address[0] = add_id[0] = add_region[0] = '\0';
      igOpenPopup_Str("##add_server", 0);
    }
    igSameLine(0, -1);
    // Show All Servers: the world map (server_world_view). Its bubble stays while the map's favourite button is new too.
    if (igButton(show_all, (ImVec2){show_all_width, 0})) {
      ui_settings_mark_seen(SERVER_WORLD_VIEW_KEY);
      game_servers_want(env);
      // Its own window, over the menu (server_world_view, drawn by ui_title_screen); the IPs list closes.
      server_world_open = server_world_raise = true;
      igCloseCurrentPopup();
    }
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_SERVER_SHOW_ALL_TIP"));
    if (server_world_new()) {
      ImVec2 low, high;
      igGetItemRectMin(&low);
      igGetItemRectMax(&high);
      ui_settings_new_bubble_for(high.x - ui_settings_new_bubble_width() * .6f, low.y - (high.y - low.y) * .55f, high.y - low.y, SERVER_WORLD_VIEW_KEY);
    }
    if (igBeginPopupModal("##add_server", NULL, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) {
      igTextUnformatted(LocalizeText("TEXT_ADD_SERVER"), NULL);
      igSetNextItemWidth(260);
      if (igIsWindowAppearing()) igSetKeyboardFocusHere(0);
      igInputTextWithHint("##add_address", LocalizeText("TEXT_IPV4_PORT_DBB70A8C"), add_address,
                          sizeof(add_address), ImGuiInputTextFlags_CharsNoBlank, NULL, NULL);
      igSetNextItemWidth(260);
      igInputTextWithHint("##add_id", LocalizeText("TEXT_SERVER_ID_OPTIONAL"), add_id,
                          sizeof(add_id), ImGuiInputTextFlags_None, NULL, NULL);
      igSetNextItemWidth(260);
      igInputTextWithHint("##add_region", LocalizeText("TEXT_SERVER_REGION_OPTIONAL"), add_region,
                          sizeof(add_region), ImGuiInputTextFlags_CharsUppercase, NULL, NULL);
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_SERVER_REGION_TOOLTIP"));
      server_entry* existing = find_server(add_address);
      igBeginDisabled(!valid_server_address(add_address) ||
                      (!existing && server_list_count >= MAX_SERVER_LIST_ENTRIES));
      if (igButton(LocalizeLabel("TEXT_ADD_9FD728C6"), (ImVec2){128, 0})) {
        // Adding a listed address again just updates its ID and region.
        if (!existing) {
          existing = &server_list[server_list_count++];
          *existing = (server_entry){0};
          strcpy(existing->address, add_address);
        }
        set_server_id(existing, add_id);
        set_server_region(existing->region, sizeof(existing->region), add_region);
        save_server_list();
        igCloseCurrentPopup();
      }
      igEndDisabled();
      igSameLine(0, -1);
      if (igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"), (ImVec2){128, 0})) igCloseCurrentPopup();
      igEndPopup();
    }
    igEndPopup();
  }
}

#include "pepe_run.h"
// Pepe Runner, the play mode (5): the minigame on its own, over the whole menu, with its global boards.
static bool pepe_screen_open;
static void pepe_screen(tenv* env){
  if(!pepe_screen_open)return;
  // Switched off on the social server while open: the screen closes.
  if(!pepe_run_available()){pepe_run_hide();pepe_screen_open=false;return;}
  ImGuiViewport* vp=igGetMainViewport();
  igSetNextWindowPos(vp->Pos,ImGuiCond_Always,(ImVec2){0,0});igSetNextWindowSize(vp->Size,ImGuiCond_Always);igSetNextWindowFocus();
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,(ImVec2){0,0});
  bool open=igBegin("##pepe_runner_screen",NULL,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoScrollWithMouse);
  igPopStyleVar(1);
  if(open){
    ImDrawList_AddRectFilled(igGetWindowDrawList(),vp->Pos,(ImVec2){vp->Pos.x+vp->Size.x,vp->Pos.y+vp->Size.y},0xff16100c,0,0);
    // Back to the menu (or Escape): the run is kept, to Continue next time.
    igSetCursorScreenPos((ImVec2){vp->Pos.x+16,vp->Pos.y+14});
    bool back=igButton(LocalizeLabel("TEXT_PEPE_RUN_BACK"),(ImVec2){0,0})||igIsKeyPressed_Bool(ImGuiKey_Escape,false);
    float w=fminf(1500,vp->Size.x-40),h=fminf(fmaxf(330,w*.57f),vp->Size.y-90),x=vp->Pos.x+(vp->Size.x-w)*.5f,y=vp->Pos.y+(vp->Size.y-h)*.5f+16;
    pepe_run_set_hooks(ui_social_pepe_board,ui_social_pepe_report);ui_social_pepe_tuning_poll();ui_social_pepe_sync_poll();pepe_run_set_theme(ui_social_theme_begin,ui_social_theme_end);
    // The whole width of the screen: Pepe keeps his place (x), the road behind him shows on the left.
    pepe_run_frame_from(env,(ImVec2){vp->Pos.x+10,y},(ImVec2){vp->Pos.x+vp->Size.x-10,y+h},x);
    if(back){pepe_run_hide();pepe_screen_open=false;}
  }
  igEnd();
}
#include "play_mode.inc"

// Play: the game connects to the server in the field, with the name in the field.
static void start_game(tenv* env, bool anonymous) {
  if(updater_play_blocked())return;
  user_settings* usrs = &env->usr->usrs;
  // Incognito hides the player from the game server only: Social still knows,
  // so active clanmates on the same server see the real snake. Private mode
  // keeps that clan-only identity while hiding public gameplay activity.
  if(usrs->play_mode!=4)game_singleplayer_stop(env);
  anonymous=anonymous||usrs->play_mode==2;
  usrs->incognito=usrs->play_mode==1;if(usrs->incognito)usrs->hotkeys[HOTKEY_BIG_FOOD].active=false;
  ai_control_arm(usrs->play_mode==3&&usrs->ai_training_enabled,usrs->ai_style);
  ui_social_set_anonymous(anonymous);
  server_set_incognito(usrs->incognito);
  if(usrs->play_mode==4){save_user_settings(usrs);game_singleplayer_start(env,usrs->singleplayer_bots,usrs->singleplayer_smartness);return;}
  // Pepe Runner chosen but not on now: a normal game, as the Play button shows (play_mode.inc).
  if(usrs->play_mode==5&&pepe_run_available()){save_user_settings(usrs);pepe_screen_open=true;return;}
  remember_recent_name(usrs);
  save_user_settings(usrs);
  env->usr->gdata.conn = CONNECTING;
  env->usr->gdata.curr_screen = PLAYING;
  glfwSetTime(0);
  server_connect(env);
}

// ---- Layouts (LAYOUT_*): the title screen as Vlither-Social, vlither 1.6 and the NTL mod have it. ----

static const char* const layout_names[LAYOUT_STYLES] = {"TEXT_LAYOUT_SOCIAL", "TEXT_LAYOUT_CLASSIC", "TEXT_LAYOUT_NTL"};
static const char* const layout_hints[LAYOUT_STYLES] = {"TEXT_LAYOUT_SOCIAL_HINT", "TEXT_LAYOUT_CLASSIC_HINT", "TEXT_LAYOUT_NTL_HINT"};
// The New bubble's key of each layout that came after Vlither-Social's own.
static const char* const layout_seen_keys[LAYOUT_STYLES] = {NULL, "LAYOUT_CLASSIC", "LAYOUT_NTL"};

// A bar of a preview, placed in fractions of the preview's size.
static void preview_bar(ImDrawList* draw, ImVec2 min, ImVec2 size, float x, float y, float w, float h, ImU32 color, float rounding) {
  ImDrawList_AddRectFilled(draw, (ImVec2){min.x + size.x * x, min.y + size.y * y},
                           (ImVec2){min.x + size.x * (x + w), min.y + size.y * (y + h)}, color, rounding, 0);
}

// A small drawing of a layout's title screen, for the picker.
static void layout_preview(ImDrawList* draw, int layout, ImVec2 min, ImVec2 max) {
  ImVec2 size = {max.x - min.x, max.y - min.y};
  ImDrawList_PushClipRect(draw, min, max, true);
  if (layout == LAYOUT_SOCIAL) {
    ImDrawList_AddRectFilled(draw, min, max, 0xff221b16, 6, 0);
    for (int i = 0; i < 3; i++) preview_bar(draw, min, size, .3f, .1f + i * .07f, .25f, .035f, 0x50ffffff, 1);
    preview_bar(draw, min, size, .2f, .33f, .46f, .08f, 0xff7b444c, 2);
    preview_bar(draw, min, size, .67f, .33f, .13f, .08f, 0xff404040, 2);
    preview_bar(draw, min, size, .2f, .43f, .46f, .08f, 0xff7b444c, 2);
    preview_bar(draw, min, size, .67f, .43f, .13f, .08f, 0xff404040, 2);
    preview_bar(draw, min, size, .2f, .53f, .27f, .08f, 0xff404040, 2);
    preview_bar(draw, min, size, .48f, .53f, .05f, .08f, 0xff38802a, 2);
    preview_bar(draw, min, size, .54f, .53f, .26f, .08f, 0xff29425c, 2);
    for (int i = 0; i < 3; i++) preview_bar(draw, min, size, .2f + i * .205f, .63f, .19f, .08f, 0xff404040, 2);
    preview_bar(draw, min, size, .2f, .73f, .6f, .08f, 0xff404040, 2);
    preview_bar(draw, min, size, .2f, .87f, .6f, .08f, 0xff404040, 2);
  } else if (layout == LAYOUT_CLASSIC) {
    ImDrawList_AddRectFilled(draw, min, max, 0xff101010, 6, 0);
    ImVec2 logo = {min.x + size.x * .5f, min.y + size.y * .2f};
    ImDrawList_AddCircle(draw, logo, size.y * .12f, 0xff6eb432, 24, 3);
    ImDrawList_AddCircleFilled(draw, logo, size.y * .04f, 0xff6eb432, 12);
    preview_bar(draw, min, size, .45f, .37f, .1f, .03f, 0x60ffffff, 1);
    preview_bar(draw, min, size, .2f, .43f, .6f, .07f, 0x636e6e6e, 8);
    preview_bar(draw, min, size, .2f, .52f, .6f, .07f, 0x636e6e6e, 8);
    preview_bar(draw, min, size, .2f, .61f, .6f, .07f, 0x9e9b6659, 8);
    for (int i = 0; i < 3; i++) preview_bar(draw, min, size, .2f + i * .205f, .7f, .19f, .07f, 0x9e9b6659, 8);
    preview_bar(draw, min, size, .2f, .79f, .6f, .07f, 0xff4d4db3, 8);
    preview_bar(draw, min, size, .2f, .88f, .6f, .07f, 0x9e9b6659, 8);
  } else {
    ImDrawList_AddRectFilled(draw, min, max, 0xff1a1a1a, 6, 0);
    preview_bar(draw, min, size, .25f, .07f, .5f, .08f, 0xff7b444c, 8);
    preview_bar(draw, min, size, .38f, .18f, .24f, .08f, 0xff6bb054, 8);
    preview_bar(draw, min, size, .22f, .3f, .56f, .67f, 0x802b2b2b, 6);
    preview_bar(draw, min, size, .36f, .33f, .28f, .03f, 0xffd05880, 1);
    const ImU32 bars[6] = {0xffffffff, 0xffffffff, 0xff50af4c, 0xffff0000, 0xffff901e, 0xff0000ff};
    for (int i = 0; i < 6; i++) preview_bar(draw, min, size, .26f, .39f + i * .095f, .48f, .065f, bars[i], 3);
  }
  ImDrawList_PopClipRect(draw);
}

// The Layout window: the three layouts side by side, each as a small drawing of its title screen with its name and
// what it changes. A click picks one at once; it is kept in the settings.
static void layout_picker(tenv* env) {
  user_settings* usrs = &env->usr->usrs;
  if (!igBeginPopupModal(LocalizeLabel("TEXT_LAYOUT_TITLE"), NULL, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse)) return;
  ui_dismiss_popup_outside();
  igTextDisabled("%s", LocalizeText("TEXT_LAYOUT_INTRO"));
  igSpacing();
  const float card = 230, preview = 160;
  for (int i = 0; i < LAYOUT_STYLES; i++) {
    if (i) igSameLine(0, 14);
    igPushID_Int(i);
    igBeginGroup();
    ImVec2 at;
    igGetCursorScreenPos(&at);
    bool chosen = usrs->layout_style == i;
    if (igInvisibleButton("##card", (ImVec2){card, preview}, 0)) {
      usrs->layout_style = i;
      save_user_settings(usrs);
      if (layout_seen_keys[i]) ui_settings_mark_seen(layout_seen_keys[i]);
    }
    bool hovered = igIsItemHovered(0);
    ImDrawList* draw = igGetWindowDrawList();
    ImVec2 end = {at.x + card, at.y + preview};
    layout_preview(draw, i, at, end);
    ImDrawList_AddRect(draw, at, end, chosen ? 0xff3dc24a : hovered ? 0xa0ffffff : 0x40ffffff, 6, 0, chosen ? 3 : 1);
    if (layout_seen_keys[i] && !ui_settings_seen(layout_seen_keys[i])) ui_settings_new_bubble_for(at.x + 6, at.y + 6, igGetTextLineHeight(), layout_seen_keys[i]);
    if (chosen) igTextColored((ImVec4){.3f, .9f, .4f, 1}, " %s", LocalizeText(layout_names[i]));
    else igTextUnformatted(LocalizeText(layout_names[i]), NULL);
    igPushTextWrapPos(igGetCursorPosX() + card);
    igTextDisabled("%s", LocalizeText(layout_hints[i]));
    igPopTextWrapPos();
    igEndGroup();
    igPopID();
  }
  igSpacing();
  igSeparator();
  ImVec2 room;
  igGetContentRegionAvail(&room);
  igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - 120) * .5f));
  if (igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"), (ImVec2){120, 0})) igCloseCurrentPopup();
  igEndPopup();
}

// The Layout button, in the middle of the title screen in every layout, and the window it opens. The window opens
// by itself the first time the title screen shows; until then the button wears the New bubble.
static void layout_button(tenv* env, ImVec2 size) {
  bool unseen = !ui_settings_seen("LAYOUT_PICKER");
  // A player who has never opened it gets it once by itself, as soon as nothing else (the update prompt, What's
  // new) is open on the title screen.
  bool first_time = unseen && !igIsPopupOpen_Str("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
  if (igButton(LocalizeLabel("TEXT_LAYOUT_BUTTON"), size) || first_time) {
    igOpenPopup_Str(LocalizeLabel("TEXT_LAYOUT_TITLE"), ImGuiPopupFlags_None);
    ui_settings_mark_seen("LAYOUT_PICKER");
    unseen = false;
  }
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_LAYOUT_TOOLTIP"));
  if (unseen) {
    ImVec2 low, high;
    igGetItemRectMin(&low);
    igGetItemRectMax(&high);
    ui_settings_new_bubble_for(high.x - 30, low.y - (high.y - low.y) * .5f, high.y - low.y, "LAYOUT_PICKER");
  }
  layout_picker(env);
}

// The last connection's outcome, centred under the menu: green when the player left, red otherwise.
static void connection_status_line(user_settings* usrs, float center_x, float y) {
  const char* status = localized_connection_status(usrs->last_connection_status);
  ImVec2 size;
  igCalcTextSize(&size, status, NULL, false, -1);
  igSetCursorScreenPos((ImVec2){center_x - size.x * .5f, y});
  igTextColored(usrs->last_connection_intentional ? (ImVec4){0.35f, 1, 0.35f, 0.9f} : (ImVec4){1, 0.35f, 0.35f, 0.9f}, "%s", status);
}

static void quit_game(tenv* env) {
  env->config.running = false;
  save_user_settings(&env->usr->usrs);
}

// vlither 1.6's logo, loaded the first time the Classic title screen shows.
static texture* classic_logo;
static VkDescriptorSet classic_logo_set;
static bool classic_logo_attempted;
static void release_classic_logo(tenv* env) {
  if (classic_logo) {
    vkDeviceWaitIdle(env->ctx->device);
    if (classic_logo_set) igImplVulkan_RemoveTexture(classic_logo_set);
    destroy_texture(env->ctx, classic_logo);
    classic_logo = NULL;
    classic_logo_set = 0;
  }
  classic_logo_attempted = false;
}

// A line centred in the column: the label, then its value in bold, as 1.6 showed the last game's length and kills.
static void classic_result(tenv* env, float left, float width, const char* label, int value) {
  tuser_data* usr = env->usr;
  ImFont* regular = usr->imgui_data.regular_font[usr->usrs.ui_font_size];
  ImFont* bold = usr->imgui_data.regular_font_bold[usr->usrs.ui_font_size];
  char number[16];
  snprintf(number, sizeof(number), "%d", value);
  ImVec2 label_size, number_size;
  ImFont_CalcTextSizeA(&label_size, regular, regular->LegacySize, FLT_MAX, 0, label, NULL, NULL);
  ImFont_CalcTextSizeA(&number_size, bold, bold->LegacySize, FLT_MAX, 0, number, NULL, NULL);
  igSetCursorPosX(left + (width - label_size.x - igGetStyle()->ItemSpacing.x - number_size.x) * .5f);
  igTextUnformatted(label, NULL);
  igSameLine(0, -1);
  igPushFont(bold, bold->LegacySize);
  igTextUnformatted(number, NULL);
  igPopFont();
}

// The skin editor's new Snake Tags section: a bubble on the way there, which opening the editor does not acknowledge.
static void skin_editor_tags_bubble(void){
  if(ui_settings_seen("TEXT_EDITOR_SNAKE_TAGS"))return;
  ImVec2 low,high;igGetItemRectMin(&low);igGetItemRectMax(&high);
  ui_settings_new_bubble_for(high.x-ui_settings_new_bubble_width()*.6f,low.y-(high.y-low.y)*.55f,high.y-low.y,"TEXT_EDITOR_SNAKE_TAGS");
}
// vlither 1.6's title screen: the logo, the last game's length and kills, the name and server fields, Play, then
// Set skin, Layout and Settings, and a red Save & quit; the community leaderboard under it.
static void title_screen_classic(tenv* env) {
  tuser_data* usr = env->usr;
  tcontext* ctx = env->ctx;
  user_settings* usrs = &usr->usrs;
  ImGuiStyle* style = igGetStyle();
  // The column is centred on its height the frame before; on a short window the logo gives up room first.
  static float rest = 360;
  const float width = 400;
  float logo = fminf(300, fmaxf(120, ctx->size[1] - rest - 20));
  float left = floorf(ctx->size[0] * .5f - width * .5f), top = fmaxf(10, floorf((ctx->size[1] - rest - logo) * .5f));
  if (!classic_logo_attempted) {
    classic_logo_attempted = true;
    classic_logo = create_mipmap_texture(ctx, "app/res/textures/classic_logo.png");
    if (classic_logo) classic_logo_set = igImplVulkan_AddTexture(usr->r->linear_sampler, classic_logo->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  }
  ImVec2 origin;
  igGetWindowPos(&origin);
  if (classic_logo && classic_logo_set)
    ImDrawList_AddImage(igGetWindowDrawList(), (ImTextureRef){NULL, (ImTextureID)classic_logo_set}, (ImVec2){origin.x + left + (width - logo) * .5f, origin.y + top},
                        (ImVec2){origin.x + left + (width + logo) * .5f, origin.y + top + logo}, (ImVec2){0, 0}, (ImVec2){1, 1}, 0xffffffff);
  igSetCursorPos((ImVec2){left, top + logo});
  bool played = usrs->score > 0;
  if (played) {
    classic_result(env, left, width, LocalizeText("TEXT_CLASSIC_HUD_LENGTH"), usrs->score);
    classic_result(env, left, width, LocalizeText("TEXT_CLASSIC_HUD_KILLS"), usrs->kills);
  }
  igSetCursorPosX(left);
  igSetNextItemWidth(width);
  igInputTextWithHint("##nickname_input", LocalizeText("TEXT_NICKNAME_D720F61C"), usrs->nickname, MAX_NICKNAME_LEN + 1, ImGuiInputTextFlags_None, NULL, NULL);
  igSetCursorPosX(left);
  igSetNextItemWidth(width - 90 - style->ItemSpacing.x);
  igInputTextWithHint("##ipv4_input", LocalizeText("TEXT_IPV4_PORT_DBB70A8C"), usrs->ipv4, MAX_IPV4_LEN + 1, ImGuiInputTextFlags_CharsNoBlank, NULL, NULL);
  igSameLine(0, -1);
  servers_button(env,usrs, 90, LocalizeLabel("TEXT_SERVER_IPS_BUTTON"), false);
  igSetCursorPosX(left);
  if (igButton(LocalizeLabel(played ? "TEXT_CLASSIC_PLAY_AGAIN" : "TEXT_PLAY_86B9FB70"), (ImVec2){width, 0})) start_game(env, false);
  float third = (width - style->ItemSpacing.x * 2) / 3;
  igSetCursorPosX(left);
  if (igButton(LocalizeLabel("TEXT_CLASSIC_SET_SKIN"), (ImVec2){third, 0})) usr->gdata.curr_screen = SKIN_EDITOR;
  skin_editor_tags_bubble();
  igSameLine(0, -1);
  layout_button(env, (ImVec2){third, 0});
  igSameLine(0, -1);
  if (igButton(LocalizeLabel("TEXT_SETTINGS_1F2E346B"), (ImVec2){third, 0}) | settings_button_bubble()) usr->gdata.curr_screen = SETTINGS;
  igSetCursorPosX(left);
  if (killcam_menu_button(env, width)) igSetCursorPosX(left);
  igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){0.7f, 0.3f, 0.3f, 1});
  igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){0.8f, 0.4f, 0.4f, 1});
  igPushStyleColor_Vec4(ImGuiCol_ButtonActive, (ImVec4){0.9f, 0.5f, 0.5f, 1});
  if (igButton(LocalizeLabel("TEXT_CLASSIC_SAVE_QUIT"), (ImVec2){width, 0})) quit_game(env);
  igPopStyleColor(3);
  igSetCursorPosX(left);
  igDummy((ImVec2){0, igGetFrameHeight() * .5f});
  igSetCursorPosX(left);
  if (igButton(LocalizeLabel("TEXT_COMMUNITY_LEADERBOARD_CD7AEFFE"), (ImVec2){width, 0}))
    open_community_boards(env);
  // New clips in the Clip Repository: the bubble on its corner.
  {ImVec2 low, high; igGetItemRectMin(&low); igGetItemRectMax(&high); ui_social_bubble(high.x - 2, low.y + 2, ui_social_clip_news()); pepe_board_bubble(low, high);}
  ImVec2 bottom;
  igGetItemRectMax(&bottom);
  float status_y = bottom.y + style->ItemSpacing.y + igGetFrameHeight() * .5f;
  connection_status_line(usrs, origin.x + left + width * .5f, status_y);
  rest = status_y + igGetTextLineHeight() - origin.y - top - logo;
}

// A button of the NTL mod: flat colour, white letters, round corners and a light grey edge.
static bool ntl_button(const char* label, ImVec2 size, ImVec4 color, ImVec4 hovered) {
  igPushStyleColor_Vec4(ImGuiCol_Button, color);
  igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, hovered);
  igPushStyleColor_Vec4(ImGuiCol_ButtonActive, (ImVec4){color.x * .8f, color.y * .8f, color.z * .8f, 1});
  igPushStyleColor_Vec4(ImGuiCol_Text, (ImVec4){1, 1, 1, 1});
  igPushStyleColor_Vec4(ImGuiCol_Border, (ImVec4){.8f, .8f, .8f, 1});
  igPushStyleVar_Float(ImGuiStyleVar_FrameBorderSize, 1);
  igPushStyleVar_Float(ImGuiStyleVar_FrameRounding, 8);
  bool pressed = igButton(label, size);
  igPopStyleVar(2);
  igPopStyleColor(5);
  return pressed;
}

// The NTL mod's title screen: slither's own name field and Play button, and under them NTL's charcoal box, its
// heading in purple, then the server field, Select server in white, the Leaderboards in green, Settings in blue,
// Change Skin in light blue, Layout in purple and its red Play.
static void title_screen_ntl(tenv* env) {
  tuser_data* usr = env->usr;
  tcontext* ctx = env->ctx;
  user_settings* usrs = &usr->usrs;
  ImGuiStyle* style = igGetStyle();
  const float width = 300, pad = 15;
  float left = floorf(ctx->size[0] * .5f - width * .5f);
  float frame = igGetFrameHeight();
  // Centred on its height the frame before.
  static float height = 600;
  float top = fmaxf(10, floorf((ctx->size[1] - height) * .5f));

  // slither.io's own: the purple name pill and the green Play under it.
  igSetCursorPos((ImVec2){left, top});
  igPushStyleColor_Vec4(ImGuiCol_FrameBg, (ImVec4){0.297f, 0.265f, 0.484f, 1});
  igPushStyleColor_Vec4(ImGuiCol_FrameBgHovered, (ImVec4){0.34f, 0.3f, 0.54f, 1});
  igPushStyleColor_Vec4(ImGuiCol_FrameBgActive, (ImVec4){0.36f, 0.32f, 0.58f, 1});
  igPushStyleVar_Float(ImGuiStyleVar_FrameRounding, frame * .5f);
  igSetNextItemWidth(width - 78 - style->ItemSpacing.x);
  igInputTextWithHint("##nickname_input", LocalizeText("TEXT_NICKNAME_D720F61C"), usrs->nickname, MAX_NICKNAME_LEN + 1, ImGuiInputTextFlags_None, NULL, NULL);
  igPopStyleVar(1);
  igPopStyleColor(3);
  igSameLine(0, -1);
  names_button(usrs, 78);
  float play_width = 160;
  igSetCursorPos((ImVec2){left + (width - play_width) * .5f, top + frame + style->ItemSpacing.y * 4});
  igPushStyleVar_Float(ImGuiStyleVar_FrameRounding, frame * .5f);
  bool play = ntl_button(LocalizeLabel("TEXT_PLAY_86B9FB70"), (ImVec2){play_width, frame * 1.2f}, (ImVec4){.33f, .69f, .42f, 1}, (ImVec4){.4f, .78f, .5f, 1});
  igPopStyleVar(1);

  // NTL's box: drawn behind its contents once they are laid out, as tall as they turned out.
  ImDrawList* draw = igGetWindowDrawList();
  ImDrawList_ChannelsSplit(draw, 2);
  ImDrawList_ChannelsSetCurrent(draw, 1);
  float box_top = top + frame * 2.2f + style->ItemSpacing.y * 10;
  igSetCursorPos((ImVec2){left, box_top + pad});
  char heading[64];
  snprintf(heading, sizeof(heading), "Vlither-Social v%s", APP_VERSION);
  ImVec2 heading_size;
  igCalcTextSize(&heading_size, heading, NULL, false, -1);
  igSetCursorPosX(left + (width - heading_size.x) * .5f);
  igTextColored((ImVec4){128 / 255.f, 88 / 255.f, 208 / 255.f, 1}, "%s", heading);
  if (ui_changelog_exists() && igIsItemHovered(0)) {
    igSetMouseCursor(ImGuiMouseCursor_Hand);
    igSetTooltip("%s", LocalizeText("TEXT_CHANGELOG_TOOLTIP"));
    if (igIsMouseClicked_Bool(ImGuiMouseButton_Left, false)) ui_changelog_open();
  }
  igSetCursorPosX(left);
  igPushStyleColor_Vec4(ImGuiCol_FrameBg, (ImVec4){1, 1, 1, 1});
  igPushStyleColor_Vec4(ImGuiCol_FrameBgHovered, (ImVec4){.95f, .95f, .95f, 1});
  igPushStyleColor_Vec4(ImGuiCol_FrameBgActive, (ImVec4){1, 1, 1, 1});
  igPushStyleColor_Vec4(ImGuiCol_Text, (ImVec4){0, 0, 0, 1});
  igPushStyleColor_Vec4(ImGuiCol_TextDisabled, (ImVec4){.45f, .45f, .45f, 1});
  igPushStyleVar_Float(ImGuiStyleVar_FrameRounding, 4);
  igSetNextItemWidth(width);
  igInputTextWithHint("##ipv4_input", LocalizeText("TEXT_IPV4_PORT_DBB70A8C"), usrs->ipv4, MAX_IPV4_LEN + 1, ImGuiInputTextFlags_CharsNoBlank, NULL, NULL);
  igPopStyleVar(1);
  igPopStyleColor(5);
  igSetCursorPosX(left);
  igPushStyleVar_Float(ImGuiStyleVar_FrameRounding, 4);
  servers_button(env,usrs, width, LocalizeLabel("TEXT_NTL_SELECT_SERVER"), true);
  igPopStyleVar(1);
  igSetCursorPosX(left);
  if (ntl_button(LocalizeLabel("TEXT_COMMUNITY_LEADERBOARD_CD7AEFFE"), (ImVec2){width, 0}, (ImVec4){.298f, .686f, .314f, 1}, (ImVec4){.161f, .502f, .725f, 1}))
    open_community_boards(env);
  // New clips in the Clip Repository: the bubble on its corner.
  {ImVec2 low, high; igGetItemRectMin(&low); igGetItemRectMax(&high); ui_social_bubble(high.x - 2, low.y + 2, ui_social_clip_news()); pepe_board_bubble(low, high);}
  igSetCursorPosX(left);
  if (ntl_button(LocalizeLabel("TEXT_SETTINGS_1F2E346B"), (ImVec2){width, 0}, (ImVec4){0, 0, 1, 1}, (ImVec4){1, 0, 0, 1}) | settings_button_bubble())
    usr->gdata.curr_screen = SETTINGS;
  igSetCursorPosX(left);
  if (ntl_button(LocalizeLabel("TEXT_SKIN_EDITOR_DB7EF032"), (ImVec2){width, 0}, (ImVec4){.118f, .565f, 1, 1}, (ImVec4){.161f, .502f, .725f, 1}))
    usr->gdata.curr_screen = SKIN_EDITOR;
  skin_editor_tags_bubble();
  igSetCursorPosX(left);
  igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.5f, .345f, .816f, 1});
  igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){.6f, .45f, .9f, 1});
  igPushStyleColor_Vec4(ImGuiCol_ButtonActive, (ImVec4){.42f, .28f, .7f, 1});
  igPushStyleVar_Float(ImGuiStyleVar_FrameRounding, 8);
  layout_button(env, (ImVec2){width, 0});
  igPopStyleVar(1);
  igPopStyleColor(3);
  igSetCursorPosX(left);
  if (killcam_menu_button(env, width)) igSetCursorPosX(left);
  igDummy((ImVec2){0, 6});
  igSetCursorPosX(left);
  play |= ntl_button(LocalizeLabel("TEXT_NTL_PLAY"), (ImVec2){width, 0}, (ImVec4){1, 0, 0, 1}, (ImVec4){1, .412f, .706f, 1});
  igSetCursorPosX(left);
  if (ntl_button(LocalizeLabel("TEXT_QUIT_37B3DBF0"), (ImVec2){width, 0}, (ImVec4){.25f, .25f, .25f, 1}, (ImVec4){.35f, .35f, .35f, 1})) quit_game(env);
  ImVec2 last;
  igGetItemRectMax(&last);
  ImDrawList_ChannelsSetCurrent(draw, 0);
  ImVec2 origin;
  igGetWindowPos(&origin);
  ImVec2 box_min = {origin.x + left - pad, origin.y + box_top}, box_max = {origin.x + left + width + pad, last.y + pad};
  // Its shadow: a dark haze below and around it.
  for (int i = 1; i <= 6; i++)
    ImDrawList_AddRectFilled(draw, (ImVec2){box_min.x - i * 3, box_min.y - i * 2 + 6}, (ImVec2){box_max.x + i * 3, box_max.y + i * 4 + 6}, 0x0c000000, 10 + i * 3, 0);
  ImDrawList_AddRectFilled(draw, box_min, box_max, 0x802b2b2b, 10, 0);
  ImDrawList_ChannelsMerge(draw);
  if (play) start_game(env, false);
  connection_status_line(usrs, box_min.x + (box_max.x - box_min.x) * .5f, box_max.y + 14);
  height = box_max.y + 14 + igGetTextLineHeight() - origin.y - top;
}

void ui_title_screen(tenv* env) {
  pepe_screen(env);
  server_world_view(env, &env->usr->usrs);
  tuser_data* usr = env->usr;
  tcontext* ctx = env->ctx;
  user_settings* usrs = &usr->usrs;
  ImGuiStyle* style = igGetStyle();
  ImGuiIO* io = igGetIO_Nil();
  game_data* gdata = &usr->gdata;
  server_poll(env);
  ImGuiStyle special_saved;bool special_title=ui_social_theme_title_begin(&special_saved);
  if(!special_title){
  if(usrs->menu_background_image&&(!menu_image_attempted||menu_image_revision!=usrs->menu_background_revision)){
    release_menu_image(env);menu_image_attempted=true;menu_image_revision=usrs->menu_background_revision;
    const char* menu_file="app/res/user/menu-background.image";
    if(animated_background_file(menu_file))menu_animated=animated_background_open(ctx,menu_file,&menu_image);else menu_image=create_menu_background_texture(ctx,menu_file);
    if(menu_image)menu_image_set=igImplVulkan_AddTexture(usr->r->linear_sampler,menu_image->view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  }
  if(usrs->custom_menu_background) {
    ImVec4 color={usrs->menu_background[0],usrs->menu_background[1],usrs->menu_background[2],1};
    ImDrawList_AddRectFilled(igGetWindowDrawList(),(ImVec2){0,0},(ImVec2){ctx->size[0],ctx->size[1]},igColorConvertFloat4ToU32(color),0,0);
  }
  if(usrs->menu_background_image&&menu_image&&menu_image_set){
    animated_background_update(ctx,menu_animated);
    float view_ratio=(float)ctx->size[0]/fmaxf(1,ctx->size[1]),image_ratio=(float)menu_image->size[0]/menu_image->size[1];ImVec2 uv0={0,0},uv1={1,1};
    if(image_ratio>view_ratio){float span=view_ratio/image_ratio;uv0.x=(1-span)*.5f;uv1.x=1-uv0.x;}else{float span=image_ratio/view_ratio;uv0.y=(1-span)*.5f;uv1.y=1-uv0.y;}
    ImDrawList_AddImage(igGetWindowDrawList(),(ImTextureRef){NULL,(ImTextureID)menu_image_set},(ImVec2){0,0},(ImVec2){ctx->size[0],ctx->size[1]},uv0,uv1,0xffffffff);
  }
  // The colour effect (an accent or an animation) over the colour or the image.
  background_fx_paint(igGetWindowDrawList(),(ImVec2){0,0},(ImVec2){ctx->size[0],ctx->size[1]},&usrs->menu_fx,&usrs->menu_blob,&usrs->menu_galaxy,&usrs->menu_smoke,igGetTime());
  }else ui_social_theme_title_background();


  // version
  // Clicking it opens the changelog. An available update turns it orange behind
  // an info icon, and clicking it then brings the update prompt back instead.
  bool update_available = ui_update_available();
  char version_str[96] = {0};
  if (update_available) snprintf(version_str, sizeof(version_str), "\uea0c ");
  snprintf(version_str + strlen(version_str), sizeof(version_str) - strlen(version_str), LocalizeText("TEXT_V_A8EDF200"), APP_VERSION);
  igPushFont(usr->imgui_data.regular_font[FONT_SIZE_SMALL],
             usr->imgui_data.regular_font[FONT_SIZE_SMALL]->LegacySize);
  ImVec2 vtxtsz; igCalcTextSize(&vtxtsz, version_str, NULL, false, -1);
  igSetCursorPosX(ctx->size[0] - vtxtsz.x - style->WindowPadding.x);
  igTextColored(update_available ? (ImVec4){1, .62f, .25f, 1} : (ImVec4){0.168f, 0.668f, 0.375f, 1}, "%s", version_str);
  igPopFont();
  if (update_available && igIsItemHovered(0)) {
    igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s", LocalizeText("TEXT_UPDATE_TOOLTIP"));
    if (igIsMouseClicked_Bool(ImGuiMouseButton_Left, false)) ui_update_prompt();
  } else if (!update_available && ui_changelog_exists() && igIsItemHovered(0)) {
    igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s", LocalizeText("TEXT_CHANGELOG_TOOLTIP"));
    if (igIsMouseClicked_Bool(ImGuiMouseButton_Left, false)) ui_changelog_open();
  }
  // Under it: what holds the frame rate back; clicking it shows the last games' average FPS.
  ui_performance_label(env);
  // Lower right corner: the Debug Menu.
  ui_debug_menu(env);

  igPushFont(usr->imgui_data.regular_font[usrs->ui_font_size],
             usr->imgui_data.regular_font[usrs->ui_font_size]->LegacySize);

  usr->r->global.bg_opacity = 0;
  usr->r->global.bd_opacity = 0;
  usr->r->global.minimap_opacity = 0;
  usr->r->global.map_center_color[3] = 0; // left over from a game it kept the empty scene (a full-screen pass) drawn
  usr->r->global.classic = 0;

  // The other layouts lay the menu out their own way.
  if (usrs->layout_style == LAYOUT_CLASSIC || usrs->layout_style == LAYOUT_NTL) {
    if (usrs->layout_style == LAYOUT_CLASSIC) title_screen_classic(env);
    else title_screen_ntl(env);
    igPopFont();
    if(special_title)ui_social_theme_end(special_saved);
    return;
  }

  float frame_height = igGetFrameHeight();
  // The menu hangs from the middle of the window. On a short window (a phone held sideways) it is lifted just
  // enough that the Community Leaderboard button, nine rows below the middle, keeps a margin from the bottom edge.
  float mid = fminf(ctx->size[1] * 0.5f, ctx->size[1] - (style->ItemSpacing.y + frame_height) * 9 - frame_height - 12);

  float logo_size = 440;
  float logo_gap = 5;

  char last_play_time[32];
  char total_play_time[32];
  format_duration(last_play_time, sizeof(last_play_time), usrs->play_time);
  format_duration(total_play_time, sizeof(total_play_time),
                  usrs->total_play_time);

  igPushFont(usr->imgui_data.mono_font[usrs->ui_font_size],
             usr->imgui_data.mono_font[usrs->ui_font_size]->LegacySize);
  igSetCursorPosX(ctx->size[0] * 0.5f - logo_size * 0.5f);
  igSetCursorPosY(mid -
                  (igGetFrameHeight() - style->ItemSpacing.x) * 4);
  if (igBeginTable("title_stats", 4, ImGuiTableFlags_NoHostExtendX,
                   (ImVec2){logo_size, 0}, 0)) {
    float value_width = (logo_size - 32) / 3.0f;
    igTableSetupColumn("##icon", ImGuiTableColumnFlags_WidthFixed, 32, 0);
    igTableSetupColumn(LocalizeText("TEXT_LAST_EB970EB0"), ImGuiTableColumnFlags_WidthFixed, value_width, 0);
    igTableSetupColumn(LocalizeText("TEXT_BEST_C47D21C6"), ImGuiTableColumnFlags_WidthFixed, value_width, 0);
    igTableSetupColumn(LocalizeText("TEXT_TOTAL_C9B3C382"), ImGuiTableColumnFlags_WidthFixed, value_width, 0);

    igTableNextRow(ImGuiTableRowFlags_None, 0);
   // igTableSetColumnIndex(1); igTextDisabled("%s",LocalizeText("TEXT_LAST_EB970EB0"));
   // igTableSetColumnIndex(2); igTextDisabled("%s",LocalizeText("TEXT_BEST_C47D21C6"));
   // igTableSetColumnIndex(3); igTextDisabled("%s",LocalizeText("TEXT_TOTAL_C9B3C382"));

    igTableNextRow(ImGuiTableRowFlags_None, 0);
    igTableSetColumnIndex(0); igTextColored((ImVec4){1,1,1,0.5f}, "\ue99e");
    igTableSetColumnIndex(1); igTextColored((ImVec4){1,1,1,0.5f}, "%d", usrs->score);
   // igTableSetColumnIndex(2); igTextColored((ImVec4){1,1,1,0.5f}, "%d", usrs->top_score);

    igTableNextRow(ImGuiTableRowFlags_None, 0);
    igTableSetColumnIndex(0); igTextColored((ImVec4){1,1,1,0.5f}, "\ueaeb");
    igTableSetColumnIndex(1); igTextColored((ImVec4){1,1,1,0.5f}, "%d", usrs->kills);
   // igTableSetColumnIndex(2); igTextColored((ImVec4){1,1,1,0.5f}, "%d", usrs->top_kills);
   // igTableSetColumnIndex(3); igTextColored((ImVec4){1,1,1,0.5f}, "%d", usrs->total_kills);

    igTableNextRow(ImGuiTableRowFlags_None, 0);
    igTableSetColumnIndex(0); igTextColored((ImVec4){1,1,1,0.6f}, "\ue952");
    igTableSetColumnIndex(1); igTextColored((ImVec4){1,1,1,0.6f}, "%s", last_play_time);
  //  igTableSetColumnIndex(3); igTextColored((ImVec4){1,1,1,0.6f}, "%s", total_play_time);
    igEndTable();
  }
  igPopFont();

  igSetCursorPosX(ctx->size[0] / 2.0f - logo_size / 2);
  igSetCursorPosY(mid + style->ItemSpacing.y);
  igPushStyleColor_Vec4(ImGuiCol_FrameBg,
                        (ImVec4){0.297f, 0.265f, 0.484f, 1.0f});
  igSetNextItemWidth(logo_size - 78 - style->ItemSpacing.x);
  igInputTextWithHint("##nickname_input", LocalizeText("TEXT_NICKNAME_D720F61C"), usrs->nickname,
                      MAX_NICKNAME_LEN + 1, ImGuiInputTextFlags_None, NULL,
                      NULL);
  ImVec2 name_rect_max;
  igGetItemRectMax(&name_rect_max);
  char name_count[24];
  snprintf(name_count, sizeof(name_count), "(%d/%d)",
           (int)strlen(usrs->nickname), MAX_NICKNAME_LEN);
  ImVec2 name_count_size;
  igCalcTextSize(&name_count_size, name_count, NULL, false, -1);
  ImDrawList_AddText_Vec2(
      igGetWindowDrawList(),
      (ImVec2){name_rect_max.x - style->FramePadding.x - name_count_size.x,
               name_rect_max.y - frame_height + style->FramePadding.y},
      igColorConvertFloat4ToU32((ImVec4){1, 1, 1, 0.45f}), name_count, NULL);
  igSameLine(0, -1);
  names_button(usrs, 78);

  igSetCursorPosX(ctx->size[0] / 2.0f - logo_size / 2);
  igSetCursorPosY(mid + style->ItemSpacing.y * 2 +
                  frame_height);
  igSetNextItemWidth(logo_size - 78 - style->ItemSpacing.x);
  igInputTextWithHint("##ipv4_input", LocalizeText("TEXT_IPV4_PORT_DBB70A8C"), usrs->ipv4,
                      MAX_IPV4_LEN + 1, ImGuiInputTextFlags_CharsNoBlank, NULL, NULL);
  update_ip_probe(env, usrs->ipv4);
  ImVec2 ip_rect_max;
  igGetItemRectMax(&ip_rect_max);
  char latency_text[24];
  snprintf(latency_text, sizeof(latency_text), "(%s)",
           ip_probe.milliseconds >= 0 ? "" : "--");
  if (ip_probe.milliseconds >= 0)
    snprintf(latency_text, sizeof(latency_text), LocalizeText("TEXT_MS_3CAF0DDC"),
             ip_probe.milliseconds);
  ImVec2 latency_size;
  igCalcTextSize(&latency_size, latency_text, NULL, false, -1);
  ImDrawList_AddText_Vec2(
      igGetWindowDrawList(),
      (ImVec2){ip_rect_max.x - style->FramePadding.x - latency_size.x,
               ip_rect_max.y - frame_height + style->FramePadding.y},
      igColorConvertFloat4ToU32((ImVec4){1, 1, 1, 0.45f}), latency_text,
      NULL);
  igSameLine(0, -1);
  servers_button(env,usrs, 78, LocalizeLabel("TEXT_SERVER_IPS_BUTTON"), false);
  igPopStyleColor(1);
  igSetCursorPosX(ctx->size[0] / 2.0f - logo_size / 2);
  igSetCursorPosY(mid + style->ItemSpacing.y * 3 +
                  frame_height * 2);

  if(title_play_button(env,logo_size))start_game(env,usrs->play_mode==2);
  igSetCursorPosX(ctx->size[0] / 2.0f - logo_size / 2);
  igSetCursorPosY(mid + style->ItemSpacing.y * 4 +
                  frame_height * 3);
  if(igButton(LocalizeLabel("TEXT_SKIN_EDITOR_DB7EF032"),(ImVec2){logo_size,0}))usr->gdata.curr_screen=SKIN_EDITOR;
  skin_editor_tags_bubble();
  igSetCursorPosX(ctx->size[0]/2.0f-logo_size/2);
  igSetCursorPosY(mid+style->ItemSpacing.y*5+frame_height*4);
  float third=(logo_size-style->ItemSpacing.x*2)/3;
  layout_button(env,(ImVec2){third,0});igSameLine(0,-1);killcam_menu_button(env,third);igSameLine(0,-1);
  if(igButton(LocalizeLabel("TEXT_SETTINGS_1F2E346B"),(ImVec2){third,0})|settings_button_bubble())usr->gdata.curr_screen=SETTINGS;
  igSetCursorPosX(ctx->size[0]/2.0f-logo_size/2);
  igSetCursorPosY(mid+style->ItemSpacing.y*6+frame_height*5);
  if (igButton(LocalizeLabel("TEXT_QUIT_37B3DBF0"), (ImVec2){logo_size})) {
    env->config.running = false;
    save_user_settings(usrs);
  }

  ImVec2 quit_min, quit_max;
  igGetItemRectMin(&quit_min);
  igGetItemRectMax(&quit_max);
  ImVec2 connection_status_size;
  igCalcTextSize(&connection_status_size, localized_connection_status(usrs->last_connection_status), NULL,
                 false, -1);
  igSetCursorPosX((quit_min.x + quit_max.x - connection_status_size.x) * 0.5f);
  igSetCursorPosY(quit_max.y + style->ItemSpacing.y + frame_height);
  igTextColored(usrs->last_connection_intentional
                    ? (ImVec4){0.35f, 1, 0.35f, 0.9f}
                    : (ImVec4){1, 0.35f, 0.35f, 0.9f},
                "%s", localized_connection_status(usrs->last_connection_status));

  igSetCursorPosX(ctx->size[0] / 2.0f - logo_size / 2);
  igSetCursorPosY(quit_max.y + style->ItemSpacing.y * 3 + frame_height * 2);
  if (igButton(LocalizeLabel("TEXT_COMMUNITY_LEADERBOARD_CD7AEFFE"), (ImVec2){logo_size}))
    open_community_boards(env);
  // New clips in the Clip Repository: the bubble on its corner.
  {ImVec2 low, high; igGetItemRectMin(&low); igGetItemRectMax(&high); ui_social_bubble(high.x - 2, low.y + 2, ui_social_clip_news()); pepe_board_bubble(low, high);}

  igPopFont();
  if(special_title)ui_social_theme_end(special_saved);
}

void ui_title_screen_destroy(tenv* env) {release_menu_image(env);menu_image_attempted=false;release_classic_logo(env);}
