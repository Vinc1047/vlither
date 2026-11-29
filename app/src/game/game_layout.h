#ifndef GAME_LAYOUT_H
#define GAME_LAYOUT_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

typedef enum {
  HUD_TOP_TEN, HUD_PLAYER_NAME, HUD_SERVER, HUD_TIMER, HUD_HOTKEYS,
  HUD_KILLS, HUD_RANK, HUD_SCORE, HUD_MINIMAP, HUD_PARTY,
  HUD_CONNECTION, HUD_BRANDING, HUD_CLASSIC_STATS, HUD_NTL_STATS, HUD_NTL_PERFORMANCE,
  HUD_CURRENT_CLAN, // Added after layout code version 3: codes 1-3 hold the fifteen items before it.
  HUD_ITEM_COUNT
} hud_item;

enum { GAME_LAYOUT_STEPS = 1000, GAME_LAYOUT_LABEL_SIZE = 97,
       GAME_LAYOUT_MEDIA_COUNT = 4, GAME_LAYOUT_LABEL_COUNT = 10,
       GAME_LAYOUT_CODE_SIZE = 2304, GAME_LAYOUT_NAME_SIZE = 49, GAME_LAYOUT_PRESET_LIMIT = 32,
       GAME_LAYOUT_MESSAGE_SIZE = GAME_LAYOUT_CODE_SIZE + GAME_LAYOUT_NAME_SIZE };

enum { LAYOUT_SCALE_DEFAULT = 100, LAYOUT_SCALE_MIN = 25, LAYOUT_SCALE_MAX = 250 };

// Zero means the HUD style's built-in position. Stored coordinates are one-based.
typedef struct { unsigned short x, y; } hud_position;
typedef struct { uint8_t x, y; } hud_scale; // Percentage. Zero is 100%.
typedef struct {
  uint64_t asset;
  hud_position position;
  hud_scale scale;
  uint8_t hidden;
} hud_media;

typedef struct {
  hud_position items[HUD_ITEM_COUNT];
  uint16_t hidden[2]; // Normal, Assist
  hud_scale scale[HUD_ITEM_COUNT];
  uint8_t leaderboard_rows; // Zero keeps the original ten.
  uint8_t leaderboard_extra; // Zero shows rank outside the list, 1 always adds it, 2 hides it.
  bool has_heading;
  char labels[GAME_LAYOUT_LABEL_COUNT][GAME_LAYOUT_LABEL_SIZE];
  hud_media media[GAME_LAYOUT_MEDIA_COUNT];
} game_layout;

int game_layout_label_index(hud_item item);
const char* game_layout_label(const game_layout* layout, hud_item item);
void game_layout_format_label(hud_item item, const char* label, const char* first, const char* second,
                              const char* third, char* out, size_t size);
void game_layout_label_tokens(hud_item item, char* out, size_t size);
int game_layout_leaderboard_rows(const game_layout* layout);
bool game_layout_leaderboard_extra(const game_layout* layout, int rank);
float game_layout_scale(unsigned percent);
void game_layout_restore_item(game_layout* layout, hud_item item);

static inline bool game_layout_visible(const game_layout* layout, hud_item item, bool assist) {
  return !(layout->hidden[assist] & (1u << item));
}

static inline void game_layout_set_visible(game_layout* layout, hud_item item, bool assist, bool visible) {
  if (visible) layout->hidden[assist] &= (uint16_t)~(1u << item);
  else layout->hidden[assist] |= (uint16_t)(1u << item);
}

const game_layout* game_layout_active(void);
bool game_layout_apply(const game_layout* layout);
void game_layout_encode(const game_layout* layout, char code[GAME_LAYOUT_CODE_SIZE]);
bool game_layout_decode(const char* code, game_layout* layout);
void game_layout_message(const game_layout* layout, const char* name, char text[GAME_LAYOUT_MESSAGE_SIZE]);
bool game_layout_read_message(const char* text, game_layout* layout, char name[GAME_LAYOUT_NAME_SIZE]);

int game_layout_preset_count(void);
const char* game_layout_preset_name(int index);
const game_layout* game_layout_preset(int index);
bool game_layout_preset_save(const char* name, const game_layout* layout);
bool game_layout_preset_delete(int index);
bool game_layout_preset_import(const char* name, const game_layout* layout, char saved_as[GAME_LAYOUT_NAME_SIZE]);
bool game_layout_name_valid(const char* name);

float game_layout_axis(unsigned short coordinate, float start, float span, float extent, float default_position);
unsigned short game_layout_coordinate(float pos, float start, float span, float extent);

#endif
