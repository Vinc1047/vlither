#ifndef SETTINGS_H
#define SETTINGS_H

#include <thermite.h>
#include "../user.h"

void ui_settings_init(tenv* env);
void ui_settings(tenv* env);
void ui_settings_destroy(tenv* env);
bool ui_settings_mode_button(const char* label, ImVec2 size, bool assist);
// Shows a page of the settings (and a kind of setting on it, or -1 for All) the next time they are drawn: a settings
// path clicked in a chat (settings_path.h numbers).
void ui_settings_show_path(int page, int kind);

// Things the player has never clicked can carry a red "New" bubble; which
// ones were clicked is remembered by name.
bool ui_settings_seen(const char* key);
bool ui_settings_any_new(void);
void ui_settings_mark_seen(const char* key);
float ui_settings_new_bubble_width(void);
// Clicking a bubble itself clears it and all it leads to: _for does so for key and its children (bubble_children in
// settings.c). A bubble standing for several things uses _clicked right after drawing it, and clears them itself.
float ui_settings_new_bubble_for(float x, float y, float line, const char* key);
bool ui_settings_new_bubble_clicked(void);
void ui_settings_clear_bubble(const char* key);
float ui_settings_new_bubble(float x,float y,float line);
// The website's logo ("v" square, "vlither / social") centred in the room left, over a faint line.
void ui_settings_social_logo(void);
// The same logo at any size (unit 1: its square 36 across): how big it is, and drawn with its top left at at.
ImVec2 ui_social_logo_size(float unit);
void ui_social_logo_draw(ImDrawList* draw, ImVec2 at, float unit);
#endif
