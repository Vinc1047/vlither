#include "../rendering/fd_renderer.h"
#include "settings_presets.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

#include "../localization.h"

#define PRESET_FOLDER "app/res/user/presets"
#define PRESET_ENDING ".preset"
#define PRESET_MAGIC_OLD 0x31504c56u  // "VLP1": the settings alone
#define PRESET_MAGIC 0x32504c56u      // "VLP2": a description, then the settings
// The presets of the game's own that the player deleted, one number a line.
#define PRESET_HIDDEN_FILE PRESET_FOLDER "/removed.cfg"
#define MAX_OWN_PRESETS 64

// The numbers are what removed.cfg holds: a new preset takes the next one, wherever it is listed.
enum { PRESET_DEFAULT, PRESET_PERFORMANCE, PRESET_QUALITY, PRESET_COMPETITIVE, PRESET_RECORDING, PRESET_CLASSIC, PRESET_LOL, PRESET_NTL, PRESET_SURPRISE, BUILTIN_PRESETS };
// The order they are listed in.
static const int builtin_order[BUILTIN_PRESETS] = {PRESET_DEFAULT, PRESET_SURPRISE, PRESET_CLASSIC, PRESET_PERFORMANCE, PRESET_QUALITY, PRESET_COMPETITIVE, PRESET_NTL, PRESET_RECORDING, PRESET_LOL};
static const char* const builtin_names[BUILTIN_PRESETS] = {"TEXT_PRESET_DEFAULT", "TEXT_PRESET_PERFORMANCE", "TEXT_PRESET_QUALITY", "TEXT_PRESET_COMPETITIVE", "TEXT_PRESET_RECORDING", "TEXT_PRESET_CLASSIC", "TEXT_PRESET_LOL", "TEXT_PRESET_NTL", "TEXT_PRESET_SURPRISE"};
static const char* const builtin_hints[BUILTIN_PRESETS] = {"TEXT_PRESET_DEFAULT_HINT", "TEXT_PRESET_PERFORMANCE_HINT", "TEXT_PRESET_QUALITY_HINT", "TEXT_PRESET_COMPETITIVE_HINT",
                                                           "TEXT_PRESET_RECORDING_HINT", "TEXT_PRESET_CLASSIC_HINT", "TEXT_PRESET_LOL_HINT", "TEXT_PRESET_NTL_HINT", "TEXT_PRESET_SURPRISE_HINT"};
static user_settings surprise;
static bool surprise_ready;
static float random_between(float low, float high) { return low + (high-low) * ((float)rand() / RAND_MAX); }
static void surprise_generate(void) {
  memset(&surprise, 0, sizeof(surprise)); user_settings_default(&surprise);
  surprise.layout_style = rand() % LAYOUT_STYLES;
  surprise.enhanced_visuals = rand() % 2; surprise.smooth_zoom = rand() % 2;
  surprise.ui_font_size = rand() % 3; surprise.lb_font_size = rand() % 3;
  surprise.normal_skin_transparency=random_between(.4f,1);
  surprise.assist_skin_transparency=random_between(.4f,1);
  surprise.uniform_nick_color=rand()%2;
  surprise.normal_snake_spine=rand()%2; surprise.assist_snake_spine=rand()%2;
  for(int c=0;c<3;c++) {
    surprise.bd_color[c]=random_between(.1f,1);
    surprise.laser_color[c]=random_between(.1f,1);
    surprise.uniform_nick_color_value[c]=random_between(.3f,1);
    surprise.normal_segment_color[c]=random_between(.2f,1);
    surprise.assist_segment_color[c]=random_between(.2f,1);
  }
  for (int i=0;i<2;i++) {
    gameplay_mode* m = &surprise.modes[i];
    m->food_flicker=rand()%2; m->food_float=rand()%2; m->uniform_food_color=rand()%2;
    m->show_crosshair=rand()%2; m->show_boost=rand()%2; m->show_shadows=rand()%2;
    m->show_background=rand()%2; m->show_accessories=rand()%2; m->death_effect=rand()%2;
    m->player_names_outline=rand()%2; m->const_food_scale=rand()%2;
    m->food_type=rand()%FD_TYPES; m->boost_type=rand()%4; m->render_mode=rand()%3;
    m->food_scale=random_between(.5f,2.5f); m->qsm=random_between(1,4);
    m->bg_scale=random_between(.5f,4); m->boost_strength=random_between(.2f,1);
    for (int c=0;c<3;c++) m->food_color[c]=random_between(.1f,1);
    surprise.high_visibility[i]=rand()%2; surprise.food_opacity[i]=random_between(.4f,1);
    surprise.food_flicker_interval[i]=random_between(FOOD_FLICKER_MIN,FOOD_FLICKER_MAX);
    surprise.boost_pulse_interval[i]=random_between(BOOST_PULSE_MIN,BOOST_PULSE_MAX);
    surprise.boost_segment_colors[i]=rand()%2;
    surprise.mouth[i]=rand()%2; surprise.mouth_shape[i]=rand()%MOUTH_SHAPES;
    surprise.mouth_scale[i]=random_between(.5f,2); surprise.mouth_chew_speed[i]=random_between(.5f,2);
    surprise.emotions[i]=rand()%2; surprise.limbs[i]=rand()%2; surprise.limb_style[i]=rand()%LIMB_STYLES;
    surprise.limb_pairs[i]=1+rand()%5; surprise.limb_size[i]=random_between(.5f,1.5f);
    surprise.limb_speed[i]=random_between(.5f,2); surprise.village[i]=rand()%2;
    surprise.food_rotation[i]=rand()%2;
    food_color_range* range=&surprise.food_colors[i]; range->enabled=rand()%2; range->random=rand()%2; range->count=2+rand()%7;
    for(int c=0;c<range->count;c++)for(int v=0;v<3;v++)range->colors[c][v]=random_between(.1f,1);
    if(range->enabled)m->uniform_food_color=false;
  }
  surprise.normal_food_neon=rand()%2; surprise.assist_food_neon=rand()%2;
  surprise_ready=true;
}
static char own[MAX_OWN_PRESETS][PRESET_NAME_LEN + 1];
static char own_about[MAX_OWN_PRESETS][PRESET_ABOUT_LEN + 1];
static int own_count;
// The game's own presets still listed, in their order; Default always is.
static int listed[BUILTIN_PRESETS], listed_count;
static bool hidden[BUILTIN_PRESETS];
static void make_folders(void) {
#ifdef _WIN32
  _mkdir("app/res/user");
  _mkdir(PRESET_FOLDER);
#else
  mkdir("app/res/user", 0755);
  mkdir(PRESET_FOLDER, 0755);
#endif
}

// What is the player's and no setting: taken from `from` into `into`.
#define KEEP(field) memcpy(&into->field, &from->field, sizeof(into->field))
static void keep_personal(user_settings* into, const user_settings* from, bool hotkeys_too) {
  KEEP(custom_cursor_signature);KEEP(custom_cursor_revision);KEEP(use_custom_cursor);KEEP(custom_cursor_kind);KEEP(custom_cursor_size);KEEP(custom_cursor_hot_x);KEEP(custom_cursor_hot_y);
  KEEP(steering_signature);KEEP(steering_avoid);KEEP(steering_mouse);KEEP(steering_assist);KEEP(steering_normal);KEEP(steering_horizon);KEEP(steering_margin);KEEP(steering_max_angle);KEEP(steering_smoothing);
  KEEP(cursor_signature);KEEP(recording_capture_cursor);KEEP(custom_cursor_color);KEEP(cursor_color);
  KEEP(recording_nick_signature);KEEP(recording_custom_nick);KEEP(recording_nick);
  KEEP(recording_skin_signature);KEEP(recording_custom_skin);KEEP(recording_skin_name);KEEP(recording_skin_code);
  KEEP(recording_skin_default);KEEP(recording_skin_accessory);
  KEEP(version);KEEP(nickname);KEEP(ipv4);KEEP(skin_code);KEEP(accessory);KEEP(custom_skin);KEEP(default_skin);
  KEEP(score);KEEP(play_time);KEEP(kills);KEEP(top_score);KEEP(top_kills);KEEP(total_kills);KEEP(total_play_time);
  KEEP(friend_count);KEEP(friends);KEEP(friend_enabled);KEEP(friend_case_sensitive);KEEP(friend_wildcard);
  KEEP(enemy_count);KEEP(enemies);KEEP(enemy_enabled);KEEP(enemy_case_sensitive);KEEP(enemy_wildcard);
  KEEP(recent_name_count);KEEP(recent_names);KEEP(last_connection_status);KEEP(last_connection_intentional);
  KEEP(leaderboard_heading);KEEP(profile_settings_seen);
  // The backgrounds are pictures and colours of the player's choosing, kept in files of their own.
  KEEP(menu_background);KEEP(custom_menu_background);KEEP(menu_background_image);KEEP(menu_background_revision);KEEP(menu_background_signature);KEEP(menu_fx_signature);KEEP(menu_fx);KEEP(menu_blob_signature);KEEP(menu_blob);KEEP(menu_galaxy_signature);KEEP(menu_galaxy);KEEP(menu_smoke_signature);KEEP(menu_smoke);
  KEEP(game_background);KEEP(custom_game_background);KEEP(game_background_image);KEEP(game_background_revision);KEEP(game_background_signature);KEEP(game_background_scale);KEEP(game_galaxy_signature);KEEP(game_galaxy);
  // Social and privacy choices, made on the profile.
  KEEP(global_online_indicators);KEEP(chat_country_flags);KEEP(ranker_min_score);KEEP(chat_sound_muted);KEEP(chat_effects);KEEP(chat_effects_reduce);KEEP(chat_effects_signature);KEEP(chat_censor);KEEP(chat_censor_signature);KEEP(hide_badges);KEEP(incognito);KEEP(play_mode);KEEP(play_mode_signature);KEEP(ai_training_enabled);KEEP(ai_style);KEEP(ai_keep_signature);KEEP(ai_keep_prompt);KEEP(ai_keep_style);
  // How the head marker behaves is the player's own, like its key.
  KEEP(head_marker_style);KEEP(head_marker_style_signature);
  KEEP(head_marker_features_signature);KEEP(race_detection);KEEP(race_hints);KEEP(race_reach_along);KEEP(race_reach_side);
  KEEP(race_tuning_signature);KEEP(danger_hints_signature);KEEP(danger_hints);KEEP(race_level);KEEP(race_kill_reach);KEEP(race_death_reach);KEEP(race_head_share);KEEP(race_margin);
  if (hotkeys_too) {
    KEEP(hotkeys);KEEP(head_marker_hotkey);KEEP(chat_hotkey);KEEP(save_that_hotkey);KEEP(hide_ui_hotkey);KEEP(team_menu_hotkey);KEEP(clone_skin_hotkey);KEEP(record_hotkey);KEEP(reverse_hotkey_signature);KEEP(reverse_steering_hotkey);KEEP(interaction_hotkey);KEEP(game_actions_signature);KEEP(game_actions);
  }
}
#undef KEEP

// The presets that come with the game, each as its differences from the defaults.
static void builtin(int which, user_settings* s) {
  user_settings_default(s);
  gameplay_mode* normal = &s->modes[0];
  gameplay_mode* assist = &s->modes[1];
  switch (which) {
    case PRESET_PERFORMANCE:
      // For a slow computer: less to draw and nothing that only decorates.
      s->resolution_auto = false;
      s->resolution_scale = 0.75f;
      s->enhanced_visuals = false;
      s->smooth_zoom = false;
      s->kill_cam = false;
      for (int m = 0; m < 2; m++) {
        gameplay_mode* mode = &s->modes[m];
        mode->show_shadows = false;
        mode->death_effect = false;
        mode->food_flicker = false;
        mode->food_float = false;
        mode->show_accessories = false;
        mode->boost_type = 1;     // simple
        mode->render_mode = 1;    // solid
        mode->qsm = 2;            // half as many body parts
      }
      break;
    case PRESET_QUALITY:
      // Everything the game can show, at the screen's own resolution.
      s->resolution_auto = false;
      s->resolution_scale = 1;
      s->enhanced_visuals = true;
      s->smooth_zoom = true;
      s->vsync = true;
      normal->show_shadows = normal->death_effect = normal->food_flicker = normal->food_float = normal->show_accessories = normal->show_boost = normal->show_background = true;
      normal->boost_type = 0;
      normal->render_mode = 0;
      normal->qsm = 1;
      assist->show_shadows = true;
      assist->qsm = 1;
      break;
    case PRESET_COMPETITIVE:
      // To read the game at a glance: steady food, clear names and scores, no effects in the way.
      s->vsync = false;
      s->smooth_zoom = false;
      s->snake_scores = true;
      s->bot_detection = true;
      s->instant_restart = true;
      s->ui_update_rate_ms = 250;
      for (int m = 0; m < 2; m++) {
        gameplay_mode* mode = &s->modes[m];
        mode->food_flicker = false;
        mode->food_float = false;
        mode->death_effect = false;
        mode->show_shadows = false;
        mode->show_accessories = false;
        mode->player_names_outline = true;
        mode->show_crosshair = true;
        mode->boost_type = 1;     // simple
        mode->render_mode = 1;    // solid
      }
      break;
    case PRESET_CLASSIC:
      // The game as it always looked, in both modes: Assist shows what Normal shows (the background,
      // the boost glow, the accessories, the textured snakes and food), with no helpers drawn over it.
      *assist = *normal;
      // And the original game's zoom: none of the player's own, out by itself as the snake grows.
      s->disable_zoom = true;
      s->assist_skin_transparency = s->normal_skin_transparency;
      s->assist_transparency_mode = s->normal_transparency_mode;
      s->assist_snake_spine = s->normal_snake_spine;
      s->assist_spine_targets = s->normal_spine_targets;memcpy(s->assist_spine_color,s->normal_spine_color,sizeof(s->assist_spine_color));
      memcpy(s->assist_segment_color, s->normal_segment_color, sizeof(s->assist_segment_color));
      break;
    case PRESET_LOL:
      // Everything that is only there for fun, at once: mouths and eyebrows on every snake, and food with a
      // scared little face that glows, drifts and flickers, large enough to see it looking at you.
      for (int m = 0; m < 2; m++) {
        gameplay_mode* mode = &s->modes[m];
        s->mouth[m] = true;
        s->mouth_chew_speed[m] = 1.5f;
        s->mouth_scale[m] = 1.3f;
        s->emotions[m] = true;
        s->emotion_mask[m] = (1 << EMOTIONS) - 1;
        mode->food_type = FD_TYPE_FACE;
        mode->food_scale = 1.7f;
        mode->uniform_food_color = false;
        mode->food_flicker = true;
        mode->food_float = true;
        mode->show_boost = true;
        mode->boost_type = 3;     // neon glow, every segment in its own colour
      }
      s->mouth_shape[0] = MOUTH_GAP;
      s->mouth_shape[1] = MOUTH_RAZOR;
      s->normal_food_neon = s->assist_food_neon = true;
      // The little foods' village for a background, legs on every snake, and what is left of the dead.
      for (int m = 0; m < 2; m++) {
        s->village[m] = true;
        s->modes[m].show_background = true;
        s->gore[m] = true;
        s->limbs[m] = true;
      }
      s->limb_style[0] = LIMB_FEET;
      s->limb_style[1] = LIMB_ANT;
      break;
    case PRESET_NTL:
      // The look of NTL MOD as its author sets it for competitive play: nothing behind the game but black,
      // bright skins without the darker rings, no shadows, no boost glow, and the food as small see-through
      // squares. Scores beside the names, as its Nicks+ shows them.
      s->snake_scores = true;
      for (int m = 0; m < 2; m++) {
        gameplay_mode* mode = &s->modes[m];
        mode->show_background = false;
        mode->show_shadows = false;
        mode->show_boost = false;
        mode->death_effect = false;
        mode->show_accessories = true;
        mode->render_mode = 0;    // textured
        mode->qsm = 7.0f / 6;     // its rings are a little further apart
        mode->food_type = FD_SQUARE;
        mode->food_scale = 0.4f;
        mode->uniform_food_color = false;
        mode->food_flicker = false;
        mode->food_float = true;
        s->high_visibility[m] = true;
        s->food_opacity[m] = 0.7f;
        s->village[m] = false;
      }
      s->normal_food_neon = s->assist_food_neon = false;
      break;
    case PRESET_RECORDING:
      // For clips and videos: the full look, steady frames, Gameplay Recording on.
      s->resolution_auto = false;
      s->resolution_scale = 1;
      s->enhanced_visuals = true;
      s->smooth_zoom = true;
      s->vsync = true;
      s->kill_cam = true;
      s->kill_cam_quality = KILL_CAM_HIGH;
      s->kill_cam_fps = 60;
      s->kill_cam_before = 5;
      s->kill_cam_after = 3;
      s->kill_cam_record_laser = false;
      s->kill_cam_record_crosshair = false;
      break;
  }
}

static void preset_path(char* out, size_t size, const char* name) { snprintf(out, size, PRESET_FOLDER "/%s" PRESET_ENDING, name); }
static int by_name(const void* a, const void* b) {
#ifdef _WIN32
  return _stricmp((const char*)a, (const char*)b);
#else
  return strcasecmp((const char*)a, (const char*)b);
#endif
}
static void add_file(const char* file) {
  size_t length = strlen(file), ending = strlen(PRESET_ENDING);
  if (length <= ending || length - ending > PRESET_NAME_LEN || strcmp(file + length - ending, PRESET_ENDING) || own_count == MAX_OWN_PRESETS) return;
  memcpy(own[own_count], file, length - ending);
  own[own_count][length - ending] = 0;
  if (settings_preset_name_valid(own[own_count])) own_count++;
}
// A preset's description, from the start of its file.
static void read_about(const char* name, char* about) {
  char path[160];
  preset_path(path, sizeof(path), name);
  about[0] = 0;
  FILE* file = fopen(path, "rb");
  uint32_t header[2];
  if (file && fread(header, sizeof(header), 1, file) == 1 && header[0] == PRESET_MAGIC && fread(about, 1, PRESET_ABOUT_LEN + 1, file) == PRESET_ABOUT_LEN + 1) about[PRESET_ABOUT_LEN] = 0;
  else about[0] = 0;
  if (file) fclose(file);
}
void settings_presets_refresh(void) {
  if (!surprise_ready) surprise_generate();
  own_count = 0;
  memset(hidden, 0, sizeof(hidden));
  FILE* removed = fopen(PRESET_HIDDEN_FILE, "r");
  if (removed) {
    int which;
    // Default cannot be deleted, whatever the file says.
    while (fscanf(removed, "%d", &which) == 1)
      if (which > PRESET_DEFAULT && which < BUILTIN_PRESETS && which != PRESET_SURPRISE) hidden[which] = true;
    fclose(removed);
  }
  listed_count = 0;
  for (int i = 0; i < BUILTIN_PRESETS; i++)
    if (!hidden[builtin_order[i]]) listed[listed_count++] = builtin_order[i];
#ifdef _WIN32
  WIN32_FIND_DATAA found;
  HANDLE search = FindFirstFileA(PRESET_FOLDER "\\*" PRESET_ENDING, &found);
  if (search != INVALID_HANDLE_VALUE) {
    do {
      if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) add_file(found.cFileName);
    } while (FindNextFileA(search, &found));
    FindClose(search);
  }
#else
  DIR* folder = opendir(PRESET_FOLDER);
  if (folder) {
    for (struct dirent* entry = readdir(folder); entry; entry = readdir(folder)) add_file(entry->d_name);
    closedir(folder);
  }
#endif
  qsort(own, (size_t)own_count, sizeof(own[0]), by_name);
  for (int i = 0; i < own_count; i++) read_about(own[i], own_about[i]);
}
int settings_presets_count(void) {
  if (!listed_count) settings_presets_refresh();
  return listed_count + own_count;
}
bool settings_preset_builtin(int index) { return index >= 0 && index < listed_count; }
// The newest of them that is still listed.
const char* settings_presets_new_key(void) { return !hidden[PRESET_NTL] ? "PRESET_NTL" : hidden[PRESET_LOL] ? NULL : "PRESET_SLITHER_LOL"; }
const char* settings_preset_new_key(int index) { return !settings_preset_builtin(index) ? NULL : listed[index] == PRESET_LOL ? "PRESET_SLITHER_LOL" : listed[index] == PRESET_NTL ? "PRESET_NTL" : NULL; }
bool settings_preset_deletable(int index) { return index >= 0 && index < settings_presets_count() && !(settings_preset_builtin(index) && (listed[index] == PRESET_DEFAULT || listed[index] == PRESET_SURPRISE)); }
const char* settings_preset_name(int index) {
  if (settings_preset_builtin(index)) return LocalizeText(builtin_names[listed[index]]);
  return index >= listed_count && index < settings_presets_count() ? own[index - listed_count] : "";
}
const char* settings_preset_hint(int index) {
  if (settings_preset_builtin(index)) return LocalizeText(builtin_hints[listed[index]]);
  return index >= listed_count && index < settings_presets_count() && own_about[index - listed_count][0] ? own_about[index - listed_count] : NULL;
}

bool settings_preset_name_valid(const char* name) {
  size_t length = strlen(name);
  if (!length || length > PRESET_NAME_LEN || name[0] == ' ' || name[length - 1] == ' ') return false;
  for (size_t i = 0; i < length; i++)
    if (!isalnum((unsigned char)name[i]) && !strchr(" -_", name[i])) return false;
  // The names of the game's own presets that are listed are taken; one that was deleted frees its name.
  for (int i = 0; i < BUILTIN_PRESETS; i++)
    if (!hidden[i] && !by_name(name, LocalizeText(builtin_names[i]))) return false;
  return true;
}
bool settings_preset_exists(const char* name) {
  for (int i = 0; i < own_count; i++)
    if (!by_name(name, own[i])) return true;
  return false;
}

static bool preset_apply(int index, user_settings* settings, bool consume) {
  if (!settings || index < 0 || index >= settings_presets_count()) return false;
  user_settings* loaded = malloc(sizeof(*loaded));
  if (!loaded) return false;
  bool ok = false;
  if (settings_preset_builtin(index)) {
    // As Reset does it: over the present settings, so what the defaults do not name stays as it is.
    *loaded = *settings;
    if (listed[index] == PRESET_SURPRISE) {
      if (!surprise_ready) surprise_generate();
      *loaded = surprise;
    } else builtin(listed[index], loaded);
    keep_personal(loaded, settings, true);
    ok = true;
  } else if (index < settings_presets_count()) {
    char path[160];
    preset_path(path, sizeof(path), own[index - listed_count]);
    FILE* file = fopen(path, "rb");
    uint32_t header[2];
    char about[PRESET_ABOUT_LEN + 1];
    if (file && fread(header, sizeof(header), 1, file) == 1 && header[1] >= 64 &&
        (header[0] == PRESET_MAGIC_OLD || (header[0] == PRESET_MAGIC && fread(about, sizeof(about), 1, file) == 1))) {
      // A preset saved by an older version is shorter: the settings added since keep their present values.
      *loaded = *settings;
      size_t stored = header[1] < sizeof(*loaded) ? header[1] : sizeof(*loaded);
      ok = fread(loaded, 1, stored, file) == stored;
      keep_personal(loaded, settings, false);
      // What a hotkey switched on while the preset was saved is not part of it.
      loaded->hide_ui_hotkey.mode = HIDE_UI_NOTHING;
      loaded->hide_ui_hotkey.active = loaded->team_menu_hotkey.active = loaded->save_that_hotkey.active = loaded->clone_skin_hotkey.active = loaded->record_hotkey.active = loaded->interaction_hotkey.active = false;
      for(int a=0;a<GAME_ACTION_COUNT;a++)loaded->game_actions[a].active=false;
    }
    if (file) fclose(file);
  }
  if (ok) *settings = *loaded;
  if (ok && consume && settings_preset_builtin(index) && listed[index] == PRESET_SURPRISE) surprise_generate();
  free(loaded);
  return ok;
}
bool settings_preset_load(int index, user_settings* settings) { return preset_apply(index, settings, true); }
bool settings_preset_preview(int index, user_settings* settings) { return preset_apply(index, settings, false); }
bool settings_preset_save(const char* name, const char* description, const user_settings* settings) {
  if (!settings_preset_name_valid(name)) return false;
  make_folders();
  // Saved again under a name that differs only in its capitals: the same file, the name as now typed.
  for (int i = 0; i < own_count; i++)
    if (!by_name(name, own[i]) && strcmp(name, own[i])) {
      char old[160];
      preset_path(old, sizeof(old), own[i]);
      remove(old);
    }
  char path[160];
  preset_path(path, sizeof(path), name);
  FILE* file = fopen(path, "wb");
  if (!file) return false;
  uint32_t header[2] = {PRESET_MAGIC, (uint32_t)sizeof(*settings)};
  char about[PRESET_ABOUT_LEN + 1] = {0};
  snprintf(about, sizeof(about), "%s", description ? description : "");
  bool ok = fwrite(header, sizeof(header), 1, file) == 1 && fwrite(about, sizeof(about), 1, file) == 1 && fwrite(settings, sizeof(*settings), 1, file) == 1;
  if (fclose(file) != 0) ok = false;
  if (!ok) remove(path);
  settings_presets_refresh();
  return ok;
}
bool settings_preset_delete(int index) {
  if (!settings_preset_deletable(index)) return false;
  bool ok;
  if (settings_preset_builtin(index)) {
    // One of the game's own is not a file: it is noted as removed and no longer listed.
    make_folders();
    hidden[listed[index]] = true;
    FILE* removed = fopen(PRESET_HIDDEN_FILE, "w");
    ok = removed != NULL;
    for (int i = 0; removed && i < BUILTIN_PRESETS; i++)
      if (hidden[i]) fprintf(removed, "%d\n", i);
    if (removed) fclose(removed);
  } else {
    char path[160];
    preset_path(path, sizeof(path), own[index - listed_count]);
    ok = remove(path) == 0;
  }
  settings_presets_refresh();
  return ok;
}

bool settings_preset_shareable(int index, user_settings* out) {
  if (index < 0 || index >= settings_presets_count() || settings_preset_builtin(index)) return false;
  user_settings defaults;
  user_settings_default(&defaults);
  *out = defaults;
  if (!settings_preset_preview(index, out)) return false;
  // What preset_apply keeps is already the defaults'; the window and screen are this computer's too.
  keep_personal(out, &defaults, false);
  out->resolution_auto = defaults.resolution_auto;
  out->resolution_scale = defaults.resolution_scale;
  return true;
}
void settings_preset_from_shared(const user_settings* shared, const user_settings* current, user_settings* out) {
  *out = *shared;
  keep_personal(out, current, false);
  out->resolution_auto = current->resolution_auto;
  out->resolution_scale = current->resolution_scale;
  out->hide_ui_hotkey.mode = HIDE_UI_NOTHING;
  out->hide_ui_hotkey.active = out->team_menu_hotkey.active = out->save_that_hotkey.active = out->clone_skin_hotkey.active = out->record_hotkey.active = out->interaction_hotkey.active = false;
  for (int a = 0; a < GAME_ACTION_COUNT; a++) out->game_actions[a].active = false;
  user_settings_repair(out);
}
bool settings_preset_import(const char* name, const user_settings* shared, const user_settings* current, char* saved_as, size_t saved_size) {
  char base[PRESET_NAME_LEN + 1], tried[PRESET_NAME_LEN + 1];
  size_t n = 0;
  for (const char* c = name ? name : ""; *c && n < PRESET_NAME_LEN - 5; c++)
    if ((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == ' ' || *c == '-' || *c == '_') base[n++] = *c;
  base[n] = 0;
  while (n && base[n - 1] == ' ') base[--n] = 0;
  if (!n) snprintf(base, sizeof(base), "Shared");
  snprintf(tried, sizeof(tried), "%s", base);
  for (int k = 2; (settings_preset_exists(tried) || !settings_preset_name_valid(tried)) && k < 100; k++) snprintf(tried, sizeof(tried), "%s %d", base, k);
  if (!settings_preset_name_valid(tried) || settings_preset_exists(tried)) return false;
  user_settings* ready = malloc(sizeof(*ready));
  if (!ready) return false;
  settings_preset_from_shared(shared, current, ready);
  bool ok = settings_preset_save(tried, "", ready);
  free(ready);
  if (ok && saved_as) snprintf(saved_as, saved_size, "%s", tried);
  return ok;
}
