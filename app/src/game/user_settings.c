/*
 * File:   app/src/game/user_settings.c
 * Original author: for-loop9
 * Modified by: Vinc1047
 * Added:  2026-01-25
 * Last Edited by: Vinc1047 [2026-12-07]
 *
 * Notes:
 *  - player settings, loaded and saved; save_that_seconds goes up to 320 (VIP level reach)
 *  - no user.dat yet = fresh install: writes the "#fresh" line of settings-seen.cfg (no New bubbles for new players)
 */
#include "user_settings.h"
#include "../network/server_address.h"

#include <string.h>
#include <stddef.h>
#include <thermite.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

// Off, high quality at 30 frames a second, three seconds before a kill and
// three after, kills from a score of 6000, and the clips of a game offered
// for saving when it ends.
// Save That on C (the last 15 seconds), Hide UI on U, Clan Signals on X.
static void user_settings_extra_hotkeys_default(user_settings* usr_settings) {
  usr_settings->save_that_hotkey = (hotkey){GLFW_KEY_C, false, 0, "Save That"};
  usr_settings->save_that_seconds = 15;
  usr_settings->hide_ui_hotkey = (hotkey){GLFW_KEY_UNKNOWN, false, 0, ""};
  usr_settings->team_menu_hotkey = (hotkey){GLFW_KEY_X, false, 0, "Clan Signals"};
  usr_settings->extra_hotkeys_signature = 0x484b5831;
}
// Clone Skin on O.
static void user_settings_clone_hotkey_default(user_settings* usr_settings) {
  usr_settings->clone_skin_hotkey = (hotkey){GLFW_KEY_O, false, 0, "Clone Skin"};
  usr_settings->clone_hotkey_signature = 0x434c4e31;
}
// Recording on V, or on the first letter no other hotkey holds.
static void user_settings_record_hotkey_default(user_settings* usr_settings) {
  int key = GLFW_KEY_V;
  for (int tried = 0; tried < 26; tried++) {
    bool used = key == GLFW_KEY_M || key == GLFW_KEY_N || key == usr_settings->head_marker_hotkey.key || key == usr_settings->chat_hotkey.key ||
                key == usr_settings->save_that_hotkey.key || key == usr_settings->team_menu_hotkey.key ||
                key == usr_settings->clone_skin_hotkey.key;
    for (int i = 0; i < NUM_HOTKEYS; i++) used = used || key == usr_settings->hotkeys[i].key;
    if(usr_settings->game_actions_signature==GAME_ACTIONS_SIGNATURE)for(int a=0;a<GAME_ACTION_COUNT;a++)used|=usr_settings->game_actions[a].key==key;
    if (!used) break;
    key = key == GLFW_KEY_Z ? GLFW_KEY_A : key + 1;
  }
  usr_settings->record_hotkey = (hotkey){key, false, 0, "Recording"};
  usr_settings->record_hotkey_signature = 0x52454331;
}
static void user_settings_reverse_hotkey_default(user_settings* s){
 int key=GLFW_KEY_B;
 for(int tried=0;tried<26;tried++){
  bool used=key==GLFW_KEY_M||key==GLFW_KEY_N;
  hotkey* extra[]={&s->head_marker_hotkey,&s->chat_hotkey,&s->save_that_hotkey,&s->team_menu_hotkey,&s->clone_skin_hotkey,&s->record_hotkey};
  for(int i=0;i<NUM_HOTKEYS;i++)used|=s->hotkeys[i].key==key;
  for(int i=0;i<6;i++)used|=extra[i]->key==key;
  used|=user_settings_binding_used(s,&s->reverse_steering_hotkey,key);
  if(!used)break;key=key==GLFW_KEY_Z?GLFW_KEY_A:key+1;
 }
 s->reverse_steering_hotkey=(hotkey){key,false,0,"Reverse Steering"};
 s->reverse_hotkey_signature=REVERSE_HOTKEY_SIGNATURE;
}
static void user_settings_interaction_default(user_settings* s) {
  int key = GLFW_KEY_P;
  while (user_settings_binding_used(s, &s->interaction_hotkey, key)) {
    if (++key > GLFW_KEY_Z) { key = GLFW_KEY_UNKNOWN; break; }
  }
  s->interaction_hotkey = (hotkey){key, false, 0, "Interaction"};
  for (int i = 0; i < INTERACTION_SLOTS; i++) s->interaction_slots[i] = (uint8_t)(i + 1);
  s->interaction_style = INTERACTION_GRID;
  s->interaction_signature = INTERACTION_SIGNATURE;
}

static void user_settings_kill_cam_default(user_settings* usr_settings) {
  usr_settings->kill_cam = false;
  usr_settings->kill_cam_quality = KILL_CAM_HIGH;
  usr_settings->kill_cam_min_score = 6000;
  usr_settings->kill_cam_before = 3;
  usr_settings->kill_cam_after = 3;
  usr_settings->kill_cam_save_all = false;
  usr_settings->kill_cam_popup = true;
  usr_settings->kill_cam_signature = 0x4b434d31;
  usr_settings->kill_cam_fps = 30;
  usr_settings->kill_cam_invalid_kills = false;
  usr_settings->kill_cam_invalid_signature = 0x4b434932;
  usr_settings->kill_cam_record_laser = usr_settings->kill_cam_record_crosshair = true;
  usr_settings->kill_cam_overlay_signature = 0x4b434f31;
}

void user_settings_reverse_steering_default(user_settings* usr_settings) {
  usr_settings->reverse_legacy_normal = usr_settings->reverse_legacy_assist = false;
  usr_settings->reverse_public_signature = REVERSE_PUBLIC_SIGNATURE;
  usr_settings->reverse_enabled = true;
  usr_settings->reverse_interval_ms = 120;
  usr_settings->reverse_behind_angle = 30;
  usr_settings->reverse_engage_angle = 20;
  usr_settings->reverse_steering_signature = REVERSE_STEERING_SIGNATURE;
  usr_settings->reverse_pattern = REVERSE_SIDE_TO_SIDE;
  usr_settings->reverse_spin_ms = 200;
  usr_settings->reverse_spin_steps = 4;
  usr_settings->reverse_spin_direction = REVERSE_SPIN_ALTERNATE;
  usr_settings->reverse_spin_signature = REVERSE_SPIN_SIGNATURE;
}
// What Cosmetic Fun gained after the mouth and the emotions, as it is before the player changes it.
void user_settings_fun_default(user_settings* usr_settings) {
  for (int i = 0; i < 2; i++) {
    usr_settings->village[i] = false;
    usr_settings->gore[i] = false;
    usr_settings->gore_splatter[i] = usr_settings->gore_decals[i] = usr_settings->gore_skeletons[i] = true;
    usr_settings->gore_fade[i] = 12;
    usr_settings->limbs[i] = false;
    usr_settings->limb_style[i] = LIMB_FEET;
    usr_settings->limb_pairs[i] = 12;
    usr_settings->limb_spacing[i] = 3;
    usr_settings->limb_size[i] = .69f;
    usr_settings->limb_speed[i] = 1.56f;
  }
  usr_settings->fun_signature = FUN_SIGNATURE;
}

void user_settings_race_tuning_default(user_settings* usr_settings) {
  usr_settings->race_tuning_signature = RACE_TUNING_SIGNATURE;
  usr_settings->race_level = 0.3f;
  usr_settings->race_kill_reach = 1;
  usr_settings->race_death_reach = 1;
  usr_settings->race_head_share = 0.75f;
  usr_settings->race_margin = 0;
}

void user_settings_head_marker_features_default(user_settings* usr_settings) {
  usr_settings->head_marker_features_signature = HEAD_MARKER_FEATURES_SIGNATURE;
  usr_settings->race_detection = true;
  usr_settings->race_hints = true;
  usr_settings->race_reach_along = 3;
  usr_settings->race_reach_side = 1.2f;
  user_settings_race_tuning_default(usr_settings);
  usr_settings->danger_hints_signature = DANGER_HINTS_SIGNATURE;
  usr_settings->danger_hints = true;
}

// Whether a mode's boost effect took each segment's colour before Boost Segment Colours: Neon Glow Full always did, and
// Normal and Simple did in every render mode but the second; the rest took the first segment's.
bool user_settings_boost_colors_were(const gameplay_mode* mode) { return mode->boost_type == 3 || (mode->boost_type < 2 && mode->render_mode != 2); }
void user_settings_default(user_settings* usr_settings) {
  // Set first: the rest of the defaults below leave them alone.
  usr_settings->signal_menu_signature = SIGNAL_MENU_SIGNATURE;
  usr_settings->signal_menu_style = SIGNAL_MENU_LIST;
  usr_settings->marker_icon_signature = MARKER_ICON_SIGNATURE;
  usr_settings->marker_icon_percent = MARKER_ICON_DEFAULT;
  usr_settings->reward_fx_signature = 0x52465831;
  usr_settings->reward_fx = true;
  usr_settings->inventory_unmuted = false;
  usr_settings->touch_signature = TOUCH_SIGNATURE;
  usr_settings->touch_steer = TOUCH_STEER_FIXED;
  usr_settings->touch_size = 1;
  usr_settings->touch_boost = TOUCH_BOOST_RIGHT;
  usr_settings->touch_zoom = TOUCH_ZOOM_BOTH;
  usr_settings->touch_opacity = 60;
  usr_settings->touch_zoom_in_place[0] = usr_settings->touch_zoom_in_place[1] = -1;
  memset(usr_settings->touch_buttons, 0, sizeof(usr_settings->touch_buttons));
#ifdef __ANDROID__
  usr_settings->mobile_social_button_scale = MOBILE_SOCIAL_BUTTON_SCALE_DEFAULT;
#endif
  usr_settings->touch_place_signature = TOUCH_PLACE_SIGNATURE;
  for (int i = 0; i < TOUCH_PLACES; i++) usr_settings->touch_place[i][0] = usr_settings->touch_place[i][1] = -1;
  usr_settings->touch_laser[0] = usr_settings->touch_laser[1] = true;
  usr_settings->game_actions_signature=0;
  user_settings_radar_default(usr_settings);
 usr_settings->singleplayer_signature=0x53504c31;usr_settings->singleplayer_bots=16;usr_settings->singleplayer_smartness=1;usr_settings->singleplayer_skip_setup=false;
  usr_settings->food_hide_signature=FOOD_HIDE_SIGNATURE;usr_settings->hide_food[0]=usr_settings->hide_food[1]=HIDE_FOOD_OFF;
  usr_settings->mobile_header_signature=MOBILE_HEADER_SIGNATURE;usr_settings->simulate_mobile_header=false;
  usr_settings->connect_flow_signature=CONNECT_FLOW_SIGNATURE;usr_settings->experimental_connect_flow=false;usr_settings->connect_last_v6=true;
  usr_settings->play_mode=0;usr_settings->play_mode_signature=0x504c5931;
  usr_settings->classic_look_signature=CLASSIC_LOOK_SIGNATURE;usr_settings->classic_look[0]=usr_settings->classic_look[1]=false;
  usr_settings->smooth_skin_signature=SMOOTH_SKIN_SIGNATURE;usr_settings->smooth_skin[0]=usr_settings->smooth_skin[1]=false;
  usr_settings->ai_training_enabled=false;usr_settings->ai_style=0;
  usr_settings->ai_keep_signature=AI_KEEP_SIGNATURE;usr_settings->ai_keep_prompt=true;usr_settings->ai_keep_style=0;
  usr_settings->ui_font_size = FONT_SIZE_SMALL;
  usr_settings->lb_font_size = FONT_SIZE_REGULAR;
  usr_settings->snake_names_font_size = FONT_SIZE_REGULAR;
  usr_settings->stats_font_size = FONT_SIZE_REGULAR;

  strcpy(usr_settings->version, SETTINGS_VERSION);

  usr_settings->bd_color[0] = 1;
  usr_settings->bd_color[1] = 0.25f;
  usr_settings->bd_color[2] = 0.25f;
  usr_settings->laser_color[0] = 0.5f;
  usr_settings->laser_color[1] = 1;
  usr_settings->laser_color[2] = 0.5f;
  usr_settings->laser_color[3] = 1;
  usr_settings->laser_thickness = 2;
  usr_settings->cursor_size = 48;
  usr_settings->minimap_size = 300;
  usr_settings->zoom_step = 0.1f;
  usr_settings->resolution_auto = true;
  usr_settings->resolution_scale = 1.0f;
  usr_settings->skin_transparency = 1.0f;
  usr_settings->ui_update_rate_ms = 1000;
  usr_settings->top_score = 0;
  usr_settings->top_kills = 0;
  usr_settings->total_kills = 0;
  usr_settings->total_play_time = 0;
  usr_settings->friend_count = 0;
  memset(usr_settings->friends, 0, sizeof(usr_settings->friends));
  for (int i = 0; i < MAX_FRIENDS; i++)
    usr_settings->friend_enabled[i] = true;
  memset(usr_settings->friend_case_sensitive, 0,
         sizeof(usr_settings->friend_case_sensitive));
  memset(usr_settings->friend_wildcard, 0,
         sizeof(usr_settings->friend_wildcard));
  strcpy(usr_settings->last_connection_status, "Ready!");
  usr_settings->last_connection_intentional = true;
  usr_settings->normal_skin_transparency = 1.0f;
  usr_settings->assist_skin_transparency = 1.0f;
  usr_settings->normal_transparency_mode = 0;
  usr_settings->assist_transparency_mode = 0;
  usr_settings->bot_detection = false;
  usr_settings->uniform_nick_color = false;
  usr_settings->uniform_nick_color_value[0] = 1.0f;
  usr_settings->uniform_nick_color_value[1] = 1.0f;
  usr_settings->uniform_nick_color_value[2] = 1.0f;
  usr_settings->enemy_count = 0;
  memset(usr_settings->enemies, 0, sizeof(usr_settings->enemies));
  for (int i = 0; i < MAX_FRIENDS; i++) usr_settings->enemy_enabled[i] = true;
  memset(usr_settings->enemy_case_sensitive, 0,
         sizeof(usr_settings->enemy_case_sensitive));
  memset(usr_settings->enemy_wildcard, 0,
         sizeof(usr_settings->enemy_wildcard));
  usr_settings->head_marker = false;
  usr_settings->head_marker_hotkey = (hotkey){GLFW_KEY_G, false, 0, "Head marker"};
  usr_settings->enter_bot_in_chat = false;
  usr_settings->chat_hotkey = (hotkey){GLFW_KEY_I, false, 0, "Chats"};
  usr_settings->leaderboard_heading[0] = 0;
  usr_settings->global_online_indicators = false;
  usr_settings->chat_country_flags = true;
  usr_settings->chat_sound_muted = false;
  usr_settings->chat_effects = true;
  usr_settings->chat_effects_reduce = false;
  usr_settings->chat_censor = true;
  usr_settings->chat_censor_signature = 0x43454e31;
  usr_settings->chat_effects_signature = 0x43465832;
  usr_settings->sound_prefs_signature = 0x534e4431;
  usr_settings->profile_settings_seen = false;
  usr_settings->enhanced_visuals = true;
  usr_settings->preview_eyes = true;
  usr_settings->preview_eyes_signature = 0x45594531;
  usr_settings->game_default_background_signature=0x47444231;
  usr_settings->game_default_background=true;
  user_settings_kill_cam_default(usr_settings);
  user_settings_extra_hotkeys_default(usr_settings);
  user_settings_clone_hotkey_default(usr_settings);
  usr_settings->visual_prefs_signature = 0x56495331;
  usr_settings->normal_snake_spine = usr_settings->assist_snake_spine = false;
  usr_settings->normal_spine_targets = usr_settings->assist_spine_targets = SNAKE_SPINE_EVERYONE;
  usr_settings->spine_color_signature=0x53504331;for(int c=0;c<3;c++)usr_settings->normal_spine_color[c]=usr_settings->assist_spine_color[c]=1;
  usr_settings->spine_prefs_signature = 0x53504e32;
  user_settings_reverse_steering_default(usr_settings);
  usr_settings->social_prefs_signature = 0x53505231;
  usr_settings->menu_background[0] = 25 / 255.f;
  usr_settings->menu_background[1] = 31 / 255.f;
  usr_settings->menu_background[2] = 38 / 255.f;
  usr_settings->custom_menu_background = true;
  usr_settings->menu_background_image = false;
  usr_settings->menu_background_revision = 0;
  usr_settings->menu_background_signature = 0x494d4731;
  usr_settings->menu_fx_signature = MENU_FX_SIGNATURE;background_fx_menu_default(&usr_settings->menu_fx);
  usr_settings->menu_blob_signature = MENU_BLOB_SIGNATURE;background_blob_menu_default(&usr_settings->menu_blob);
  usr_settings->menu_galaxy_signature = MENU_GALAXY_SIGNATURE;background_galaxy_default(&usr_settings->menu_galaxy);
  usr_settings->menu_smoke_signature = MENU_SMOKE_SIGNATURE;background_smoke_default(&usr_settings->menu_smoke);
  usr_settings->game_galaxy_signature = GAME_GALAXY_SIGNATURE;background_game_galaxy_default(&usr_settings->game_galaxy);
  usr_settings->game_background[0]=81/255.f;usr_settings->game_background[1]=106/255.f;usr_settings->game_background[2]=131/255.f;usr_settings->custom_game_background=true;usr_settings->game_background_image=false;usr_settings->game_background_revision=0;usr_settings->game_background_signature=0x47424731;
  usr_settings->game_background_scale=4;
  for(int i=0;i<3;i++)usr_settings->normal_segment_color[i]=usr_settings->assist_segment_color[i]=1;usr_settings->segment_color_signature=0x53474331;
  usr_settings->recent_name_count = 0;
  memset(usr_settings->recent_names, 0, sizeof(usr_settings->recent_names));
  usr_settings->snake_scores = true;
  usr_settings->restart_rc = false;
  usr_settings->quit_mc = false;
  usr_settings->smooth_zoom = false;
  usr_settings->disable_zoom = false;
  usr_settings->zoom_signature = 0x5a4f4d31;
  usr_settings->vsync = false;
  usr_settings->instant_restart = false;
  usr_settings->bot_radius_mult = 20;
  usr_settings->bot_follow_circle_score = 2000;

  usr_settings->food_rotation_signature=FOOD_ROTATION_SIGNATURE;
  usr_settings->food_rotation[0]=usr_settings->food_rotation[1]=false;

  // normal mode
  usr_settings->modes[0].food_flicker = true;
  usr_settings->normal_food_neon = usr_settings->assist_food_neon = false;
  usr_settings->food_neon_signature = FOOD_NEON_SIGNATURE;
 user_settings_steering_default(usr_settings);
 user_settings_map_center_default(usr_settings);
 usr_settings->food_brightness_signature=FOOD_BRIGHTNESS_SIGNATURE;
 usr_settings->food_brightness[0]=usr_settings->food_brightness[1]=FOOD_BRIGHTNESS_DEFAULT;
  for (int i = 0; i < 2; i++) { usr_settings->high_visibility[i] = false; usr_settings->food_opacity[i] = 1; }
  usr_settings->snake_tags_signature = SNAKE_TAGS_SIGNATURE;
  usr_settings->show_snake_tags[0] = usr_settings->show_snake_tags[1] = true;
  for (int i = 0; i < 2; i++) { usr_settings->boost_pulse_interval[i] = BOOST_PULSE_DEFAULT; usr_settings->food_flicker_interval[i] = FOOD_FLICKER_DEFAULT; }
  usr_settings->custom_cursor_signature=0x43555331;usr_settings->custom_cursor_revision=0;usr_settings->use_custom_cursor=false;usr_settings->custom_cursor_kind=0;usr_settings->custom_cursor_size=32;usr_settings->custom_cursor_hot_x=usr_settings->custom_cursor_hot_y=0;
  usr_settings->cursor_signature=0x43555231;usr_settings->recording_capture_cursor=false;usr_settings->custom_cursor_color=false;for(int c=0;c<3;c++)usr_settings->cursor_color[c]=1;
  usr_settings->recording_nick_signature = RECORDING_NICK_SIGNATURE;
  usr_settings->recording_skin_signature = RECORDING_SKIN_SIGNATURE;
  usr_settings->recording_custom_skin = false;
  usr_settings->recording_skin_name[0] = usr_settings->recording_skin_code[0] = 0;
  usr_settings->recording_skin_default=-1;usr_settings->recording_skin_accessory=NO_ACCESSORY;
  usr_settings->recording_custom_nick = false;
  usr_settings->food_color_range_signature = FOOD_COLOR_RANGE_SIGNATURE;
  for (int i = 0; i < 2; i++) food_color_range_default(&usr_settings->food_colors[i]);
  snprintf(usr_settings->recording_nick, sizeof(usr_settings->recording_nick), "Player");
  usr_settings->effect_timing_signature = EFFECT_TIMING_SIGNATURE;
  usr_settings->clarity_signature = CLARITY_SIGNATURE;
  usr_settings->ranker_min_score = RANKER_SCORE_DEFAULT;
  usr_settings->head_marker_style_signature = HEAD_MARKER_STYLE_SIGNATURE;
  usr_settings->head_marker_style = HEAD_MARKER_NORMAL;
  user_settings_head_marker_features_default(usr_settings);
  for (int i = 0; i < 2; i++) { usr_settings->mouth[i] = false; usr_settings->mouth_shape[i] = MOUTH_SMILE; usr_settings->mouth_chew_speed[i] = 1.3f; usr_settings->mouth_scale[i] = 1.75f; usr_settings->mouth_forward[i] = 1.6f; usr_settings->mouth_sideways[i] = 0; }
  usr_settings->mouth_signature = MOUTH_SIGNATURE;
  for (int i = 0; i < 2; i++) { usr_settings->emotions[i] = false; usr_settings->emotion_mask[i] = (1 << EMOTIONS) - 1; }
  usr_settings->emotion_signature = EMOTION_SIGNATURE;
  for (int i = 0; i < 2; i++) { usr_settings->brow_forward[i] = 0; usr_settings->brow_thickness[i] = 1; }
  user_settings_fun_default(usr_settings);
  usr_settings->modes[0].food_float = true;
  usr_settings->modes[0].uniform_food_color = false;
  usr_settings->modes[0].food_type = 0;
  usr_settings->modes[0].food_scale = 1;
  usr_settings->modes[0].food_color[0] = 1;
  usr_settings->modes[0].food_color[1] = 1;
  usr_settings->modes[0].food_color[2] = 1;
  usr_settings->modes[0].boost_type = 0;
  usr_settings->modes[0].qsm = 1;
  usr_settings->modes[0].bg_scale = 599 / 4096.0f;
  usr_settings->modes[0].boost_strength = 1;
  usr_settings->modes[0].show_crosshair = false;
#ifdef __ANDROID__
  usr_settings->modes[0].show_crosshair = true; // no mouse pointer to aim with on a phone
#endif
  usr_settings->modes[0].show_boost = true;
  usr_settings->modes[0].show_shadows = true;
  usr_settings->modes[0].show_background = true;
  usr_settings->modes[0].show_accessories = true;
  usr_settings->modes[0].death_effect = true;
  usr_settings->modes[0].player_names_outline = false;
  usr_settings->modes[0].render_mode = 0;
  usr_settings->modes[0].const_food_scale = false;

  // assist mode
  usr_settings->modes[1].food_flicker = false;
  usr_settings->modes[1].food_float = false;
  usr_settings->modes[1].uniform_food_color = true;
  usr_settings->modes[1].food_type = 1;
  usr_settings->modes[1].food_scale = 1;
  usr_settings->modes[1].food_color[0] = 0.7f;
  usr_settings->modes[1].food_color[1] = 0.7f;
  usr_settings->modes[1].food_color[2] = 0.7f;
  usr_settings->modes[1].boost_type = 1;
  usr_settings->modes[1].qsm = 1;
  usr_settings->modes[1].bg_scale = 599 / 4096.0f;
  usr_settings->modes[1].boost_strength = 1;
  usr_settings->modes[1].show_crosshair = true;
  usr_settings->modes[1].show_boost = false;
  usr_settings->modes[1].show_shadows = true;
  usr_settings->modes[1].show_background = false;
  usr_settings->modes[1].show_accessories = false;
  usr_settings->modes[1].death_effect = false;
  usr_settings->modes[1].player_names_outline = true;
  usr_settings->modes[1].render_mode = 1;
  usr_settings->modes[1].const_food_scale = false;

  usr_settings->hotkeys[HOTKEY_HUD] = (hotkey){GLFW_KEY_H, true, 0, "HUD"};
  usr_settings->hotkeys[HOTKEY_SHOW_NAMES] =
      (hotkey){GLFW_KEY_Q, true, 0, "Show names"};
  usr_settings->hotkeys[HOTKEY_BIG_FOOD] =
      (hotkey){GLFW_KEY_W, false, 0, "Big food"};
  usr_settings->hotkeys[HOTKEY_ASSIST] =
      (hotkey){GLFW_KEY_R, false, 1, "Assist"};
  usr_settings->hotkeys[HOTKEY_BOT] =
      (hotkey){GLFW_KEY_T, false, 0, "Bot"};
  usr_settings->hotkeys[HOTKEY_MENU] =
      (hotkey){GLFW_KEY_Z, true, 0, "Hotkey menu"};
  usr_settings->hotkeys[HOTKEY_RESTART] =
      (hotkey){GLFW_KEY_0, false, 1, "Restart"};
  usr_settings->hotkeys[HOTKEY_QUIT] = (hotkey){GLFW_KEY_9, false, 1, "Quit"};
  // Last: it looks at the keys the others hold.
  user_settings_record_hotkey_default(usr_settings);
  user_settings_reverse_hotkey_default(usr_settings);
  user_settings_interaction_default(usr_settings);
  user_settings_game_actions_default(usr_settings);
  // As the effects always were with these modes' boost and render mode.
  for (int i = 0; i < 2; i++) usr_settings->boost_segment_colors[i] = user_settings_boost_colors_were(&usr_settings->modes[i]);
}

void write_default_settings(user_settings* usr_settings) {
  user_settings_default(usr_settings);
  save_user_settings(usr_settings);
}

// The checks every settings file goes through after it is read: values out of range, fields older files lack (by their
// signatures) and what is only valid with another setting. bytes_read: how much of the struct the file had.
static void settings_repair(user_settings* usr_settings,size_t bytes_read) {
#ifdef __ANDROID__
  if (bytes_read < offsetof(user_settings, mobile_social_button_scale) + sizeof(usr_settings->mobile_social_button_scale) ||
      usr_settings->mobile_social_button_scale < 100 || usr_settings->mobile_social_button_scale > 500)
    usr_settings->mobile_social_button_scale = MOBILE_SOCIAL_BUTTON_SCALE_DEFAULT;
  if (bytes_read < offsetof(user_settings, mobile_refresh_custom) + sizeof(usr_settings->mobile_refresh_custom) ||
      !(usr_settings->mobile_refresh_rate >= 1 && usr_settings->mobile_refresh_rate <= 1000)) {
    usr_settings->mobile_refresh_rate = 0;
    usr_settings->mobile_refresh_custom = false;
  }
#endif
  user_settings_steering_validate(usr_settings);
  if(usr_settings->food_hide_signature!=FOOD_HIDE_SIGNATURE)usr_settings->hide_food[0]=usr_settings->hide_food[1]=HIDE_FOOD_OFF;
  for(int i=0;i<2;i++)if(usr_settings->hide_food[i]<0||usr_settings->hide_food[i]>=HIDE_FOOD_OPTIONS)usr_settings->hide_food[i]=HIDE_FOOD_OFF;
  usr_settings->food_hide_signature=FOOD_HIDE_SIGNATURE;
  {unsigned char raw=0;memcpy(&raw,&usr_settings->simulate_mobile_header,1);usr_settings->simulate_mobile_header=usr_settings->mobile_header_signature==MOBILE_HEADER_SIGNATURE&&raw==1;usr_settings->mobile_header_signature=MOBILE_HEADER_SIGNATURE;}
  if(usr_settings->singleplayer_signature!=0x53504c31){usr_settings->singleplayer_bots=16;usr_settings->singleplayer_smartness=1;}usr_settings->singleplayer_signature=0x53504c31;usr_settings->singleplayer_bots=GLM_MAX(1,GLM_MIN(515,usr_settings->singleplayer_bots));usr_settings->singleplayer_smartness=GLM_MAX(0,GLM_MIN(2,usr_settings->singleplayer_smartness));
  {unsigned char raw=0;memcpy(&raw,&usr_settings->singleplayer_skip_setup,1);usr_settings->singleplayer_skip_setup=raw==1;}
  {unsigned char flow=0,v6=1;if(usr_settings->connect_flow_signature==CONNECT_FLOW_SIGNATURE){memcpy(&flow,&usr_settings->experimental_connect_flow,1);memcpy(&v6,&usr_settings->connect_last_v6,1);}
   usr_settings->experimental_connect_flow=flow==1;usr_settings->connect_last_v6=v6!=0;usr_settings->connect_flow_signature=CONNECT_FLOW_SIGNATURE;}
  if(usr_settings->play_mode_signature!=0x504c5931)usr_settings->play_mode=usr_settings->incognito?1:0;
  if(usr_settings->play_mode<0||usr_settings->play_mode>5)usr_settings->play_mode=0;
  if(usr_settings->ai_style<0||usr_settings->ai_style>4)usr_settings->ai_style=0;
  {unsigned char raw=1;if(usr_settings->ai_keep_signature==AI_KEEP_SIGNATURE)memcpy(&raw,&usr_settings->ai_keep_prompt,1);else usr_settings->ai_keep_style=0;
   usr_settings->ai_keep_prompt=raw!=0;if(usr_settings->ai_keep_style<0||usr_settings->ai_keep_style>4)usr_settings->ai_keep_style=0;usr_settings->ai_keep_signature=AI_KEEP_SIGNATURE;}
  usr_settings->play_mode_signature=0x504c5931;
  if(usr_settings->radar_signature!=RADAR_SETTINGS_SIGNATURE||usr_settings->radar_corner<0||usr_settings->radar_corner>4||!(usr_settings->radar_size>=.05f&&usr_settings->radar_size<=.6f)||
     !(usr_settings->radar_x>=0&&usr_settings->radar_x<=1)||!(usr_settings->radar_y>=0&&usr_settings->radar_y<=1)||!(usr_settings->radar_custom_size>=.05f&&usr_settings->radar_custom_size<=.6f))user_settings_radar_default(usr_settings);
  // The dot's colour came later: white in a file from before it (its flag was padding, any byte but 1 is off).
  {unsigned char raw=0;memcpy(&raw,&usr_settings->radar_dot_custom,1);usr_settings->radar_dot_custom=usr_settings->radar_dot_signature==RADAR_DOT_SIGNATURE&&raw==1;
   if(usr_settings->radar_dot_signature!=RADAR_DOT_SIGNATURE)usr_settings->radar_dot[0]=usr_settings->radar_dot[1]=usr_settings->radar_dot[2]=255;usr_settings->radar_dot_signature=RADAR_DOT_SIGNATURE;}
  {unsigned char raw=1;if(usr_settings->radar_arrow_signature==RADAR_ARROW_SIGNATURE)memcpy(&raw,&usr_settings->radar_arrow,1);usr_settings->radar_arrow=raw==1;usr_settings->radar_arrow_signature=RADAR_ARROW_SIGNATURE;}
  if(usr_settings->radar_arrow_size_signature!=RADAR_ARROW_SIZE_SIGNATURE||!(usr_settings->radar_arrow_size>=.1f&&usr_settings->radar_arrow_size<=2)){usr_settings->radar_arrow_size=.43f;usr_settings->radar_arrow_size_signature=RADAR_ARROW_SIZE_SIGNATURE;}
  if(usr_settings->cursor_signature!=0x43555231){usr_settings->recording_capture_cursor=false;usr_settings->custom_cursor_color=false;for(int c=0;c<3;c++)usr_settings->cursor_color[c]=1;}
  usr_settings->cursor_signature=0x43555231;
  if(usr_settings->custom_cursor_signature!=0x43555331){usr_settings->custom_cursor_revision=0;usr_settings->use_custom_cursor=false;usr_settings->custom_cursor_kind=0;usr_settings->custom_cursor_size=32;usr_settings->custom_cursor_hot_x=usr_settings->custom_cursor_hot_y=0;}
  usr_settings->custom_cursor_signature=0x43555331;
  if(usr_settings->custom_cursor_kind<0||usr_settings->custom_cursor_kind>4)usr_settings->custom_cursor_kind=0;
  if(usr_settings->custom_cursor_size<16||usr_settings->custom_cursor_size>128)usr_settings->custom_cursor_size=32;
  if(usr_settings->custom_cursor_hot_x<0||usr_settings->custom_cursor_hot_x>=usr_settings->custom_cursor_size)usr_settings->custom_cursor_hot_x=0;
  if(usr_settings->custom_cursor_hot_y<0||usr_settings->custom_cursor_hot_y>=usr_settings->custom_cursor_size)usr_settings->custom_cursor_hot_y=0;
  for(int c=0;c<3;c++)if(!(usr_settings->cursor_color[c]>=0&&usr_settings->cursor_color[c]<=1))usr_settings->cursor_color[c]=1;
  if(bytes_read<offsetof(user_settings,menu_background_signature)+sizeof(usr_settings->menu_background_signature)||usr_settings->menu_background_signature!=0x494d4731){usr_settings->menu_background_image=false;usr_settings->menu_background_revision=0;usr_settings->menu_background_signature=0x494d4731;}
  // These fields took over former struct padding, so older files hold arbitrary bytes there.
  if(usr_settings->social_prefs_signature!=0x53505231){usr_settings->chat_country_flags=true;usr_settings->profile_settings_seen=false;usr_settings->social_prefs_signature=0x53505231;}
  if(usr_settings->chat_effects_signature!=0x43465832){usr_settings->chat_effects=true;usr_settings->chat_effects_reduce=false;usr_settings->chat_effects_signature=0x43465832;}
  if(bytes_read<offsetof(user_settings,chat_censor_signature)+sizeof(usr_settings->chat_censor_signature)||usr_settings->chat_censor_signature!=0x43454e31){usr_settings->chat_censor=true;usr_settings->chat_censor_signature=0x43454e31;}
  if(usr_settings->sound_prefs_signature!=0x534e4431){usr_settings->chat_sound_muted=false;usr_settings->sound_prefs_signature=0x534e4431;}
  if(usr_settings->visual_prefs_signature!=0x56495331){usr_settings->enhanced_visuals=true;usr_settings->visual_prefs_signature=0x56495331;}
  {bool valid=usr_settings->spine_color_signature==0x53504331;for(int c=0;c<3;c++)if(!isfinite(usr_settings->normal_spine_color[c])||!isfinite(usr_settings->assist_spine_color[c])||usr_settings->normal_spine_color[c]<0||usr_settings->normal_spine_color[c]>1||usr_settings->assist_spine_color[c]<0||usr_settings->assist_spine_color[c]>1)valid=false;if(!valid){for(int c=0;c<3;c++)usr_settings->normal_spine_color[c]=usr_settings->assist_spine_color[c]=1;usr_settings->spine_color_signature=0x53504331;}}
  if(usr_settings->spine_prefs_signature!=0x53504e32||usr_settings->normal_spine_targets<SNAKE_SPINE_ME||usr_settings->normal_spine_targets>SNAKE_SPINE_EVERYONE||usr_settings->assist_spine_targets<SNAKE_SPINE_ME||usr_settings->assist_spine_targets>SNAKE_SPINE_EVERYONE){usr_settings->normal_snake_spine=usr_settings->assist_snake_spine=false;usr_settings->normal_spine_targets=usr_settings->assist_spine_targets=SNAKE_SPINE_EVERYONE;usr_settings->spine_prefs_signature=0x53504e32;}
  if(usr_settings->menu_fx_signature!=MENU_FX_SIGNATURE||!background_fx_valid(&usr_settings->menu_fx)){usr_settings->menu_fx_signature=MENU_FX_SIGNATURE;background_fx_default(&usr_settings->menu_fx);}
  if(usr_settings->menu_galaxy_signature!=MENU_GALAXY_SIGNATURE||!background_galaxy_valid(&usr_settings->menu_galaxy)){usr_settings->menu_galaxy_signature=MENU_GALAXY_SIGNATURE;background_galaxy_default(&usr_settings->menu_galaxy);}
  if(usr_settings->menu_smoke_signature!=MENU_SMOKE_SIGNATURE||!background_smoke_valid(&usr_settings->menu_smoke)){usr_settings->menu_smoke_signature=MENU_SMOKE_SIGNATURE;background_smoke_default(&usr_settings->menu_smoke);}
  if(usr_settings->game_galaxy_signature==GAME_GALAXY_SIGNATURE&&usr_settings->game_galaxy.snake.reach==0)background_smoke_default(&usr_settings->game_galaxy.snake);
  if(usr_settings->game_galaxy.quality<1||usr_settings->game_galaxy.quality>5)usr_settings->game_galaxy.quality=3;
  if(usr_settings->game_galaxy_signature!=GAME_GALAXY_SIGNATURE||!background_game_galaxy_valid(&usr_settings->game_galaxy)){usr_settings->game_galaxy_signature=GAME_GALAXY_SIGNATURE;background_game_galaxy_default(&usr_settings->game_galaxy);}
  // From before the Blob: one who never changed the main menu background gets the new look with it, others keep theirs.
  if(usr_settings->menu_blob_signature!=MENU_BLOB_SIGNATURE||!background_blob_valid(&usr_settings->menu_blob)){
    if(usr_settings->menu_blob_signature!=MENU_BLOB_SIGNATURE&&!usr_settings->custom_menu_background&&!usr_settings->menu_background_image&&usr_settings->menu_fx.style==BACKGROUND_FX_SINGLE){
      usr_settings->menu_background[0]=25/255.f;usr_settings->menu_background[1]=31/255.f;usr_settings->menu_background[2]=38/255.f;usr_settings->custom_menu_background=true;background_fx_menu_default(&usr_settings->menu_fx);
    }
    usr_settings->menu_blob_signature=MENU_BLOB_SIGNATURE;background_blob_menu_default(&usr_settings->menu_blob);
  }
  if(usr_settings->game_background_signature!=0x47424731){usr_settings->game_background[0]=81/255.f;usr_settings->game_background[1]=106/255.f;usr_settings->game_background[2]=131/255.f;usr_settings->custom_game_background=true;usr_settings->game_background_image=false;usr_settings->game_background_revision=0;usr_settings->game_background_signature=0x47424731;}
  if(usr_settings->segment_color_signature!=0x53474331){for(int i=0;i<3;i++)usr_settings->normal_segment_color[i]=usr_settings->assist_segment_color[i]=1;usr_settings->segment_color_signature=0x53474331;}
  if(usr_settings->game_default_background_signature!=0x47444231){usr_settings->game_default_background_signature=0x47444231;usr_settings->game_default_background=!usr_settings->game_background_image;}
  if(usr_settings->game_default_background)usr_settings->game_galaxy.enabled=false;
  if(usr_settings->preview_eyes_signature!=0x45594531){usr_settings->preview_eyes=true;usr_settings->preview_eyes_signature=0x45594531;}
  // The food's neon glow came later: off in a file from before it.
  if(usr_settings->food_neon_signature!=FOOD_NEON_SIGNATURE){usr_settings->normal_food_neon=usr_settings->assist_food_neon=false;usr_settings->food_neon_signature=FOOD_NEON_SIGNATURE;}
  for(int i=0;i<2;i++)if(usr_settings->food_brightness_signature!=FOOD_BRIGHTNESS_SIGNATURE||!(usr_settings->food_brightness[i]>=FOOD_BRIGHTNESS_MIN&&usr_settings->food_brightness[i]<=FOOD_BRIGHTNESS_MAX))usr_settings->food_brightness[i]=FOOD_BRIGHTNESS_DEFAULT;
  usr_settings->food_brightness_signature=FOOD_BRIGHTNESS_SIGNATURE;
  user_settings_map_center_validate(usr_settings);
  // And the clearer look: off in a file from before it.
  for(int i=0;i<2;i++)if(usr_settings->clarity_signature!=CLARITY_SIGNATURE||!(usr_settings->food_opacity[i]>=.1f&&usr_settings->food_opacity[i]<=1)){usr_settings->high_visibility[i]=false;usr_settings->food_opacity[i]=1;}
  usr_settings->clarity_signature=CLARITY_SIGNATURE;
  // Show Snake Tags came later: on in a file from before it (a flag's byte other than 0 or 1 is not one we wrote).
  for(int i=0;i<2;i++){unsigned char raw=1;if(usr_settings->snake_tags_signature==SNAKE_TAGS_SIGNATURE)memcpy(&raw,&usr_settings->show_snake_tags[i],1);usr_settings->show_snake_tags[i]=raw!=0;}
  usr_settings->snake_tags_signature=SNAKE_TAGS_SIGNATURE;
  if(usr_settings->ranker_min_score<RANKER_SCORE_MIN||usr_settings->ranker_min_score>RANKER_SCORE_MAX)usr_settings->ranker_min_score=RANKER_SCORE_DEFAULT;
  // The head marker's style came later: Normal (as it always was) in a file from before it.
  if(usr_settings->head_marker_style_signature!=HEAD_MARKER_STYLE_SIGNATURE||usr_settings->head_marker_style<HEAD_MARKER_NORMAL||usr_settings->head_marker_style>=HEAD_MARKER_STYLES){usr_settings->head_marker_style=HEAD_MARKER_NORMAL;usr_settings->head_marker_style_signature=HEAD_MARKER_STYLE_SIGNATURE;}
  if(usr_settings->head_marker_features_signature!=HEAD_MARKER_FEATURES_SIGNATURE||!(usr_settings->race_reach_along>=.5f&&usr_settings->race_reach_along<=8)||!(usr_settings->race_reach_side>=.5f&&usr_settings->race_reach_side<=4))user_settings_head_marker_features_default(usr_settings);
  if(usr_settings->race_tuning_signature!=RACE_TUNING_SIGNATURE||!(usr_settings->race_level>=.05f&&usr_settings->race_level<=1)||!(usr_settings->race_kill_reach>=.2f&&usr_settings->race_kill_reach<=2)||!(usr_settings->race_death_reach>=.2f&&usr_settings->race_death_reach<=2)||!(usr_settings->race_head_share>=0&&usr_settings->race_head_share<=1.5f)||!(usr_settings->race_margin>=-1&&usr_settings->race_margin<=1))user_settings_race_tuning_default(usr_settings);
  if(usr_settings->danger_hints_signature!=DANGER_HINTS_SIGNATURE){usr_settings->danger_hints=true;usr_settings->danger_hints_signature=DANGER_HINTS_SIGNATURE;}
  // So did the snake's mouth.
  for(int i=0;i<2;i++)if(usr_settings->mouth_signature!=MOUTH_SIGNATURE||usr_settings->mouth_shape[i]<0||usr_settings->mouth_shape[i]>=MOUTH_SHAPES||!(usr_settings->mouth_chew_speed[i]>=.25f&&usr_settings->mouth_chew_speed[i]<=3)){usr_settings->mouth[i]=false;usr_settings->mouth_shape[i]=MOUTH_SMILE;usr_settings->mouth_chew_speed[i]=1.3f;}
  usr_settings->mouth_signature=MOUTH_SIGNATURE;
  // The own snake's emotions came after the others: ticked in a file from before them, the rest as it was.
  if(usr_settings->emotion_signature==EMOTION_SIGNATURE_EVERYONE){for(int i=0;i<2;i++)usr_settings->emotion_mask[i]|=((1<<EMOTIONS)-1)&~((1<<EMOTIONS_EVERYONE)-1);usr_settings->emotion_signature=EMOTION_SIGNATURE;}
  if(usr_settings->emotion_signature!=EMOTION_SIGNATURE){for(int i=0;i<2;i++){usr_settings->emotions[i]=false;usr_settings->emotion_mask[i]=(1<<EMOTIONS)-1;}usr_settings->emotion_signature=EMOTION_SIGNATURE;}
  for(int i=0;i<2;i++)usr_settings->emotion_mask[i]&=(1<<EMOTIONS)-1;
  for(int i=0;i<2;i++){if(!(usr_settings->brow_forward[i]>=-8&&usr_settings->brow_forward[i]<=8))usr_settings->brow_forward[i]=0;if(!(usr_settings->brow_thickness[i]>=.4f&&usr_settings->brow_thickness[i]<=2.5f))usr_settings->brow_thickness[i]=1;}
  {bool sound=usr_settings->fun_signature==FUN_SIGNATURE;
   for(int i=0;i<2&&sound;i++)sound=usr_settings->gore_fade[i]>=2&&usr_settings->gore_fade[i]<=120&&usr_settings->limb_style[i]>=0&&usr_settings->limb_style[i]<LIMB_STYLES&&usr_settings->limb_pairs[i]>=1&&usr_settings->limb_pairs[i]<=100
     &&usr_settings->limb_spacing[i]>=1&&usr_settings->limb_spacing[i]<=20&&usr_settings->limb_size[i]>=.4f&&usr_settings->limb_size[i]<=2.5f&&usr_settings->limb_speed[i]>=.2f&&usr_settings->limb_speed[i]<=4;
   if(!sound)user_settings_fun_default(usr_settings);}
  for(int i=0;i<2;i++)if(!(usr_settings->mouth_scale[i]>=.5f&&usr_settings->mouth_scale[i]<=1.75f))usr_settings->mouth_scale[i]=1.75f;
  for(int i=0;i<2;i++){if(!(usr_settings->mouth_forward[i]>=-8&&usr_settings->mouth_forward[i]<=8))usr_settings->mouth_forward[i]=1.6f;if(!(usr_settings->mouth_sideways[i]>=-8&&usr_settings->mouth_sideways[i]<=8))usr_settings->mouth_sideways[i]=0;}
  // Appended later; absent or out of range in older files.
  if(usr_settings->reverse_spin_signature!=REVERSE_SPIN_SIGNATURE||usr_settings->reverse_pattern<REVERSE_SIDE_TO_SIDE||usr_settings->reverse_pattern>REVERSE_SPIN||usr_settings->reverse_spin_ms<60||usr_settings->reverse_spin_ms>2000||usr_settings->reverse_spin_steps<3||usr_settings->reverse_spin_steps>16||usr_settings->reverse_spin_direction<REVERSE_SPIN_ALTERNATE||usr_settings->reverse_spin_direction>REVERSE_SPIN_COUNTER){
    // The spin came later: a file from before it keeps its side-to-side settings.
    usr_settings->reverse_pattern=REVERSE_SIDE_TO_SIDE;usr_settings->reverse_spin_ms=200;usr_settings->reverse_spin_steps=4;usr_settings->reverse_spin_direction=REVERSE_SPIN_ALTERNATE;usr_settings->reverse_spin_signature=REVERSE_SPIN_SIGNATURE;}
  if(usr_settings->reverse_steering_signature!=REVERSE_STEERING_SIGNATURE||usr_settings->reverse_interval_ms<0||usr_settings->reverse_interval_ms>1000||!(usr_settings->reverse_behind_angle>=5&&usr_settings->reverse_behind_angle<=85)||!(usr_settings->reverse_engage_angle>=2&&usr_settings->reverse_engage_angle<=85))user_settings_reverse_steering_default(usr_settings);
  if(usr_settings->kill_cam_signature!=0x4b434d31)user_settings_kill_cam_default(usr_settings);
  if(usr_settings->kill_cam_quality<0||usr_settings->kill_cam_quality>=KILL_CAM_QUALITIES)usr_settings->kill_cam_quality=KILL_CAM_MEDIUM;
  if(usr_settings->kill_cam_before<1||usr_settings->kill_cam_before>20)usr_settings->kill_cam_before=3;
  if(usr_settings->kill_cam_after<1||usr_settings->kill_cam_after>10)usr_settings->kill_cam_after=3;
  if(usr_settings->kill_cam_min_score<0)usr_settings->kill_cam_min_score=0;
  if(usr_settings->extra_hotkeys_signature!=0x484b5831)user_settings_extra_hotkeys_default(usr_settings);
  if(usr_settings->clone_hotkey_signature!=0x434c4e31||!tkeyboard_binding_valid(usr_settings->clone_skin_hotkey.key))user_settings_clone_hotkey_default(usr_settings);
  if(usr_settings->record_hotkey_signature!=0x52454331||!tkeyboard_binding_valid(usr_settings->record_hotkey.key))user_settings_record_hotkey_default(usr_settings);
  hotkey* reverse_hotkey = &usr_settings->reverse_steering_hotkey;
  if (usr_settings->reverse_hotkey_signature != REVERSE_HOTKEY_SIGNATURE ||
      (reverse_hotkey->key != GLFW_KEY_UNKNOWN && !tkeyboard_binding_valid(reverse_hotkey->key)) ||
      reverse_hotkey->mode < 0 || reverse_hotkey->mode > 1)
    user_settings_reverse_hotkey_default(usr_settings);
  if (usr_settings->interaction_signature != INTERACTION_SIGNATURE)
    user_settings_interaction_default(usr_settings);
  hotkey* interaction = &usr_settings->interaction_hotkey;
  if (interaction->key != GLFW_KEY_UNKNOWN && !tkeyboard_binding_valid(interaction->key))
    interaction->key = GLFW_KEY_UNKNOWN;
  interaction->active = false;
  interaction->mode = 0;
  if (usr_settings->interaction_style < 0 || usr_settings->interaction_style >= INTERACTION_STYLES)
    usr_settings->interaction_style = INTERACTION_GRID;
  // The same emoji may sit on several keys (R2, 2026-12-07).
  for (int i = 0; i < INTERACTION_SLOTS; i++)
    if (usr_settings->interaction_slots[i] > INTERACTION_REACTIONS) usr_settings->interaction_slots[i] = 0;
  reverse_hotkey->active = false;
  usr_settings->reverse_legacy_normal = usr_settings->reverse_legacy_assist = false;
  if(usr_settings->game_actions_signature!=GAME_ACTIONS_SIGNATURE)user_settings_game_actions_default(usr_settings);
  for(int a=0;a<GAME_ACTION_COUNT;a++){hotkey* hk=usr_settings->game_actions+a;if(hk->key!=-1&&!tkeyboard_binding_valid(hk->key))hk->key=-1;if(hk->mode<0||hk->mode>1||tkeyboard_binding_scroll(hk->key))hk->mode=1;hk->active=false;}
  if(usr_settings->zoom_signature!=0x5a4f4d31){usr_settings->disable_zoom=false;usr_settings->zoom_signature=0x5a4f4d31;}
  if(usr_settings->save_that_seconds<5||usr_settings->save_that_seconds>320)usr_settings->save_that_seconds=15;
  // A size this build does not know (a settings file from a newer one) falls back to the default.
  if(usr_settings->ui_font_size<0||usr_settings->ui_font_size>=NUM_FONT_SIZES)usr_settings->ui_font_size=FONT_SIZE_SMALL;
  if(usr_settings->stats_font_size<0||usr_settings->stats_font_size>FONT_SIZE_LARGE)usr_settings->stats_font_size=FONT_SIZE_REGULAR;
  if(usr_settings->lb_font_size<0||usr_settings->lb_font_size>FONT_SIZE_LARGE)usr_settings->lb_font_size=FONT_SIZE_REGULAR;
  if(usr_settings->snake_names_font_size<0||usr_settings->snake_names_font_size>FONT_SIZE_LARGE)usr_settings->snake_names_font_size=FONT_SIZE_REGULAR;
  if(usr_settings->kill_cam_overlay_signature!=0x4b434f31){usr_settings->kill_cam_record_laser=usr_settings->kill_cam_record_crosshair=true;usr_settings->kill_cam_overlay_signature=0x4b434f31;}
  if(usr_settings->record_tip_signature!=0x52544931){usr_settings->kill_cam_ever_enabled=usr_settings->kill_cam;usr_settings->record_tip_games=0;usr_settings->record_tip_signature=0x52544931;}
  if(usr_settings->kill_cam)usr_settings->kill_cam_ever_enabled=true;
  if(usr_settings->kill_cam_invalid_signature!=0x4b434932){usr_settings->kill_cam_invalid_kills=false;usr_settings->kill_cam_invalid_signature=0x4b434932;}
  // Appended later; absent in older files.
  if(usr_settings->kill_cam_fps<10||usr_settings->kill_cam_fps>1000)usr_settings->kill_cam_fps=30;
  // Appended later; absent or out of range in older files.
  if(!(usr_settings->game_background_scale>=.25f&&usr_settings->game_background_scale<=20))usr_settings->game_background_scale=4;
  if(usr_settings->layout_style<LAYOUT_SOCIAL||usr_settings->layout_style>=LAYOUT_STYLES)usr_settings->layout_style=LAYOUT_SOCIAL;
  // Former struct padding: anything but 1 is off.
  {unsigned char always;memcpy(&always,&usr_settings->always_show_hotkeys,1);usr_settings->always_show_hotkeys=always==1;}
  // The effects' timing and colours came later: as they always were in a file from before them (Neon Glow Full took
  // each segment's colour, every other effect the first one's).
  for(int i=0;i<2;i++){
    if(usr_settings->effect_timing_signature!=EFFECT_TIMING_SIGNATURE){usr_settings->boost_segment_colors[i]=user_settings_boost_colors_were(&usr_settings->modes[i]);usr_settings->boost_pulse_interval[i]=BOOST_PULSE_DEFAULT;usr_settings->food_flicker_interval[i]=FOOD_FLICKER_DEFAULT;}
    if(!(usr_settings->boost_pulse_interval[i]>=BOOST_PULSE_MIN&&usr_settings->boost_pulse_interval[i]<=BOOST_PULSE_MAX))usr_settings->boost_pulse_interval[i]=BOOST_PULSE_DEFAULT;
    if(!(usr_settings->food_flicker_interval[i]>=FOOD_FLICKER_MIN&&usr_settings->food_flicker_interval[i]<=FOOD_FLICKER_MAX))usr_settings->food_flicker_interval[i]=FOOD_FLICKER_DEFAULT;
    {unsigned char colors;memcpy(&colors,&usr_settings->boost_segment_colors[i],1);usr_settings->boost_segment_colors[i]=colors==1;}
  }
  usr_settings->effect_timing_signature=EFFECT_TIMING_SIGNATURE;
  for(int i=0;i<2;i++){unsigned char enabled;memcpy(&enabled,&usr_settings->food_rotation[i],1);usr_settings->food_rotation[i]=usr_settings->food_rotation_signature==FOOD_ROTATION_SIGNATURE&&enabled==1;}
  usr_settings->food_rotation_signature=FOOD_ROTATION_SIGNATURE;
  if(usr_settings->recording_nick_signature!=RECORDING_NICK_SIGNATURE){usr_settings->recording_custom_nick=false;snprintf(usr_settings->recording_nick,sizeof(usr_settings->recording_nick),"Player");}
  usr_settings->recording_nick_signature=RECORDING_NICK_SIGNATURE;
  usr_settings->recording_nick[sizeof(usr_settings->recording_nick)-1]=0;
  if(usr_settings->recording_skin_signature!=RECORDING_SKIN_SIGNATURE){usr_settings->recording_custom_skin=false;usr_settings->recording_skin_name[0]=usr_settings->recording_skin_code[0]=0;usr_settings->recording_skin_default=-1;usr_settings->recording_skin_accessory=NO_ACCESSORY;}
  usr_settings->recording_skin_signature=RECORDING_SKIN_SIGNATURE;
  usr_settings->recording_skin_name[sizeof(usr_settings->recording_skin_name)-1]=0;
  usr_settings->recording_skin_code[sizeof(usr_settings->recording_skin_code)-1]=0;
  if(usr_settings->recording_skin_default< -1||usr_settings->recording_skin_default>=NUM_DEFAULT_SKINS)usr_settings->recording_skin_default=-1;
  if(usr_settings->recording_skin_accessory!=NO_ACCESSORY&&(usr_settings->recording_skin_accessory<0||usr_settings->recording_skin_accessory>=NUM_ACCESSORIES))usr_settings->recording_skin_accessory=NO_ACCESSORY;
  for (int i = 0; i < 2; i++) {
    if (usr_settings->food_color_range_signature != FOOD_COLOR_RANGE_SIGNATURE) food_color_range_default(&usr_settings->food_colors[i]);
    else food_color_range_validate(&usr_settings->food_colors[i]);
  }
  usr_settings->food_color_range_signature = FOOD_COLOR_RANGE_SIGNATURE;
  // Classic Look came later: off in a file from before it.
  for(int i=0;i<2;i++){unsigned char raw=0;if(bytes_read>=offsetof(user_settings,classic_look)+sizeof(usr_settings->classic_look)&&usr_settings->classic_look_signature==CLASSIC_LOOK_SIGNATURE)memcpy(&raw,&usr_settings->classic_look[i],1);usr_settings->classic_look[i]=raw==1;}
  usr_settings->classic_look_signature=CLASSIC_LOOK_SIGNATURE;
  // So did Smooth Skin.
  for(int i=0;i<2;i++){unsigned char raw=0;if(bytes_read>=offsetof(user_settings,smooth_skin)+sizeof(usr_settings->smooth_skin)&&usr_settings->smooth_skin_signature==SMOOTH_SKIN_SIGNATURE)memcpy(&raw,&usr_settings->smooth_skin[i],1);usr_settings->smooth_skin[i]=raw==1;}
  usr_settings->smooth_skin_signature=SMOOTH_SKIN_SIGNATURE;
  // Reverse Steering went public with a setting of its own, on by default: on in a file from before that.
  {unsigned char raw=1;if(usr_settings->reverse_public_signature==REVERSE_PUBLIC_SIGNATURE)memcpy(&raw,&usr_settings->reverse_enabled,1);usr_settings->reverse_enabled=raw!=0;usr_settings->reverse_public_signature=REVERSE_PUBLIC_SIGNATURE;}
  if(usr_settings->signal_menu_signature!=SIGNAL_MENU_SIGNATURE||usr_settings->signal_menu_style<0||usr_settings->signal_menu_style>=SIGNAL_MENU_STYLES)usr_settings->signal_menu_style=SIGNAL_MENU_LIST;
  usr_settings->signal_menu_signature=SIGNAL_MENU_SIGNATURE;
  if(usr_settings->marker_icon_signature!=MARKER_ICON_SIGNATURE||usr_settings->marker_icon_percent<100||usr_settings->marker_icon_percent>180)usr_settings->marker_icon_percent=MARKER_ICON_DEFAULT;
  usr_settings->marker_icon_signature=MARKER_ICON_SIGNATURE;
  if(bytes_read<offsetof(user_settings,reward_fx_signature)+sizeof(usr_settings->reward_fx_signature)+sizeof(usr_settings->reward_fx)||usr_settings->reward_fx_signature!=0x52465831){usr_settings->reward_fx=true;usr_settings->reward_fx_signature=0x52465831;}
  // Touch controls: fixed left joystick, right boost, zoom buttons and pinch.
  if(bytes_read<offsetof(user_settings,touch_opacity)+sizeof(usr_settings->touch_opacity)||usr_settings->touch_signature!=TOUCH_SIGNATURE){
    usr_settings->touch_steer=TOUCH_STEER_FIXED;usr_settings->touch_size=1;usr_settings->touch_boost=TOUCH_BOOST_RIGHT;usr_settings->touch_zoom=TOUCH_ZOOM_BOTH;usr_settings->touch_opacity=60;usr_settings->touch_signature=TOUCH_SIGNATURE;}
  if(usr_settings->touch_steer<0||usr_settings->touch_steer>=TOUCH_STEERS)usr_settings->touch_steer=TOUCH_STEER_FIXED;
  if(usr_settings->touch_size<0||usr_settings->touch_size>2)usr_settings->touch_size=1;
  if(usr_settings->touch_boost<0||usr_settings->touch_boost>=TOUCH_BOOSTS)usr_settings->touch_boost=TOUCH_BOOST_RIGHT;
  if(usr_settings->touch_zoom<0||usr_settings->touch_zoom>=TOUCH_ZOOMS)usr_settings->touch_zoom=TOUCH_ZOOM_BOTH;
  if(usr_settings->touch_opacity<20||usr_settings->touch_opacity>100)usr_settings->touch_opacity=60;
  // Moved controls and the phone's laser: none moved and the laser on in both modes by default. A phone shows the
  // crosshair in Normal too then, since there is no mouse pointer to aim with.
  if(bytes_read<offsetof(user_settings,touch_laser)+sizeof(usr_settings->touch_laser)||usr_settings->touch_place_signature!=TOUCH_PLACE_SIGNATURE){
    for(int i=0;i<TOUCH_PLACES;i++)usr_settings->touch_place[i][0]=usr_settings->touch_place[i][1]=-1;
    usr_settings->touch_laser[0]=usr_settings->touch_laser[1]=true;usr_settings->touch_place_signature=TOUCH_PLACE_SIGNATURE;
#ifdef __ANDROID__
    usr_settings->modes[0].show_crosshair=true;
#endif
  }
  bool old_touch_layout = bytes_read < offsetof(user_settings,touch_zoom_in_place) + sizeof(usr_settings->touch_zoom_in_place);
#ifdef __ANDROID__
  if (old_touch_layout && usr_settings->touch_steer == TOUCH_STEER_FLOATING &&
      usr_settings->touch_boost == TOUCH_BOOST_LEFT && usr_settings->touch_zoom == TOUCH_ZOOM_PINCH &&
      usr_settings->touch_size == 1 && usr_settings->touch_opacity == 60 &&
      usr_settings->touch_place[TOUCH_PLACE_STICK][0] < 0 && usr_settings->touch_place[TOUCH_PLACE_BOOST][0] < 0 &&
      usr_settings->touch_place[TOUCH_PLACE_ZOOM_OUT][0] < 0) {
    usr_settings->touch_steer = TOUCH_STEER_FIXED;
    usr_settings->touch_boost = TOUCH_BOOST_RIGHT;
    usr_settings->touch_zoom = TOUCH_ZOOM_BOTH;
  }
#endif
  if(old_touch_layout ||
     !(usr_settings->touch_zoom_in_place[0]>=0 && usr_settings->touch_zoom_in_place[0]<=1 &&
       usr_settings->touch_zoom_in_place[1]>=0 && usr_settings->touch_zoom_in_place[1]<=1))
    usr_settings->touch_zoom_in_place[0] = usr_settings->touch_zoom_in_place[1] = -1;
  for(int i=0;i<TOUCH_PLACES;i++)for(int k=0;k<2;k++){float v=usr_settings->touch_place[i][k];if(!(v>=0&&v<=1))usr_settings->touch_place[i][0]=usr_settings->touch_place[i][1]=-1;}
  if (bytes_read < offsetof(user_settings, touch_buttons) + sizeof(usr_settings->touch_buttons))
    memset(usr_settings->touch_buttons, 0, sizeof(usr_settings->touch_buttons));
  for (int i = 0; i < TOUCH_BUTTONS; i++)
    if (usr_settings->touch_buttons[i].shape >= TOUCH_SHAPES) usr_settings->touch_buttons[i].shape = TOUCH_SHAPE_CIRCLE;
}
// The same checks for settings that came from elsewhere (a shared config, settings_presets.c): a whole struct.
void user_settings_repair(user_settings* usr_settings) { settings_repair(usr_settings, sizeof(user_settings)); }

static void read_saved_settings(user_settings* usr_settings) {
  FILE* f = fopen(USER_SETTINGS_FILE, "rb");
  if (!f) f = fopen("user.dat", "rb");

  if (f == NULL) {
    // No settings yet: a fresh install. Nothing that ships now is new to this player, so tell
    // ui/settings.c to count every New bubble as seen (it fills in the build on first read).
    FILE* seen = fopen(SETTINGS_SEEN_FILE, "rb");
    if (seen) fclose(seen);
    else if ((seen = fopen(SETTINGS_SEEN_FILE, "w"))) { fputs("#fresh\n", seen); fclose(seen); }
    write_default_settings(usr_settings);
    return;
  }

  size_t bytes_read = fread(usr_settings, 1, sizeof(user_settings), f);
  if(bytes_read<sizeof(user_settings))memset((unsigned char*)usr_settings+bytes_read,0,sizeof(user_settings)-bytes_read);
  settings_repair(usr_settings,bytes_read);
  fclose(f);

  if(bytes_read < sizeof(user_settings)) {
    if(bytes_read<offsetof(user_settings,menu_background_revision)+sizeof(usr_settings->menu_background_revision)){usr_settings->menu_background_image=false;usr_settings->menu_background_revision=0;}
    if(bytes_read<offsetof(user_settings,global_online_indicators)) {
      usr_settings->leaderboard_heading[0]=0;
      usr_settings->global_online_indicators=false;
      usr_settings->menu_background[0]=.08f;
      usr_settings->menu_background[1]=.1f;
      usr_settings->menu_background[2]=.12f;
      usr_settings->custom_menu_background=false;
    }
    if(bytes_read<offsetof(user_settings,leaderboard_heading)) {
      usr_settings->enter_bot_in_chat=false;
      usr_settings->chat_hotkey=(hotkey){GLFW_KEY_I,false,0,"Chats"};
    }
    if(bytes_read>=offsetof(user_settings,enter_bot_in_chat)&&strncmp(usr_settings->version,SETTINGS_VERSION,strlen(SETTINGS_VERSION))==0){save_user_settings(usr_settings);return;}
  }

  if (bytes_read == sizeof(user_settings) &&
      strncmp(usr_settings->version, SETTINGS_VERSION,
              strlen(SETTINGS_VERSION)) == 0) {
    usr_settings->leaderboard_heading[sizeof(usr_settings->leaderboard_heading)-1]=0;
    return;
  }

  // Version 2.1 predates the appended head marker fields.
  if (bytes_read > 0 && strncmp(usr_settings->version, "2.1", 3) == 0) {
    usr_settings->head_marker = false;
    usr_settings->head_marker_hotkey = (hotkey){GLFW_KEY_G, false, 0, "Head marker"};
    strcpy(usr_settings->version, SETTINGS_VERSION);
    save_user_settings(usr_settings);
    return;
  }

  // Version 2.0 has all prior additions; append only its new nickname history.
  if (bytes_read > 0 && strncmp(usr_settings->version, "2.0", 3) == 0) {
  usr_settings->head_marker = false;
  usr_settings->head_marker_hotkey = (hotkey){GLFW_KEY_G, false, 0, "Head marker"};
    usr_settings->recent_name_count = 0;
    memset(usr_settings->recent_names, 0, sizeof(usr_settings->recent_names));
    strcpy(usr_settings->version, SETTINGS_VERSION);
    save_user_settings(usr_settings);
    return;
  }

  // Versions 1.3 and 1.4 predate the appended profile/statistics fields.
  // Preserve all existing settings and initialize only those additions.
  if (bytes_read > 0 &&
      (strncmp(usr_settings->version, "1.3", 3) == 0 ||
       strncmp(usr_settings->version, "1.4", 3) == 0 ||
       strncmp(usr_settings->version, "1.5", 3) == 0 ||
       strncmp(usr_settings->version, "1.6", 3) == 0 ||
       strncmp(usr_settings->version, "1.7", 3) == 0 ||
       strncmp(usr_settings->version, "1.8", 3) == 0 ||
       strncmp(usr_settings->version, "1.9", 3) == 0)) {
    usr_settings->resolution_auto = true;
    usr_settings->resolution_scale = 1.0f;
    usr_settings->skin_transparency = 1.0f;
    usr_settings->ui_update_rate_ms = 1000;
    usr_settings->top_score = 0;
    usr_settings->top_kills = 0;
    usr_settings->total_kills = 0;
    usr_settings->total_play_time = 0;
    usr_settings->friend_count = 0;
    memset(usr_settings->friends, 0, sizeof(usr_settings->friends));
    for (int i = 0; i < MAX_FRIENDS; i++)
      usr_settings->friend_enabled[i] = true;
    memset(usr_settings->friend_case_sensitive, 0,
           sizeof(usr_settings->friend_case_sensitive));
    memset(usr_settings->friend_wildcard, 0,
           sizeof(usr_settings->friend_wildcard));
    // Convert legacy '^' wildcard entries to the explicit checkbox form.
    for (int i = 0; i < usr_settings->friend_count; i++) {
      char* marker = strchr(usr_settings->friends[i], '^');
      if (marker == NULL) continue;
      usr_settings->friend_wildcard[i] = true;
      if (marker == usr_settings->friends[i])
        memmove(usr_settings->friends[i], marker + 1,
                strlen(marker + 1) + 1);
      else
        *marker = '\0';
      size_t len = strlen(usr_settings->friends[i]);
      if (len > 0 && usr_settings->friends[i][len - 1] == '*')
        usr_settings->friends[i][len - 1] = '\0';
    }
    strcpy(usr_settings->last_connection_status, "Ready!");
    usr_settings->last_connection_intentional = true;
    usr_settings->normal_skin_transparency = usr_settings->skin_transparency;
    usr_settings->assist_skin_transparency = usr_settings->skin_transparency;
    usr_settings->normal_transparency_mode = 0;
    usr_settings->assist_transparency_mode = 0;
    usr_settings->bot_detection = false;
    usr_settings->uniform_nick_color = false;
    usr_settings->uniform_nick_color_value[0] = 1.0f;
    usr_settings->uniform_nick_color_value[1] = 1.0f;
    usr_settings->uniform_nick_color_value[2] = 1.0f;
    usr_settings->enemy_count = 0;
    memset(usr_settings->enemies, 0, sizeof(usr_settings->enemies));
    for (int i = 0; i < MAX_FRIENDS; i++) usr_settings->enemy_enabled[i] = true;
    memset(usr_settings->enemy_case_sensitive, 0,
           sizeof(usr_settings->enemy_case_sensitive));
    memset(usr_settings->enemy_wildcard, 0,
           sizeof(usr_settings->enemy_wildcard));
    strcpy(usr_settings->version, SETTINGS_VERSION);
    save_user_settings(usr_settings);
    return;
  }

  printf("Settings file outdated, recreating with default settings.\n");
  write_default_settings(usr_settings);
}

// The status line is part of the saved settings, so a new run would show
// whatever the last one ended with; it always starts out as ready.
void read_user_settings(user_settings* usr_settings) {
  read_saved_settings(usr_settings);
  server_address_trim(usr_settings->ipv4,sizeof(usr_settings->ipv4));
  strcpy(usr_settings->last_connection_status, "Ready!");
  usr_settings->last_connection_intentional = true;
  // A screenshot mode left on must not start the next run with nothing on screen.
  usr_settings->hide_ui_hotkey.active = false;
  usr_settings->hide_ui_hotkey.mode = HIDE_UI_NOTHING;
  usr_settings->team_menu_hotkey.active = false;
  usr_settings->save_that_hotkey.active = false;
  usr_settings->clone_skin_hotkey.active = false;
  usr_settings->record_hotkey.active = false;
}

void save_user_settings(user_settings* usr_settings) {
  server_address_trim(usr_settings->ipv4,sizeof(usr_settings->ipv4));
#ifdef _WIN32
  char temp[MAX_PATH], folder[MAX_PATH];
  const char* path = USER_SETTINGS_FILE;
  const char* slash = strrchr(path, '/');
  const char* backslash = strrchr(path, '\\');
  if (backslash && (!slash || backslash > slash)) slash = backslash;
  if (slash) snprintf(folder, sizeof(folder), "%.*s", (int)(slash - path), path);
  else strcpy(folder, ".");
  if (!GetTempFileNameA(folder, "usr", 0, temp)) {
    fprintf(stderr, "Could not create a settings file.\n");
    return;
  }
  FILE* f = fopen(temp, "wb");
#else
  char temp[512];
  if (snprintf(temp, sizeof(temp), "%s.XXXXXX", USER_SETTINGS_FILE) >= (int)sizeof(temp)) return;
  int fd = mkstemp(temp);
  if (fd < 0) {
    fprintf(stderr, "Could not create a settings file.\n");
    return;
  }
  FILE* f = fdopen(fd, "wb");
  if (!f) close(fd);
#endif
  bool ok = false;
  if (f) {
    ok = fwrite(usr_settings, sizeof(*usr_settings), 1, f) == 1;
    if (fclose(f)) ok = false;
  }
  if (ok) {
#ifdef _WIN32
    ok = MoveFileExA(temp, USER_SETTINGS_FILE, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
#else
    ok = rename(temp, USER_SETTINGS_FILE) == 0;
#endif
  }
  if (!ok) {
    remove(temp);
    fprintf(stderr, "Could not save settings.\n");
  }
}


static bool chars_equal(char a, char b, bool case_sensitive) {
  if (case_sensitive) return a == b;
  if (a >= 'A' && a <= 'Z') a += 'a' - 'A';
  if (b >= 'A' && b <= 'Z') b += 'a' - 'A';
  return a == b;
}

static bool contains_name(const char* text, const char* needle,
                          bool case_sensitive) {
  size_t needle_len = strlen(needle);
  if (needle_len == 0) return false;
  for (; *text != '\0'; text++) {
    size_t i = 0;
    while (i < needle_len && text[i] != '\0' &&
           chars_equal(text[i], needle[i], case_sensitive))
      i++;
    if (i == needle_len) return true;
  }
  return false;
}

bool user_settings_friend_matches(const user_settings* usr_settings,
                                  const char* nickname) {
  for (int i = 0; i < usr_settings->friend_count; i++) {
    if (!usr_settings->friend_enabled[i]) continue;
    const char* entry = usr_settings->friends[i];
    if (entry[0] == '\0') continue;
    bool case_sensitive = usr_settings->friend_case_sensitive[i];

    if (usr_settings->friend_wildcard[i]) {
      if (contains_name(nickname, entry, case_sensitive)) return true;
      continue;
    }

    size_t name_len = strlen(nickname);
    if (strlen(entry) == name_len) {
      bool equal = true;
      for (size_t j = 0; j < name_len; j++)
        if (!chars_equal(entry[j], nickname[j], case_sensitive)) equal = false;
      if (equal) return true;
    }
  }
  return false;
}


bool user_settings_enemy_matches(const user_settings* usr_settings,
                                 const char* nickname) {
  for (int i = 0; i < usr_settings->enemy_count; i++) {
    if (!usr_settings->enemy_enabled[i]) continue;
    const char* entry = usr_settings->enemies[i];
    if (entry[0] == '\0') continue;
    bool sensitive = usr_settings->enemy_case_sensitive[i];
    if (usr_settings->enemy_wildcard[i]) {
      if (contains_name(nickname, entry, sensitive)) return true;
    } else if (strlen(entry) == strlen(nickname)) {
      bool equal = true;
      for (size_t j = 0; nickname[j] != '\0'; j++)
        if (!chars_equal(entry[j], nickname[j], sensitive)) equal = false;
      if (equal) return true;
    }
  }
  return false;
}
