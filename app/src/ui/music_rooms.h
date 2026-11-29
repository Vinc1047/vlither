#ifndef UI_MUSIC_ROOMS_H
#define UI_MUSIC_ROOMS_H
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
void music_rooms_snapshot(const char* body, size_t length);
void music_rooms_clock(int64_t server_ms, uint64_t elapsed_ms);
void music_rooms_player_message(const char* body);
bool music_rooms_active(void);
#endif
