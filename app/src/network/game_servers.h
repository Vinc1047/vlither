// Every slither.io server where it stands, for the IPs list's Show All Servers world map (2026-11-05): the social
// server's GET /v1/game-servers (backend game_servers.go), slither.io's own list with each server's country and
// coordinates. The observers' player counts and top tens come from the community leaderboard.
#ifndef GAME_SERVERS_H
#define GAME_SERVERS_H
#include <stdbool.h>
#include <thermite.h>
#define GAME_SERVERS_MAX 512
typedef struct game_server_place {
  char address[24];  // "a.b.c.d:port"
  unsigned id;
  bool active, ipv6, located;  // located: lat and lon are known
  bool battledome;             // an approved BattleDome, not one of slither.io's (a "?" on the map)
  int load, region;            // region: 1 Africa .. 6 Oceania, 0 unknown
  char country[3];
  float lat, lon;
} game_server_place;
typedef struct game_servers {
  game_server_place list[GAME_SERVERS_MAX];
  int count;
  bool answered, refreshing, failed;
  double asked_at;
} game_servers;
// The list as last answered; asks again (in the background) when it is over five minutes old or never came.
const game_servers* game_servers_want(tenv* env);
// The entry for that address, NULL when the list has none.
const game_server_place* game_servers_find(const char* address);
// A server's minimap as its observer last saw it (GET /v1/server-minimap, the social server's 30-second copy), for the
// radar on the map's hover card: size by size dots, row by row from the top, highest bit first. Asked again 30 seconds
// after the last answer while wanted. size 0: none (no observer there, or not answered yet: see answered).
#define SERVER_MINIMAP_MAX 256
typedef struct server_minimap { char address[24]; int size; bool answered; unsigned char bits[SERVER_MINIMAP_MAX * SERVER_MINIMAP_MAX / 8]; double asked_at, used_at; } server_minimap;
const server_minimap* server_minimap_want(const char* address);
// Where the player roughly is (GET /v1/my-place): their connection's country, at a point near its middle; asked once
// a run. False while not known.
bool game_servers_my_place(float* lat, float* lon, char country[3]);
// The stations (GET /v1/stations): the machines that run a backend or observers, where they are, and the game
// servers their observers watch. Asked every five minutes while wanted.
#define GAME_STATIONS_MAX 16
#define GAME_STATION_SERVERS 128
typedef struct game_station { char id[32], name[64], kind[24], country[3]; float lat, lon; int server_count; char servers[GAME_STATION_SERVERS][24]; } game_station;
typedef struct game_stations { game_station list[GAME_STATIONS_MAX]; int count; bool answered; double asked_at; } game_stations;
const game_stations* game_stations_want(void);
#endif
