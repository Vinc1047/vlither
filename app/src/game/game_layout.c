#include "game_layout.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

#define LAYOUT_PREFIX_V1 "VLITHER-LAYOUT-1:"
#define LAYOUT_PREFIX_V2 "VLITHER-LAYOUT-2:"
#define LAYOUT_PREFIX_V3 "VLITHER-LAYOUT-3:"
#define LAYOUT_PREFIX "VLITHER-LAYOUT-4:"
#define LAYOUT_FILE "app/res/user/game-layouts.txt"
#define LAYOUT_TEMP "app/res/user/game-layouts.tmp"

// Codes 1-3 were written before the Current Clan label and hold fifteen items.
enum { LAYOUT_V3_ITEMS = HUD_CURRENT_CLAN,
       LAYOUT_POSITIONS_END = sizeof(LAYOUT_PREFIX) - 1 + LAYOUT_V3_ITEMS * 5,
       LAYOUT_VISIBILITY_END = LAYOUT_POSITIONS_END + 8,
       ITEM_DEFAULT_CODE = 0xfffff, LEGACY_ITEM_HIDDEN_CODE = 0xffffe };
_Static_assert(HUD_ITEM_COUNT <= 16, "The layout visibility masks hold up to sixteen HUD items");

int game_layout_label_index(hud_item item) {
  switch (item) {
    case HUD_TOP_TEN: return 0;
    case HUD_PLAYER_NAME: return 1;
    case HUD_SERVER: return 2;
    case HUD_TIMER: return 3;
    case HUD_KILLS: return 4;
    case HUD_RANK: return 5;
    case HUD_SCORE: return 6;
    case HUD_CONNECTION: return 7;
    case HUD_BRANDING: return 8;
    case HUD_CURRENT_CLAN: return 9;
    default: return -1;
  }
}

const char* game_layout_label(const game_layout* layout, hud_item item) {
  int index = game_layout_label_index(item);
  return index >= 0 ? layout->labels[index] : "";
}

static const char* const label_tokens[HUD_ITEM_COUNT][3] = {
  [HUD_PLAYER_NAME] = {"{NAME}"}, [HUD_SERVER] = {"{SERVER}"}, [HUD_TIMER] = {"{TIME}"},
  [HUD_KILLS] = {"{KILLS}", "{BEST_KILLS}"}, [HUD_RANK] = {"{RANK}", "{PLAYERS}"},
  [HUD_SCORE] = {"{SCORE}", "{BEST_SCORE}"},
  [HUD_CONNECTION] = {"{FPS}", "{PING}", "{AVG_PING}"}, [HUD_BRANDING] = {"{VERSION}"},
  [HUD_CURRENT_CLAN] = {"{TAG}", "{CLAN}"}
};

void game_layout_format_label(hud_item item, const char* label, const char* first, const char* second,
                              const char* third, char* out, size_t size) {
  if (!size) return;
  const char* values[] = {first, second, third};
  for (; *label && size > 1; ) {
    int i = 0;
    const char* const* tokens = label_tokens[item];
    while (i < 3 && tokens[i] && strncmp(label, tokens[i], strlen(tokens[i]))) i++;
    if (i == 3 || !tokens[i] || !values[i]) {
      *out++ = *label++;
      size--;
      continue;
    }
    size_t count = strlen(values[i]);
    if (count >= size) break;
    memcpy(out, values[i], count);
    out += count;
    size -= count;
    label += strlen(tokens[i]);
  }
  *out = 0;
}

void game_layout_label_tokens(hud_item item, char* out, size_t size) {
  const char* const* tokens = label_tokens[item];
  snprintf(out, size, "%s%s%s%s%s", tokens[0] ? tokens[0] : "",
           tokens[1] ? "  " : "", tokens[1] ? tokens[1] : "",
           tokens[2] ? "  " : "", tokens[2] ? tokens[2] : "");
}

int game_layout_leaderboard_rows(const game_layout* layout) {
  return layout->leaderboard_rows ? layout->leaderboard_rows : 10;
}

bool game_layout_leaderboard_extra(const game_layout* layout, int rank) {
  if (rank <= 0 || layout->leaderboard_extra == 2) return false;
  return layout->leaderboard_extra == 1 || rank > game_layout_leaderboard_rows(layout);
}

float game_layout_scale(unsigned percent) {
  return percent ? percent / 100.f : 1.f;
}

void game_layout_restore_item(game_layout* layout, hud_item item) {
  layout->items[item] = (hud_position){0};
  layout->scale[item] = (hud_scale){0};
  game_layout_set_visible(layout, item, false, true);
  game_layout_set_visible(layout, item, true, true);
  int index = game_layout_label_index(item);
  if (index >= 0) memset(layout->labels[index], 0, GAME_LAYOUT_LABEL_SIZE);
  if (item == HUD_TOP_TEN) {
    layout->leaderboard_rows = layout->leaderboard_extra = 0;
    layout->has_heading = true;
  }
}

typedef struct {
  char name[GAME_LAYOUT_NAME_SIZE];
  game_layout layout;
} layout_preset;

static game_layout active;
static layout_preset presets[GAME_LAYOUT_PRESET_LIMIT];
static int preset_count;
static bool loaded;

static int layout_version(const char* text) {
  if (!text) return 0;
  if (!strncmp(text, LAYOUT_PREFIX, sizeof(LAYOUT_PREFIX) - 1)) return 4;
  if (!strncmp(text, LAYOUT_PREFIX_V3, sizeof(LAYOUT_PREFIX_V3) - 1)) return 3;
  if (!strncmp(text, LAYOUT_PREFIX_V2, sizeof(LAYOUT_PREFIX_V2) - 1)) return 2;
  if (!strncmp(text, LAYOUT_PREFIX_V1, sizeof(LAYOUT_PREFIX_V1) - 1)) return 1;
  return 0;
}

static bool decode_hex(const char* text, int length, unsigned* value) {
  const char digits[] = "0123456789ABCDEF";
  *value = 0;
  for (int i = 0; i < length; i++) {
    if (!text[i]) return false;
    const char* digit = strchr(digits, text[i]);
    if (!digit) return false;
    *value = *value * 16 + (unsigned)(digit - digits);
  }
  return true;
}

static unsigned encode_position(hud_position p) {
  return p.x ? ((unsigned)(p.x - 1) << 10) | (p.y - 1) : ITEM_DEFAULT_CODE;
}

static bool decode_position(unsigned value, hud_position* position) {
  if (value == ITEM_DEFAULT_CODE) return true;
  unsigned x = value >> 10, y = value & 1023;
  if (x > GAME_LAYOUT_STEPS || y > GAME_LAYOUT_STEPS) return false;
  *position = (hud_position){x + 1, y + 1};
  return true;
}

static bool valid_scale(unsigned scale) {
  return !scale || (scale >= LAYOUT_SCALE_MIN && scale <= LAYOUT_SCALE_MAX);
}

// Items added after code 3 that are still as built in: such a layout is written as code 3,
// so older clients can still read it.
static bool layout_needs_v4(const game_layout* layout) {
  for (int i = LAYOUT_V3_ITEMS; i < HUD_ITEM_COUNT; i++) {
    int label = game_layout_label_index(i);
    if (layout->items[i].x || layout->scale[i].x || layout->scale[i].y ||
        ((layout->hidden[0] | layout->hidden[1]) & (1u << i)) || (label >= 0 && layout->labels[label][0])) return true;
  }
  return false;
}

void game_layout_encode(const game_layout* layout, char code[GAME_LAYOUT_CODE_SIZE]) {
  bool v4 = layout_needs_v4(layout);
  int items = v4 ? HUD_ITEM_COUNT : LAYOUT_V3_ITEMS;
  memcpy(code, v4 ? LAYOUT_PREFIX : LAYOUT_PREFIX_V3, sizeof(LAYOUT_PREFIX));
  char* at = code + sizeof(LAYOUT_PREFIX) - 1;
  for (int i = 0; i < items; i++, at += 5)
    snprintf(at, 6, "%05X", encode_position(layout->items[i]));
  at += snprintf(at, 9, "%04X%04X", (unsigned)layout->hidden[0], (unsigned)layout->hidden[1]);

  // Sparse extra records keep a typical customized layout small enough to paste in chat.
  if (layout->leaderboard_rows || layout->leaderboard_extra)
    at += snprintf(at, 5, "R%02X%1X", layout->leaderboard_rows, layout->leaderboard_extra);
  for (int i = 0; i < items; i++)
    if (layout->scale[i].x || layout->scale[i].y)
      at += snprintf(at, 7, "S%1X%02X%02X", i, layout->scale[i].x, layout->scale[i].y);
  for (int i = 0; i < GAME_LAYOUT_LABEL_COUNT; i++) {
    size_t length = strlen(layout->labels[i]);
    if (!length && (i || !layout->has_heading)) continue;
    if (!v4 && i >= game_layout_label_index(HUD_CURRENT_CLAN)) continue;
    at += snprintf(at, 5, "T%1X%02X", i, (unsigned)length);
    for (size_t pos = 0; pos < length; pos++, at += 2)
      snprintf(at, 3, "%02X", (unsigned char)layout->labels[i][pos]);
  }
  for (int i = 0; i < GAME_LAYOUT_MEDIA_COUNT; i++) {
    const hud_media* media = &layout->media[i];
    if (!media->asset) continue;
    at += snprintf(at, 29, "M%1X%08X%08X%05X%02X%02X%1X", i,
                   (unsigned)(media->asset >> 32), (unsigned)media->asset,
                   encode_position(media->position), media->scale.x, media->scale.y, media->hidden);
  }
}

bool game_layout_decode(const char* code, game_layout* layout) {
  int version = layout_version(code);
  if (!version) return false;
  size_t length = strlen(code);
  int items = version >= 4 ? HUD_ITEM_COUNT : LAYOUT_V3_ITEMS;
  size_t extra = (size_t)(items - LAYOUT_V3_ITEMS) * 5;
  if (length >= GAME_LAYOUT_CODE_SIZE || (version == 1 && length != LAYOUT_POSITIONS_END) ||
      (version == 2 && length != LAYOUT_VISIBILITY_END) ||
      (version >= 3 && length < LAYOUT_VISIBILITY_END + extra)) return false;
  game_layout decoded = {0};
  const char* at = code + sizeof(LAYOUT_PREFIX) - 1;
  for (int i = 0; i < items; i++, at += 5) {
    unsigned value;
    if (!decode_hex(at, 5, &value)) return false;
    if (version == 1 && value == LEGACY_ITEM_HIDDEN_CODE) {
      game_layout_set_visible(&decoded, i, false, false);
      game_layout_set_visible(&decoded, i, true, false);
    } else if (!decode_position(value, &decoded.items[i])) return false;
  }
  if (version >= 2) {
    for (int mode = 0; mode < 2; mode++, at += 4) {
      unsigned hidden;
      if (!decode_hex(at, 4, &hidden) || hidden >> items) return false;
      decoded.hidden[mode] = (uint16_t)hidden;
    }
  }

  const char* end = code + length;
  while (at < end) {
    char kind = *at++;
    unsigned index, x, y, value;
    switch (kind) {
      case 'R':
        if (end - at < 3 || !decode_hex(at, 2, &x) || !decode_hex(at + 2, 1, &y) || x > 10 || y > 2) return false;
        decoded.leaderboard_rows = x;
        decoded.leaderboard_extra = y;
        at += 3;
        break;
      case 'S':
        if (end - at < 5 || !decode_hex(at, 1, &index) || index >= (unsigned)items ||
            !decode_hex(at + 1, 2, &x) || !valid_scale(x) || !decode_hex(at + 3, 2, &y) || !valid_scale(y)) return false;
        decoded.scale[index] = (hud_scale){x, y};
        at += 5;
        break;
      case 'T': {
        if (end - at < 3 || !decode_hex(at, 1, &index) ||
            index >= (unsigned)(version >= 4 ? GAME_LAYOUT_LABEL_COUNT : game_layout_label_index(HUD_CURRENT_CLAN)) ||
            !decode_hex(at + 1, 2, &value) || value >= GAME_LAYOUT_LABEL_SIZE || end - at - 3 < 2 * value) return false;
        at += 3;
        char* label = decoded.labels[index];
        memset(label, 0, GAME_LAYOUT_LABEL_SIZE);
        for (unsigned i = 0; i < value; i++, at += 2) {
          if (!decode_hex(at, 2, &x) || x < 32 || x == 127) return false;
          label[i] = (char)x;
        }
        if (!index) decoded.has_heading = true;
        break;
      }
      case 'M': {
        unsigned high, low, mask;
        if (end - at < 27 || !decode_hex(at, 1, &index) || index >= GAME_LAYOUT_MEDIA_COUNT ||
            !decode_hex(at + 1, 8, &high) || !decode_hex(at + 9, 8, &low) || (!high && !low) ||
            !decode_hex(at + 17, 5, &value) || !decode_hex(at + 22, 2, &x) || !valid_scale(x) ||
            !decode_hex(at + 24, 2, &y) || !valid_scale(y) || !decode_hex(at + 26, 1, &mask) || mask > 3) return false;
        hud_media* media = &decoded.media[index];
        *media = (hud_media){.asset = ((uint64_t)high << 32) | low, .scale = {x,y}, .hidden = mask};
        if (!decode_position(value, &media->position)) return false;
        at += 27;
        break;
      }
      default: return false;
    }
  }
  *layout = decoded;
  return true;
}

bool game_layout_name_valid(const char* name) {
  size_t length = strlen(name);
  if (!length || length >= GAME_LAYOUT_NAME_SIZE || name[0] == ' ' || name[length - 1] == ' ')
    return false;
  for (const unsigned char* at = (const unsigned char*)name; *at; at++)
    if (*at < 32 || *at == 127) return false;
  return true;
}

void game_layout_message(const game_layout* layout, const char* name, char text[GAME_LAYOUT_MESSAGE_SIZE]) {
  game_layout_encode(layout, text);
  if (name && game_layout_name_valid(name)) {
    size_t length = strlen(text);
    snprintf(text + length, GAME_LAYOUT_MESSAGE_SIZE - length, " %s", name);
  }
}

bool game_layout_read_message(const char* text, game_layout* layout, char name[GAME_LAYOUT_NAME_SIZE]) {
  name[0] = 0;
  if (!layout_version(text)) return false;
  size_t code_length = strcspn(text, " ");
  if (!text[code_length]) return game_layout_decode(text, layout);
  if (code_length >= GAME_LAYOUT_CODE_SIZE || !game_layout_name_valid(text + code_length + 1)) return false;
  char code[GAME_LAYOUT_CODE_SIZE];
  memcpy(code, text, code_length);
  code[code_length] = 0;
  if (!game_layout_decode(code, layout)) return false;
  strcpy(name, text + code_length + 1);  return true;
}

static void load_layouts(void) {
  if (loaded) return;
  loaded = true;
  FILE* file = fopen(LAYOUT_FILE, "r");
  if (!file) return;
  char line[GAME_LAYOUT_CODE_SIZE + GAME_LAYOUT_NAME_SIZE + 4];
  if (fgets(line, sizeof(line), file)) {
    line[strcspn(line, "\r\n")] = 0;
    game_layout_decode(line, &active);
  }
  while (preset_count < GAME_LAYOUT_PRESET_LIMIT && fgets(line, sizeof(line), file)) {
    size_t length = strcspn(line, "\r\n");
    if (!line[length] && !feof(file)) {
      int c;
      while ((c = fgetc(file)) != EOF && c != '\n') {}
      continue;
    }
    line[length] = 0;
    char* name = strchr(line, '\t');
    if (!name) continue;
    *name++ = 0;
    layout_preset* preset = &presets[preset_count];
    if (game_layout_name_valid(name) && game_layout_decode(line, &preset->layout)) {
      strcpy(preset->name, name);
      preset_count++;
    }
  }
  fclose(file);
}

static bool save_layouts(void) {
  FILE* file = fopen(LAYOUT_TEMP, "w");
  if (!file) return false;
  char code[GAME_LAYOUT_CODE_SIZE];
  game_layout_encode(&active, code);
  bool ok = fprintf(file, "%s\n", code) > 0;
  for (int i = 0; ok && i < preset_count; i++) {
    game_layout_encode(&presets[i].layout, code);
    ok = fprintf(file, "%s\t%s\n", code, presets[i].name) > 0;
  }
  if (fclose(file)) ok = false;
#ifdef _WIN32
  if (ok) ok = MoveFileExA(LAYOUT_TEMP, LAYOUT_FILE, MOVEFILE_REPLACE_EXISTING) != 0;
#else
  if (ok) ok = rename(LAYOUT_TEMP, LAYOUT_FILE) == 0;
#endif
  if (!ok) remove(LAYOUT_TEMP);
  return ok;
}

const game_layout* game_layout_active(void) {
  load_layouts();
  return &active;
}

bool game_layout_apply(const game_layout* layout) {
  load_layouts();
  game_layout previous = active;
  active = *layout;
  if (save_layouts()) return true;
  active = previous;
  return false;
}

int game_layout_preset_count(void) {
  load_layouts();
  return preset_count;
}

const game_layout* game_layout_preset(int index) {
  load_layouts();
  return index >= 0 && index < preset_count ? &presets[index].layout : NULL;
}

const char* game_layout_preset_name(int index) {
  return game_layout_preset(index) ? presets[index].name : NULL;
}

bool game_layout_preset_save(const char* name, const game_layout* layout) {
  load_layouts();
  if (!game_layout_name_valid(name)) return false;
  int index = 0;
  while (index < preset_count && strcmp(name, presets[index].name)) index++;
  bool added = index == preset_count;
  if (added && preset_count == GAME_LAYOUT_PRESET_LIMIT) return false;
  layout_preset previous = presets[index];
  layout_preset next = {.layout = *layout};
  strcpy(next.name, name);
  presets[index] = next;
  if (added) preset_count++;
  if (save_layouts()) return true;
  presets[index] = previous;
  if (added) preset_count--;
  return false;
}

bool game_layout_preset_import(const char* name, const game_layout* layout, char saved_as[GAME_LAYOUT_NAME_SIZE]) {
  if (!game_layout_name_valid(name)) return false;
  load_layouts();
  strcpy(saved_as, name);
  for (int suffix = 2; suffix <= GAME_LAYOUT_PRESET_LIMIT + 2; suffix++) {
    int index = 0;
    while (index < preset_count && strcmp(saved_as, presets[index].name)) index++;
    if (index == preset_count) return game_layout_preset_save(saved_as, layout);
    char saved_code[GAME_LAYOUT_CODE_SIZE], incoming_code[GAME_LAYOUT_CODE_SIZE];
    game_layout_encode(&presets[index].layout, saved_code);
    game_layout_encode(layout, incoming_code);
    if (!strcmp(saved_code, incoming_code)) return true;
    char ending[12];
    int digits = snprintf(ending, sizeof(ending), " (%d)", suffix);
    size_t length = strlen(name), max_length = GAME_LAYOUT_NAME_SIZE - 1 - digits;
    if (length > max_length) {
      length = max_length;
      while (length && ((unsigned char)name[length] & 0xc0) == 0x80) length--;
    }
    snprintf(saved_as, GAME_LAYOUT_NAME_SIZE, "%.*s%s", (int)length, name, ending);
  }
  return false;
}

bool game_layout_preset_delete(int index) {
  if (!game_layout_preset(index)) return false;
  layout_preset previous = presets[index];
  size_t tail = (size_t)(--preset_count - index) * sizeof(previous);
  memmove(presets + index, presets + index + 1, tail);
  if (save_layouts()) return true;
  memmove(presets + index + 1, presets + index, tail);
  presets[index] = previous;
  preset_count++;
  return false;
}

float game_layout_axis(unsigned short coordinate, float start, float span, float extent, float default_position) {
  if (!coordinate) return default_position;
  return start + fmaxf(0, span - extent) * (coordinate - 1) / GAME_LAYOUT_STEPS;
}

unsigned short game_layout_coordinate(float pos, float start, float span, float extent) {
  float travel = span - extent;
  if (travel <= 0) return 1;
  return (unsigned short)(1 + lroundf(GAME_LAYOUT_STEPS * fminf(1, fmaxf(0, (pos - start) / travel))));
}
