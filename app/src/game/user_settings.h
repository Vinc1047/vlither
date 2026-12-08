/*
 * File:   app/src/game/user_settings.h
 * Original author: for-loop9
 * Modified by: Vinc1047
 * Added:  2026-01-25
 * Last Edited by: Vinc1047 [2026-12-07]
 *
 * Notes:
 *  - player settings struct
 */
#ifndef USER_SETTINGS_H
#define USER_SETTINGS_H

#include <cglm/cglm.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../constants.h"
#include "food_colors.h"
#include <framework/tkeyboard.h>

// A colour effect over a background (the main menu's, the Social Theme's): none (the background's own colour), a
// still accent glow of a second colour, or an animation of it. x and y place it (0 to 1 across and down); a wave
// travels along angle (degrees, 0 rightwards). size is a share of the background's longer side, strength the
// accent's most opacity and speed a multiple of the usual pace.
enum { BACKGROUND_FX_SINGLE, BACKGROUND_FX_ACCENT, BACKGROUND_FX_ANIMATED, BACKGROUND_FX_STYLES };
enum { BACKGROUND_FX_GLOW, BACKGROUND_FX_WAVE, BACKGROUND_FX_RIPPLE, BACKGROUND_FX_FADE, BACKGROUND_FX_BLOB, BACKGROUND_FX_GALAXY, BACKGROUND_FX_GRID, BACKGROUND_FX_NETWORK, BACKGROUND_FX_ANIMATIONS };
typedef struct background_fx {
  int style, animation;
  float color[3];
  float x, y, size, strength, speed, angle; // Grid uses angle 0=random, 1=cursor; other animations keep their existing angle.
} background_fx;
// The shape and behaviour of the Blob animation, apart from background_fx as that sits in the middle of the settings
// file. stretch: its width over its height. softness: how much of it fades out towards its edge. deform: how far it
// bends out of shape, lumps: how many bulges it has at once. drift: how far it wanders from where it is placed, a share
// of its background's longer side. follow: it goes after the cursor, at follow_speed, overshooting by bounce and drawn
// out along its way by motion.
typedef struct background_blob {
  float stretch, softness, deform, lumps, drift;
  int follow;
  float follow_speed, bounce, motion;
} background_blob;
static inline void background_blob_menu_default(background_blob* b) {
  *b = (background_blob){.stretch = 1.1f, .softness = 1, .deform = .58f, .lumps = 2.77f, .drift = .52f, .follow = 1, .follow_speed = .23f, .bounce = .14f, .motion = .62f};
}
static inline void background_blob_theme_default(background_blob* b) {
  *b = (background_blob){.stretch = 1.16f, .softness = 1, .deform = 1, .lumps = 2.82f, .drift = 0, .follow = 1, .follow_speed = .48f, .bounce = .23f, .motion = .03f};
}
static inline bool background_blob_valid(const background_blob* b) {
  return b->stretch >= .4f && b->stretch <= 3 && b->softness >= 0 && b->softness <= 1 && b->deform >= 0 && b->deform <= 1 && b->lumps >= .5f && b->lumps <= 6 &&
         b->drift >= 0 && b->drift <= 1 && (b->follow == 0 || b->follow == 1) && b->follow_speed >= .2f && b->follow_speed <= 10 && b->bounce >= 0 && b->bounce <= 1 && b->motion >= 0 && b->motion <= 1;
}
// The Galaxy animation: clouds of the accent and color2, with stars over them. nebula: how much of the background the
// clouds fill, detail: how fine they are. stars: how many, twinkle: how much they pulse. flares: how many bright stars
// swell up with a cross of light at a time, flare_size: how large. drift: how fast it all floats along.
typedef struct background_galaxy {
  float color2[3];
  float nebula, detail, stars, twinkle, flares, flare_size, drift;
} background_galaxy;
static inline void background_galaxy_default(background_galaxy* g) {
  *g = (background_galaxy){.color2 = {.42f, .12f, .75f}, .nebula = .85f, .detail = 1.5f, .stars = .5f, .twinkle = .7f, .flares = .35f, .flare_size = 1, .drift = .2f};
}
static inline bool background_galaxy_valid(const background_galaxy* g) {
  for (int c = 0; c < 3; c++) if (!(g->color2[c] >= 0 && g->color2[c] <= 1)) return false;
  return g->nebula >= 0 && g->nebula <= 1 && g->detail >= .5f && g->detail <= 4 && g->stars >= 0 && g->stars <= 1 && g->twinkle >= 0 && g->twinkle <= 1 &&
         g->flares >= 0 && g->flares <= 1 && g->flare_size >= .2f && g->flare_size <= 3 && g->drift >= 0 && g->drift <= 1;
}
// How the cursor stirs the Galaxy's clouds like smoke. reach: how far around it, a share of the background's longer
// side. push: how far it shoves them aside. clear: how much it thins them where it passes. settle: the seconds they take
// to drift back. swirl: how unevenly they curl away.
typedef struct background_smoke {
  int enabled;
  float reach, push, clear, settle, swirl;
} background_smoke;
static inline void background_smoke_default(background_smoke* s) {
  *s = (background_smoke){.enabled = 1, .reach = .2f, .push = .6f, .clear = .5f, .settle = 2.5f, .swirl = .5f};
}
static inline bool background_smoke_valid(const background_smoke* s) {
  return (s->enabled == 0 || s->enabled == 1) && s->reach >= .05f && s->reach <= .6f && s->push >= 0 && s->push <= 1 && s->clear >= 0 && s->clear <= 1 && s->settle >= .2f && s->settle <= 8 && s->swirl >= 0 && s->swirl <= 1;
}
// The Galaxy as the background of the game: its clouds and colours as in galaxy, a fixed size on the screen however
// far the camera is zoomed. The default is screen-fixed, with stars; procedural interaction is opt-in.
typedef struct background_game_galaxy {
  int enabled, stars;
  float color[3];
  float strength, speed;
  background_galaxy galaxy;
  // Off (Procedural Galaxy, whose 0 older settings files read as): it lies on the map, and the camera
  // flies across it and zooms out of it as it does the world.
  int screen_fixed;
  // Interactive Galaxy, on the map only: how the snakes push the clouds away, enabled being its checkbox and reach a
  // thousandth of the world's units. A reach of 0 is a file from before it.
  background_smoke snake;
  int quality; // 1..5 collision-grid resolution; appended so existing settings retain all prior fields.
} background_game_galaxy;
static inline void background_game_galaxy_default(background_game_galaxy* g) {
  *g = (background_game_galaxy){.enabled = 0, .stars = 1, .screen_fixed = 1, .color = {38/255.f, 89/255.f, 204/255.f}, .strength = .55f, .speed = 1.1f, .quality = 3,
    .galaxy = {.color2 = {107/255.f, 31/255.f, 191/255.f}, .nebula = .70f, .detail = 1.08f, .stars = .14f, .twinkle = 1, .flares = 1, .flare_size = .63f, .drift = .40f},
    .snake = {.enabled = 0, .reach = .13f, .push = .77f, .clear = .89f, .settle = 2, .swirl = .69f}};
}
static inline bool background_game_galaxy_valid(const background_game_galaxy* g) {
  for (int c = 0; c < 3; c++) if (!(g->color[c] >= 0 && g->color[c] <= 1)) return false;
  return (g->enabled == 0 || g->enabled == 1) && (g->stars == 0 || g->stars == 1) && (g->screen_fixed == 0 || g->screen_fixed == 1) && g->strength >= 0 && g->strength <= 1 && g->speed >= .2f && g->speed <= 4 && background_galaxy_valid(&g->galaxy) && background_smoke_valid(&g->snake) && g->quality >= 1 && g->quality <= 5;
}
#define BACKGROUND_FX_SIZE_MIN .05f
#define BACKGROUND_FX_SIZE_MAX 1.5f
#define BACKGROUND_FX_NETWORK_REACH_MIN .01f
#define BACKGROUND_FX_SPEED_MIN .2f
#define BACKGROUND_FX_SPEED_MAX 4.0f
static inline void background_fx_default(background_fx* fx) {
  *fx = (background_fx){.style = BACKGROUND_FX_SINGLE, .animation = BACKGROUND_FX_GLOW, .color = {.25f, .55f, 1}, .x = .5f, .y = .5f,
                        .size = .45f, .strength = .55f, .speed = 1, .angle = 0};
}
// What a new player starts with: the Blob, each over its own background.
static inline void background_fx_menu_default(background_fx* fx) {
  *fx = (background_fx){.style = BACKGROUND_FX_ANIMATED, .animation = BACKGROUND_FX_BLOB, .color = {78 / 255.f, 115 / 255.f, 158 / 255.f}, .x = .5f, .y = .5f,
                        .size = .28f, .strength = .36f, .speed = .5f, .angle = 0};
}
static inline void background_fx_theme_default(background_fx* fx) {
  *fx = (background_fx){.style = BACKGROUND_FX_ANIMATED, .animation = BACKGROUND_FX_BLOB, .color = {64 / 255.f, 140 / 255.f, 1}, .x = .5f, .y = .5f,
                        .size = .24f, .strength = .57f, .speed = .5f, .angle = 0};
}
// Also false for values that are not numbers, as a file from before these fields holds arbitrary bytes there.
static inline bool background_fx_valid(const background_fx* fx) {
  if (fx->style < 0 || fx->style >= BACKGROUND_FX_STYLES || fx->animation < 0 || fx->animation >= BACKGROUND_FX_ANIMATIONS) return false;
  for (int c = 0; c < 3; c++) if (!(fx->color[c] >= 0 && fx->color[c] <= 1)) return false;
  float size_min = fx->animation == BACKGROUND_FX_NETWORK && fx->style != BACKGROUND_FX_ACCENT ? BACKGROUND_FX_NETWORK_REACH_MIN : BACKGROUND_FX_SIZE_MIN;
  return fx->x >= 0 && fx->x <= 1 && fx->y >= 0 && fx->y <= 1 && fx->size >= size_min && fx->size <= BACKGROUND_FX_SIZE_MAX &&
         fx->strength >= 0 && fx->strength <= 1 && fx->speed >= BACKGROUND_FX_SPEED_MIN && fx->speed <= BACKGROUND_FX_SPEED_MAX &&
         fx->angle >= -360 && fx->angle <= 360;
}

// The touch controls that can be moved: the fixed joystick, the boost button, the zoom buttons (a pair).
enum { TOUCH_PLACE_STICK, TOUCH_PLACE_BOOST, TOUCH_PLACE_ZOOM_OUT, TOUCH_PLACES };
enum { TOUCH_BUTTON_BOOST, TOUCH_BUTTON_ZOOM_IN, TOUCH_BUTTON_ZOOM_OUT, TOUCH_BUTTONS };
enum { TOUCH_SHAPE_CIRCLE, TOUCH_SHAPE_ROUNDED, TOUCH_SHAPE_SQUARE, TOUCH_SHAPE_DIAMOND, TOUCH_SHAPE_HEXAGON,
       TOUCH_SHAPE_CUSTOM, TOUCH_SHAPES };
#define TOUCH_SHAPE_SIZE 16
typedef struct touch_button_style {
  uint32_t shape;
  uint16_t rows[TOUCH_SHAPE_SIZE];
} touch_button_style;
typedef struct hotkey {
  int key;
  bool active;
  int mode;
  char description[MAX_HOTKEY_DESC_LENGTH + 1];
} hotkey;
enum { GAME_ACTION_BOOST, GAME_ACTION_BOOST_KEY, GAME_ACTION_BOOST_ALT, GAME_ACTION_ZOOM_IN, GAME_ACTION_ZOOM_IN_KEY, GAME_ACTION_ZOOM_OUT, GAME_ACTION_ZOOM_OUT_KEY, GAME_ACTION_COUNT };

typedef struct gameplay_mode {
  bool food_flicker;
  bool food_float;
  bool uniform_food_color;
  bool show_crosshair;
  bool show_boost;
  bool show_shadows;
  bool show_background;
  bool show_accessories;
  bool death_effect;
  bool player_names_outline;
  bool const_food_scale;
  int food_type;
  int boost_type;
  int render_mode;
  float food_scale;
  float qsm;
  float bg_scale;
  float boost_strength;
  vec3 food_color;
} gameplay_mode;

#define MAX_FRIENDS 32
#define MAX_FRIEND_NAME_LEN MAX_NICKNAME_LEN
#define MAX_RECENT_NAMES 16

typedef struct user_settings {
  char version[4];
  char nickname[MAX_NICKNAME_LEN + 1];
  char ipv4[MAX_IPV4_LEN + 1];
  char skin_code[MAX_SKIN_CODE_LEN + 1];
  uint8_t accessory;
  bool custom_skin;
  uint8_t default_skin;
  int score;
  double play_time;
  int kills;
  font_size ui_font_size;
  font_size lb_font_size;
  font_size snake_names_font_size;
  font_size stats_font_size;

  // global settings:
  vec3 bd_color;
  vec4 laser_color;
  int laser_thickness;
  int cursor_size;
  int minimap_size;
  bool restart_rc;
  bool quit_mc;
  bool vsync;
  bool smooth_zoom;
  bool snake_scores;
  bool instant_restart;
  float zoom_step;
  int bot_radius_mult;
  int bot_follow_circle_score;

  gameplay_mode modes[2];

  // hotkeys:
  hotkey hotkeys[NUM_HOTKEYS];

  // Added at the end so existing settings files retain their original layout.
  bool resolution_auto;
  float resolution_scale;

  // Appended settings keep older profile data compatible during migration.
  float skin_transparency;
  int ui_update_rate_ms;
  int top_score;
  int top_kills;
  int total_kills;
  double total_play_time;
  int friend_count;
  char friends[MAX_FRIENDS][MAX_FRIEND_NAME_LEN + 1];
  bool friend_enabled[MAX_FRIENDS];
  bool friend_case_sensitive[MAX_FRIENDS];
  bool friend_wildcard[MAX_FRIENDS];
  char last_connection_status[96];
  bool last_connection_intentional;
  float normal_skin_transparency;
  float assist_skin_transparency;
  int normal_transparency_mode;
  int assist_transparency_mode;
  bool bot_detection;
  bool uniform_nick_color;
  vec3 uniform_nick_color_value;
  int enemy_count;
  char enemies[MAX_FRIENDS][MAX_FRIEND_NAME_LEN + 1];
  bool enemy_enabled[MAX_FRIENDS];
  bool enemy_case_sensitive[MAX_FRIENDS];
  bool enemy_wildcard[MAX_FRIENDS];
  int recent_name_count;
  char recent_names[MAX_RECENT_NAMES][MAX_NICKNAME_LEN + 1];
  bool head_marker;
  hotkey head_marker_hotkey;
  bool enter_bot_in_chat;
  hotkey chat_hotkey;
  char leaderboard_heading[97];
  bool global_online_indicators;
  float menu_background[3];
  bool custom_menu_background;
  bool menu_background_image;
  unsigned menu_background_revision;
  uint32_t menu_background_signature;
  bool chat_country_flags;
  bool profile_settings_seen;
  uint32_t social_prefs_signature;
  bool chat_sound_muted;
  uint32_t sound_prefs_signature;
  // Glow and animation on unlocked achievements; on unless the player turns it off.
  bool enhanced_visuals;
  uint32_t visual_prefs_signature;
  // A white line along the middle of snakes, set per gameplay mode: whose, by SNAKE_SPINE_*.
  bool normal_snake_spine, assist_snake_spine;
  int normal_spine_targets, assist_spine_targets;
  uint32_t spine_prefs_signature;
  // The background while in a game, chosen as the main menu's is: a colour, or an image tiled over the map.
  float game_background[3];
  bool custom_game_background;
  bool game_background_image;
  unsigned game_background_revision;
  uint32_t game_background_signature;
  // How large the game background image is drawn before it repeats.
  float game_background_scale;
  // Tint of the default background's segments, per gameplay mode; white leaves them as they are.
  float normal_segment_color[3], assist_segment_color[3];
  uint32_t segment_color_signature;
  // The eyes of the small skin previews follow the cursor (those of the Skin Editor's large preview always do).
  bool preview_eyes;
  uint32_t preview_eyes_signature;
  // Kill Cam: record the screen while playing and keep a clip around each kill.
  bool kill_cam;
  int kill_cam_quality;     // KILL_CAM_VERY_LOW .. KILL_CAM_FULL
  int kill_cam_min_score;   // the player's own score a kill needs to be kept
  int kill_cam_before;      // seconds of footage kept before a kill
  int kill_cam_after;       // and after it
  bool kill_cam_save_all;   // keep every clip without asking
  bool kill_cam_popup;      // show Clips this Session after a game
  uint32_t kill_cam_signature;
  int kill_cam_fps;         // frames recorded per second, 10 up to the screen's refresh rate
  // Hide every name badge (verified, VIP, country, channels) except the staff one. Off in older files.
  bool hide_badges;
  // Incognito: games report a random default skin and no name to the game server. Off in older files.
  bool incognito;
  // Hotkeys added later, valid while extra_hotkeys_signature is set.
  hotkey save_that_hotkey;   // keeps the last save_that_seconds of gameplay as a clip
  int save_that_seconds;     // 5 up to the VIP level's reach (30 to 320, killcam.c save_that_max); verified accounts only
  // Hides what is drawn over the game, for screenshots. active: something is hidden;
  // mode: which press it is at (HIDE_UI_*).
  hotkey hide_ui_hotkey;
  hotkey team_menu_hotkey;   // opens the clan signals (Help me!, Come Here, Danger, Fake Detected, Attack)
  uint32_t extra_hotkeys_signature;
  // The FPS and ping graph under those numbers in the HUD; shown unless this is set (so it is on in older files).
  bool hide_perf_graph;
  // Kill cam: also record kills whose victim was not seen on the screen. Off unless
  // the signature is set, as older files hold arbitrary bytes here.
  uint32_t kill_cam_invalid_signature;
  bool kill_cam_invalid_kills;
  // Clone Skin, for VIP members: opens a snake selector, and the skin of the snake
  // picked goes into My Skins. Valid while clone_hotkey_signature is set.
  uint32_t clone_hotkey_signature;
  hotkey clone_skin_hotkey;
  // Kill cam: whether the Assist laser and the crosshair appear in the clips. Both on
  // unless the signature is set (they always were recorded before).
  uint32_t kill_cam_overlay_signature;
  bool kill_cam_record_laser;
  bool kill_cam_record_crosshair;
  // Recording: opens the controls of a full gameplay recording (Start, Pause, Stop),
  // which is for VIP members. Valid while record_hotkey_signature is set.
  uint32_t record_hotkey_signature;
  hotkey record_hotkey;
  // Disable Zoom: the wheel and the zoom keys do nothing and the game keeps its own zoom.
  // Off unless zoom_signature is set.
  uint32_t zoom_signature;
  bool disable_zoom;
  // My Clips: the size of the folders, in quarter steps from the normal one. 0 in older files.
  int clip_folder_zoom;
  // Record Audio: 0 off (as in older files), 1 the game's own sound, 2 what the rest of the computer plays,
  // 3 both (see killcam/audio_capture.h).
  int kill_cam_audio;
  // Reverse steering: instead of the cursor's direction, the game is told a point behind
  // the head, on one side then the other, so the snake goes towards the cursor in a wiggle (see input.c).
  // Valid while reverse_steering_signature is set.
  uint32_t reverse_steering_signature;
  bool reverse_legacy_normal, reverse_legacy_assist; // Reserved for the binary settings layout.
  int reverse_interval_ms;      // how long one side is held before the other may be taken
  float reverse_behind_angle;   // degrees the reported point lies off straight behind
  float reverse_engage_angle;   // the wiggle starts once the snake heads within this many degrees of the cursor
  // The second pattern of reverse steering: the point circles the head. Valid while reverse_spin_signature is set.
  uint32_t reverse_spin_signature;
  int reverse_pattern;          // REVERSE_SIDE_TO_SIDE or REVERSE_SPIN
  int reverse_spin_ms;          // one full circle
  int reverse_spin_steps;       // points told in a circle
  int reverse_spin_direction;   // REVERSE_SPIN_ALTERNATE, _CLOCKWISE or _COUNTER
  // Food Neon Glow, per gameplay mode: a glow around every food, whatever its shape. Valid while
  // food_neon_signature is set.
  uint32_t food_neon_signature;
  bool normal_food_neon, assist_food_neon;
  // Snake Mouth, per gameplay mode ([0] Normal, [1] Assist): a mouth on every snake's head, open while it
  // eats, chewing for a moment after, closed otherwise. Valid while mouth_signature is set.
  uint32_t mouth_signature;
  bool mouth[2];
  int mouth_shape[2];        // MOUTH_*
  float mouth_chew_speed[2]; // 1 is the usual pace
  float mouth_scale[2];      // 1 is the usual size; came after the rest, so checked on its own
  // Where the mouth is moved to from its usual place, in the head's own measure (its radius is 14.5):
  // towards the snout (back when negative), and to the snake's right (left when negative). Also checked alone.
  float mouth_forward[2], mouth_sideways[2];
  // Snake Emotions, per gameplay mode: eyebrows on every snake that show what it is up to. Which of the
  // emotions are shown is emotion_mask (a bit for each of EMOTION_*). Valid while emotion_signature is set.
  uint32_t emotion_signature;
  bool emotions[2];
  int emotion_mask[2];
  // The eyebrows: moved towards the snout (back when negative), and how thick they are (1 the usual). These
  // came after the rest of the emotions and are checked alone.
  float brow_forward[2], brow_thickness[2];
  // More of Cosmetic Fun, per gameplay mode. Valid while fun_signature is set.
  uint32_t fun_signature;
  // The Food Village: a background of the little foods' homes, in place of the game's own.
  bool village[2];
  // Gore: blood from the player's own head when they die, blood where any snake died, and its skeleton,
  // all gone after gore_fade seconds.
  bool gore[2], gore_splatter[2], gore_decals[2], gore_skeletons[2];
  float gore_fade[2];
  // Snake Limbs: up to limb_pairs pairs of legs along every snake, limb_spacing body widths apart, running.
  bool limbs[2];
  int limb_style[2], limb_pairs[2];   // LIMB_*
  float limb_spacing[2], limb_size[2], limb_speed[2];
  // A plainer, clearer look, per gameplay mode (what the NTL preset is made of). Valid while clarity_signature is set.
  uint32_t clarity_signature;
  // High Visibility Skins: textured snakes without the wave of darker rings along the body, every part at full brightness.
  bool high_visibility[2];
  // How solid the food is drawn: 1 as always, less lets the game show through it.
  float food_opacity[2];
  // All Users, Rankers: the score a snake played without the client needs to be listed, RANKER_SCORE_MIN to
  // RANKER_SCORE_MAX. Anything else (as in an older file) stands for RANKER_SCORE_DEFAULT.
  int ranker_min_score;
  // Head Marker style: HEAD_MARKER_NORMAL always shown, HEAD_MARKER_AUTO only while another snake is close,
  // HEAD_MARKER_SMART always shown and coloured by what is going on (see head_marker_color in redraw.c).
  // Valid while head_marker_style_signature is set.
  uint32_t head_marker_style_signature;
  int head_marker_style;
  // The Smart head marker's features, valid while head_marker_features_signature is set. race_detection: its colour
  // shows a race; race_hints: an arrow beside it to the side a swipe would kill the other snake on. A race starts
  // with the other head no more than race_reach_along ahead or behind, and the two bodies' fronts no more than
  // race_reach_side apart, both in the two snakes' widths together.
  uint32_t head_marker_features_signature;
  bool race_detection, race_hints;
  float race_reach_along, race_reach_side;
  // Thresholds of the race colours and hints, for tuning; valid while race_tuning_signature is set. race_level: the
  // heads count as level within this many widths. A swipe (see marker_swipe_kills in redraw.c) kills once the
  // player's body comes within race_kill_reach of the other snake's way (times the player's body radius), while the
  // other tip is no more than race_head_share of the player's head radius past its centre; it is lost once the
  // player's tip comes within race_death_reach of the other body (times that body's radius). race_margin: a lead,
  // in widths, the hint asks for on top.
  uint32_t race_tuning_signature;
  float race_level, race_kill_reach, race_death_reach, race_head_share, race_margin;
  // The Smart head marker's danger hints: a red arrow beside the marker to each side the snake cannot turn to
  // without running into a body. Valid while danger_hints_signature is set (on in older files).
  uint32_t danger_hints_signature;
  bool danger_hints;
  // Classic Minimap: a crosshair across the minimap and the hours of a clock around its edge. Off in older files.
  bool classic_minimap;
  // The layout (LAYOUT_*): menus, window colours and the HUD. Vlither-Social's own in older files.
  int layout_style;
  // The hotkeys' list at the top left in every layout and even with the Hotkey menu closed. Off (as in older files):
  // only Vlither-Social's layout shows it, while the Hotkey menu is open.
  bool always_show_hotkeys;
  // Per gameplay mode: the seconds between two beats of the boost's glow, the seconds a food's flicker takes, and
  // whether every boost effect takes each segment's colour (else the first segment's for the whole snake). Valid
  // while effect_timing_signature is set.
  uint32_t effect_timing_signature;
  float boost_pulse_interval[2], food_flicker_interval[2];
  bool boost_segment_colors[2];
  // Recording-only alias, appended to preserve older binary settings layouts.
  uint32_t recording_nick_signature;
  bool recording_custom_nick;
  char recording_nick[96];
  // Append new fields so saved settings and older presets keep their offsets.
  uint32_t food_color_range_signature;
  food_color_range food_colors[2];
  uint32_t recording_skin_signature;
  bool recording_custom_skin;
  char recording_skin_name[64];
  char recording_skin_code[MAX_SKIN_CODE_LEN + 1];
  int recording_skin_default, recording_skin_accessory;
  uint32_t food_rotation_signature;
  bool food_rotation[2]; // Appended: preserve the layout of older settings files.
  uint32_t cursor_signature;
  bool recording_capture_cursor, custom_cursor_color;
  float cursor_color[3];
  uint32_t custom_cursor_signature, custom_cursor_revision;
  bool use_custom_cursor;
  int custom_cursor_kind, custom_cursor_size, custom_cursor_hot_x, custom_cursor_hot_y;
  uint32_t spine_color_signature;
  float normal_spine_color[3], assist_spine_color[3];
  // The main menu background's colour effect, over its colour or its image. Valid while menu_fx_signature is set.
  uint32_t menu_fx_signature;
  background_fx menu_fx;
  // Appended so existing binary settings keep their offsets.
  uint32_t play_mode_signature;
  int play_mode; // 0 normal, 1 incognito, 2 private
  bool ai_training_enabled; // Debug Menu -> Experiments: record games for the AI, show AI Controlled (ai_training.c)
  int ai_style; // the style AI Controlled plays (ai_style_key)
  // Appended: older binary settings retain all existing field offsets.
  uint32_t food_hide_signature;
  int hide_food[2]; // Normal and Assist: off, tiny (<3), small (<8), all.
  uint32_t mobile_header_signature;
  bool simulate_mobile_header;
  uint32_t singleplayer_signature;
  int singleplayer_bots,singleplayer_smartness;
  bool singleplayer_skip_setup; // Keep setup available in Settings when Play skips the popup.
  // Debug Menu -> Experiments: Experimental Connection Flow (loop.c), and the address family that last let the player in.
  uint32_t connect_flow_signature;
  bool experimental_connect_flow, connect_last_v6;
  // Appended to preserve the offsets in existing settings and presets.
  uint32_t reverse_hotkey_signature;
  hotkey reverse_steering_hotkey;
  // Appended: the main menu's Blob animation (background_fx.h). Valid while menu_blob_signature is set.
  uint32_t menu_blob_signature;
  background_blob menu_blob;
  // Appended: the main menu's Galaxy animation. Valid while menu_galaxy_signature is set.
  uint32_t menu_galaxy_signature;
  background_galaxy menu_galaxy;
  // Appended: how the cursor stirs the main menu's Galaxy. Valid while menu_smoke_signature is set.
  uint32_t menu_smoke_signature;
  background_smoke menu_smoke;
  // Appended: the Galaxy as the game's background. Valid while game_galaxy_signature is set.
  uint32_t game_galaxy_signature;
  background_game_galaxy game_galaxy;
  // Appended: AI Training's end-of-game popup. Off: every recorded game is kept with ai_keep_style without asking.
  uint32_t ai_keep_signature;
  bool ai_keep_prompt;
  int ai_keep_style;
  // Appended: where the Streamer Radar reads a streamer's minimap in their stream's picture (ui/streamer_radar.h's
  // radar_region). Valid while radar_signature is RADAR_SETTINGS_SIGNATURE.
  uint32_t radar_signature;
  int radar_corner;
  float radar_size, radar_x, radar_y, radar_custom_size;
  // Appended: the colour of the streamer's dot on their minimap, picked in the radar's preview (white when not picked).
  uint32_t radar_dot_signature;
  bool radar_dot_custom;
  unsigned char radar_dot[3];
  // Appended: the Streamer Radar's arrow on the screen pointing towards the streamer. On by default.
  uint32_t radar_arrow_signature;
  bool radar_arrow;
  // Appended: that arrow's size (1: the full 32-pixel arrow). 43% by default.
  uint32_t radar_arrow_size_signature;
  float radar_arrow_size;
  // Appended to preserve the on-disk layout of older settings.
  uint32_t food_brightness_signature;
  float food_brightness[2];
  uint32_t steering_signature;
  bool steering_avoid,steering_mouse,steering_assist,steering_normal;
  float steering_horizon,steering_margin,steering_max_angle,steering_smoothing;
  uint32_t map_center_signature;
  bool map_center_enabled;
  float map_center_color[4];
  float map_center_radius;
  uint32_t game_default_background_signature;
  bool game_default_background;
  uint32_t game_actions_signature;
  hotkey game_actions[GAME_ACTION_COUNT];
  // Show Snake Tags (each mode, under Show Accessories): custom and NTL MOD tags on snakes. On in a file from before it.
  uint32_t snake_tags_signature;
  bool show_snake_tags[2];
  // Chat message effects (ui/chat_effects_ui.inc): on unless the player turns them off; Reduce motion draws a soft
  // glow on the trigger instead of moving it or throwing particles.
  uint32_t chat_effects_signature;
  bool chat_effects,chat_effects_reduce;
  // Chat censoring (ui/chat_censor_ui.inc): bad words starred unless the player turns it off (then highlighted only).
  uint32_t chat_censor_signature;
  bool chat_censor;
  // The Gameplay Recording tip: whether recording (kill_cam) was ever on, and how many games with a kill of a
  // 4000+ snake were played while it never was (the tip shows on the 1st, 11th, 21st... of those).
  uint32_t record_tip_signature;
  bool kill_cam_ever_enabled;
  int record_tip_games;
  // Classic Look (each mode, under Render Mode): snakes, food and the minimap drawn as vlither 1.6 drew them, with
  // everything newer (accessories, mouths, boost effects, backgrounds...) on top. Off in a file from before it.
  uint32_t classic_look_signature;
  bool classic_look[2];
  // Smooth Skin (each mode, under Render Mode): textured snakes drawn as one smooth tube in their skin's colours
  // instead of a row of round textured parts. Off in a file from before it.
  uint32_t smooth_skin_signature;
  bool smooth_skin[2];
  // Enables the Reverse Steering hotkey in both Normal and Assist modes.
  uint32_t reverse_public_signature;
  bool reverse_enabled;
  // The clan and party signals menu's look (Settings -> Hotkeys, 2026-11-23): SIGNAL_MENU_* below, the list with
  // coloured number chips by default. Unset in a file from before it.
  uint32_t signal_menu_signature;
  int signal_menu_style;
  // Clan markers on the minimap that are a picture or an emoji, in percent of their size before 2026-11-23
  // (Gameplay -> Team -> Configure marker): 100..180, 130 by default.
  uint32_t marker_icon_signature;
  int marker_icon_percent;
  // Reward animations (ui/reward_fx.inc, 2026-11-24): bought items fly into the backpack, using VIP shows VIP Active.
  // On unless the player turns them off (My Profile -> Region & Language). Unset in a file from before it.
  uint32_t reward_fx_signature;
  bool reward_fx;
  // Touch controls (the Android client only, Settings -> General -> Mobile, 2026-11-28): how a
  // finger steers (TOUCH_STEER_*), the joystick's and buttons' size (0 small, 1 medium, 2 large), where the boost
  // button sits (TOUCH_BOOST_*), how the view zooms (TOUCH_ZOOM_*) and how opaque the controls are (20..100 %).
  uint32_t touch_signature;
  int touch_steer, touch_size, touch_boost, touch_zoom, touch_opacity;
  // Added 2026-11-29: where the player dragged the controls to (Customize Positions), as a share of the window's
  // width and height, x below 0 for the usual spot; and whether Normal and Assist show the laser on a phone.
  uint32_t touch_place_signature;
  float touch_place[TOUCH_PLACES][2];
  bool touch_laser[2];
  uint32_t interaction_signature;
  hotkey interaction_hotkey;
  uint8_t interaction_slots[10];
  int interaction_style;
  float touch_zoom_in_place[2];
  touch_button_style touch_buttons[TOUCH_BUTTONS];
#ifdef __ANDROID__
  float mobile_refresh_rate; // 0 lets Android choose
  bool mobile_refresh_custom;
  int mobile_social_button_scale;
#endif
  // Interaction (2026-12-07, R1): a sticker per key for SVIP, 0 for the key's emoji. Older files read it as all 0.
  uint64_t interaction_stickers[10];
  // Inventory notifications (2026-12-07): muted unless the player turns them on in the Inventory. Older files read false.
  bool inventory_unmuted;
} user_settings;
#ifdef __ANDROID__
enum { MOBILE_SOCIAL_BUTTON_SCALE_DEFAULT = 150 };
#endif
#define INTERACTION_SIGNATURE 0x494e5431
enum { INTERACTION_SLOTS=10, INTERACTION_REACTIONS=32 };
enum { INTERACTION_GRID, INTERACTION_BAR, INTERACTION_STYLES };
#define TOUCH_SIGNATURE 0x54434831
#define TOUCH_PLACE_SIGNATURE 0x54504c31
enum { TOUCH_STEER_FLOATING, TOUCH_STEER_FIXED, TOUCH_STEER_FINGER, TOUCH_STEERS };
enum { TOUCH_BOOST_LEFT, TOUCH_BOOST_RIGHT, TOUCH_BOOST_OFF, TOUCH_BOOSTS };
enum { TOUCH_ZOOM_PINCH, TOUCH_ZOOM_BUTTONS, TOUCH_ZOOM_BOTH, TOUCH_ZOOMS };
#define REVERSE_PUBLIC_SIGNATURE 0x52565031
#define SIGNAL_MENU_SIGNATURE 0x53474d31
enum { SIGNAL_MENU_LIST, SIGNAL_MENU_WHEEL, SIGNAL_MENU_BAR, SIGNAL_MENU_CLASSIC, SIGNAL_MENU_STYLES };
#define MARKER_ICON_SIGNATURE 0x4d4b4931
#define MARKER_ICON_DEFAULT 130
#define CLASSIC_LOOK_SIGNATURE 0x434c4b31
#define SMOOTH_SKIN_SIGNATURE 0x534d5331
// Classic Look is a developer feature (SOCIAL_DEV_FEATURE_CLASSIC_LOOK in social_service.h): it draws only for a
// signed-in account that has it, whatever the settings say.
#define USER_SETTINGS_CLASSIC_LOOK_FEATURE 4
int ui_social_dev_feature_state(int feature);
// Whether a mode (0 Normal, 1 Assist) has Classic Look on, and whether the mode being played has.
static inline bool user_settings_classic_look_in(const user_settings* s, int mode) { return s->classic_look[mode ? 1 : 0] && ui_social_dev_feature_state(USER_SETTINGS_CLASSIC_LOOK_FEATURE) == 1; }
static inline bool user_settings_classic_look(const user_settings* s) { return user_settings_classic_look_in(s, s->hotkeys[HOTKEY_ASSIST].active); }
#define GAME_ACTIONS_SIGNATURE 0x47414331
static inline int user_settings_action_default(int action){const int keys[]={TKEY_MOUSE_BASE,32,265,TKEY_WHEEL_UP,78,TKEY_WHEEL_DOWN,77};return keys[action];}
static inline bool user_settings_binding_used(const user_settings* s,const hotkey* except,int key){
 if(key<0)return false;
 for(int i=0;i<NUM_HOTKEYS;i++)if(s->hotkeys+i!=except&&s->hotkeys[i].key==key)return true;
 const hotkey* extra[]={&s->head_marker_hotkey,&s->chat_hotkey,&s->save_that_hotkey,&s->team_menu_hotkey,&s->clone_skin_hotkey,&s->record_hotkey,&s->reverse_steering_hotkey,&s->interaction_hotkey};
 for(size_t i=0;i<sizeof(extra)/sizeof(extra[0]);i++)if(extra[i]!=except&&extra[i]->key==key)return true;
 if(s->game_actions_signature==GAME_ACTIONS_SIGNATURE)for(int i=0;i<GAME_ACTION_COUNT;i++)if(s->game_actions+i!=except&&s->game_actions[i].key==key)return true;
 return false;
}
static inline void user_settings_game_actions_default(user_settings* s){
 memset(s->game_actions,0,sizeof(s->game_actions));for(int i=0;i<GAME_ACTION_COUNT;i++)s->game_actions[i].key=-1;
 s->game_actions_signature=GAME_ACTIONS_SIGNATURE;
 for(int i=0;i<GAME_ACTION_COUNT;i++){int key=user_settings_action_default(i);s->game_actions[i].key=user_settings_binding_used(s,s->game_actions+i,key)?-1:key;s->game_actions[i].mode=1;}
}
#define MAP_CENTER_SIGNATURE 0x4d435231
#define MAP_CENTER_RADIUS_DEFAULT 50.0f
#define MAP_CENTER_RADIUS_MIN 1.0f
#define MAP_CENTER_RADIUS_MAX 1000.0f
static inline void user_settings_map_center_default(user_settings* s){
 s->map_center_signature=MAP_CENTER_SIGNATURE;s->map_center_enabled=true;
 s->map_center_radius=MAP_CENTER_RADIUS_DEFAULT;
 s->map_center_color[0]=1;s->map_center_color[1]=s->map_center_color[2]=.15f;s->map_center_color[3]=1;
}
static inline void user_settings_map_center_validate(user_settings* s){
 if(s->map_center_signature!=MAP_CENTER_SIGNATURE){user_settings_map_center_default(s);return;}
 unsigned char enabled;memcpy(&enabled,&s->map_center_enabled,1);s->map_center_enabled=enabled==1;
 if(!(s->map_center_radius>=MAP_CENTER_RADIUS_MIN&&s->map_center_radius<=MAP_CENTER_RADIUS_MAX))s->map_center_radius=MAP_CENTER_RADIUS_DEFAULT;
 for(int i=0;i<4;i++)if(!(s->map_center_color[i]>=0&&s->map_center_color[i]<=1))s->map_center_color[i]=i==0||i==3?1:.15f;
}

#define STEERING_ADJUSTMENT_SIGNATURE 0x53544131
static inline void user_settings_steering_default(user_settings* s){s->steering_signature=STEERING_ADJUSTMENT_SIGNATURE;s->steering_avoid=false;s->steering_mouse=true;s->steering_assist=true;s->steering_normal=false;s->steering_horizon=.65f;s->steering_margin=3;s->steering_max_angle=90;s->steering_smoothing=.15f;}
static inline void user_settings_steering_validate(user_settings* s){
 if(s->steering_signature!=STEERING_ADJUSTMENT_SIGNATURE){user_settings_steering_default(s);return;}
 unsigned char flags[4];memcpy(flags,&s->steering_avoid,4);s->steering_avoid=flags[0]==1;s->steering_mouse=flags[1]==1;s->steering_assist=flags[2]==1;s->steering_normal=flags[3]==1;
 if(!(s->steering_horizon>=.15f&&s->steering_horizon<=1.5f))s->steering_horizon=.65f;
 if(!(s->steering_margin>=0&&s->steering_margin<=25))s->steering_margin=3;
 if(!(s->steering_max_angle>=10&&s->steering_max_angle<=150))s->steering_max_angle=90;
 if(!(s->steering_smoothing>=0&&s->steering_smoothing<=1))s->steering_smoothing=.15f;
}
#define FOOD_BRIGHTNESS_SIGNATURE 0x46425231
#define FOOD_BRIGHTNESS_DEFAULT 1.0f
#define FOOD_BRIGHTNESS_MIN .1f
#define FOOD_BRIGHTNESS_MAX 4.0f
#define RADAR_ARROW_SIZE_SIGNATURE 0x52415333 // 3: the default became 43% (from 25%)
#define RADAR_DOT_SIGNATURE 0x52444f31
#define RADAR_ARROW_SIGNATURE 0x52415231
#define RADAR_SETTINGS_SIGNATURE 0x52414431
// Bottom right, a fifth of the picture's height: how most streams show slither.io's minimap.
static inline void user_settings_radar_default(user_settings* s){s->radar_signature=RADAR_SETTINGS_SIGNATURE;s->radar_corner=0;s->radar_size=.2f;s->radar_x=.85f;s->radar_y=.8f;s->radar_custom_size=.2f;s->radar_dot_signature=RADAR_DOT_SIGNATURE;s->radar_dot_custom=false;s->radar_dot[0]=s->radar_dot[1]=s->radar_dot[2]=255;s->radar_arrow_signature=RADAR_ARROW_SIGNATURE;s->radar_arrow=true;s->radar_arrow_size_signature=RADAR_ARROW_SIZE_SIGNATURE;s->radar_arrow_size=.43f;}
#define REVERSE_HOTKEY_SIGNATURE 0x52564831
static inline void user_settings_reverse_hotkey(user_settings* s,bool approved,bool captured,bool pressed,bool held){
  hotkey* hk = &s->reverse_steering_hotkey;
  if (!approved || hk->key < 0) hk->active = false;
  else if (hk->mode || tkeyboard_binding_scroll(hk->key)) hk->active = !captured && held;
  else if (!captured && pressed) hk->active = !hk->active;
}
#define CONNECT_FLOW_SIGNATURE 0x43464c31
#define FOOD_HIDE_SIGNATURE 0x46484431
#define MOBILE_HEADER_SIGNATURE 0x4d484431
enum { HIDE_FOOD_OFF, HIDE_FOOD_TINY, HIDE_FOOD_SMALL, HIDE_FOOD_ALL, HIDE_FOOD_OPTIONS };
static inline bool user_settings_food_hidden(int policy,float size){return policy==HIDE_FOOD_ALL||(policy==HIDE_FOOD_TINY&&size<3)||(policy==HIDE_FOOD_SMALL&&size<8);}
#define FOOD_ROTATION_SIGNATURE 0x46525431
#define MENU_FX_SIGNATURE 0x4D465831
#define MENU_BLOB_SIGNATURE 0x4D424C31
#define MENU_GALAXY_SIGNATURE 0x4D474C31
#define MENU_SMOKE_SIGNATURE 0x4D534D31
#define GAME_GALAXY_SIGNATURE 0x47474C31
#define AI_KEEP_SIGNATURE 0x41494B31
#define RECORDING_SKIN_SIGNATURE 0x52534b31
#define RECORDING_NICK_SIGNATURE 0x524e4b31
#define EFFECT_TIMING_SIGNATURE 0x45544d31
// As they always were: a beat every third of a second, a flicker of about 1.36 seconds (2 pi times 13 frames).
#define BOOST_PULSE_DEFAULT 0.333f
#define BOOST_PULSE_MIN 0.1f
#define BOOST_PULSE_MAX 2.0f
#define FOOD_FLICKER_DEFAULT 1.36f
#define FOOD_FLICKER_MIN 0.3f
#define FOOD_FLICKER_MAX 5.0f
// How much faster than its default an effect beats with the interval set (a value out of range: the default).
static inline float effect_speed(float interval, float fallback, float low, float high) { return interval >= low && interval <= high ? fallback / interval : 1; }
#define RANKER_SCORE_MIN 1000
#define RANKER_SCORE_MAX 1000000
#define RANKER_SCORE_DEFAULT 75000
#define CLARITY_SIGNATURE 0x434C5231
#define HEAD_MARKER_STYLE_SIGNATURE 0x484D5331
enum { HEAD_MARKER_NORMAL, HEAD_MARKER_AUTO, HEAD_MARKER_SMART, HEAD_MARKER_STYLES };
#define HEAD_MARKER_FEATURES_SIGNATURE 0x484D4631
#define RACE_TUNING_SIGNATURE 0x52545531
#define DANGER_HINTS_SIGNATURE 0x44484E31
void user_settings_race_tuning_default(user_settings* usr_settings);
void user_settings_head_marker_features_default(user_settings* usr_settings);
enum { REVERSE_SIDE_TO_SIDE, REVERSE_SPIN };
enum { REVERSE_SPIN_ALTERNATE, REVERSE_SPIN_CLOCKWISE, REVERSE_SPIN_COUNTER };
#define REVERSE_SPIN_SIGNATURE 0x52565332
#define FOOD_NEON_SIGNATURE 0x464E4731
#define SNAKE_TAGS_SIGNATURE 0x53544731
#define MOUTH_SIGNATURE 0x4D4F5531
enum { MOUTH_SMILE, MOUTH_GAP, MOUTH_RAZOR, MOUTH_FANGS, MOUTH_SHAPES };
#define EMOTION_SIGNATURE 0x454D4F32
#define FUN_SIGNATURE 0x46554E31
enum { LIMB_FEET, LIMB_LEGS, LIMB_ANT, LIMB_WHEELS, LIMB_CRAB, LIMB_STYLES };
void user_settings_fun_default(user_settings* usr_settings);
// The signature before the player's own snake had emotions of its own.
#define EMOTION_SIGNATURE_EVERYONE 0x454D4F31
// Every snake: happy while eating, angry while boosting, scared with a larger snake's head close, sad while
// dying. From EMOTIONS_EVERYONE on, the player's own snake alone, of which more is known: smug for a moment
// after a kill, proud while first on the leaderboard, determined while the bot or Assist is steering.
enum { EMOTION_HAPPY, EMOTION_ANGRY, EMOTION_SCARED, EMOTION_SAD, EMOTIONS_EVERYONE,
       EMOTION_SMUG = EMOTIONS_EVERYONE, EMOTION_PROUD, EMOTION_DETERMINED, EMOTIONS };
#define REVERSE_STEERING_SIGNATURE 0x52565331
// 1: reverse steering is a developer feature (community developers, and whoever they gave it to). 0: for everyone
// (since 2026-11-22).
#define REVERSE_STEERING_DEV_ONLY 0
void user_settings_reverse_steering_default(user_settings* usr_settings);
// Hide UI: nothing hidden, everything hidden (first press), everything but the names, the minimap and the top ten (second).
enum { HIDE_UI_NOTHING, HIDE_UI_ALL, HIDE_UI_PARTLY };
static inline void user_settings_cycle_hud(user_settings* s){int stage=!s->hide_ui_hotkey.active?HIDE_UI_ALL:s->hide_ui_hotkey.mode==HIDE_UI_ALL?HIDE_UI_PARTLY:HIDE_UI_NOTHING;s->hide_ui_hotkey.mode=stage;s->hide_ui_hotkey.active=stage!=HIDE_UI_NOTHING;s->hotkeys[HOTKEY_HUD].active=true;}

enum { KILL_CAM_VERY_LOW, KILL_CAM_LOW, KILL_CAM_MEDIUM, KILL_CAM_HIGH, KILL_CAM_FULL, KILL_CAM_QUALITIES };
enum { SNAKE_SPINE_ME, SNAKE_SPINE_OTHERS, SNAKE_SPINE_EVERYONE };

void user_settings_default(user_settings* usr_settings);
bool user_settings_boost_colors_were(const gameplay_mode* mode);
bool user_settings_friend_matches(const user_settings* usr_settings,
                                  const char* nickname);
bool user_settings_enemy_matches(const user_settings* usr_settings,
                                 const char* nickname);
void read_user_settings(user_settings* usr_settings);
// The checks a settings file goes through after it is read, for settings that came from elsewhere (a shared config).
void user_settings_repair(user_settings* usr_settings);
void save_user_settings(user_settings* usr_settings);

#endif
