#ifndef LOOP_H
#define LOOP_H

#include <thermite.h>

void game_loop(tenv* env);
bool game_singleplayer_active(void);
void game_singleplayer_stop(tenv* env);
void game_singleplayer_destroy(void);
void game_singleplayer_start(tenv* env,int bots,int smartness);
void game_loop_prefer_v6(const char* server);
bool game_showcase_active(void);
void game_showcase_start(tenv* env, int preset);
struct user_settings;
void game_showcase_start_shared(tenv* env, const struct user_settings* shared);
void game_showcase_exit(tenv* env);

#endif
