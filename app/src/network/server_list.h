// The official list of game servers, for the one thing the client needs of it: every server's IPv6
// address. A game server has an IPv4 and an IPv6 address; the official page uses whichever answers
// faster, and a server whose IPv4 side is under a bot attack still lets players in over IPv6.
//
// The list is slither.io's own file (its name is in the game's script, which is named in the page).
// It is read once in a run, in the background, and kept in app/res/config/game_servers.txt, so the
// addresses are known at once the next time.
#ifndef SERVER_LIST_H
#define SERVER_LIST_H
#include <stdbool.h>
#include <stddef.h>

#include "../user.h"

void server_list_init(tenv* env);
unsigned server_list_revision(void);
int server_list_count_all(void);
bool server_list_entry(int index,char* address,size_t size,unsigned* id,bool* active);
void server_list_refresh(void);
// Once a frame: carries the background reading on.
void server_list_poll(tenv* env);
// The IPv6 address of the game server at "a.b.c.d:port", as "[x:x:x:x:x:x:x:x]:port". False when the
// list does not hold that server, or gives it no IPv6 address.
bool server_list_ipv6(const char* ipv4_address, char* out, size_t size);
// How many servers of the list have an IPv6 address (0 before the list is known).
int server_list_ipv6_count(void);
// The rest of an entry: its IPv6 address ("" for none) and how busy the list says it is.
bool server_list_details(int index, char* ipv6, size_t size, unsigned* load);
// A candidate from the official list; consecutive indices visit different servers.
bool server_list_pick(unsigned index, char* out, size_t size);
#endif
