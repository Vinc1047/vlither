#ifndef SERVER_H
#define SERVER_H

#include <thermite.h>
#include "../constants.h"

void server_init(tenv* env);
void server_connect(tenv* env);
// The same to any address of a game server: "a.b.c.d:port" or "[IPv6]:port".
void server_connect_to(tenv* env, const char* address);
// Automatic IPv6 fallback pauses briefly after a transport failure; explicit addresses remain allowed.
bool server_ipv6_retry_ready(void);
void server_transport_failed(bool ipv6);
// Whether the socket opened last goes to the server's IPv6 address.
bool server_started_v6(void);
// A line for the connection log (app/res/config/connect.log), with the time since the first one.
void server_log(const char* format, ...);
// Play Incognito: games started from now on report a random default skin and
// no name to the game server, while this screen keeps the player's own.
void server_set_incognito(bool incognito);
// Whether the game in progress was started incognito.
bool server_incognito(void);
int server_incognito_view_stage(void);
int server_cycle_incognito_view(void);
void server_apply_incognito_view(tenv* env);
const char* server_view_nickname(const char* normal);
// Snakes seen dying lately, so a kill can be matched to its victim.
typedef struct server_death { double time; int score; float x, y; char nick[MAX_NICKNAME_LEN + 1]; } server_death;
// The times (server_clock) of the player's own kills, oldest first, once they are older than ready_before;
// each is handed out once. For matching a kill to the snake that died of it (see server_recent_deaths).
bool server_next_own_kill(double ready_before, double* at);
// The clock those times are on, in seconds.
double server_clock(void);
// Copies the deaths since a time into out; returns how many.
int server_recent_deaths(double since, server_death* out, int capacity);
void server_poll(tenv* env);
void server_destroy(tenv* env);

#endif