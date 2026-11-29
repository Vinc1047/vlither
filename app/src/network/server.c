#include "server.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../user.h"
#include "callback.h"
#include "community_leaderboard.h"
#include "server_list.h"
#include "server_address.h"
#include "connection_policy.h"
#if defined(_WIN32) && !defined(VLITHER_OBSERVER_ROUTES)
#include "../updater.h"
#endif

static connection_gate connect_gate;
static char pending_address[256];
static bool connect_pending;
// Whether the socket opened last goes to an IPv6 address.
static bool started_v6;
bool server_started_v6(void) { return started_v6; }
static uint64_t ipv6_retry_after;
bool server_ipv6_retry_ready(void) { return mg_millis() >= ipv6_retry_after; }
void server_transport_failed(bool ipv6) {
  if (!ipv6) return;
  ipv6_retry_after = mg_millis() + 60000;
  printf("IPv6 transport failed; automatic IPv6 fallback paused for 60s, retrying the selected server over IPv4.\n");
  server_log("IPv6 transport failure: automatic fallback paused for 60s");
}
static void server_start_pending(tenv* env);

void server_init(tenv* env) {
  connect_gate=(connection_gate){0};connect_pending=false;ipv6_retry_after=0;
  tuser_data* usr = env->usr;
  game_data* gdata = &usr->gdata;
  user_settings* usrs = &usr->usrs;
  mg_log_set(MG_LL_NONE);
  mg_mgr_init(&gdata->network_manager);
  community_leaderboard_init(&gdata->community_leaderboard);
  server_list_init(env);
}

// The connection log: what every attempt to reach a game server came to, in app/res/config/connect.log.
// Begun afresh with each run of the game; a few lines a connection.
#ifndef CONNECT_LOG
#define CONNECT_LOG "app/res/config/connect.log"
#endif
static uint64_t log_started;
void server_log(const char* format, ...) {
  FILE* f = fopen(CONNECT_LOG, log_started ? "a" : "w");
  if (!log_started) log_started = mg_millis();
  if (!f) return;
  fprintf(f, "%8.3f  ", (double)(mg_millis() - log_started) / 1000.0);
  va_list arguments;
  va_start(arguments, format);
  vfprintf(f, format, arguments);
  va_end(arguments);
  fputc('\n', f);
  fclose(f);
}

void server_connect_to(tenv* env, const char* address) {
  server_address_trim(env->usr->usrs.ipv4,sizeof(env->usr->usrs.ipv4));
#if defined(_WIN32) && !defined(VLITHER_OBSERVER_ROUTES)
  if(updater_play_blocked()){connect_pending=false;env->usr->gdata.conn=DISCONNECTED;env->usr->gdata.curr_screen=TITLE_SCREEN;env->usr->gdata.closed=true;server_log("game connection blocked: update check or mandatory update");return;}
#endif
  if(!address||strlen(address)>=sizeof(pending_address)){connect_pending=false;env->usr->gdata.closed=true;return;}
  if(env->usr->gdata.connection){env->usr->gdata.connection->is_closing=true;env->usr->gdata.connection=NULL;}
  snprintf(pending_address,sizeof(pending_address),"%s",address);
  server_address_trim(pending_address,sizeof(pending_address));
  if(!pending_address[0]){connect_pending=false;env->usr->gdata.closed=true;return;}
  connect_pending=true;env->usr->gdata.closed=false;
  server_start_pending(env);
}
static void server_start_pending(tenv* env) {
  if(!connect_pending||!connection_gate_ready(&connect_gate,mg_millis()))return;
  if(env->usr->gdata.conn!=CONNECTING){connect_pending=false;return;}
  const char* address=pending_address;connect_pending=false;started_v6=address[0]=='[';
  connection_gate_started(&connect_gate,mg_millis());
  // Each new socket gets a clean world, as the browser's connect/reset path does.
  // Keep the selected address, networking manager, retry gate and UI settings.
  game_data_reset(env);
  glfwSetTime(0);
  tuser_data* usr = env->usr;
  game_data* gdata = &usr->gdata;

  char url[256] = {};
#ifdef VLITHER_OBSERVER_ROUTES
  extern bool observer_route_url(char*,size_t);
  extern const char* observer_route_worker(void);
#endif
  snprintf(url, sizeof(url), "ws://%s/slither", address);
#ifdef CONNECT_TRACE
  setvbuf(stdout, NULL, _IONBF, 0);
#endif
#ifdef VLITHER_OBSERVER_ROUTES
  bool routed=observer_route_url(url,sizeof(url));
#endif
  // An attempt still open is given up for this one: its socket closes by itself, unheard (see server_callback).
  if (gdata->connection) gdata->connection->is_closing = true;
  gdata->closed = false;
  // Browser metadata changes only for the explicit debug experiment. Origin and binary login stay unchanged.
  const char* mobile=usr->usrs.simulate_mobile_header?GAME_MOBILE_HEADERS:"";
  gdata->connection = mg_ws_connect(&gdata->network_manager,url,server_callback,env,
#ifdef VLITHER_OBSERVER_ROUTES
    routed?GAME_ORIGIN_HEADER "%sX-Observer-Target: %s\r\nX-Observer-Worker: %s\r\n":GAME_ORIGIN_HEADER "%s",
    mobile,address,observer_route_worker());
#else
    GAME_ORIGIN_HEADER "%s",mobile);
#endif
  // No socket at all (the address makes no sense): as a connection that closed at once.
  if (!gdata->connection) gdata->closed = true;
  server_log("connect to %s%s", address, gdata->connection ? "" : ": no socket");
}

// The server the player chose, at its IPv4 address. The game loop moves on to the server's IPv6
// address when that one refuses (see loop.c). With the Experimental Connection Flow the first
// attempt goes to the address family that last let the player in instead.
void server_connect(tenv* env) {
  user_settings* usrs = &env->usr->usrs;
  server_address_trim(usrs->ipv4,sizeof(usrs->ipv4));
  char v6[80];
  if (usrs->experimental_connect_flow && usrs->connect_last_v6 && server_ipv6_retry_ready() && server_list_ipv6(usrs->ipv4, v6, sizeof(v6))) {
    server_connect_to(env, v6);
    return;
  }
  server_connect_to(env, usrs->ipv4);
}

void server_poll(tenv* env) {
  tuser_data* usr = env->usr;
  game_data* gdata = &usr->gdata;

  if(connect_pending&&gdata->conn!=CONNECTING)connect_pending=false;
  server_start_pending(env);
  mg_mgr_poll(&gdata->network_manager, 0);
  community_leaderboard_poll(env);
  server_list_poll(env);
}

void server_destroy(tenv* env) {
  tuser_data* usr = env->usr;
  game_data* gdata = &usr->gdata;

  mg_mgr_free(&gdata->network_manager);
}
