// Settings presets: whole sets of the settings window's choices, loaded and
// saved from its bottom row, and listed under General -> Presets (also in All).
// A few come with the game; the player's own are
// files in app/res/user/presets, each with a description of the player's.
// Every preset can be deleted but Default and Surprise me! One of the game's own that was
// deleted is noted in removed.cfg in that folder (deleting that file brings
// them all back).
//
// A preset never touches what is the player's own and not a setting: the
// nickname, skin, server, statistics, friends and enemies, the backgrounds
// chosen, and the social and privacy choices. The presets that come with the
// game leave the hotkeys alone too; the player's own hold them.
#ifndef SETTINGS_PRESETS_H
#define SETTINGS_PRESETS_H
#include <stdbool.h>

#include "user_settings.h"

#define PRESET_NAME_LEN 32
#define PRESET_ABOUT_LEN 127

// The list: the game's own first, then the player's by name. Refresh re-reads the folder.
void settings_presets_refresh(void);
int settings_presets_count(void);
const char* settings_preset_name(int index);
// What a preset is for: the game's own text, or the description the player gave theirs (NULL when none).
const char* settings_preset_hint(int index);
bool settings_preset_builtin(int index);
// A preset that came with a later version carries a "New" bubble until it is clicked: the key that bubble
// is kept under, or NULL for a preset that has none.
const char* settings_preset_new_key(int index);
// The key of such a preset, if the game has one (whether or not the list holds it now), else NULL.
const char* settings_presets_new_key(void);
// Everything but Default and Surprise me!.
bool settings_preset_deletable(int index);

bool settings_preset_load(int index, user_settings* settings);
// Applies the same cached surprise as Load, without generating its successor.
bool settings_preset_preview(int index, user_settings* settings);
// Letters, digits, spaces, '-' and '_', and not the name of one of the game's own that is listed.
bool settings_preset_name_valid(const char* name);
bool settings_preset_exists(const char* name);
bool settings_preset_save(const char* name, const char* description, const user_settings* settings);
bool settings_preset_delete(int index);
// Shared configs (a VIP member's preset sent in a chat, backend config_cards.go). shareable: a saved preset as it may
// leave this computer: everything personal (nickname, skin, server, statistics, friends, backgrounds, cursor files,
// social and privacy choices, window size) set back to the defaults; false for one of the game's own.
bool settings_preset_shareable(int index, user_settings* out);
// A shared config made ready to use: the player's own personal settings kept from current, the rest checked like a
// settings file (user_settings_repair).
void settings_preset_from_shared(const user_settings* shared, const user_settings* current, user_settings* out);
// Saves a shared config as a preset of its own; the name gets " 2", " 3"... when taken (presets take no brackets). The name used is written
// to saved_as.
bool settings_preset_import(const char* name, const user_settings* shared, const user_settings* current, char* saved_as, size_t saved_size);
#endif
