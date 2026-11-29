#ifndef GAME_LAYOUT_EDITOR_H
#define GAME_LAYOUT_EDITOR_H

#include "../game/game_layout.h"
#include "../user.h"

bool ui_game_layout_available(const tenv* env);
bool ui_game_layout_editor_active(void);
void ui_game_layout_open(tenv* env, const game_layout* received);
void ui_game_layout_editor(tenv* env);

#endif
