#ifndef SETTING_PREVIEW_H
#define SETTING_PREVIEW_H

#include "../user.h"

// The small window that shows what a setting of Normal or Assist Mode does. What is in it is the game itself:
// a snake going round and eating, in a little world of its own, drawn by the game's renderer with that
// mode's settings, and with the setting that was clicked switched on whatever it is set to.
// It is opened by a click on a setting's label, in the settings screen (no game is running there).
// text_id: the setting's name; mode: 0 Normal, 1 Assist, -1 for a setting that is not a mode's.
void setting_preview_open(const char* text_id, int mode);
// The same little world inside the window being drawn (a setting's own popup), at the size given.
// Called every frame the popup is open, after setting_preview_window; the preview window closes for it.
void setting_preview_embed(tenv* env, const char* text_id, int mode, float width, float height);
// Draws the window while it is open; called once a frame from the settings.
void setting_preview_window(tenv* env);
// Puts the little world away. Called when the settings are left; harmless when nothing is open.
void setting_preview_close(tenv* env);

#endif
