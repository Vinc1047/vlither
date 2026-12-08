#ifndef PREVIEW_WORLD_H
#define PREVIEW_WORLD_H

#include "../user.h"

// The little world of the settings' preview (ui/setting_preview.c): one snake going round in a figure of
// eight and food for it to eat, made in the game's own place while no game is running, and drawn by the
// game's own code.
// A frame of it, drawn into the part of the window given (in window pixels) with the settings of the mode
// `which` (0 Normal, 1 Assist) and with the setting named (its text's id) switched on. The world is made
// on the first frame. False when it could not be.
bool preview_world_frame(tenv* env, const char* setting, int which, float left, float top, float width, float height, float zoom);
// Controls for the isolated Skin Editor world; never applied to a live game.
void preview_world_editor_controls(float zoom,bool boost);
// Puts it away and leaves the game's place as a closed game leaves it. Harmless when there is none.
void preview_world_close(tenv* env);
#ifndef __ANDROID__
bool preview_world_benchmark_active(void);
#endif

#endif
